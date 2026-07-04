// SPDX-License-Identifier: GPL-2.0
/*
 * Copyright (c) 2000-2001,2005 Silicon Graphics, Inc.
 * All Rights Reserved.
 */
#include "xfs.h"
#include "xfs_fs.h"
#include "xfs_shared.h"
#include "xfs_format.h"
#include "xfs_log_format.h"
#include "xfs_trans_resv.h"
#include "xfs_bit.h"
#include "xfs_mount.h"
#include "xfs_btree.h"
#include "xfs_btree_staging.h"
#include "xfs_ialloc.h"
#include "xfs_ialloc_btree.h"
#include "xfs_alloc.h"
#include "xfs_error.h"
#include "xfs_health.h"
#include "xfs_trace.h"
#include "xfs_trans.h"
#include "xfs_rmap.h"
#include "xfs_ag.h"

static struct kmem_cache	*myxfs_inobt_cur_cache;

STATIC int
myxfs_inobt_get_minrecs(
	struct myxfs_btree_cur	*cur,
	int			level)
{
	return M_IGEO(cur->bc_mp)->inobt_mnr[level != 0];
}

STATIC struct myxfs_btree_cur *
myxfs_inobt_dup_cursor(
	struct myxfs_btree_cur	*cur)
{
	return myxfs_inobt_init_cursor(to_perag(cur->bc_group), cur->bc_tp,
			cur->bc_ag.agbp);
}

STATIC struct myxfs_btree_cur *
myxfs_finobt_dup_cursor(
	struct myxfs_btree_cur	*cur)
{
	return myxfs_finobt_init_cursor(to_perag(cur->bc_group), cur->bc_tp,
			cur->bc_ag.agbp);
}

STATIC void
myxfs_inobt_set_root(
	struct myxfs_btree_cur		*cur,
	const union myxfs_btree_ptr	*nptr,
	int				inc)	/* level change */
{
	struct myxfs_buf		*agbp = cur->bc_ag.agbp;
	struct myxfs_agi		*agi = agbp->b_addr;

	agi->agi_root = nptr->s;
	be32_add_cpu(&agi->agi_level, inc);
	myxfs_ialloc_log_agi(cur->bc_tp, agbp, MYXFS_AGI_ROOT | MYXFS_AGI_LEVEL);
}

STATIC void
myxfs_finobt_set_root(
	struct myxfs_btree_cur		*cur,
	const union myxfs_btree_ptr	*nptr,
	int				inc)	/* level change */
{
	struct myxfs_buf		*agbp = cur->bc_ag.agbp;
	struct myxfs_agi		*agi = agbp->b_addr;

	agi->agi_free_root = nptr->s;
	be32_add_cpu(&agi->agi_free_level, inc);
	myxfs_ialloc_log_agi(cur->bc_tp, agbp,
			   MYXFS_AGI_FREE_ROOT | MYXFS_AGI_FREE_LEVEL);
}

/* Update the inode btree block counter for this btree. */
static inline void
myxfs_inobt_mod_blockcount(
	struct myxfs_btree_cur	*cur,
	int			howmuch)
{
	struct myxfs_buf		*agbp = cur->bc_ag.agbp;
	struct myxfs_agi		*agi = agbp->b_addr;

	if (!myxfs_has_inobtcounts(cur->bc_mp))
		return;

	if (myxfs_btree_is_fino(cur->bc_ops))
		be32_add_cpu(&agi->agi_fblocks, howmuch);
	else
		be32_add_cpu(&agi->agi_iblocks, howmuch);
	myxfs_ialloc_log_agi(cur->bc_tp, agbp, MYXFS_AGI_IBLOCKS);
}

STATIC int
__myxfs_inobt_alloc_block(
	struct myxfs_btree_cur		*cur,
	const union myxfs_btree_ptr	*start,
	union myxfs_btree_ptr		*new,
	int				*stat,
	enum myxfs_ag_resv_type		resv)
{
	myxfs_alloc_arg_t		args;		/* block allocation args */
	int			error;		/* error return value */
	myxfs_agblock_t		sbno = be32_to_cpu(start->s);

