// SPDX-License-Identifier: GPL-2.0
/*
 * Copyright (c) 2000-2005 Silicon Graphics, Inc.
 * Copyright (c) 2013 Red Hat, Inc.
 * All Rights Reserved.
 */
#include "xfs.h"
#include "xfs_fs.h"
#include "xfs_shared.h"
#include "xfs_format.h"
#include "xfs_log_format.h"
#include "xfs_trans_resv.h"
#include "xfs_mount.h"
#include "xfs_inode.h"
#include "xfs_bmap.h"
#include "xfs_dir2.h"
#include "xfs_dir2_priv.h"
#include "xfs_error.h"
#include "xfs_trace.h"
#include "xfs_trans.h"
#include "xfs_buf_item.h"
#include "xfs_log.h"
#include "xfs_health.h"

/*
 * Function declarations.
 */
static int myxfs_dir2_leafn_add(struct myxfs_buf *bp, myxfs_da_args_t *args,
			      int index);
static void myxfs_dir2_leafn_rebalance(myxfs_da_state_t *state,
				     myxfs_da_state_blk_t *blk1,
				     myxfs_da_state_blk_t *blk2);
static int myxfs_dir2_leafn_remove(myxfs_da_args_t *args, struct myxfs_buf *bp,
				 int index, myxfs_da_state_blk_t *dblk,
				 int *rval);

/*
 * Convert data space db to the corresponding free db.
 */
static myxfs_dir2_db_t
myxfs_dir2_db_to_fdb(struct myxfs_da_geometry *geo, myxfs_dir2_db_t db)
{
	return myxfs_dir2_byte_to_db(geo, MYXFS_DIR2_FREE_OFFSET) +
			(db / geo->free_max_bests);
}

/*
 * Convert data space db to the corresponding index in a free db.
 */
static int
myxfs_dir2_db_to_fdindex(struct myxfs_da_geometry *geo, myxfs_dir2_db_t db)
{
	return db % geo->free_max_bests;
}

/*
 * Check internal consistency of a leafn block.
 */
#ifdef DEBUG
static myxfs_failaddr_t
myxfs_dir3_leafn_check(
	struct myxfs_inode	*dp,
	struct myxfs_buf		*bp)
{
	struct myxfs_dir2_leaf	*leaf = bp->b_addr;
	struct myxfs_dir3_icleaf_hdr leafhdr;

	myxfs_dir2_leaf_hdr_from_disk(dp->i_mount, &leafhdr, leaf);

	if (leafhdr.magic == MYXFS_DIR3_LEAFN_MAGIC) {
		struct myxfs_dir3_leaf_hdr *leaf3 = bp->b_addr;
		if (be64_to_cpu(leaf3->info.blkno) != myxfs_buf_daddr(bp))
			return __this_address;
	} else if (leafhdr.magic != MYXFS_DIR2_LEAFN_MAGIC)
		return __this_address;

	return myxfs_dir3_leaf_check_int(dp->i_mount, &leafhdr, leaf, false);
}

static inline void
myxfs_dir3_leaf_check(
	struct myxfs_inode	*dp,
	struct myxfs_buf		*bp)
{
	myxfs_failaddr_t		fa;

	fa = myxfs_dir3_leafn_check(dp, bp);
	if (!fa)
		return;
	myxfs_corruption_error(__func__, MYXFS_ERRLEVEL_LOW, dp->i_mount,
			bp->b_addr, BBTOB(bp->b_length), __FILE__, __LINE__,
			fa);
	ASSERT(0);
}
#else
#define	myxfs_dir3_leaf_check(dp, bp)
#endif

static myxfs_failaddr_t
myxfs_dir3_free_verify(
	struct myxfs_buf		*bp)
{
	struct myxfs_mount	*mp = bp->b_mount;
	struct myxfs_dir2_free_hdr *hdr = bp->b_addr;

	if (!myxfs_verify_magic(bp, hdr->magic))
		return __this_address;

	if (myxfs_has_crc(mp)) {
		struct myxfs_dir3_blk_hdr *hdr3 = bp->b_addr;

		if (!uuid_equal(&hdr3->uuid, &mp->m_sb.sb_meta_uuid))
			return __this_address;
		if (be64_to_cpu(hdr3->blkno) != myxfs_buf_daddr(bp))
			return __this_address;
		if (!myxfs_log_check_lsn(mp, be64_to_cpu(hdr3->lsn)))
			return __this_address;
	}

	/* XXX: should bounds check the myxfs_dir3_icfree_hdr here */

	return NULL;
}

static void
myxfs_dir3_free_read_verify(
	struct myxfs_buf	*bp)
{
	struct myxfs_mount	*mp = bp->b_mount;
	myxfs_failaddr_t		fa;

	if (myxfs_has_crc(mp) &&
	    !myxfs_buf_verify_cksum(bp, MYXFS_DIR3_FREE_CRC_OFF))
		myxfs_verifier_error(bp, -EFSBADCRC, __this_address);
	else {
		fa = myxfs_dir3_free_verify(bp);
		if (fa)
			myxfs_verifier_error(bp, -EFSCORRUPTED, fa);
	}
}

static void
myxfs_dir3_free_write_verify(
	struct myxfs_buf	*bp)
{
	struct myxfs_mount	*mp = bp->b_mount;
	struct myxfs_buf_log_item	*bip = bp->b_log_item;
	struct myxfs_dir3_blk_hdr	*hdr3 = bp->b_addr;
	myxfs_failaddr_t		fa;

	fa = myxfs_dir3_free_verify(bp);
	if (fa) {
		myxfs_verifier_error(bp, -EFSCORRUPTED, fa);
		return;
	}

	if (!myxfs_has_crc(mp))
		return;

	if (bip)
		hdr3->lsn = cpu_to_be64(bip->bli_item.li_lsn);

	myxfs_buf_update_cksum(bp, MYXFS_DIR3_FREE_CRC_OFF);
}

const struct myxfs_buf_ops myxfs_dir3_free_buf_ops = {
	.name = "myxfs_dir3_free",
	.magic = { cpu_to_be32(MYXFS_DIR2_FREE_MAGIC),
		   cpu_to_be32(MYXFS_DIR3_FREE_MAGIC) },
	.verify_read = myxfs_dir3_free_read_verify,
	.verify_write = myxfs_dir3_free_write_verify,
	.verify_struct = myxfs_dir3_free_verify,
};

/* Everything ok in the free block header? */
static myxfs_failaddr_t
myxfs_dir3_free_header_check(
	struct myxfs_buf		*bp,
	myxfs_ino_t		owner,
	myxfs_dablk_t		fbno)
{
	struct myxfs_mount	*mp = bp->b_mount;
	int			maxbests = mp->m_dir_geo->free_max_bests;
	unsigned int		firstdb;

	firstdb = (myxfs_dir2_da_to_db(mp->m_dir_geo, fbno) -
		   myxfs_dir2_byte_to_db(mp->m_dir_geo, MYXFS_DIR2_FREE_OFFSET)) *
			maxbests;
	if (myxfs_has_crc(mp)) {
		struct myxfs_dir3_free_hdr *hdr3 = bp->b_addr;

		if (be32_to_cpu(hdr3->firstdb) != firstdb)
			return __this_address;
		if (be32_to_cpu(hdr3->nvalid) > maxbests)
			return __this_address;
		if (be32_to_cpu(hdr3->nvalid) < be32_to_cpu(hdr3->nused))
			return __this_address;
		if (be64_to_cpu(hdr3->hdr.owner) != owner)
			return __this_address;
	} else {
		struct myxfs_dir2_free_hdr *hdr = bp->b_addr;

		if (be32_to_cpu(hdr->firstdb) != firstdb)
			return __this_address;
		if (be32_to_cpu(hdr->nvalid) > maxbests)
			return __this_address;
		if (be32_to_cpu(hdr->nvalid) < be32_to_cpu(hdr->nused))
			return __this_address;
	}
	return NULL;
}

static int
__myxfs_dir3_free_read(
	struct myxfs_trans	*tp,
	struct myxfs_inode	*dp,
	myxfs_ino_t		owner,
	myxfs_dablk_t		fbno,
	unsigned int		flags,
	struct myxfs_buf		**bpp)
{
	myxfs_failaddr_t		fa;
	int			err;

	err = myxfs_da_read_buf(tp, dp, fbno, flags, bpp, MYXFS_DATA_FORK,
			&myxfs_dir3_free_buf_ops);
	if (err || !*bpp)
		return err;

	/* Check things that we can't do in the verifier. */
	fa = myxfs_dir3_free_header_check(*bpp, owner, fbno);
	if (fa) {
		__myxfs_buf_mark_corrupt(*bpp, fa);
		myxfs_trans_brelse(tp, *bpp);
		*bpp = NULL;
		myxfs_dirattr_mark_sick(dp, MYXFS_DATA_FORK);
		return -EFSCORRUPTED;
	}

	/* try read returns without an error or *bpp if it lands in a hole */
	if (tp)
		myxfs_trans_buf_set_type(tp, *bpp, MYXFS_BLFT_DIR_FREE_BUF);

	return 0;
}

void
myxfs_dir2_free_hdr_from_disk(
	struct myxfs_mount		*mp,
	struct myxfs_dir3_icfree_hdr	*to,
	struct myxfs_dir2_free		*from)
{
	if (myxfs_has_crc(mp)) {
		struct myxfs_dir3_free	*from3 = (struct myxfs_dir3_free *)from;

		to->magic = be32_to_cpu(from3->hdr.hdr.magic);
		to->firstdb = be32_to_cpu(from3->hdr.firstdb);
		to->nvalid = be32_to_cpu(from3->hdr.nvalid);
		to->nused = be32_to_cpu(from3->hdr.nused);
		to->bests = from3->bests;

		ASSERT(to->magic == MYXFS_DIR3_FREE_MAGIC);
	} else {
		to->magic = be32_to_cpu(from->hdr.magic);
		to->firstdb = be32_to_cpu(from->hdr.firstdb);
		to->nvalid = be32_to_cpu(from->hdr.nvalid);
		to->nused = be32_to_cpu(from->hdr.nused);
		to->bests = from->bests;

		ASSERT(to->magic == MYXFS_DIR2_FREE_MAGIC);
	}
}

static void
myxfs_dir2_free_hdr_to_disk(
	struct myxfs_mount		*mp,
	struct myxfs_dir2_free		*to,
	struct myxfs_dir3_icfree_hdr	*from)
{
	if (myxfs_has_crc(mp)) {
		struct myxfs_dir3_free	*to3 = (struct myxfs_dir3_free *)to;

		ASSERT(from->magic == MYXFS_DIR3_FREE_MAGIC);

		to3->hdr.hdr.magic = cpu_to_be32(from->magic);
		to3->hdr.firstdb = cpu_to_be32(from->firstdb);
		to3->hdr.nvalid = cpu_to_be32(from->nvalid);
		to3->hdr.nused = cpu_to_be32(from->nused);
	} else {
		ASSERT(from->magic == MYXFS_DIR2_FREE_MAGIC);

		to->hdr.magic = cpu_to_be32(from->magic);
		to->hdr.firstdb = cpu_to_be32(from->firstdb);
		to->hdr.nvalid = cpu_to_be32(from->nvalid);
		to->hdr.nused = cpu_to_be32(from->nused);
	}
}