	memset(&args, 0, sizeof(args));
	args.tp = cur->bc_tp;
	args.mp = cur->bc_mp;
	args.pag = to_perag(cur->bc_group);
	args.oinfo = MYXFS_RMAP_OINFO_INOBT;
	args.minlen = 1;
	args.maxlen = 1;
	args.prod = 1;
	args.resv = resv;

	error = myxfs_alloc_vextent_near_bno(&args,
			myxfs_agbno_to_fsb(args.pag, sbno));
	if (error)
		return error;

	if (args.fsbno == NULLFSBLOCK) {
		*stat = 0;
		return 0;
	}
	ASSERT(args.len == 1);

	new->s = cpu_to_be32(MYXFS_FSB_TO_AGBNO(args.mp, args.fsbno));
	*stat = 1;
	myxfs_inobt_mod_blockcount(cur, 1);
	return 0;
}

STATIC int
myxfs_inobt_alloc_block(
	struct myxfs_btree_cur		*cur,
	const union myxfs_btree_ptr	*start,
	union myxfs_btree_ptr		*new,
	int				*stat)
{
	return __myxfs_inobt_alloc_block(cur, start, new, stat, MYXFS_AG_RESV_NONE);
}

STATIC int
myxfs_finobt_alloc_block(
	struct myxfs_btree_cur		*cur,
	const union myxfs_btree_ptr	*start,
	union myxfs_btree_ptr		*new,
	int				*stat)
{
	if (cur->bc_mp->m_finobt_nores)
		return myxfs_inobt_alloc_block(cur, start, new, stat);
	return __myxfs_inobt_alloc_block(cur, start, new, stat,
			MYXFS_AG_RESV_METADATA);
}

STATIC int
__myxfs_inobt_free_block(
	struct myxfs_btree_cur	*cur,
	struct myxfs_buf		*bp,
	enum myxfs_ag_resv_type	resv)
{
	myxfs_fsblock_t		fsbno;

	myxfs_inobt_mod_blockcount(cur, -1);
	fsbno = MYXFS_DADDR_TO_FSB(cur->bc_mp, myxfs_buf_daddr(bp));
	return myxfs_free_extent_later(cur->bc_tp, fsbno, 1,
			&MYXFS_RMAP_OINFO_INOBT, resv, 0);
}

STATIC int
myxfs_inobt_free_block(
	struct myxfs_btree_cur	*cur,
	struct myxfs_buf		*bp)
{
	return __myxfs_inobt_free_block(cur, bp, MYXFS_AG_RESV_NONE);
}

STATIC int
myxfs_finobt_free_block(
	struct myxfs_btree_cur	*cur,
	struct myxfs_buf		*bp)
{
	if (cur->bc_mp->m_finobt_nores)
		return myxfs_inobt_free_block(cur, bp);
	return __myxfs_inobt_free_block(cur, bp, MYXFS_AG_RESV_METADATA);
}

STATIC int
myxfs_inobt_get_maxrecs(
	struct myxfs_btree_cur	*cur,
	int			level)
{
	return M_IGEO(cur->bc_mp)->inobt_mxr[level != 0];
}

STATIC void
myxfs_inobt_init_key_from_rec(
	union myxfs_btree_key		*key,
	const union myxfs_btree_rec	*rec)
{
	key->inobt.ir_startino = rec->inobt.ir_startino;
}

STATIC void
myxfs_inobt_init_high_key_from_rec(
	union myxfs_btree_key		*key,
	const union myxfs_btree_rec	*rec)
{
	__u32				x;

	x = be32_to_cpu(rec->inobt.ir_startino);
	x += MYXFS_INODES_PER_CHUNK - 1;
	key->inobt.ir_startino = cpu_to_be32(x);
}