int
myxfs_dir2_free_read(
	struct myxfs_trans	*tp,
	struct myxfs_inode	*dp,
	myxfs_ino_t		owner,
	myxfs_dablk_t		fbno,
	struct myxfs_buf		**bpp)
{
	return __myxfs_dir3_free_read(tp, dp, owner, fbno, 0, bpp);
}

static int
myxfs_dir2_free_try_read(
	struct myxfs_trans	*tp,
	struct myxfs_inode	*dp,
	myxfs_ino_t		owner,
	myxfs_dablk_t		fbno,
	struct myxfs_buf		**bpp)
{
	return __myxfs_dir3_free_read(tp, dp, owner, fbno, MYXFS_DABUF_MAP_HOLE_OK,
			bpp);
}

static int
myxfs_dir3_free_get_buf(
	myxfs_da_args_t		*args,
	myxfs_dir2_db_t		fbno,
	struct myxfs_buf		**bpp)
{
	struct myxfs_trans	*tp = args->trans;
	struct myxfs_inode	*dp = args->dp;
	struct myxfs_mount	*mp = dp->i_mount;
	struct myxfs_buf		*bp;
	int			error;
	struct myxfs_dir3_icfree_hdr hdr;

	error = myxfs_da_get_buf(tp, dp, myxfs_dir2_db_to_da(args->geo, fbno),
			&bp, MYXFS_DATA_FORK);
	if (error)
		return error;

	myxfs_trans_buf_set_type(tp, bp, MYXFS_BLFT_DIR_FREE_BUF);
	bp->b_ops = &myxfs_dir3_free_buf_ops;

	/*
	 * Initialize the new block to be empty, and remember
	 * its first slot as our empty slot.
	 */
	memset(bp->b_addr, 0, sizeof(struct myxfs_dir3_free_hdr));
	memset(&hdr, 0, sizeof(hdr));

	if (myxfs_has_crc(mp)) {
		struct myxfs_dir3_free_hdr *hdr3 = bp->b_addr;

		hdr.magic = MYXFS_DIR3_FREE_MAGIC;

		hdr3->hdr.blkno = cpu_to_be64(myxfs_buf_daddr(bp));
		hdr3->hdr.owner = cpu_to_be64(args->owner);
		uuid_copy(&hdr3->hdr.uuid, &mp->m_sb.sb_meta_uuid);
	} else
		hdr.magic = MYXFS_DIR2_FREE_MAGIC;
	myxfs_dir2_free_hdr_to_disk(mp, bp->b_addr, &hdr);
	*bpp = bp;
	return 0;
}

/*
 * Log entries from a freespace block.
 */
STATIC void
myxfs_dir2_free_log_bests(
	struct myxfs_da_args	*args,
	struct myxfs_dir3_icfree_hdr *hdr,
	struct myxfs_buf		*bp,
	int			first,		/* first entry to log */
	int			last)		/* last entry to log */
{
	struct myxfs_dir2_free	*free = bp->b_addr;

	ASSERT(free->hdr.magic == cpu_to_be32(MYXFS_DIR2_FREE_MAGIC) ||
	       free->hdr.magic == cpu_to_be32(MYXFS_DIR3_FREE_MAGIC));
	myxfs_trans_log_buf(args->trans, bp,
			  (char *)&hdr->bests[first] - (char *)free,
			  (char *)&hdr->bests[last] - (char *)free +
			   sizeof(hdr->bests[0]) - 1);
}

/*
 * Log header from a freespace block.
 */
static void
myxfs_dir2_free_log_header(
	struct myxfs_da_args	*args,
	struct myxfs_buf		*bp)
{
#ifdef DEBUG
	myxfs_dir2_free_t		*free;		/* freespace structure */

	free = bp->b_addr;
	ASSERT(free->hdr.magic == cpu_to_be32(MYXFS_DIR2_FREE_MAGIC) ||
	       free->hdr.magic == cpu_to_be32(MYXFS_DIR3_FREE_MAGIC));
#endif
	myxfs_trans_log_buf(args->trans, bp, 0,
			  args->geo->free_hdr_size - 1);
}

/*
 * Convert a leaf-format directory to a node-format directory.
 * We need to change the magic number of the leaf block, and copy
 * the freespace table out of the leaf block into its own block.
 */
int						/* error */
myxfs_dir2_leaf_to_node(
	myxfs_da_args_t		*args,		/* operation arguments */
	struct myxfs_buf		*lbp)		/* leaf buffer */
{
	myxfs_inode_t		*dp;		/* incore directory inode */
	int			error;		/* error return value */
	struct myxfs_buf		*fbp;		/* freespace buffer */
	myxfs_dir2_db_t		fdb;		/* freespace block number */
	__be16			*from;		/* pointer to freespace entry */
	int			i;		/* leaf freespace index */
	myxfs_dir2_leaf_t		*leaf;		/* leaf structure */
	myxfs_dir2_leaf_tail_t	*ltp;		/* leaf tail structure */
	int			n;		/* count of live freespc ents */
	myxfs_dir2_data_off_t	off;		/* freespace entry value */
	myxfs_trans_t		*tp;		/* transaction pointer */
	struct myxfs_dir3_icfree_hdr freehdr;

	trace_myxfs_dir2_leaf_to_node(args);

	dp = args->dp;
	tp = args->trans;
	/*
	 * Add a freespace block to the directory.
	 */
	if ((error = myxfs_dir2_grow_inode(args, MYXFS_DIR2_FREE_SPACE, &fdb))) {
		return error;
	}
	ASSERT(fdb == myxfs_dir2_byte_to_db(args->geo, MYXFS_DIR2_FREE_OFFSET));
	/*
	 * Get the buffer for the new freespace block.
	 */
	error = myxfs_dir3_free_get_buf(args, fdb, &fbp);
	if (error)
		return error;

	myxfs_dir2_free_hdr_from_disk(dp->i_mount, &freehdr, fbp->b_addr);
	leaf = lbp->b_addr;
	ltp = myxfs_dir2_leaf_tail_p(args->geo, leaf);
	if (be32_to_cpu(ltp->bestcount) >
				(uint)dp->i_disk_size / args->geo->blksize) {
		myxfs_buf_mark_corrupt(lbp);
		myxfs_da_mark_sick(args);
		return -EFSCORRUPTED;
	}

	/*
	 * Copy freespace entries from the leaf block to the new block.
	 * Count active entries.
	 */
	from = myxfs_dir2_leaf_bests_p(ltp);
	for (i = n = 0; i < be32_to_cpu(ltp->bestcount); i++, from++) {
		off = be16_to_cpu(*from);
		if (off != NULLDATAOFF)
			n++;
		freehdr.bests[i] = cpu_to_be16(off);
	}

	/*
	 * Now initialize the freespace block header.
	 */
	freehdr.nused = n;
	freehdr.nvalid = be32_to_cpu(ltp->bestcount);

	myxfs_dir2_free_hdr_to_disk(dp->i_mount, fbp->b_addr, &freehdr);
	myxfs_dir2_free_log_bests(args, &freehdr, fbp, 0, freehdr.nvalid - 1);
	myxfs_dir2_free_log_header(args, fbp);

	/*
	 * Converting the leaf to a leafnode is just a matter of changing the
	 * magic number and the ops. Do the change directly to the buffer as
	 * it's less work (and less code) than decoding the header to host
	 * format and back again.
	 */
	if (leaf->hdr.info.magic == cpu_to_be16(MYXFS_DIR2_LEAF1_MAGIC))
		leaf->hdr.info.magic = cpu_to_be16(MYXFS_DIR2_LEAFN_MAGIC);
	else
		leaf->hdr.info.magic = cpu_to_be16(MYXFS_DIR3_LEAFN_MAGIC);
	lbp->b_ops = &myxfs_dir3_leafn_buf_ops;
	myxfs_trans_buf_set_type(tp, lbp, MYXFS_BLFT_DIR_LEAFN_BUF);
	myxfs_dir3_leaf_log_header(args, lbp);
	myxfs_dir3_leaf_check(dp, lbp);
	return 0;
}

/*
 * Add a leaf entry to a leaf block in a node-form directory.
 * The other work necessary is done from the caller.
 */
static int					/* error */
myxfs_dir2_leafn_add(
	struct myxfs_buf		*bp,		/* leaf buffer */
	struct myxfs_da_args	*args,		/* operation arguments */
	int			index)		/* insertion pt for new entry */
{
	struct myxfs_dir3_icleaf_hdr leafhdr;
	struct myxfs_inode	*dp = args->dp;
	struct myxfs_dir2_leaf	*leaf = bp->b_addr;
	struct myxfs_dir2_leaf_entry *lep;
	struct myxfs_dir2_leaf_entry *ents;
	int			compact;	/* compacting stale leaves */
	int			highstale = 0;	/* next stale entry */
	int			lfloghigh;	/* high leaf entry logging */
	int			lfloglow;	/* low leaf entry logging */
	int			lowstale = 0;	/* previous stale entry */

	trace_myxfs_dir2_leafn_add(args, index);

	myxfs_dir2_leaf_hdr_from_disk(dp->i_mount, &leafhdr, leaf);
	ents = leafhdr.ents;

	/*
	 * Quick check just to make sure we are not going to index
	 * into other peoples memory
	 */
	if (index < 0) {
		myxfs_buf_mark_corrupt(bp);
		myxfs_da_mark_sick(args);
		return -EFSCORRUPTED;
	}

	/*
	 * If there are already the maximum number of leaf entries in
	 * the block, if there are no stale entries it won't fit.
	 * Caller will do a split.  If there are stale entries we'll do
	 * a compact.
	 */

	if (leafhdr.count == args->geo->leaf_max_ents) {
		if (!leafhdr.stale)
			return -ENOSPC;
		compact = leafhdr.stale > 1;
	} else
		compact = 0;
	ASSERT(index == 0 || be32_to_cpu(ents[index - 1].hashval) <= args->hashval);
	ASSERT(index == leafhdr.count ||
	       be32_to_cpu(ents[index].hashval) >= args->hashval);

	if (args->op_flags & MYXFS_DA_OP_JUSTCHECK)
		return 0;

	/*
	 * Compact out all but one stale leaf entry.  Leaves behind
	 * the entry closest to index.
	 */
	if (compact)
		myxfs_dir3_leaf_compact_x1(&leafhdr, ents, &index, &lowstale,
					 &highstale, &lfloglow, &lfloghigh);
	else if (leafhdr.stale) {
		/*
		 * Set impossible logging indices for this case.
		 */
		lfloglow = leafhdr.count;
		lfloghigh = -1;
	}

	/*
	 * Insert the new entry, log everything.
	 */
	lep = myxfs_dir3_leaf_find_entry(&leafhdr, ents, index, compact, lowstale,
				       highstale, &lfloglow, &lfloghigh);

	lep->hashval = cpu_to_be32(args->hashval);
	lep->address = cpu_to_be32(myxfs_dir2_db_off_to_dataptr(args->geo,
				args->blkno, args->index));

	myxfs_dir2_leaf_hdr_to_disk(dp->i_mount, leaf, &leafhdr);
	myxfs_dir3_leaf_log_header(args, bp);
	myxfs_dir3_leaf_log_ents(args, &leafhdr, bp, lfloglow, lfloghigh);
	myxfs_dir3_leaf_check(dp, bp);
	return 0;
}

#ifdef DEBUG
static void
myxfs_dir2_free_hdr_check(
	struct myxfs_inode *dp,
	struct myxfs_buf	*bp,
	myxfs_dir2_db_t	db)
{
	struct myxfs_dir3_icfree_hdr hdr;

	myxfs_dir2_free_hdr_from_disk(dp->i_mount, &hdr, bp->b_addr);

	ASSERT((hdr.firstdb % dp->i_mount->m_dir_geo->free_max_bests) == 0);
	ASSERT(hdr.firstdb <= db);
	ASSERT(db < hdr.firstdb + hdr.nvalid);
}
#else
#define myxfs_dir2_free_hdr_check(dp, bp, db)
#endif	/* DEBUG */

/*
 * Return the last hash value in the leaf.
 * Stale entries are ok.
 */
myxfs_dahash_t					/* hash value */
myxfs_dir2_leaf_lasthash(
	struct myxfs_inode *dp,
	struct myxfs_buf	*bp,			/* leaf buffer */
	int		*count)			/* count of entries in leaf */
{
	struct myxfs_dir3_icleaf_hdr leafhdr;

	myxfs_dir2_leaf_hdr_from_disk(dp->i_mount, &leafhdr, bp->b_addr);

	ASSERT(leafhdr.magic == MYXFS_DIR2_LEAFN_MAGIC ||
	       leafhdr.magic == MYXFS_DIR3_LEAFN_MAGIC ||
	       leafhdr.magic == MYXFS_DIR2_LEAF1_MAGIC ||
	       leafhdr.magic == MYXFS_DIR3_LEAF1_MAGIC);

	if (count)
		*count = leafhdr.count;
	if (!leafhdr.count)
		return 0;
	return be32_to_cpu(leafhdr.ents[leafhdr.count - 1].hashval);
}

/*
 * Look up a leaf entry for space to add a name in a node-format leaf block.
 * The extrablk in state is a freespace block.
 */
STATIC int
myxfs_dir2_leafn_lookup_for_addname(
	struct myxfs_buf		*bp,		/* leaf buffer */
	myxfs_da_args_t		*args,		/* operation arguments */
	int			*indexp,	/* out: leaf entry index */
	myxfs_da_state_t		*state)		/* state to fill in */
{
	struct myxfs_buf		*curbp = NULL;	/* current data/free buffer */
	myxfs_dir2_db_t		curdb = -1;	/* current data block number */
	myxfs_dir2_db_t		curfdb = -1;	/* current free block number */
	myxfs_inode_t		*dp;		/* incore directory inode */
	int			error;		/* error return value */
	int			fi;		/* free entry index */
	myxfs_dir2_free_t		*free = NULL;	/* free block structure */
	int			index;		/* leaf entry index */
	myxfs_dir2_leaf_t		*leaf;		/* leaf structure */
	int			length;		/* length of new data entry */
	myxfs_dir2_leaf_entry_t	*lep;		/* leaf entry */
	myxfs_mount_t		*mp;		/* filesystem mount point */
	myxfs_dir2_db_t		newdb;		/* new data block number */
	myxfs_dir2_db_t		newfdb;		/* new free block number */
	myxfs_trans_t		*tp;		/* transaction pointer */
	struct myxfs_dir3_icleaf_hdr leafhdr;

	dp = args->dp;
	tp = args->trans;
	mp = dp->i_mount;
	leaf = bp->b_addr;
	myxfs_dir2_leaf_hdr_from_disk(mp, &leafhdr, leaf);

	myxfs_dir3_leaf_check(dp, bp);
	ASSERT(leafhdr.count > 0);

	/*
	 * Look up the hash value in the leaf entries.
	 */
	index = myxfs_dir2_leaf_search_hash(args, bp);
	/*
	 * Do we have a buffer coming in?
	 */
	if (state->extravalid) {
		/* If so, it's a free block buffer, get the block number. */
		curbp = state->extrablk.bp;
		curfdb = state->extrablk.blkno;
		free = curbp->b_addr;
		ASSERT(free->hdr.magic == cpu_to_be32(MYXFS_DIR2_FREE_MAGIC) ||
		       free->hdr.magic == cpu_to_be32(MYXFS_DIR3_FREE_MAGIC));
	}
	length = myxfs_dir2_data_entsize(mp, args->namelen);
	/*
	 * Loop over leaf entries with the right hash value.
	 */
	for (lep = &leafhdr.ents[index];
	     index < leafhdr.count && be32_to_cpu(lep->hashval) == args->hashval;
	     lep++, index++) {
		/*
		 * Skip stale leaf entries.
		 */
		if (be32_to_cpu(lep->address) == MYXFS_DIR2_NULL_DATAPTR)
			continue;
		/*
		 * Pull the data block number from the entry.
		 */
		newdb = myxfs_dir2_dataptr_to_db(args->geo,
					       be32_to_cpu(lep->address));
		/*
		 * For addname, we're looking for a place to put the new entry.
		 * We want to use a data block with an entry of equal
		 * hash value to ours if there is one with room.
		 *
		 * If this block isn't the data block we already have
		 * in hand, take a look at it.
		 */
		if (newdb != curdb) {
			struct myxfs_dir3_icfree_hdr freehdr;

			curdb = newdb;
			/*
			 * Convert the data block to the free block
			 * holding its freespace information.
			 */
			newfdb = myxfs_dir2_db_to_fdb(args->geo, newdb);
			/*
			 * If it's not the one we have in hand, read it in.
			 */
			if (newfdb != curfdb) {
				/*
				 * If we had one before, drop it.
				 */
				if (curbp)
					myxfs_trans_brelse(tp, curbp);

				error = myxfs_dir2_free_read(tp, dp, args->owner,
						myxfs_dir2_db_to_da(args->geo,
								  newfdb),
						&curbp);
				if (error)
					return error;
				free = curbp->b_addr;

				myxfs_dir2_free_hdr_check(dp, curbp, curdb);
			}
			/*
			 * Get the index for our entry.
			 */
			fi = myxfs_dir2_db_to_fdindex(args->geo, curdb);
			/*
			 * If it has room, return it.
			 */
			myxfs_dir2_free_hdr_from_disk(mp, &freehdr, free);
			if (MYXFS_IS_CORRUPT(mp,
					   freehdr.bests[fi] ==
					   cpu_to_be16(NULLDATAOFF))) {
				if (curfdb != newfdb)
					myxfs_trans_brelse(tp, curbp);
				myxfs_da_mark_sick(args);
				return -EFSCORRUPTED;
			}
			curfdb = newfdb;
			if (be16_to_cpu(freehdr.bests[fi]) >= length)
				goto out;
		}
	}
	/* Didn't find any space */
	fi = -1;
out:
	ASSERT(args->op_flags & MYXFS_DA_OP_OKNOENT);
	if (curbp) {
		/* Giving back a free block. */
		state->extravalid = 1;
		state->extrablk.bp = curbp;
		state->extrablk.index = fi;
		state->extrablk.blkno = curfdb;

		/*
		 * Important: this magic number is not in the buffer - it's for
		 * buffer type information and therefore only the free/data type
		 * matters here, not whether CRCs are enabled or not.
		 */
		state->extrablk.magic = MYXFS_DIR2_FREE_MAGIC;
	} else {
		state->extravalid = 0;
	}
	/*
	 * Return the index, that will be the insertion point.
	 */
	*indexp = index;
	return -ENOENT;
}

/*
 * Look up a leaf entry in a node-format leaf block.
 * The extrablk in state a data block.
 */