STATIC void
myxfs_inobt_init_rec_from_cur(
	struct myxfs_btree_cur	*cur,
	union myxfs_btree_rec	*rec)
{
	rec->inobt.ir_startino = cpu_to_be32(cur->bc_rec.i.ir_startino);
	if (myxfs_has_sparseinodes(cur->bc_mp)) {
		rec->inobt.ir_u.sp.ir_holemask =
					cpu_to_be16(cur->bc_rec.i.ir_holemask);
		rec->inobt.ir_u.sp.ir_count = cur->bc_rec.i.ir_count;
		rec->inobt.ir_u.sp.ir_freecount = cur->bc_rec.i.ir_freecount;
	} else {
		/* ir_holemask/ir_count not supported on-disk */
		rec->inobt.ir_u.f.ir_freecount =
					cpu_to_be32(cur->bc_rec.i.ir_freecount);
	}
	rec->inobt.ir_free = cpu_to_be64(cur->bc_rec.i.ir_free);
}

/*
 * initial value of ptr for lookup
 */
STATIC void
myxfs_inobt_init_ptr_from_cur(
	struct myxfs_btree_cur	*cur,
	union myxfs_btree_ptr	*ptr)
{
	struct myxfs_agi		*agi = cur->bc_ag.agbp->b_addr;

	ASSERT(cur->bc_group->xg_gno == be32_to_cpu(agi->agi_seqno));

	ptr->s = agi->agi_root;
}

STATIC void
myxfs_finobt_init_ptr_from_cur(
	struct myxfs_btree_cur	*cur,
	union myxfs_btree_ptr	*ptr)
{
	struct myxfs_agi		*agi = cur->bc_ag.agbp->b_addr;

	ASSERT(cur->bc_group->xg_gno == be32_to_cpu(agi->agi_seqno));

	ptr->s = agi->agi_free_root;
}

STATIC int64_t
myxfs_inobt_key_diff(
	struct myxfs_btree_cur		*cur,
	const union myxfs_btree_key	*key)
{
	return (int64_t)be32_to_cpu(key->inobt.ir_startino) -
			  cur->bc_rec.i.ir_startino;
}

STATIC int64_t
myxfs_inobt_diff_two_keys(
	struct myxfs_btree_cur		*cur,
	const union myxfs_btree_key	*k1,
	const union myxfs_btree_key	*k2,
	const union myxfs_btree_key	*mask)
{
	ASSERT(!mask || mask->inobt.ir_startino);

	return (int64_t)be32_to_cpu(k1->inobt.ir_startino) -
			be32_to_cpu(k2->inobt.ir_startino);
}

static myxfs_failaddr_t
myxfs_inobt_verify(
	struct myxfs_buf		*bp)
{
	struct myxfs_mount	*mp = bp->b_mount;
	struct myxfs_btree_block	*block = MYXFS_BUF_TO_BLOCK(bp);
	myxfs_failaddr_t		fa;
	unsigned int		level;

	if (!myxfs_verify_magic(bp, block->bb_magic))
		return __this_address;

	/*
	 * During growfs operations, we can't verify the exact owner as the
	 * perag is not fully initialised and hence not attached to the buffer.
	 *
	 * Similarly, during log recovery we will have a perag structure
	 * attached, but the agi information will not yet have been initialised
	 * from the on disk AGI. We don't currently use any of this information,
	 * but beware of the landmine (i.e. need to check
	 * myxfs_perag_initialised_agi(pag)) if we ever do.
	 */
	if (myxfs_has_crc(mp)) {
		fa = myxfs_btree_agblock_v5hdr_verify(bp);
		if (fa)
			return fa;
	}

	/* level verification */
	level = be16_to_cpu(block->bb_level);
	if (level >= M_IGEO(mp)->inobt_maxlevels)
		return __this_address;

	return myxfs_btree_agblock_verify(bp,
			M_IGEO(mp)->inobt_mxr[level != 0]);
}

static void
myxfs_inobt_read_verify(
	struct myxfs_buf	*bp)
{
	myxfs_failaddr_t	fa;