STATIC int
myxfs_dir2_leafn_lookup_for_entry(
	struct myxfs_buf		*bp,		/* leaf buffer */
	myxfs_da_args_t		*args,		/* operation arguments */
	int			*indexp,	/* out: leaf entry index */
	myxfs_da_state_t		*state)		/* state to fill in */
{
	struct myxfs_buf		*curbp = NULL;	/* current data/free buffer */
	myxfs_dir2_db_t		curdb = -1;	/* current data block number */
	myxfs_dir2_data_entry_t	*dep;		/* data block entry */
	myxfs_inode_t		*dp;		/* incore directory inode */
	int			error;		/* error return value */
	int			index;		/* leaf entry index */
	myxfs_dir2_leaf_t		*leaf;		/* leaf structure */
	myxfs_dir2_leaf_entry_t	*lep;		/* leaf entry */
	myxfs_mount_t		*mp;		/* filesystem mount point */
	myxfs_dir2_db_t		newdb;		/* new data block number */
	myxfs_trans_t		*tp;		/* transaction pointer */
	enum myxfs_dacmp		cmp;		/* comparison result */
	struct myxfs_dir3_icleaf_hdr leafhdr;

	dp = args->dp;
	tp = args->trans;
	mp = dp->i_mount;
	leaf = bp->b_addr;
	myxfs_dir2_leaf_hdr_from_disk(mp, &leafhdr, leaf);

	myxfs_dir3_leaf_check(dp, bp);
	if (leafhdr.count <= 0) {
		myxfs_buf_mark_corrupt(bp);
		myxfs_da_mark_sick(args);
		return -EFSCORRUPTED;
	}

	/*
	 * Look up the hash value in the leaf entries.
	 */
	index = myxfs_dir2_leaf_search_hash(args, bp);
	/*
	 * Do we have a buffer coming in?
	 */
	if (state->extravalid) {
		curbp = state->extrablk.bp;
		curdb = state->extrablk.blkno;
	}
	/*
	 * Loop over leaf entries with the right hash value.
	 */
	for (lep = &leafhdr.ents[index];
	     index < leafhdr.count && be32_to_cpu(lep->hashval) == args->hashval;
	     lep++, index++) {
		/*
		 * Skip stale leaf entries.
		 */
		if (be32_to_cpu(lep->address) == MYXFS_DIR2_NULL_DATAPTR)
			continue;
		/*
		 * Pull the data block number from the entry.
		 */
		newdb = myxfs_dir2_dataptr_to_db(args->geo,
					       be32_to_cpu(lep->address));
		/*
		 * Not adding a new entry, so we really want to find
		 * the name given to us.
		 *
		 * If it's a different data block, go get it.
		 */
		if (newdb != curdb) {
			/*
			 * If we had a block before that we aren't saving
			 * for a CI name, drop it
			 */
			if (curbp && (args->cmpresult == MYXFS_CMP_DIFFERENT ||
						curdb != state->extrablk.blkno))
				myxfs_trans_brelse(tp, curbp);
			/*
			 * If needing the block that is saved with a CI match,
			 * use it otherwise read in the new data block.
			 */
			if (args->cmpresult != MYXFS_CMP_DIFFERENT &&
					newdb == state->extrablk.blkno) {
				ASSERT(state->extravalid);
				curbp = state->extrablk.bp;
			} else {
				error = myxfs_dir3_data_read(tp, dp, args->owner,
						myxfs_dir2_db_to_da(args->geo,
								  newdb),
						0, &curbp);
				if (error)
					return error;
			}
			myxfs_dir3_data_check(dp, curbp);
			curdb = newdb;
		}
		/*
		 * Point to the data entry.
		 */
		dep = (myxfs_dir2_data_entry_t *)((char *)curbp->b_addr +
			myxfs_dir2_dataptr_to_off(args->geo,
						be32_to_cpu(lep->address)));
		/*
		 * Compare the entry and if it's an exact match, return
		 * EEXIST immediately. If it's the first case-insensitive
		 * match, store the block & inode number and continue looking.
		 */
		cmp = myxfs_dir2_compname(args, dep->name, dep->namelen);
		if (cmp != MYXFS_CMP_DIFFERENT && cmp != args->cmpresult) {
			/* If there is a CI match block, drop it */
			if (args->cmpresult != MYXFS_CMP_DIFFERENT &&
						curdb != state->extrablk.blkno)
				myxfs_trans_brelse(tp, state->extrablk.bp);
			args->cmpresult = cmp;
			args->inumber = be64_to_cpu(dep->inumber);
			args->filetype = myxfs_dir2_data_get_ftype(mp, dep);
			*indexp = index;
			state->extravalid = 1;
			state->extrablk.bp = curbp;
			state->extrablk.blkno = curdb;
			state->extrablk.index = (int)((char *)dep -
							(char *)curbp->b_addr);
			state->extrablk.magic = MYXFS_DIR2_DATA_MAGIC;
			curbp->b_ops = &myxfs_dir3_data_buf_ops;
			myxfs_trans_buf_set_type(tp, curbp, MYXFS_BLFT_DIR_DATA_BUF);
			if (cmp == MYXFS_CMP_EXACT)
				return -EEXIST;
		}
	}
	ASSERT(index == leafhdr.count || (args->op_flags & MYXFS_DA_OP_OKNOENT));
	if (curbp) {
		if (args->cmpresult == MYXFS_CMP_DIFFERENT) {
			/* Giving back last used data block. */
			state->extravalid = 1;
			state->extrablk.bp = curbp;
			state->extrablk.index = -1;
			state->extrablk.blkno = curdb;
			state->extrablk.magic = MYXFS_DIR2_DATA_MAGIC;
			curbp->b_ops = &myxfs_dir3_data_buf_ops;
			myxfs_trans_buf_set_type(tp, curbp, MYXFS_BLFT_DIR_DATA_BUF);
		} else {
			/* If the curbp is not the CI match block, drop it */
			if (state->extrablk.bp != curbp)
				myxfs_trans_brelse(tp, curbp);
		}
	} else {
		state->extravalid = 0;
	}
	*indexp = index;
	return -ENOENT;
}

/*
 * Look up a leaf entry in a node-format leaf block.
 * If this is an addname then the extrablk in state is a freespace block,
 * otherwise it's a data block.
 */
int
myxfs_dir2_leafn_lookup_int(
	struct myxfs_buf		*bp,		/* leaf buffer */
	myxfs_da_args_t		*args,		/* operation arguments */
	int			*indexp,	/* out: leaf entry index */
	myxfs_da_state_t		*state)		/* state to fill in */
{
	if (args->op_flags & MYXFS_DA_OP_ADDNAME)
		return myxfs_dir2_leafn_lookup_for_addname(bp, args, indexp,
							state);
	return myxfs_dir2_leafn_lookup_for_entry(bp, args, indexp, state);
}

/*
 * Move count leaf entries from source to destination leaf.
 * Log entries and headers.  Stale entries are preserved.
 */
static void
myxfs_dir3_leafn_moveents(
	myxfs_da_args_t			*args,	/* operation arguments */
	struct myxfs_buf			*bp_s,	/* source */
	struct myxfs_dir3_icleaf_hdr	*shdr,
	struct myxfs_dir2_leaf_entry	*sents,
	int				start_s,/* source leaf index */
	struct myxfs_buf			*bp_d,	/* destination */
	struct myxfs_dir3_icleaf_hdr	*dhdr,
	struct myxfs_dir2_leaf_entry	*dents,
	int				start_d,/* destination leaf index */
	int				count)	/* count of leaves to copy */
{
	int				stale;	/* count stale leaves copied */

	trace_myxfs_dir2_leafn_moveents(args, start_s, start_d, count);

	/*
	 * Silently return if nothing to do.
	 */
	if (count == 0)
		return;

	/*
	 * If the destination index is not the end of the current
	 * destination leaf entries, open up a hole in the destination
	 * to hold the new entries.
	 */
	if (start_d < dhdr->count) {
		memmove(&dents[start_d + count], &dents[start_d],
			(dhdr->count - start_d) * sizeof(myxfs_dir2_leaf_entry_t));
		myxfs_dir3_leaf_log_ents(args, dhdr, bp_d, start_d + count,
				       count + dhdr->count - 1);
	}
	/*
	 * If the source has stale leaves, count the ones in the copy range
	 * so we can update the header correctly.
	 */
	if (shdr->stale) {
		int	i;			/* temp leaf index */

		for (i = start_s, stale = 0; i < start_s + count; i++) {
			if (sents[i].address ==
					cpu_to_be32(MYXFS_DIR2_NULL_DATAPTR))
				stale++;
		}
	} else
		stale = 0;
	/*
	 * Copy the leaf entries from source to destination.
	 */
	memcpy(&dents[start_d], &sents[start_s],
		count * sizeof(myxfs_dir2_leaf_entry_t));
	myxfs_dir3_leaf_log_ents(args, dhdr, bp_d, start_d, start_d + count - 1);

	/*
	 * If there are source entries after the ones we copied,
	 * delete the ones we copied by sliding the next ones down.
	 */
	if (start_s + count < shdr->count) {
		memmove(&sents[start_s], &sents[start_s + count],
			count * sizeof(myxfs_dir2_leaf_entry_t));
		myxfs_dir3_leaf_log_ents(args, shdr, bp_s, start_s,
				       start_s + count - 1);
	}

	/*
	 * Update the headers and log them.
	 */
	shdr->count -= count;
	shdr->stale -= stale;
	dhdr->count += count;
	dhdr->stale += stale;
}

/*
 * Determine the sort order of two leaf blocks.
 * Returns 1 if both are valid and leaf2 should be before leaf1, else 0.
 */
int						/* sort order */
myxfs_dir2_leafn_order(
	struct myxfs_inode	*dp,
	struct myxfs_buf		*leaf1_bp,		/* leaf1 buffer */
	struct myxfs_buf		*leaf2_bp)		/* leaf2 buffer */
{
	struct myxfs_dir2_leaf	*leaf1 = leaf1_bp->b_addr;
	struct myxfs_dir2_leaf	*leaf2 = leaf2_bp->b_addr;
	struct myxfs_dir2_leaf_entry *ents1;
	struct myxfs_dir2_leaf_entry *ents2;
	struct myxfs_dir3_icleaf_hdr hdr1;
	struct myxfs_dir3_icleaf_hdr hdr2;

	myxfs_dir2_leaf_hdr_from_disk(dp->i_mount, &hdr1, leaf1);
	myxfs_dir2_leaf_hdr_from_disk(dp->i_mount, &hdr2, leaf2);
	ents1 = hdr1.ents;
	ents2 = hdr2.ents;

	if (hdr1.count > 0 && hdr2.count > 0 &&
	    (be32_to_cpu(ents2[0].hashval) < be32_to_cpu(ents1[0].hashval) ||
	     be32_to_cpu(ents2[hdr2.count - 1].hashval) <
				be32_to_cpu(ents1[hdr1.count - 1].hashval)))
		return 1;
	return 0;
}

/*
 * Rebalance leaf entries between two leaf blocks.
 * This is actually only called when the second block is new,
 * though the code deals with the general case.
 * A new entry will be inserted in one of the blocks, and that
 * entry is taken into account when balancing.
 */
static void
myxfs_dir2_leafn_rebalance(
	myxfs_da_state_t		*state,		/* btree cursor */
	myxfs_da_state_blk_t	*blk1,		/* first btree block */
	myxfs_da_state_blk_t	*blk2)		/* second btree block */
{
	myxfs_da_args_t		*args;		/* operation arguments */
	int			count;		/* count (& direction) leaves */
	int			isleft;		/* new goes in left leaf */
	myxfs_dir2_leaf_t		*leaf1;		/* first leaf structure */
	myxfs_dir2_leaf_t		*leaf2;		/* second leaf structure */
	int			mid;		/* midpoint leaf index */
#if defined(DEBUG) || defined(MYXFS_WARN)
	int			oldstale;	/* old count of stale leaves */
#endif
	int			oldsum;		/* old total leaf count */
	int			swap_blocks;	/* swapped leaf blocks */
	struct myxfs_dir2_leaf_entry *ents1;
	struct myxfs_dir2_leaf_entry *ents2;
	struct myxfs_dir3_icleaf_hdr hdr1;
	struct myxfs_dir3_icleaf_hdr hdr2;
	struct myxfs_inode	*dp = state->args->dp;

	args = state->args;
	/*
	 * If the block order is wrong, swap the arguments.
	 */
	swap_blocks = myxfs_dir2_leafn_order(dp, blk1->bp, blk2->bp);
	if (swap_blocks)
		swap(blk1, blk2);

	leaf1 = blk1->bp->b_addr;
	leaf2 = blk2->bp->b_addr;
	myxfs_dir2_leaf_hdr_from_disk(dp->i_mount, &hdr1, leaf1);
	myxfs_dir2_leaf_hdr_from_disk(dp->i_mount, &hdr2, leaf2);
	ents1 = hdr1.ents;
	ents2 = hdr2.ents;

	oldsum = hdr1.count + hdr2.count;
#if defined(DEBUG) || defined(MYXFS_WARN)
	oldstale = hdr1.stale + hdr2.stale;
#endif
	mid = oldsum >> 1;

	/*
	 * If the old leaf count was odd then the new one will be even,
	 * so we need to divide the new count evenly.
	 */
	if (oldsum & 1) {
		myxfs_dahash_t	midhash;	/* middle entry hash value */

		if (mid >= hdr1.count)
			midhash = be32_to_cpu(ents2[mid - hdr1.count].hashval);
		else
			midhash = be32_to_cpu(ents1[mid].hashval);
		isleft = args->hashval <= midhash;
	}
	/*
	 * If the old count is even then the new count is odd, so there's
	 * no preferred side for the new entry.
	 * Pick the left one.
	 */
	else
		isleft = 1;
	/*
	 * Calculate moved entry count.  Positive means left-to-right,
	 * negative means right-to-left.  Then move the entries.
	 */
	count = hdr1.count - mid + (isleft == 0);
	if (count > 0)
		myxfs_dir3_leafn_moveents(args, blk1->bp, &hdr1, ents1,
					hdr1.count - count, blk2->bp,
					&hdr2, ents2, 0, count);
	else if (count < 0)
		myxfs_dir3_leafn_moveents(args, blk2->bp, &hdr2, ents2, 0,
					blk1->bp, &hdr1, ents1,
					hdr1.count, count);

	ASSERT(hdr1.count + hdr2.count == oldsum);
	ASSERT(hdr1.stale + hdr2.stale == oldstale);

	/* log the changes made when moving the entries */
	myxfs_dir2_leaf_hdr_to_disk(dp->i_mount, leaf1, &hdr1);
	myxfs_dir2_leaf_hdr_to_disk(dp->i_mount, leaf2, &hdr2);
	myxfs_dir3_leaf_log_header(args, blk1->bp);
	myxfs_dir3_leaf_log_header(args, blk2->bp);

	myxfs_dir3_leaf_check(dp, blk1->bp);
	myxfs_dir3_leaf_check(dp, blk2->bp);

	/*
	 * Mark whether we're inserting into the old or new leaf.
	 */
	if (hdr1.count < hdr2.count)
		state->inleaf = swap_blocks;
	else if (hdr1.count > hdr2.count)
		state->inleaf = !swap_blocks;
	else
		state->inleaf = swap_blocks ^ (blk1->index <= hdr1.count);
	/*
	 * Adjust the expected index for insertion.
	 */
	if (!state->inleaf)
		blk2->index = blk1->index - hdr1.count;

	/*
	 * Finally sanity check just to make sure we are not returning a
	 * negative index
	 */
	if (blk2->index < 0) {
		state->inleaf = 1;
		blk2->index = 0;
		myxfs_alert(dp->i_mount,
	"%s: picked the wrong leaf? reverting original leaf: blk1->index %d",
			__func__, blk1->index);
	}
}

static int
myxfs_dir3_data_block_free(
	myxfs_da_args_t		*args,
	struct myxfs_dir2_data_hdr *hdr,
	struct myxfs_dir2_free	*free,
	myxfs_dir2_db_t		fdb,
	int			findex,
	struct myxfs_buf		*fbp,
	int			longest)
{
	int			logfree = 0;
	struct myxfs_dir3_icfree_hdr freehdr;
	struct myxfs_inode	*dp = args->dp;

	myxfs_dir2_free_hdr_from_disk(dp->i_mount, &freehdr, free);
	if (hdr) {
		/*
		 * Data block is not empty, just set the free entry to the new
		 * value.
		 */
		freehdr.bests[findex] = cpu_to_be16(longest);
		myxfs_dir2_free_log_bests(args, &freehdr, fbp, findex, findex);
		return 0;
	}

	/* One less used entry in the free table. */
	freehdr.nused--;

	/*
	 * If this was the last entry in the table, we can trim the table size
	 * back.  There might be other entries at the end referring to
	 * non-existent data blocks, get those too.
	 */
	if (findex == freehdr.nvalid - 1) {
		int	i;		/* free entry index */

		for (i = findex - 1; i >= 0; i--) {
			if (freehdr.bests[i] != cpu_to_be16(NULLDATAOFF))
				break;
		}
		freehdr.nvalid = i + 1;
		logfree = 0;
	} else {
		/* Not the last entry, just punch it out.  */
		freehdr.bests[findex] = cpu_to_be16(NULLDATAOFF);
		logfree = 1;
	}

	myxfs_dir2_free_hdr_to_disk(dp->i_mount, free, &freehdr);
	myxfs_dir2_free_log_header(args, fbp);

	/*
	 * If there are no useful entries left in the block, get rid of the
	 * block if we can.
	 */
	if (!freehdr.nused) {
		int error;

		error = myxfs_dir2_shrink_inode(args, fdb, fbp);
		if (error == 0) {
			fbp = NULL;
			logfree = 0;
		} else if (error != -ENOSPC || args->total != 0)
			return error;
		/*
		 * It's possible to get ENOSPC if there is no
		 * space reservation.  In this case some one
		 * else will eventually get rid of this block.
		 */
	}

	/* Log the free entry that changed, unless we got rid of it.  */
	if (logfree)
		myxfs_dir2_free_log_bests(args, &freehdr, fbp, findex, findex);
	return 0;
}

/*
 * Remove an entry from a node directory.
 * This removes the leaf entry and the data entry,
 * and updates the free block if necessary.
 */
static int					/* error */
myxfs_dir2_leafn_remove(
	myxfs_da_args_t		*args,		/* operation arguments */
	struct myxfs_buf		*bp,		/* leaf buffer */
	int			index,		/* leaf entry index */
	myxfs_da_state_blk_t	*dblk,		/* data block */
	int			*rval)		/* resulting block needs join */
{
	struct myxfs_da_geometry	*geo = args->geo;
	myxfs_dir2_data_hdr_t	*hdr;		/* data block header */
	myxfs_dir2_db_t		db;		/* data block number */
	struct myxfs_buf		*dbp;		/* data block buffer */
	myxfs_dir2_data_entry_t	*dep;		/* data block entry */
	myxfs_inode_t		*dp;		/* incore directory inode */
	myxfs_dir2_leaf_t		*leaf;		/* leaf structure */
	myxfs_dir2_leaf_entry_t	*lep;		/* leaf entry */
	int			longest;	/* longest data free entry */
	int			off;		/* data block entry offset */
	int			needlog;	/* need to log data header */
	int			needscan;	/* need to rescan data frees */
	myxfs_trans_t		*tp;		/* transaction pointer */
	struct myxfs_dir2_data_free *bf;		/* bestfree table */
	struct myxfs_dir3_icleaf_hdr leafhdr;

	trace_myxfs_dir2_leafn_remove(args, index);

	dp = args->dp;
	tp = args->trans;
	leaf = bp->b_addr;
	myxfs_dir2_leaf_hdr_from_disk(dp->i_mount, &leafhdr, leaf);

	/*
	 * Point to the entry we're removing.
	 */
	lep = &leafhdr.ents[index];

	/*
	 * Extract the data block and offset from the entry.
	 */
	db = myxfs_dir2_dataptr_to_db(geo, be32_to_cpu(lep->address));
	ASSERT(dblk->blkno == db);
	off = myxfs_dir2_dataptr_to_off(geo, be32_to_cpu(lep->address));
	ASSERT(dblk->index == off);

	/*
	 * Kill the leaf entry by marking it stale.
	 * Log the leaf block changes.
	 */
	leafhdr.stale++;
	myxfs_dir2_leaf_hdr_to_disk(dp->i_mount, leaf, &leafhdr);
	myxfs_dir3_leaf_log_header(args, bp);

	lep->address = cpu_to_be32(MYXFS_DIR2_NULL_DATAPTR);
	myxfs_dir3_leaf_log_ents(args, &leafhdr, bp, index, index);

	/*
	 * Make the data entry free.  Keep track of the longest freespace
	 * in the data block in case it changes.
	 */
	dbp = dblk->bp;
	hdr = dbp->b_addr;
	dep = (myxfs_dir2_data_entry_t *)((char *)hdr + off);
	bf = myxfs_dir2_data_bestfree_p(dp->i_mount, hdr);
	longest = be16_to_cpu(bf[0].length);
	needlog = needscan = 0;
	myxfs_dir2_data_make_free(args, dbp, off,
		myxfs_dir2_data_entsize(dp->i_mount, dep->namelen), &needlog,
		&needscan);
	/*
	 * Rescan the data block freespaces for bestfree.
	 * Log the data block header if needed.
	 */
	if (needscan)
		myxfs_dir2_data_freescan(dp->i_mount, hdr, &needlog);
	if (needlog)
		myxfs_dir2_data_log_header(args, dbp);
	myxfs_dir3_data_check(dp, dbp);
	/*
	 * If the longest data block freespace changes, need to update
	 * the corresponding freeblock entry.
	 */
	if (longest < be16_to_cpu(bf[0].length)) {
		int		error;		/* error return value */
		struct myxfs_buf	*fbp;		/* freeblock buffer */
		myxfs_dir2_db_t	fdb;		/* freeblock block number */
		int		findex;		/* index in freeblock entries */
		myxfs_dir2_free_t	*free;		/* freeblock structure */

		/*
		 * Convert the data block number to a free block,
		 * read in the free block.
		 */
		fdb = myxfs_dir2_db_to_fdb(geo, db);
		error = myxfs_dir2_free_read(tp, dp, args->owner,
				myxfs_dir2_db_to_da(geo, fdb), &fbp);
		if (error)
			return error;
		free = fbp->b_addr;
#ifdef DEBUG
	{
		struct myxfs_dir3_icfree_hdr freehdr;

		myxfs_dir2_free_hdr_from_disk(dp->i_mount, &freehdr, free);
		ASSERT(freehdr.firstdb == geo->free_max_bests *
			(fdb - myxfs_dir2_byte_to_db(geo, MYXFS_DIR2_FREE_OFFSET)));
	}
#endif
		/*
		 * Calculate which entry we need to fix.
		 */
		findex = myxfs_dir2_db_to_fdindex(geo, db);
		longest = be16_to_cpu(bf[0].length);
		/*
		 * If the data block is now empty we can get rid of it
		 * (usually).
		 */
		if (longest == geo->blksize - geo->data_entry_offset) {
			/*
			 * Try to punch out the data block.
			 */
			error = myxfs_dir2_shrink_inode(args, db, dbp);
			if (error == 0) {
				dblk->bp = NULL;
				hdr = NULL;
			}
			/*
			 * We can get ENOSPC if there's no space reservation.
			 * In this case just drop the buffer and some one else
			 * will eventually get rid of the empty block.
			 */
			else if (!(error == -ENOSPC && args->total == 0))
				return error;
		}
		/*
		 * If we got rid of the data block, we can eliminate that entry
		 * in the free block.
		 */
		error = myxfs_dir3_data_block_free(args, hdr, free,
						 fdb, findex, fbp, longest);
		if (error)
			return error;
	}

	myxfs_dir3_leaf_check(dp, bp);
	/*
	 * Return indication of whether this leaf block is empty enough
	 * to justify trying to join it with a neighbor.
	 */
	*rval = (geo->leaf_hdr_size +
		 (uint)sizeof(leafhdr.ents) * (leafhdr.count - leafhdr.stale)) <
		geo->magicpct;
	return 0;
}

/*
 * Split the leaf entries in the old block into old and new blocks.
 */