	if (!myxfs_btree_agblock_verify_crc(bp))
		myxfs_verifier_error(bp, -EFSBADCRC, __this_address);
	else {
		fa = myxfs_inobt_verify(bp);
		if (fa)
			myxfs_verifier_error(bp, -EFSCORRUPTED, fa);
	}

	if (bp->b_error)
		trace_myxfs_btree_corrupt(bp, _RET_IP_);
}

static void
myxfs_inobt_write_verify(
	struct myxfs_buf	*bp)
{
	myxfs_failaddr_t	fa;

	fa = myxfs_inobt_verify(bp);
	if (fa) {
		trace_myxfs_btree_corrupt(bp, _RET_IP_);
		myxfs_verifier_error(bp, -EFSCORRUPTED, fa);
		return;
	}
	myxfs_btree_agblock_calc_crc(bp);

}

const struct myxfs_buf_ops myxfs_inobt_buf_ops = {
	.name = "myxfs_inobt",
	.magic = { cpu_to_be32(MYXFS_IBT_MAGIC), cpu_to_be32(MYXFS_IBT_CRC_MAGIC) },
	.verify_read = myxfs_inobt_read_verify,
	.verify_write = myxfs_inobt_write_verify,
	.verify_struct = myxfs_inobt_verify,
};

const struct myxfs_buf_ops myxfs_finobt_buf_ops = {
	.name = "myxfs_finobt",
	.magic = { cpu_to_be32(MYXFS_FIBT_MAGIC),
		   cpu_to_be32(MYXFS_FIBT_CRC_MAGIC) },
	.verify_read = myxfs_inobt_read_verify,
	.verify_write = myxfs_inobt_write_verify,
	.verify_struct = myxfs_inobt_verify,
};

STATIC int
myxfs_inobt_keys_inorder(
	struct myxfs_btree_cur		*cur,
	const union myxfs_btree_key	*k1,
	const union myxfs_btree_key	*k2)
{
	return be32_to_cpu(k1->inobt.ir_startino) <
		be32_to_cpu(k2->inobt.ir_startino);
}

STATIC int
myxfs_inobt_recs_inorder(
	struct myxfs_btree_cur		*cur,
	const union myxfs_btree_rec	*r1,
	const union myxfs_btree_rec	*r2)
{
	return be32_to_cpu(r1->inobt.ir_startino) + MYXFS_INODES_PER_CHUNK <=
		be32_to_cpu(r2->inobt.ir_startino);
}

STATIC enum xbtree_key_contig
myxfs_inobt_keys_contiguous(
	struct myxfs_btree_cur		*cur,
	const union myxfs_btree_key	*key1,
	const union myxfs_btree_key	*key2,
	const union myxfs_btree_key	*mask)
{
	ASSERT(!mask || mask->inobt.ir_startino);

	return xbtree_key_contig(be32_to_cpu(key1->inobt.ir_startino),
				 be32_to_cpu(key2->inobt.ir_startino));
}

const struct myxfs_btree_ops myxfs_inobt_ops = {
	.name			= "ino",
	.type			= MYXFS_BTREE_TYPE_AG,

	.rec_len		= sizeof(myxfs_inobt_rec_t),
	.key_len		= sizeof(myxfs_inobt_key_t),
	.ptr_len		= MYXFS_BTREE_SHORT_PTR_LEN,

	.lru_refs		= MYXFS_INO_BTREE_REF,
	.statoff		= MYXFS_STATS_CALC_INDEX(xs_ibt_2),
	.sick_mask		= MYXFS_SICK_AG_INOBT,

	.dup_cursor		= myxfs_inobt_dup_cursor,
	.set_root		= myxfs_inobt_set_root,
	.alloc_block		= myxfs_inobt_alloc_block,
	.free_block		= myxfs_inobt_free_block,
	.get_minrecs		= myxfs_inobt_get_minrecs,
	.get_maxrecs		= myxfs_inobt_get_maxrecs,
	.init_key_from_rec	= myxfs_inobt_init_key_from_rec,
	.init_high_key_from_rec	= myxfs_inobt_init_high_key_from_rec,
	.init_rec_from_cur	= myxfs_inobt_init_rec_from_cur,
	.init_ptr_from_cur	= myxfs_inobt_init_ptr_from_cur,
	.key_diff		= myxfs_inobt_key_diff,
	.buf_ops		= &myxfs_inobt_buf_ops,
	.diff_two_keys		= myxfs_inobt_diff_two_keys,
	.keys_inorder		= myxfs_inobt_keys_inorder,
	.recs_inorder		= myxfs_inobt_recs_inorder,
	.keys_contiguous	= myxfs_inobt_keys_contiguous,
};

const struct myxfs_btree_ops myxfs_finobt_ops = {
	.name			= "fino",
	.type			= MYXFS_BTREE_TYPE_AG,

	.rec_len		= sizeof(myxfs_inobt_rec_t),
	.key_len		= sizeof(myxfs_inobt_key_t),
	.ptr_len		= MYXFS_BTREE_SHORT_PTR_LEN,

	.lru_refs		= MYXFS_INO_BTREE_REF,
	.statoff		= MYXFS_STATS_CALC_INDEX(xs_fibt_2),
	.sick_mask		= MYXFS_SICK_AG_FINOBT,

	.dup_cursor		= myxfs_finobt_dup_cursor,
	.set_root		= myxfs_finobt_set_root,
	.alloc_block		= myxfs_finobt_alloc_block,
	.free_block		= myxfs_finobt_free_block,
	.get_minrecs		= myxfs_inobt_get_minrecs,
	.get_maxrecs		= myxfs_inobt_get_maxrecs,
	.init_key_from_rec	= myxfs_inobt_init_key_from_rec,
	.init_high_key_from_rec	= myxfs_inobt_init_high_key_from_rec,
	.init_rec_from_cur	= myxfs_inobt_init_rec_from_cur,
	.init_ptr_from_cur	= myxfs_finobt_init_ptr_from_cur,
	.key_diff		= myxfs_inobt_key_diff,
	.buf_ops		= &myxfs_finobt_buf_ops,
	.diff_two_keys		= myxfs_inobt_diff_two_keys,
	.keys_inorder		= myxfs_inobt_keys_inorder,
	.recs_inorder		= myxfs_inobt_recs_inorder,
	.keys_contiguous	= myxfs_inobt_keys_contiguous,
};

/*
 * Create an inode btree cursor.
 *
 * For staging cursors tp and agbp are NULL.
 */
struct myxfs_btree_cur *
myxfs_inobt_init_cursor(
	struct myxfs_perag	*pag,
	struct myxfs_trans	*tp,
	struct myxfs_buf		*agbp)
{
	struct myxfs_mount	*mp = pag_mount(pag);
	struct myxfs_btree_cur	*cur;

	cur = myxfs_btree_alloc_cursor(mp, tp, &myxfs_inobt_ops,
			M_IGEO(mp)->inobt_maxlevels, myxfs_inobt_cur_cache);
	cur->bc_group = myxfs_group_hold(pag_group(pag));
	cur->bc_ag.agbp = agbp;
	if (agbp) {
		struct myxfs_agi		*agi = agbp->b_addr;

		cur->bc_nlevels = be32_to_cpu(agi->agi_level);
	}
	return cur;
}

/*
 * Create a free inode btree cursor.
 *
 * For staging cursors tp and agbp are NULL.
 */
struct myxfs_btree_cur *
myxfs_finobt_init_cursor(
	struct myxfs_perag	*pag,
	struct myxfs_trans	*tp,
	struct myxfs_buf		*agbp)
{
	struct myxfs_mount	*mp = pag_mount(pag);
	struct myxfs_btree_cur	*cur;