int						/* error */
myxfs_dir2_leafn_split(
	myxfs_da_state_t		*state,		/* btree cursor */
	myxfs_da_state_blk_t	*oldblk,	/* original block */
	myxfs_da_state_blk_t	*newblk)	/* newly created block */
{
	myxfs_da_args_t		*args;		/* operation arguments */
	myxfs_dablk_t		blkno;		/* new leaf block number */
	int			error;		/* error return value */
	struct myxfs_inode	*dp;

	/*
	 * Allocate space for a new leaf node.
	 */
	args = state->args;
	dp = args->dp;
	ASSERT(oldblk->magic == MYXFS_DIR2_LEAFN_MAGIC);
	error = myxfs_da_grow_inode(args, &blkno);
	if (error) {
		return error;
	}
	/*
	 * Initialize the new leaf block.
	 */
	error = myxfs_dir3_leaf_get_buf(args, myxfs_dir2_da_to_db(args->geo, blkno),
				      &newblk->bp, MYXFS_DIR2_LEAFN_MAGIC);
	if (error)
		return error;

	newblk->blkno = blkno;
	newblk->magic = MYXFS_DIR2_LEAFN_MAGIC;
	/*
	 * Rebalance the entries across the two leaves, link the new
	 * block into the leaves.
	 */
	myxfs_dir2_leafn_rebalance(state, oldblk, newblk);
	error = myxfs_da3_blk_link(state, oldblk, newblk);
	if (error) {
		return error;
	}
	/*
	 * Insert the new entry in the correct block.
	 */
	if (state->inleaf)
		error = myxfs_dir2_leafn_add(oldblk->bp, args, oldblk->index);
	else
		error = myxfs_dir2_leafn_add(newblk->bp, args, newblk->index);
	/*
	 * Update last hashval in each block since we added the name.
	 */
	oldblk->hashval = myxfs_dir2_leaf_lasthash(dp, oldblk->bp, NULL);
	newblk->hashval = myxfs_dir2_leaf_lasthash(dp, newblk->bp, NULL);
	myxfs_dir3_leaf_check(dp, oldblk->bp);
	myxfs_dir3_leaf_check(dp, newblk->bp);
	return error;
}

/*
 * Check a leaf block and its neighbors to see if the block should be
 * collapsed into one or the other neighbor.  Always keep the block
 * with the smaller block number.
 * If the current block is over 50% full, don't try to join it, return 0.
 * If the block is empty, fill in the state structure and return 2.
 * If it can be collapsed, fill in the state structure and return 1.
 * If nothing can be done, return 0.
 */
int						/* error */
myxfs_dir2_leafn_toosmall(
	myxfs_da_state_t		*state,		/* btree cursor */
	int			*action)	/* resulting action to take */
{
	myxfs_da_state_blk_t	*blk;		/* leaf block */
	myxfs_dablk_t		blkno;		/* leaf block number */
	struct myxfs_buf		*bp;		/* leaf buffer */
	int			bytes;		/* bytes in use */
	int			count;		/* leaf live entry count */
	int			error;		/* error return value */
	int			forward;	/* sibling block direction */
	int			i;		/* sibling counter */
	myxfs_dir2_leaf_t		*leaf;		/* leaf structure */
	int			rval;		/* result from path_shift */
	struct myxfs_dir3_icleaf_hdr leafhdr;
	struct myxfs_dir2_leaf_entry *ents;
	struct myxfs_inode	*dp = state->args->dp;

	/*
	 * Check for the degenerate case of the block being over 50% full.
	 * If so, it's not worth even looking to see if we might be able
	 * to coalesce with a sibling.
	 */
	blk = &state->path.blk[state->path.active - 1];
	leaf = blk->bp->b_addr;
	myxfs_dir2_leaf_hdr_from_disk(dp->i_mount, &leafhdr, leaf);
	ents = leafhdr.ents;
	myxfs_dir3_leaf_check(dp, blk->bp);

	count = leafhdr.count - leafhdr.stale;
	bytes = state->args->geo->leaf_hdr_size + count * sizeof(ents[0]);
	if (bytes > (state->args->geo->blksize >> 1)) {
		/*
		 * Blk over 50%, don't try to join.
		 */
		*action = 0;
		return 0;
	}
	/*
	 * Check for the degenerate case of the block being empty.
	 * If the block is empty, we'll simply delete it, no need to
	 * coalesce it with a sibling block.  We choose (arbitrarily)
	 * to merge with the forward block unless it is NULL.
	 */
	if (count == 0) {
		/*
		 * Make altpath point to the block we want to keep and
		 * path point to the block we want to drop (this one).
		 */
		forward = (leafhdr.forw != 0);
		memcpy(&state->altpath, &state->path, sizeof(state->path));
		error = myxfs_da3_path_shift(state, &state->altpath, forward, 0,
			&rval);
		if (error)
			return error;
		*action = rval ? 2 : 0;
		return 0;
	}
	/*
	 * Examine each sibling block to see if we can coalesce with
	 * at least 25% free space to spare.  We need to figure out
	 * whether to merge with the forward or the backward block.
	 * We prefer coalescing with the lower numbered sibling so as
	 * to shrink a directory over time.
	 */
	forward = leafhdr.forw < leafhdr.back;
	for (i = 0, bp = NULL; i < 2; forward = !forward, i++) {
		struct myxfs_dir3_icleaf_hdr hdr2;

		blkno = forward ? leafhdr.forw : leafhdr.back;
		if (blkno == 0)
			continue;
		/*
		 * Read the sibling leaf block.
		 */
		error = myxfs_dir3_leafn_read(state->args->trans, dp,
				state->args->owner, blkno, &bp);
		if (error)
			return error;

		/*
		 * Count bytes in the two blocks combined.
		 */
		count = leafhdr.count - leafhdr.stale;
		bytes = state->args->geo->blksize -
			(state->args->geo->blksize >> 2);

		leaf = bp->b_addr;
		myxfs_dir2_leaf_hdr_from_disk(dp->i_mount, &hdr2, leaf);
		ents = hdr2.ents;
		count += hdr2.count - hdr2.stale;
		bytes -= count * sizeof(ents[0]);

		/*
		 * Fits with at least 25% to spare.
		 */
		if (bytes >= 0)
			break;
		myxfs_trans_brelse(state->args->trans, bp);
	}
	/*
	 * Didn't like either block, give up.
	 */
	if (i >= 2) {
		*action = 0;
		return 0;
	}

	/*
	 * Make altpath point to the block we want to keep (the lower
	 * numbered block) and path point to the block we want to drop.
	 */
	memcpy(&state->altpath, &state->path, sizeof(state->path));
	if (blkno < blk->blkno)
		error = myxfs_da3_path_shift(state, &state->altpath, forward, 0,
			&rval);
	else
		error = myxfs_da3_path_shift(state, &state->path, forward, 0,
			&rval);
	if (error) {
		return error;
	}
	*action = rval ? 0 : 1;
	return 0;
}

/*
 * Move all the leaf entries from drop_blk to save_blk.
 * This is done as part of a join operation.
 */
void
myxfs_dir2_leafn_unbalance(
	myxfs_da_state_t		*state,		/* cursor */
	myxfs_da_state_blk_t	*drop_blk,	/* dead block */
	myxfs_da_state_blk_t	*save_blk)	/* surviving block */
{
	myxfs_da_args_t		*args;		/* operation arguments */
	myxfs_dir2_leaf_t		*drop_leaf;	/* dead leaf structure */
	myxfs_dir2_leaf_t		*save_leaf;	/* surviving leaf structure */
	struct myxfs_dir3_icleaf_hdr savehdr;
	struct myxfs_dir3_icleaf_hdr drophdr;
	struct myxfs_dir2_leaf_entry *sents;
	struct myxfs_dir2_leaf_entry *dents;
	struct myxfs_inode	*dp = state->args->dp;

	args = state->args;
	ASSERT(drop_blk->magic == MYXFS_DIR2_LEAFN_MAGIC);
	ASSERT(save_blk->magic == MYXFS_DIR2_LEAFN_MAGIC);
	drop_leaf = drop_blk->bp->b_addr;
	save_leaf = save_blk->bp->b_addr;

	myxfs_dir2_leaf_hdr_from_disk(dp->i_mount, &savehdr, save_leaf);
	myxfs_dir2_leaf_hdr_from_disk(dp->i_mount, &drophdr, drop_leaf);
	sents = savehdr.ents;
	dents = drophdr.ents;

	/*
	 * If there are any stale leaf entries, take this opportunity
	 * to purge them.
	 */
	if (drophdr.stale)
		myxfs_dir3_leaf_compact(args, &drophdr, drop_blk->bp);
	if (savehdr.stale)
		myxfs_dir3_leaf_compact(args, &savehdr, save_blk->bp);

	/*
	 * Move the entries from drop to the appropriate end of save.
	 */
	drop_blk->hashval = be32_to_cpu(dents[drophdr.count - 1].hashval);
	if (myxfs_dir2_leafn_order(dp, save_blk->bp, drop_blk->bp))
		myxfs_dir3_leafn_moveents(args, drop_blk->bp, &drophdr, dents, 0,
					save_blk->bp, &savehdr, sents, 0,
					drophdr.count);
	else
		myxfs_dir3_leafn_moveents(args, drop_blk->bp, &drophdr, dents, 0,
					save_blk->bp, &savehdr, sents,
					savehdr.count, drophdr.count);
	save_blk->hashval = be32_to_cpu(sents[savehdr.count - 1].hashval);

	/* log the changes made when moving the entries */
	myxfs_dir2_leaf_hdr_to_disk(dp->i_mount, save_leaf, &savehdr);
	myxfs_dir2_leaf_hdr_to_disk(dp->i_mount, drop_leaf, &drophdr);
	myxfs_dir3_leaf_log_header(args, save_blk->bp);
	myxfs_dir3_leaf_log_header(args, drop_blk->bp);

	myxfs_dir3_leaf_check(dp, save_blk->bp);
	myxfs_dir3_leaf_check(dp, drop_blk->bp);
}

/*
 * Add a new data block to the directory at the free space index that the caller
 * has specified.
 */