	cur = myxfs_btree_alloc_cursor(mp, tp, &myxfs_finobt_ops,
			M_IGEO(mp)->inobt_maxlevels, myxfs_inobt_cur_cache);
	cur->bc_group = myxfs_group_hold(pag_group(pag));
	cur->bc_ag.agbp = agbp;
	if (agbp) {
		struct myxfs_agi		*agi = agbp->b_addr;

		cur->bc_nlevels = be32_to_cpu(agi->agi_free_level);
	}
	return cur;
}

/*
 * Install a new inobt btree root.  Caller is responsible for invalidating
 * and freeing the old btree blocks.
 */
void
myxfs_inobt_commit_staged_btree(
	struct myxfs_btree_cur	*cur,
	struct myxfs_trans	*tp,
	struct myxfs_buf		*agbp)
{
	struct myxfs_agi		*agi = agbp->b_addr;
	struct xbtree_afakeroot	*afake = cur->bc_ag.afake;
	int			fields;

	ASSERT(cur->bc_flags & MYXFS_BTREE_STAGING);

	if (myxfs_btree_is_ino(cur->bc_ops)) {
		fields = MYXFS_AGI_ROOT | MYXFS_AGI_LEVEL;
		agi->agi_root = cpu_to_be32(afake->af_root);
		agi->agi_level = cpu_to_be32(afake->af_levels);
		if (myxfs_has_inobtcounts(cur->bc_mp)) {
			agi->agi_iblocks = cpu_to_be32(afake->af_blocks);
			fields |= MYXFS_AGI_IBLOCKS;
		}
		myxfs_ialloc_log_agi(tp, agbp, fields);
		myxfs_btree_commit_afakeroot(cur, tp, agbp);
	} else {
		fields = MYXFS_AGI_FREE_ROOT | MYXFS_AGI_FREE_LEVEL;
		agi->agi_free_root = cpu_to_be32(afake->af_root);
		agi->agi_free_level = cpu_to_be32(afake->af_levels);
		if (myxfs_has_inobtcounts(cur->bc_mp)) {
			agi->agi_fblocks = cpu_to_be32(afake->af_blocks);
			fields |= MYXFS_AGI_IBLOCKS;
		}
		myxfs_ialloc_log_agi(tp, agbp, fields);
		myxfs_btree_commit_afakeroot(cur, tp, agbp);
	}
}

/* Calculate number of records in an inode btree block. */
static inline unsigned int
myxfs_inobt_block_maxrecs(
	unsigned int		blocklen,
	bool			leaf)
{
	if (leaf)
		return blocklen / sizeof(myxfs_inobt_rec_t);
	return blocklen / (sizeof(myxfs_inobt_key_t) + sizeof(myxfs_inobt_ptr_t));
}

/*
 * Calculate number of records in an inobt btree block.
 */
unsigned int
myxfs_inobt_maxrecs(
	struct myxfs_mount	*mp,
	unsigned int		blocklen,
	bool			leaf)
{
	blocklen -= MYXFS_INOBT_BLOCK_LEN(mp);
	return myxfs_inobt_block_maxrecs(blocklen, leaf);
}

/*
 * Maximum number of inode btree records per AG.  Pretend that we can fill an
 * entire AG completely full of inodes except for the AG headers.
 */
#define MYXFS_MAX_INODE_RECORDS \
	((MYXFS_MAX_AG_BYTES - (4 * BBSIZE)) / MYXFS_DINODE_MIN_SIZE) / \
			MYXFS_INODES_PER_CHUNK

/* Compute the max possible height for the inode btree. */
static inline unsigned int
myxfs_inobt_maxlevels_ondisk(void)
{
	unsigned int		minrecs[2];
	unsigned int		blocklen;

	blocklen = min(MYXFS_MIN_BLOCKSIZE - MYXFS_BTREE_SBLOCK_LEN,
		       MYXFS_MIN_CRC_BLOCKSIZE - MYXFS_BTREE_SBLOCK_CRC_LEN);

	minrecs[0] = myxfs_inobt_block_maxrecs(blocklen, true) / 2;
	minrecs[1] = myxfs_inobt_block_maxrecs(blocklen, false) / 2;

	return myxfs_btree_compute_maxlevels(minrecs, MYXFS_MAX_INODE_RECORDS);
}

/* Compute the max possible height for the free inode btree. */
static inline unsigned int
myxfs_finobt_maxlevels_ondisk(void)
{
	unsigned int		minrecs[2];
	unsigned int		blocklen;

	blocklen = MYXFS_MIN_CRC_BLOCKSIZE - MYXFS_BTREE_SBLOCK_CRC_LEN;

	minrecs[0] = myxfs_inobt_block_maxrecs(blocklen, true) / 2;
	minrecs[1] = myxfs_inobt_block_maxrecs(blocklen, false) / 2;

	return myxfs_btree_compute_maxlevels(minrecs, MYXFS_MAX_INODE_RECORDS);
}

/* Compute the max possible height for either inode btree. */
unsigned int
myxfs_iallocbt_maxlevels_ondisk(void)
{
	return max(myxfs_inobt_maxlevels_ondisk(),
		   myxfs_finobt_maxlevels_ondisk());
}

/*
 * Convert the inode record holemask to an inode allocation bitmap. The inode
 * allocation bitmap is inode granularity and specifies whether an inode is
 * physically allocated on disk (not whether the inode is considered allocated
 * or free by the fs).
 *
 * A bit value of 1 means the inode is allocated, a value of 0 means it is free.
 */
uint64_t
myxfs_inobt_irec_to_allocmask(
	const struct myxfs_inobt_rec_incore	*rec)
{
	uint64_t			bitmap = 0;
	uint64_t			inodespbit;
	int				nextbit;
	uint				allocbitmap;

	/*
	 * The holemask has 16-bits for a 64 inode record. Therefore each
	 * holemask bit represents multiple inodes. Create a mask of bits to set
	 * in the allocmask for each holemask bit.
	 */
	inodespbit = (1 << MYXFS_INODES_PER_HOLEMASK_BIT) - 1;

	/*
	 * Allocated inodes are represented by 0 bits in holemask. Invert the 0
	 * bits to 1 and convert to a uint so we can use myxfs_next_bit(). Mask
	 * anything beyond the 16 holemask bits since this casts to a larger
	 * type.
	 */
	allocbitmap = ~rec->ir_holemask & ((1 << MYXFS_INOBT_HOLEMASK_BITS) - 1);

	/*
	 * allocbitmap is the inverted holemask so every set bit represents
	 * allocated inodes. To expand from 16-bit holemask granularity to
	 * 64-bit (e.g., bit-per-inode), set inodespbit bits in the target
	 * bitmap for every holemask bit.
	 */
	nextbit = myxfs_next_bit(&allocbitmap, 1, 0);
	while (nextbit != -1) {
		ASSERT(nextbit < (sizeof(rec->ir_holemask) * NBBY));

		bitmap |= (inodespbit <<
			   (nextbit * MYXFS_INODES_PER_HOLEMASK_BIT));

		nextbit = myxfs_next_bit(&allocbitmap, 1, nextbit + 1);
	}

	return bitmap;
}

#if defined(DEBUG) || defined(MYXFS_WARN)
/*
 * Verify that an in-core inode record has a valid inode count.
 */
int
myxfs_inobt_rec_check_count(
	struct myxfs_mount		*mp,
	struct myxfs_inobt_rec_incore	*rec)
{
	int				inocount = 0;
	int				nextbit = 0;
	uint64_t			allocbmap;
	int				wordsz;

	wordsz = sizeof(allocbmap) / sizeof(unsigned int);
	allocbmap = myxfs_inobt_irec_to_allocmask(rec);

	nextbit = myxfs_next_bit((uint *) &allocbmap, wordsz, nextbit);
	while (nextbit != -1) {
		inocount++;
		nextbit = myxfs_next_bit((uint *) &allocbmap, wordsz,
				       nextbit + 1);
	}

	if (inocount != rec->ir_count)
		return -EFSCORRUPTED;

	return 0;
}
#endif	/* DEBUG */