static int
myxfs_dir2_node_add_datablk(
	struct myxfs_da_args	*args,
	struct myxfs_da_state_blk	*fblk,
	myxfs_dir2_db_t		*dbno,
	struct myxfs_buf		**dbpp,
	struct myxfs_buf		**fbpp,
	struct myxfs_dir3_icfree_hdr *hdr,
	int			*findex)
{
	struct myxfs_inode	*dp = args->dp;
	struct myxfs_trans	*tp = args->trans;
	struct myxfs_mount	*mp = dp->i_mount;
	struct myxfs_dir2_data_free *bf;
	myxfs_dir2_db_t		fbno;
	struct myxfs_buf		*fbp;
	struct myxfs_buf		*dbp;
	int			error;

	/* Not allowed to allocate, return failure. */
	if (args->total == 0)
		return -ENOSPC;

	/* Allocate and initialize the new data block.  */
	error = myxfs_dir2_grow_inode(args, MYXFS_DIR2_DATA_SPACE, dbno);
	if (error)
		return error;
	error = myxfs_dir3_data_init(args, *dbno, &dbp);
	if (error)
		return error;

	/*
	 * Get the freespace block corresponding to the data block
	 * that was just allocated.
	 */
	fbno = myxfs_dir2_db_to_fdb(args->geo, *dbno);
	error = myxfs_dir2_free_try_read(tp, dp, args->owner,
			       myxfs_dir2_db_to_da(args->geo, fbno), &fbp);
	if (error)
		return error;

	/*
	 * If there wasn't a freespace block, the read will
	 * return a NULL fbp.  Allocate and initialize a new one.
	 */
	if (!fbp) {
		error = myxfs_dir2_grow_inode(args, MYXFS_DIR2_FREE_SPACE, &fbno);
		if (error)
			return error;

		if (MYXFS_IS_CORRUPT(mp,
				   myxfs_dir2_db_to_fdb(args->geo, *dbno) !=
				   fbno)) {
			myxfs_alert(mp,
"%s: dir ino %llu needed freesp block %lld for data block %lld, got %lld",
				__func__, (unsigned long long)dp->i_ino,
				(long long)myxfs_dir2_db_to_fdb(args->geo, *dbno),
				(long long)*dbno, (long long)fbno);
			if (fblk) {
				myxfs_alert(mp,
			" fblk "PTR_FMT" blkno %llu index %d magic 0x%x",
					fblk, (unsigned long long)fblk->blkno,
					fblk->index, fblk->magic);
			} else {
				myxfs_alert(mp, " ... fblk is NULL");
			}
			myxfs_da_mark_sick(args);
			return -EFSCORRUPTED;
		}

		/* Get a buffer for the new block. */
		error = myxfs_dir3_free_get_buf(args, fbno, &fbp);
		if (error)
			return error;
		myxfs_dir2_free_hdr_from_disk(mp, hdr, fbp->b_addr);

		/* Remember the first slot as our empty slot. */
		hdr->firstdb = (fbno - myxfs_dir2_byte_to_db(args->geo,
							MYXFS_DIR2_FREE_OFFSET)) *
				args->geo->free_max_bests;
	} else {
		myxfs_dir2_free_hdr_from_disk(mp, hdr, fbp->b_addr);
	}

	/* Set the freespace block index from the data block number. */
	*findex = myxfs_dir2_db_to_fdindex(args->geo, *dbno);

	/* Extend the freespace table if the new data block is off the end. */
	if (*findex >= hdr->nvalid) {
		ASSERT(*findex < args->geo->free_max_bests);
		hdr->nvalid = *findex + 1;
		hdr->bests[*findex] = cpu_to_be16(NULLDATAOFF);
	}

	/*
	 * If this entry was for an empty data block (this should always be
	 * true) then update the header.
	 */
	if (hdr->bests[*findex] == cpu_to_be16(NULLDATAOFF)) {
		hdr->nused++;
		myxfs_dir2_free_hdr_to_disk(mp, fbp->b_addr, hdr);
		myxfs_dir2_free_log_header(args, fbp);
	}

	/* Update the freespace value for the new block in the table. */
	bf = myxfs_dir2_data_bestfree_p(mp, dbp->b_addr);
	hdr->bests[*findex] = bf[0].length;

	*dbpp = dbp;
	*fbpp = fbp;
	return 0;
}

static int
myxfs_dir2_node_find_freeblk(
	struct myxfs_da_args	*args,
	struct myxfs_da_state_blk	*fblk,
	myxfs_dir2_db_t		*dbnop,
	struct myxfs_buf		**fbpp,
	struct myxfs_dir3_icfree_hdr *hdr,
	int			*findexp,
	int			length)
{
	struct myxfs_inode	*dp = args->dp;
	struct myxfs_trans	*tp = args->trans;
	struct myxfs_buf		*fbp = NULL;
	myxfs_dir2_db_t		firstfbno;
	myxfs_dir2_db_t		lastfbno;
	myxfs_dir2_db_t		ifbno = -1;
	myxfs_dir2_db_t		dbno = -1;
	myxfs_dir2_db_t		fbno;
	myxfs_fileoff_t		fo;
	int			findex = 0;
	int			error;

	/*
	 * If we came in with a freespace block that means that lookup
	 * found an entry with our hash value.  This is the freespace
	 * block for that data entry.
	 */
	if (fblk) {
		fbp = fblk->bp;
		findex = fblk->index;
		myxfs_dir2_free_hdr_from_disk(dp->i_mount, hdr, fbp->b_addr);
		if (findex >= 0) {
			/* caller already found the freespace for us. */
			ASSERT(findex < hdr->nvalid);
			ASSERT(be16_to_cpu(hdr->bests[findex]) != NULLDATAOFF);
			ASSERT(be16_to_cpu(hdr->bests[findex]) >= length);
			dbno = hdr->firstdb + findex;
			goto found_block;
		}

		/*
		 * The data block looked at didn't have enough room.
		 * We'll start at the beginning of the freespace entries.
		 */
		ifbno = fblk->blkno;
		myxfs_trans_brelse(tp, fbp);
		fbp = NULL;
		fblk->bp = NULL;
	}

	/*
	 * If we don't have a data block yet, we're going to scan the freespace
	 * data for a data block with enough free space in it.
	 */
	error = myxfs_bmap_last_offset(dp, &fo, MYXFS_DATA_FORK);
	if (error)
		return error;
	lastfbno = myxfs_dir2_da_to_db(args->geo, (myxfs_dablk_t)fo);
	firstfbno = myxfs_dir2_byte_to_db(args->geo, MYXFS_DIR2_FREE_OFFSET);

	for (fbno = lastfbno - 1; fbno >= firstfbno; fbno--) {
		/* If it's ifbno we already looked at it. */
		if (fbno == ifbno)
			continue;

		/*
		 * Read the block.  There can be holes in the freespace blocks,
		 * so this might not succeed.  This should be really rare, so
		 * there's no reason to avoid it.
		 */
		error = myxfs_dir2_free_try_read(tp, dp, args->owner,
				myxfs_dir2_db_to_da(args->geo, fbno),
				&fbp);
		if (error)
			return error;
		if (!fbp)
			continue;

		myxfs_dir2_free_hdr_from_disk(dp->i_mount, hdr, fbp->b_addr);

		/* Scan the free entry array for a large enough free space. */
		for (findex = hdr->nvalid - 1; findex >= 0; findex--) {
			if (be16_to_cpu(hdr->bests[findex]) != NULLDATAOFF &&
			    be16_to_cpu(hdr->bests[findex]) >= length) {
				dbno = hdr->firstdb + findex;
				goto found_block;
			}
		}

		/* Didn't find free space, go on to next free block */
		myxfs_trans_brelse(tp, fbp);
	}

found_block:
	*dbnop = dbno;
	*fbpp = fbp;
	*findexp = findex;
	return 0;
}

/*
 * Add the data entry for a node-format directory name addition.
 * The leaf entry is added in myxfs_dir2_leafn_add.
 * We may enter with a freespace block that the lookup found.
 */
static int
myxfs_dir2_node_addname_int(
	struct myxfs_da_args	*args,		/* operation arguments */
	struct myxfs_da_state_blk	*fblk)		/* optional freespace block */
{
	struct myxfs_dir2_data_unused *dup;	/* data unused entry pointer */
	struct myxfs_dir2_data_entry *dep;	/* data entry pointer */
	struct myxfs_dir2_data_hdr *hdr;		/* data block header */
	struct myxfs_dir2_data_free *bf;
	struct myxfs_trans	*tp = args->trans;
	struct myxfs_inode	*dp = args->dp;
	struct myxfs_dir3_icfree_hdr freehdr;
	struct myxfs_buf		*dbp;		/* data block buffer */
	struct myxfs_buf		*fbp;		/* freespace buffer */
	myxfs_dir2_data_aoff_t	aoff;
	myxfs_dir2_db_t		dbno;		/* data block number */
	int			error;		/* error return value */
	int			findex;		/* freespace entry index */
	int			length;		/* length of the new entry */
	int			logfree = 0;	/* need to log free entry */
	int			needlog = 0;	/* need to log data header */
	int			needscan = 0;	/* need to rescan data frees */
	__be16			*tagp;		/* data entry tag pointer */

	length = myxfs_dir2_data_entsize(dp->i_mount, args->namelen);
	error = myxfs_dir2_node_find_freeblk(args, fblk, &dbno, &fbp, &freehdr,
					   &findex, length);
	if (error)
		return error;

	/*
	 * Now we know if we must allocate blocks, so if we are checking whether
	 * we can insert without allocation then we can return now.
	 */
	if (args->op_flags & MYXFS_DA_OP_JUSTCHECK) {
		if (dbno == -1)
			return -ENOSPC;
		return 0;
	}

	/*
	 * If we don't have a data block, we need to allocate one and make
	 * the freespace entries refer to it.
	 */
	if (dbno == -1) {
		/* we're going to have to log the free block index later */
		logfree = 1;
		error = myxfs_dir2_node_add_datablk(args, fblk, &dbno, &dbp, &fbp,
						  &freehdr, &findex);
	} else {
		/* Read the data block in. */
		error = myxfs_dir3_data_read(tp, dp, args->owner,
				myxfs_dir2_db_to_da(args->geo, dbno), 0, &dbp);
	}
	if (error)
		return error;

	/* setup for data block up now */
	hdr = dbp->b_addr;
	bf = myxfs_dir2_data_bestfree_p(dp->i_mount, hdr);
	ASSERT(be16_to_cpu(bf[0].length) >= length);

	/* Point to the existing unused space. */
	dup = (myxfs_dir2_data_unused_t *)
	      ((char *)hdr + be16_to_cpu(bf[0].offset));

	/* Mark the first part of the unused space, inuse for us. */
	aoff = (myxfs_dir2_data_aoff_t)((char *)dup - (char *)hdr);
	error = myxfs_dir2_data_use_free(args, dbp, dup, aoff, length,
			&needlog, &needscan);
	if (error) {
		myxfs_trans_brelse(tp, dbp);
		return error;
	}

	/* Fill in the new entry and log it. */
	dep = (myxfs_dir2_data_entry_t *)dup;
	dep->inumber = cpu_to_be64(args->inumber);
	dep->namelen = args->namelen;
	memcpy(dep->name, args->name, dep->namelen);
	myxfs_dir2_data_put_ftype(dp->i_mount, dep, args->filetype);
	tagp = myxfs_dir2_data_entry_tag_p(dp->i_mount, dep);
	*tagp = cpu_to_be16((char *)dep - (char *)hdr);
	myxfs_dir2_data_log_entry(args, dbp, dep);

	/* Rescan the freespace and log the data block if needed. */
	if (needscan)
		myxfs_dir2_data_freescan(dp->i_mount, hdr, &needlog);
	if (needlog)
		myxfs_dir2_data_log_header(args, dbp);

	/* If the freespace block entry is now wrong, update it. */
	if (freehdr.bests[findex] != bf[0].length) {
		freehdr.bests[findex] = bf[0].length;
		logfree = 1;
	}