static myxfs_extlen_t
myxfs_inobt_max_size(
	struct myxfs_perag	*pag)
{
	struct myxfs_mount	*mp = pag_mount(pag);
	myxfs_agblock_t		agblocks = pag_group(pag)->xg_block_count;

	/* Bail out if we're uninitialized, which can happen in mkfs. */
	if (M_IGEO(mp)->inobt_mxr[0] == 0)
		return 0;

	/*
	 * The log is permanently allocated, so the space it occupies will
	 * never be available for the kinds of things that would require btree
	 * expansion.  We therefore can pretend the space isn't there.
	 */
	if (myxfs_ag_contains_log(mp, pag_agno(pag)))
		agblocks -= mp->m_sb.sb_logblocks;

	return myxfs_btree_calc_size(M_IGEO(mp)->inobt_mnr,
				(uint64_t)agblocks * mp->m_sb.sb_inopblock /
					MYXFS_INODES_PER_CHUNK);
}

static int
myxfs_finobt_count_blocks(
	struct myxfs_perag	*pag,
	struct myxfs_trans	*tp,
	myxfs_extlen_t		*tree_blocks)
{
	struct myxfs_buf		*agbp = NULL;
	struct myxfs_btree_cur	*cur;
	myxfs_filblks_t		blocks;
	int			error;

	error = myxfs_ialloc_read_agi(pag, tp, 0, &agbp);
	if (error)
		return error;

	cur = myxfs_finobt_init_cursor(pag, tp, agbp);
	error = myxfs_btree_count_blocks(cur, &blocks);
	myxfs_btree_del_cursor(cur, error);
	myxfs_trans_brelse(tp, agbp);
	*tree_blocks = blocks;

	return error;
}

/* Read finobt block count from AGI header. */
static int
myxfs_finobt_read_blocks(
	struct myxfs_perag	*pag,
	struct myxfs_trans	*tp,
	myxfs_extlen_t		*tree_blocks)
{
	struct myxfs_buf		*agbp;
	struct myxfs_agi		*agi;
	int			error;

	error = myxfs_ialloc_read_agi(pag, tp, 0, &agbp);
	if (error)
		return error;

	agi = agbp->b_addr;
	*tree_blocks = be32_to_cpu(agi->agi_fblocks);
	myxfs_trans_brelse(tp, agbp);
	return 0;
}

/*
 * Figure out how many blocks to reserve and how many are used by this btree.
 */
int
myxfs_finobt_calc_reserves(
	struct myxfs_perag	*pag,
	struct myxfs_trans	*tp,
	myxfs_extlen_t		*ask,
	myxfs_extlen_t		*used)
{
	myxfs_extlen_t		tree_len = 0;
	int			error;

	if (!myxfs_has_finobt(pag_mount(pag)))
		return 0;

	if (myxfs_has_inobtcounts(pag_mount(pag)))
		error = myxfs_finobt_read_blocks(pag, tp, &tree_len);
	else
		error = myxfs_finobt_count_blocks(pag, tp, &tree_len);
	if (error)
		return error;

	*ask += myxfs_inobt_max_size(pag);
	*used += tree_len;
	return 0;
}

/* Calculate the inobt btree size for some records. */
myxfs_extlen_t
myxfs_iallocbt_calc_size(
	struct myxfs_mount	*mp,
	unsigned long long	len)
{
	return myxfs_btree_calc_size(M_IGEO(mp)->inobt_mnr, len);
}

int __init
myxfs_inobt_init_cur_cache(void)
{
	myxfs_inobt_cur_cache = kmem_cache_create("myxfs_inobt_cur",
			myxfs_btree_cur_sizeof(myxfs_inobt_maxlevels_ondisk()),
			0, 0, NULL);

	if (!myxfs_inobt_cur_cache)
		return -ENOMEM;
	return 0;
}

void
myxfs_inobt_destroy_cur_cache(void)
{
	kmem_cache_destroy(myxfs_inobt_cur_cache);
	myxfs_inobt_cur_cache = NULL;
}