	/* Log the freespace entry if needed. */
	if (logfree)
		myxfs_dir2_free_log_bests(args, &freehdr, fbp, findex, findex);

	/* Return the data block and offset in args. */
	args->blkno = (myxfs_dablk_t)dbno;
	args->index = be16_to_cpu(*tagp);
	return 0;
}

/*
 * Top-level node form directory addname routine.
 */
int						/* error */
myxfs_dir2_node_addname(
	myxfs_da_args_t		*args)		/* operation arguments */
{
	myxfs_da_state_blk_t	*blk;		/* leaf block for insert */
	int			error;		/* error return value */
	int			rval;		/* sub-return value */
	myxfs_da_state_t		*state;		/* btree cursor */

	trace_myxfs_dir2_node_addname(args);

	/*
	 * Allocate and initialize the state (btree cursor).
	 */
	state = myxfs_da_state_alloc(args);
	/*
	 * Look up the name.  We're not supposed to find it, but
	 * this gives us the insertion point.
	 */
	error = myxfs_da3_node_lookup_int(state, &rval);
	if (error)
		rval = error;
	if (rval != -ENOENT) {
		goto done;
	}
	/*
	 * Add the data entry to a data block.
	 * Extravalid is set to a freeblock found by lookup.
	 */
	rval = myxfs_dir2_node_addname_int(args,
		state->extravalid ? &state->extrablk : NULL);
	if (rval) {
		goto done;
	}
	blk = &state->path.blk[state->path.active - 1];
	ASSERT(blk->magic == MYXFS_DIR2_LEAFN_MAGIC);
	/*
	 * Add the new leaf entry.
	 */
	rval = myxfs_dir2_leafn_add(blk->bp, args, blk->index);
	if (rval == 0) {
		/*
		 * It worked, fix the hash values up the btree.
		 */
		if (!(args->op_flags & MYXFS_DA_OP_JUSTCHECK))
			myxfs_da3_fixhashpath(state, &state->path);
	} else {
		/*
		 * It didn't work, we need to split the leaf block.
		 */
		if (args->total == 0) {
			ASSERT(rval == -ENOSPC);
			goto done;
		}
		/*
		 * Split the leaf block and insert the new entry.
		 */
		rval = myxfs_da3_split(state);
	}
done:
	myxfs_da_state_free(state);
	return rval;
}

/*
 * Lookup an entry in a node-format directory.
 * All the real work happens in myxfs_da3_node_lookup_int.
 * The only real output is the inode number of the entry.
 */
int						/* error */
myxfs_dir2_node_lookup(
	myxfs_da_args_t	*args)			/* operation arguments */
{
	int		error;			/* error return value */
	int		i;			/* btree level */
	int		rval;			/* operation return value */
	myxfs_da_state_t	*state;			/* btree cursor */

	trace_myxfs_dir2_node_lookup(args);

	/*
	 * Allocate and initialize the btree cursor.
	 */
	state = myxfs_da_state_alloc(args);

	/*
	 * Fill in the path to the entry in the cursor.
	 */
	error = myxfs_da3_node_lookup_int(state, &rval);
	if (error)
		rval = error;
	else if (rval == -ENOENT && args->cmpresult == MYXFS_CMP_CASE) {
		/* If a CI match, dup the actual name and return -EEXIST */
		myxfs_dir2_data_entry_t	*dep;

		dep = (myxfs_dir2_data_entry_t *)
			((char *)state->extrablk.bp->b_addr +
						 state->extrablk.index);
		rval = myxfs_dir_cilookup_result(args, dep->name, dep->namelen);
	}
	/*
	 * Release the btree blocks and leaf block.
	 */
	for (i = 0; i < state->path.active; i++) {
		myxfs_trans_brelse(args->trans, state->path.blk[i].bp);
		state->path.blk[i].bp = NULL;
	}
	/*
	 * Release the data block if we have it.
	 */
	if (state->extravalid && state->extrablk.bp) {
		myxfs_trans_brelse(args->trans, state->extrablk.bp);
		state->extrablk.bp = NULL;
	}
	myxfs_da_state_free(state);
	return rval;
}

/*
 * Remove an entry from a node-format directory.
 */
int						/* error */
myxfs_dir2_node_removename(
	struct myxfs_da_args	*args)		/* operation arguments */
{
	struct myxfs_da_state_blk	*blk;		/* leaf block */
	int			error;		/* error return value */
	int			rval;		/* operation return value */
	struct myxfs_da_state	*state;		/* btree cursor */

	trace_myxfs_dir2_node_removename(args);

	/*
	 * Allocate and initialize the btree cursor.
	 */
	state = myxfs_da_state_alloc(args);

	/* Look up the entry we're deleting, set up the cursor. */
	error = myxfs_da3_node_lookup_int(state, &rval);
	if (error)
		goto out_free;

	/* Didn't find it, upper layer screwed up. */
	if (rval != -EEXIST) {
		error = rval;
		goto out_free;
	}

	blk = &state->path.blk[state->path.active - 1];
	ASSERT(blk->magic == MYXFS_DIR2_LEAFN_MAGIC);
	ASSERT(state->extravalid);
	/*
	 * Remove the leaf and data entries.
	 * Extrablk refers to the data block.
	 */
	error = myxfs_dir2_leafn_remove(args, blk->bp, blk->index,
		&state->extrablk, &rval);
	if (error)
		goto out_free;
	/*
	 * Fix the hash values up the btree.
	 */
	myxfs_da3_fixhashpath(state, &state->path);
	/*
	 * If we need to join leaf blocks, do it.
	 */
	if (rval && state->path.active > 1)
		error = myxfs_da3_join(state);
	/*
	 * If no errors so far, try conversion to leaf format.
	 */
	if (!error)
		error = myxfs_dir2_node_to_leaf(state);
out_free:
	myxfs_da_state_free(state);
	return error;
}

/*
 * Replace an entry's inode number in a node-format directory.
 */
int						/* error */
myxfs_dir2_node_replace(
	myxfs_da_args_t		*args)		/* operation arguments */
{
	myxfs_da_state_blk_t	*blk;		/* leaf block */
	myxfs_dir2_data_hdr_t	*hdr;		/* data block header */
	myxfs_dir2_data_entry_t	*dep;		/* data entry changed */
	int			error;		/* error return value */
	int			i;		/* btree level */
	myxfs_ino_t		inum;		/* new inode number */
	int			ftype;		/* new file type */
	int			rval;		/* internal return value */
	myxfs_da_state_t		*state;		/* btree cursor */

	trace_myxfs_dir2_node_replace(args);

	/*
	 * Allocate and initialize the btree cursor.
	 */
	state = myxfs_da_state_alloc(args);

	/*
	 * We have to save new inode number and ftype since
	 * myxfs_da3_node_lookup_int() is going to overwrite them
	 */
	inum = args->inumber;
	ftype = args->filetype;

	/*
	 * Lookup the entry to change in the btree.
	 */
	error = myxfs_da3_node_lookup_int(state, &rval);
	if (error) {
		rval = error;
	}
	/*
	 * It should be found, since the vnodeops layer has looked it up
	 * and locked it.  But paranoia is good.
	 */
	if (rval == -EEXIST) {
		struct myxfs_dir3_icleaf_hdr	leafhdr;

		/*
		 * Find the leaf entry.
		 */
		blk = &state->path.blk[state->path.active - 1];
		ASSERT(blk->magic == MYXFS_DIR2_LEAFN_MAGIC);
		ASSERT(state->extravalid);

		myxfs_dir2_leaf_hdr_from_disk(state->mp, &leafhdr,
					    blk->bp->b_addr);
		/*
		 * Point to the data entry.
		 */
		hdr = state->extrablk.bp->b_addr;
		ASSERT(hdr->magic == cpu_to_be32(MYXFS_DIR2_DATA_MAGIC) ||
		       hdr->magic == cpu_to_be32(MYXFS_DIR3_DATA_MAGIC));
		dep = (myxfs_dir2_data_entry_t *)
		      ((char *)hdr +
		       myxfs_dir2_dataptr_to_off(args->geo,
				be32_to_cpu(leafhdr.ents[blk->index].address)));
		ASSERT(inum != be64_to_cpu(dep->inumber));
		/*
		 * Fill in the new inode number and log the entry.
		 */
		dep->inumber = cpu_to_be64(inum);
		myxfs_dir2_data_put_ftype(state->mp, dep, ftype);
		myxfs_dir2_data_log_entry(args, state->extrablk.bp, dep);
		rval = 0;
	}
	/*
	 * Didn't find it, and we're holding a data block.  Drop it.
	 */
	else if (state->extravalid) {
		myxfs_trans_brelse(args->trans, state->extrablk.bp);
		state->extrablk.bp = NULL;
	}
	/*
	 * Release all the buffers in the cursor.
	 */
	for (i = 0; i < state->path.active; i++) {
		myxfs_trans_brelse(args->trans, state->path.blk[i].bp);
		state->path.blk[i].bp = NULL;
	}
	myxfs_da_state_free(state);
	return rval;
}

/*
 * Trim off a trailing empty freespace block.
 * Return (in rvalp) 1 if we did it, 0 if not.
 */
int						/* error */
myxfs_dir2_node_trim_free(
	myxfs_da_args_t		*args,		/* operation arguments */
	myxfs_fileoff_t		fo,		/* free block number */
	int			*rvalp)		/* out: did something */
{
	struct myxfs_buf		*bp;		/* freespace buffer */
	myxfs_inode_t		*dp;		/* incore directory inode */
	int			error;		/* error return code */
	myxfs_dir2_free_t		*free;		/* freespace structure */
	myxfs_trans_t		*tp;		/* transaction pointer */
	struct myxfs_dir3_icfree_hdr freehdr;

	dp = args->dp;
	tp = args->trans;

	*rvalp = 0;

	/*
	 * Read the freespace block.
	 */
	error = myxfs_dir2_free_try_read(tp, dp, args->owner, fo, &bp);
	if (error)
		return error;
	/*
	 * There can be holes in freespace.  If fo is a hole, there's
	 * nothing to do.
	 */
	if (!bp)
		return 0;
	free = bp->b_addr;
	myxfs_dir2_free_hdr_from_disk(dp->i_mount, &freehdr, free);

	/*
	 * If there are used entries, there's nothing to do.
	 */
	if (freehdr.nused > 0) {
		myxfs_trans_brelse(tp, bp);
		return 0;
	}
	/*
	 * Blow the block away.
	 */
	error = myxfs_dir2_shrink_inode(args,
			myxfs_dir2_da_to_db(args->geo, (myxfs_dablk_t)fo), bp);
	if (error) {
		/*
		 * Can't fail with ENOSPC since that only happens with no
		 * space reservation, when breaking up an extent into two
		 * pieces.  This is the last block of an extent.
		 */
		ASSERT(error != -ENOSPC);
		myxfs_trans_brelse(tp, bp);
		return error;
	}
	/*
	 * Return that we succeeded.
	 */
	*rvalp = 1;
	return 0;
}
