// SPDX-License-Identifier: GPL-2.0
/*
 * Copyright (c) 2014 Red Hat, Inc.
 * All Rights Reserved.
 */
#include "xfs.h"
#include "xfs_fs.h"
#include "xfs_shared.h"
#include "xfs_format.h"
#include "xfs_log_format.h"
#include "xfs_trans_resv.h"
#include "xfs_mount.h"
#include "xfs_trans.h"
#include "xfs_alloc.h"
#include "xfs_btree.h"
#include "xfs_btree_staging.h"
#include "xfs_rmap.h"
#include "xfs_rmap_btree.h"
#include "xfs_health.h"
#include "xfs_trace.h"
#include "xfs_error.h"
#include "xfs_extent_busy.h"
#include "xfs_ag.h"
#include "xfs_ag_resv.h"
#include "xfs_buf_mem.h"
#include "xfs_btree_mem.h"

static struct kmem_cache	*myxfs_rmapbt_cur_cache;

/*
 * Reverse map btree.
 *
 * This is a per-ag tree used to track the owner(s) of a given extent. With
 * reflink it is possible for there to be multiple owners, which is a departure
 * from classic MYXFS. Owner records for data extents are inserted when the
 * extent is mapped and removed when an extent is unmapped.  Owner records for
 * all other block types (i.e. metadata) are inserted when an extent is
 * allocated and removed when an extent is freed. There can only be one owner
 * of a metadata extent, usually an inode or some other metadata structure like
 * an AG btree.
 *
 * The rmap btree is part of the free space management, so blocks for the tree
 * are sourced from the agfl. Hence we need transaction reservation support for
 * this tree so that the freelist is always large enough. This also impacts on
 * the minimum space we need to leave free in the AG.
 *
 * The tree is ordered by [ag block, owner, offset]. This is a large key size,
 * but it is the only way to enforce unique keys when a block can be owned by
 * multiple files at any offset. There's no need to order/search by extent
 * size for online updating/management of the tree. It is intended that most
 * reverse lookups will be to find the owner(s) of a particular block, or to
 * try to recover tree and file data from corrupt primary metadata.
 */

static struct myxfs_btree_cur *
myxfs_rmapbt_dup_cursor(
	struct myxfs_btree_cur	*cur)
{
	return myxfs_rmapbt_init_cursor(cur->bc_mp, cur->bc_tp,
				cur->bc_ag.agbp, to_perag(cur->bc_group));
}

STATIC void
myxfs_rmapbt_set_root(
	struct myxfs_btree_cur		*cur,
	const union myxfs_btree_ptr	*ptr,
	int				inc)
{
	struct myxfs_buf			*agbp = cur->bc_ag.agbp;
	struct myxfs_agf			*agf = agbp->b_addr;
	struct myxfs_perag		*pag = to_perag(cur->bc_group);

	ASSERT(ptr->s != 0);

	agf->agf_rmap_root = ptr->s;
	be32_add_cpu(&agf->agf_rmap_level, inc);
	pag->pagf_rmap_level += inc;

	myxfs_alloc_log_agf(cur->bc_tp, agbp, MYXFS_AGF_ROOTS | MYXFS_AGF_LEVELS);
}

STATIC int
myxfs_rmapbt_alloc_block(
	struct myxfs_btree_cur		*cur,
	const union myxfs_btree_ptr	*start,
	union myxfs_btree_ptr		*new,
	int				*stat)
{
	struct myxfs_buf		*agbp = cur->bc_ag.agbp;
	struct myxfs_agf		*agf = agbp->b_addr;
	struct myxfs_perag	*pag = to_perag(cur->bc_group);
	struct myxfs_alloc_arg    args = { .len = 1 };
	int			error;
	myxfs_agblock_t		bno;

	/* Allocate the new block from the freelist. If we can't, give up.  */
	error = myxfs_alloc_get_freelist(pag, cur->bc_tp, cur->bc_ag.agbp,
				       &bno, 1);
	if (error)
		return error;
	if (bno == NULLAGBLOCK) {
		*stat = 0;
		return 0;
	}

	myxfs_extent_busy_reuse(pag_group(pag), bno, 1, false);

	new->s = cpu_to_be32(bno);
	be32_add_cpu(&agf->agf_rmap_blocks, 1);
	myxfs_alloc_log_agf(cur->bc_tp, agbp, MYXFS_AGF_RMAP_BLOCKS);

	/*
	 * Since rmapbt blocks are sourced from the AGFL, they are allocated one
	 * at a time and the reservation updates don't require a transaction.
	 */
	myxfs_ag_resv_alloc_extent(pag, MYXFS_AG_RESV_RMAPBT, &args);

	*stat = 1;
	return 0;
}

STATIC int
myxfs_rmapbt_free_block(
	struct myxfs_btree_cur	*cur,
	struct myxfs_buf		*bp)
{
	struct myxfs_buf		*agbp = cur->bc_ag.agbp;
	struct myxfs_agf		*agf = agbp->b_addr;
	struct myxfs_perag	*pag = to_perag(cur->bc_group);
	myxfs_agblock_t		bno;
	int			error;

	bno = myxfs_daddr_to_agbno(cur->bc_mp, myxfs_buf_daddr(bp));
	be32_add_cpu(&agf->agf_rmap_blocks, -1);
	myxfs_alloc_log_agf(cur->bc_tp, agbp, MYXFS_AGF_RMAP_BLOCKS);
	error = myxfs_alloc_put_freelist(pag, cur->bc_tp, agbp, NULL, bno, 1);
	if (error)
		return error;

	myxfs_extent_busy_insert(cur->bc_tp, pag_group(pag), bno, 1,
			      MYXFS_EXTENT_BUSY_SKIP_DISCARD);

	myxfs_ag_resv_free_extent(pag, MYXFS_AG_RESV_RMAPBT, NULL, 1);
	return 0;
}

STATIC int
myxfs_rmapbt_get_minrecs(
	struct myxfs_btree_cur	*cur,
	int			level)
{
	return cur->bc_mp->m_rmap_mnr[level != 0];
}

STATIC int
myxfs_rmapbt_get_maxrecs(
	struct myxfs_btree_cur	*cur,
	int			level)
{
	return cur->bc_mp->m_rmap_mxr[level != 0];
}

/*
 * Convert the ondisk record's offset field into the ondisk key's offset field.
 * Fork and bmbt are significant parts of the rmap record key, but written
 * status is merely a record attribute.
 */
static inline __be64 ondisk_rec_offset_to_key(const union myxfs_btree_rec *rec)
{
	return rec->rmap.rm_offset & ~cpu_to_be64(MYXFS_RMAP_OFF_UNWRITTEN);
}

STATIC void
myxfs_rmapbt_init_key_from_rec(
	union myxfs_btree_key		*key,
	const union myxfs_btree_rec	*rec)
{
	key->rmap.rm_startblock = rec->rmap.rm_startblock;
	key->rmap.rm_owner = rec->rmap.rm_owner;
	key->rmap.rm_offset = ondisk_rec_offset_to_key(rec);
}

/*
 * The high key for a reverse mapping record can be computed by shifting
 * the startblock and offset to the highest value that would still map
 * to that record.  In practice this means that we add blockcount-1 to
 * the startblock for all records, and if the record is for a data/attr
 * fork mapping, we add blockcount-1 to the offset too.
 */
STATIC void
myxfs_rmapbt_init_high_key_from_rec(
	union myxfs_btree_key		*key,
	const union myxfs_btree_rec	*rec)
{
	uint64_t			off;
	int				adj;

	adj = be32_to_cpu(rec->rmap.rm_blockcount) - 1;

	key->rmap.rm_startblock = rec->rmap.rm_startblock;
	be32_add_cpu(&key->rmap.rm_startblock, adj);
	key->rmap.rm_owner = rec->rmap.rm_owner;
	key->rmap.rm_offset = ondisk_rec_offset_to_key(rec);
	if (MYXFS_RMAP_NON_INODE_OWNER(be64_to_cpu(rec->rmap.rm_owner)) ||
	    MYXFS_RMAP_IS_BMBT_BLOCK(be64_to_cpu(rec->rmap.rm_offset)))
		return;
	off = be64_to_cpu(key->rmap.rm_offset);
	off = (MYXFS_RMAP_OFF(off) + adj) | (off & ~MYXFS_RMAP_OFF_MASK);
	key->rmap.rm_offset = cpu_to_be64(off);
}

STATIC void
myxfs_rmapbt_init_rec_from_cur(
	struct myxfs_btree_cur	*cur,
	union myxfs_btree_rec	*rec)
{
	rec->rmap.rm_startblock = cpu_to_be32(cur->bc_rec.r.rm_startblock);
	rec->rmap.rm_blockcount = cpu_to_be32(cur->bc_rec.r.rm_blockcount);
	rec->rmap.rm_owner = cpu_to_be64(cur->bc_rec.r.rm_owner);
	rec->rmap.rm_offset = cpu_to_be64(
			myxfs_rmap_irec_offset_pack(&cur->bc_rec.r));
}

STATIC void
myxfs_rmapbt_init_ptr_from_cur(
	struct myxfs_btree_cur	*cur,
	union myxfs_btree_ptr	*ptr)
{
	struct myxfs_agf		*agf = cur->bc_ag.agbp->b_addr;

	ASSERT(cur->bc_group->xg_gno == be32_to_cpu(agf->agf_seqno));

	ptr->s = agf->agf_rmap_root;
}

/*
 * Mask the appropriate parts of the ondisk key field for a key comparison.
 * Fork and bmbt are significant parts of the rmap record key, but written
 * status is merely a record attribute.
 */
static inline uint64_t offset_keymask(uint64_t offset)
{
	return offset & ~MYXFS_RMAP_OFF_UNWRITTEN;
}

STATIC int64_t
myxfs_rmapbt_key_diff(
	struct myxfs_btree_cur		*cur,
	const union myxfs_btree_key	*key)
{
	struct myxfs_rmap_irec		*rec = &cur->bc_rec.r;
	const struct myxfs_rmap_key	*kp = &key->rmap;
	__u64				x, y;
	int64_t				d;

	d = (int64_t)be32_to_cpu(kp->rm_startblock) - rec->rm_startblock;
	if (d)
		return d;

	x = be64_to_cpu(kp->rm_owner);
	y = rec->rm_owner;
	if (x > y)
		return 1;
	else if (y > x)
		return -1;

	x = offset_keymask(be64_to_cpu(kp->rm_offset));
	y = offset_keymask(myxfs_rmap_irec_offset_pack(rec));
	if (x > y)
		return 1;
	else if (y > x)
		return -1;
	return 0;
}

STATIC int64_t
myxfs_rmapbt_diff_two_keys(
	struct myxfs_btree_cur		*cur,
	const union myxfs_btree_key	*k1,
	const union myxfs_btree_key	*k2,
	const union myxfs_btree_key	*mask)
{
	const struct myxfs_rmap_key	*kp1 = &k1->rmap;
	const struct myxfs_rmap_key	*kp2 = &k2->rmap;
	int64_t				d;
	__u64				x, y;

	/* Doesn't make sense to mask off the physical space part */
	ASSERT(!mask || mask->rmap.rm_startblock);

	d = (int64_t)be32_to_cpu(kp1->rm_startblock) -
		     be32_to_cpu(kp2->rm_startblock);
	if (d)
		return d;

	if (!mask || mask->rmap.rm_owner) {
		x = be64_to_cpu(kp1->rm_owner);
		y = be64_to_cpu(kp2->rm_owner);
		if (x > y)
			return 1;
		else if (y > x)
			return -1;
	}

	if (!mask || mask->rmap.rm_offset) {
		/* Doesn't make sense to allow offset but not owner */
		ASSERT(!mask || mask->rmap.rm_owner);

		x = offset_keymask(be64_to_cpu(kp1->rm_offset));
		y = offset_keymask(be64_to_cpu(kp2->rm_offset));
		if (x > y)
			return 1;
		else if (y > x)
			return -1;
	}

	return 0;
}

static myxfs_failaddr_t
myxfs_rmapbt_verify(
	struct myxfs_buf		*bp)
{
	struct myxfs_mount	*mp = bp->b_mount;
	struct myxfs_btree_block	*block = MYXFS_BUF_TO_BLOCK(bp);
	struct myxfs_perag	*pag = bp->b_pag;
	myxfs_failaddr_t		fa;
	unsigned int		level;

	/*
	 * magic number and level verification
	 *
	 * During growfs operations, we can't verify the exact level or owner as
	 * the perag is not fully initialised and hence not attached to the
	 * buffer.  In this case, check against the maximum tree depth.
	 *
	 * Similarly, during log recovery we will have a perag structure
	 * attached, but the agf information will not yet have been initialised
	 * from the on disk AGF. Again, we can only check against maximum limits
	 * in this case.
	 */
	if (!myxfs_verify_magic(bp, block->bb_magic))
		return __this_address;

	if (!myxfs_has_rmapbt(mp))
		return __this_address;
	fa = myxfs_btree_agblock_v5hdr_verify(bp);
	if (fa)
		return fa;

	level = be16_to_cpu(block->bb_level);
	if (pag && myxfs_perag_initialised_agf(pag)) {
		unsigned int	maxlevel = pag->pagf_rmap_level;

#ifdef CONFIG_XFS_ONLINE_REPAIR
		/*
		 * Online repair could be rewriting the free space btrees, so
		 * we'll validate against the larger of either tree while this
		 * is going on.
		 */
		maxlevel = max_t(unsigned int, maxlevel,
				pag->pagf_repair_rmap_level);
#endif
		if (level >= maxlevel)
			return __this_address;
	} else if (level >= mp->m_rmap_maxlevels)
		return __this_address;

	return myxfs_btree_agblock_verify(bp, mp->m_rmap_mxr[level != 0]);
}

static void
myxfs_rmapbt_read_verify(
	struct myxfs_buf	*bp)
{
	myxfs_failaddr_t	fa;

	if (!myxfs_btree_agblock_verify_crc(bp))
		myxfs_verifier_error(bp, -EFSBADCRC, __this_address);
	else {
		fa = myxfs_rmapbt_verify(bp);
		if (fa)
			myxfs_verifier_error(bp, -EFSCORRUPTED, fa);
	}

	if (bp->b_error)
		trace_myxfs_btree_corrupt(bp, _RET_IP_);
}

static void
myxfs_rmapbt_write_verify(
	struct myxfs_buf	*bp)
{
	myxfs_failaddr_t	fa;

	fa = myxfs_rmapbt_verify(bp);
	if (fa) {
		trace_myxfs_btree_corrupt(bp, _RET_IP_);
		myxfs_verifier_error(bp, -EFSCORRUPTED, fa);
		return;
	}
	myxfs_btree_agblock_calc_crc(bp);

}

const struct myxfs_buf_ops myxfs_rmapbt_buf_ops = {
	.name			= "myxfs_rmapbt",
	.magic			= { 0, cpu_to_be32(MYXFS_RMAP_CRC_MAGIC) },
	.verify_read		= myxfs_rmapbt_read_verify,
	.verify_write		= myxfs_rmapbt_write_verify,
	.verify_struct		= myxfs_rmapbt_verify,
};

STATIC int
myxfs_rmapbt_keys_inorder(
	struct myxfs_btree_cur		*cur,
	const union myxfs_btree_key	*k1,
	const union myxfs_btree_key	*k2)
{
	uint32_t		x;
	uint32_t		y;
	uint64_t		a;
	uint64_t		b;

	x = be32_to_cpu(k1->rmap.rm_startblock);
	y = be32_to_cpu(k2->rmap.rm_startblock);
	if (x < y)
		return 1;
	else if (x > y)
		return 0;
	a = be64_to_cpu(k1->rmap.rm_owner);
	b = be64_to_cpu(k2->rmap.rm_owner);
	if (a < b)
		return 1;
	else if (a > b)
		return 0;
	a = offset_keymask(be64_to_cpu(k1->rmap.rm_offset));
	b = offset_keymask(be64_to_cpu(k2->rmap.rm_offset));
	if (a <= b)
		return 1;
	return 0;
}

STATIC int
myxfs_rmapbt_recs_inorder(
	struct myxfs_btree_cur		*cur,
	const union myxfs_btree_rec	*r1,
	const union myxfs_btree_rec	*r2)
{
	uint32_t		x;
	uint32_t		y;
	uint64_t		a;
	uint64_t		b;

	x = be32_to_cpu(r1->rmap.rm_startblock);
	y = be32_to_cpu(r2->rmap.rm_startblock);
	if (x < y)
		return 1;
	else if (x > y)
		return 0;
	a = be64_to_cpu(r1->rmap.rm_owner);
	b = be64_to_cpu(r2->rmap.rm_owner);
	if (a < b)
		return 1;
	else if (a > b)
		return 0;
	a = offset_keymask(be64_to_cpu(r1->rmap.rm_offset));
	b = offset_keymask(be64_to_cpu(r2->rmap.rm_offset));
	if (a <= b)
		return 1;
	return 0;
}

STATIC enum xbtree_key_contig
myxfs_rmapbt_keys_contiguous(
	struct myxfs_btree_cur		*cur,
	const union myxfs_btree_key	*key1,
	const union myxfs_btree_key	*key2,
	const union myxfs_btree_key	*mask)
{
	ASSERT(!mask || mask->rmap.rm_startblock);

	/*
	 * We only support checking contiguity of the physical space component.
	 * If any callers ever need more specificity than that, they'll have to
	 * implement it here.
	 */
	ASSERT(!mask || (!mask->rmap.rm_owner && !mask->rmap.rm_offset));

	return xbtree_key_contig(be32_to_cpu(key1->rmap.rm_startblock),
				 be32_to_cpu(key2->rmap.rm_startblock));
}

const struct myxfs_btree_ops myxfs_rmapbt_ops = {
	.name			= "rmap",
	.type			= MYXFS_BTREE_TYPE_AG,
	.geom_flags		= MYXFS_BTGEO_OVERLAPPING,

	.rec_len		= sizeof(struct myxfs_rmap_rec),
	/* Overlapping btree; 2 keys per pointer. */
	.key_len		= 2 * sizeof(struct myxfs_rmap_key),
	.ptr_len		= MYXFS_BTREE_SHORT_PTR_LEN,

	.lru_refs		= MYXFS_RMAP_BTREE_REF,
	.statoff		= MYXFS_STATS_CALC_INDEX(xs_rmap_2),
	.sick_mask		= MYXFS_SICK_AG_RMAPBT,

	.dup_cursor		= myxfs_rmapbt_dup_cursor,
	.set_root		= myxfs_rmapbt_set_root,
	.alloc_block		= myxfs_rmapbt_alloc_block,
	.free_block		= myxfs_rmapbt_free_block,
	.get_minrecs		= myxfs_rmapbt_get_minrecs,
	.get_maxrecs		= myxfs_rmapbt_get_maxrecs,
	.init_key_from_rec	= myxfs_rmapbt_init_key_from_rec,
	.init_high_key_from_rec	= myxfs_rmapbt_init_high_key_from_rec,
	.init_rec_from_cur	= myxfs_rmapbt_init_rec_from_cur,
	.init_ptr_from_cur	= myxfs_rmapbt_init_ptr_from_cur,
	.key_diff		= myxfs_rmapbt_key_diff,
	.buf_ops		= &myxfs_rmapbt_buf_ops,
	.diff_two_keys		= myxfs_rmapbt_diff_two_keys,
	.keys_inorder		= myxfs_rmapbt_keys_inorder,
	.recs_inorder		= myxfs_rmapbt_recs_inorder,
	.keys_contiguous	= myxfs_rmapbt_keys_contiguous,
};

/*
 * Create a new reverse mapping btree cursor.
 *
 * For staging cursors tp and agbp are NULL.
 */
struct myxfs_btree_cur *
myxfs_rmapbt_init_cursor(
	struct myxfs_mount	*mp,
	struct myxfs_trans	*tp,
	struct myxfs_buf		*agbp,
	struct myxfs_perag	*pag)
{
	struct myxfs_btree_cur	*cur;

	cur = myxfs_btree_alloc_cursor(mp, tp, &myxfs_rmapbt_ops,
			mp->m_rmap_maxlevels, myxfs_rmapbt_cur_cache);
	cur->bc_group = myxfs_group_hold(pag_group(pag));
	cur->bc_ag.agbp = agbp;
	if (agbp) {
		struct myxfs_agf		*agf = agbp->b_addr;

		cur->bc_nlevels = be32_to_cpu(agf->agf_rmap_level);
	}
	return cur;
}

#ifdef CONFIG_XFS_BTREE_IN_MEM
static inline unsigned int
myxfs_rmapbt_mem_block_maxrecs(
	unsigned int		blocklen,
	bool			leaf)
{
	if (leaf)
		return blocklen / sizeof(struct myxfs_rmap_rec);
	return blocklen /
		(2 * sizeof(struct myxfs_rmap_key) + sizeof(__be64));
}

/*
 * Validate an in-memory rmap btree block.  Callers are allowed to generate an
 * in-memory btree even if the ondisk feature is not enabled.
 */
static myxfs_failaddr_t
myxfs_rmapbt_mem_verify(
	struct myxfs_buf		*bp)
{
	struct myxfs_btree_block	*block = MYXFS_BUF_TO_BLOCK(bp);
	myxfs_failaddr_t		fa;
	unsigned int		level;
	unsigned int		maxrecs;

	if (!myxfs_verify_magic(bp, block->bb_magic))
		return __this_address;

	fa = myxfs_btree_fsblock_v5hdr_verify(bp, MYXFS_RMAP_OWN_UNKNOWN);
	if (fa)
		return fa;

	level = be16_to_cpu(block->bb_level);
	if (level >= myxfs_rmapbt_maxlevels_ondisk())
		return __this_address;

	maxrecs = myxfs_rmapbt_mem_block_maxrecs(
			XFBNO_BLOCKSIZE - MYXFS_BTREE_LBLOCK_CRC_LEN, level == 0);
	return myxfs_btree_memblock_verify(bp, maxrecs);
}

static void
myxfs_rmapbt_mem_rw_verify(
	struct myxfs_buf	*bp)
{
	myxfs_failaddr_t	fa = myxfs_rmapbt_mem_verify(bp);

	if (fa)
		myxfs_verifier_error(bp, -EFSCORRUPTED, fa);
}

/* skip crc checks on in-memory btrees to save time */
static const struct myxfs_buf_ops myxfs_rmapbt_mem_buf_ops = {
	.name			= "myxfs_rmapbt_mem",
	.magic			= { 0, cpu_to_be32(MYXFS_RMAP_CRC_MAGIC) },
	.verify_read		= myxfs_rmapbt_mem_rw_verify,
	.verify_write		= myxfs_rmapbt_mem_rw_verify,
	.verify_struct		= myxfs_rmapbt_mem_verify,
};

const struct myxfs_btree_ops myxfs_rmapbt_mem_ops = {
	.name			= "mem_rmap",
	.type			= MYXFS_BTREE_TYPE_MEM,
	.geom_flags		= MYXFS_BTGEO_OVERLAPPING,

	.rec_len		= sizeof(struct myxfs_rmap_rec),
	/* Overlapping btree; 2 keys per pointer. */
	.key_len		= 2 * sizeof(struct myxfs_rmap_key),
	.ptr_len		= MYXFS_BTREE_LONG_PTR_LEN,

	.lru_refs		= MYXFS_RMAP_BTREE_REF,
	.statoff		= MYXFS_STATS_CALC_INDEX(xs_rmap_mem_2),

	.dup_cursor		= xfbtree_dup_cursor,
	.set_root		= xfbtree_set_root,
	.alloc_block		= xfbtree_alloc_block,
	.free_block		= xfbtree_free_block,
	.get_minrecs		= xfbtree_get_minrecs,
	.get_maxrecs		= xfbtree_get_maxrecs,
	.init_key_from_rec	= myxfs_rmapbt_init_key_from_rec,
	.init_high_key_from_rec	= myxfs_rmapbt_init_high_key_from_rec,
	.init_rec_from_cur	= myxfs_rmapbt_init_rec_from_cur,
	.init_ptr_from_cur	= xfbtree_init_ptr_from_cur,
	.key_diff		= myxfs_rmapbt_key_diff,
	.buf_ops		= &myxfs_rmapbt_mem_buf_ops,
	.diff_two_keys		= myxfs_rmapbt_diff_two_keys,
	.keys_inorder		= myxfs_rmapbt_keys_inorder,
	.recs_inorder		= myxfs_rmapbt_recs_inorder,
	.keys_contiguous	= myxfs_rmapbt_keys_contiguous,
};

/* Create a cursor for an in-memory btree. */
struct myxfs_btree_cur *
myxfs_rmapbt_mem_cursor(
	struct myxfs_perag	*pag,
	struct myxfs_trans	*tp,
	struct xfbtree		*xfbt)
{
	struct myxfs_btree_cur	*cur;

	cur = myxfs_btree_alloc_cursor(pag_mount(pag), tp, &myxfs_rmapbt_mem_ops,
			myxfs_rmapbt_maxlevels_ondisk(), myxfs_rmapbt_cur_cache);
	cur->bc_mem.xfbtree = xfbt;
	cur->bc_nlevels = xfbt->nlevels;

	cur->bc_group = myxfs_group_hold(pag_group(pag));
	return cur;
}

/* Create an in-memory rmap btree. */
int
myxfs_rmapbt_mem_init(
	struct myxfs_mount	*mp,
	struct xfbtree		*xfbt,
	struct myxfs_buftarg	*btp,
	myxfs_agnumber_t		agno)
{
	xfbt->owner = agno;
	return xfbtree_init(mp, xfbt, btp, &myxfs_rmapbt_mem_ops);
}

/* Compute the max possible height for reverse mapping btrees in memory. */
static unsigned int
myxfs_rmapbt_mem_maxlevels(void)
{
	unsigned int		minrecs[2];
	unsigned int		blocklen;

	blocklen = XFBNO_BLOCKSIZE - MYXFS_BTREE_LBLOCK_CRC_LEN;

	minrecs[0] = myxfs_rmapbt_mem_block_maxrecs(blocklen, true) / 2;
	minrecs[1] = myxfs_rmapbt_mem_block_maxrecs(blocklen, false) / 2;

	/*
	 * How tall can an in-memory rmap btree become if we filled the entire
	 * AG with rmap records?
	 */
	return myxfs_btree_compute_maxlevels(minrecs,
			MYXFS_MAX_AG_BYTES / sizeof(struct myxfs_rmap_rec));
}
#else
# define myxfs_rmapbt_mem_maxlevels()	(0)
#endif /* CONFIG_XFS_BTREE_IN_MEM */

/*
 * Install a new reverse mapping btree root.  Caller is responsible for
 * invalidating and freeing the old btree blocks.
 */
void
myxfs_rmapbt_commit_staged_btree(
	struct myxfs_btree_cur	*cur,
	struct myxfs_trans	*tp,
	struct myxfs_buf		*agbp)
{
	struct myxfs_agf		*agf = agbp->b_addr;
	struct xbtree_afakeroot	*afake = cur->bc_ag.afake;

	ASSERT(cur->bc_flags & MYXFS_BTREE_STAGING);

	agf->agf_rmap_root = cpu_to_be32(afake->af_root);
	agf->agf_rmap_level = cpu_to_be32(afake->af_levels);
	agf->agf_rmap_blocks = cpu_to_be32(afake->af_blocks);
	myxfs_alloc_log_agf(tp, agbp, MYXFS_AGF_ROOTS | MYXFS_AGF_LEVELS |
				    MYXFS_AGF_RMAP_BLOCKS);
	myxfs_btree_commit_afakeroot(cur, tp, agbp);
}

/* Calculate number of records in a reverse mapping btree block. */
static inline unsigned int
myxfs_rmapbt_block_maxrecs(
	unsigned int		blocklen,
	bool			leaf)
{
	if (leaf)
		return blocklen / sizeof(struct myxfs_rmap_rec);
	return blocklen /
		(2 * sizeof(struct myxfs_rmap_key) + sizeof(myxfs_rmap_ptr_t));
}

/*
 * Calculate number of records in an rmap btree block.
 */
unsigned int
myxfs_rmapbt_maxrecs(
	struct myxfs_mount	*mp,
	unsigned int		blocklen,
	bool			leaf)
{
	blocklen -= MYXFS_RMAP_BLOCK_LEN;
	return myxfs_rmapbt_block_maxrecs(blocklen, leaf);
}

/* Compute the max possible height for reverse mapping btrees. */
unsigned int
myxfs_rmapbt_maxlevels_ondisk(void)
{
	unsigned int		minrecs[2];
	unsigned int		blocklen;

	blocklen = MYXFS_MIN_CRC_BLOCKSIZE - MYXFS_BTREE_SBLOCK_CRC_LEN;

	minrecs[0] = myxfs_rmapbt_block_maxrecs(blocklen, true) / 2;
	minrecs[1] = myxfs_rmapbt_block_maxrecs(blocklen, false) / 2;

	/*
	 * Compute the asymptotic maxlevels for an rmapbt on any reflink fs.
	 *
	 * On a reflink filesystem, each AG block can have up to 2^32 (per the
	 * refcount record format) owners, which means that theoretically we
	 * could face up to 2^64 rmap records.  However, we're likely to run
	 * out of blocks in the AG long before that happens, which means that
	 * we must compute the max height based on what the btree will look
	 * like if it consumes almost all the blocks in the AG due to maximal
	 * sharing factor.
	 */
	return max(myxfs_btree_space_to_height(minrecs, MYXFS_MAX_CRC_AG_BLOCKS),
		   myxfs_rmapbt_mem_maxlevels());
}

/* Compute the maximum height of an rmap btree. */
void
myxfs_rmapbt_compute_maxlevels(
	struct myxfs_mount		*mp)
{
	if (!myxfs_has_rmapbt(mp)) {
		mp->m_rmap_maxlevels = 0;
		return;
	}

	if (myxfs_has_reflink(mp)) {
		/*
		 * Compute the asymptotic maxlevels for an rmap btree on a
		 * filesystem that supports reflink.
		 *
		 * On a reflink filesystem, each AG block can have up to 2^32
		 * (per the refcount record format) owners, which means that
		 * theoretically we could face up to 2^64 rmap records.
		 * However, we're likely to run out of blocks in the AG long
		 * before that happens, which means that we must compute the
		 * max height based on what the btree will look like if it
		 * consumes almost all the blocks in the AG due to maximal
		 * sharing factor.
		 */
		mp->m_rmap_maxlevels = myxfs_btree_space_to_height(mp->m_rmap_mnr,
				mp->m_sb.sb_agblocks);
	} else {
		/*
		 * If there's no block sharing, compute the maximum rmapbt
		 * height assuming one rmap record per AG block.
		 */
		mp->m_rmap_maxlevels = myxfs_btree_compute_maxlevels(
				mp->m_rmap_mnr, mp->m_sb.sb_agblocks);
	}
	ASSERT(mp->m_rmap_maxlevels <= myxfs_rmapbt_maxlevels_ondisk());
}

/* Calculate the refcount btree size for some records. */
myxfs_extlen_t
myxfs_rmapbt_calc_size(
	struct myxfs_mount	*mp,
	unsigned long long	len)
{
	return myxfs_btree_calc_size(mp->m_rmap_mnr, len);
}

/*
 * Calculate the maximum refcount btree size.
 */
myxfs_extlen_t
myxfs_rmapbt_max_size(
	struct myxfs_mount	*mp,
	myxfs_agblock_t		agblocks)
{
	/* Bail out if we're uninitialized, which can happen in mkfs. */
	if (mp->m_rmap_mxr[0] == 0)
		return 0;

	return myxfs_rmapbt_calc_size(mp, agblocks);
}

/*
 * Figure out how many blocks to reserve and how many are used by this btree.
 */
int
myxfs_rmapbt_calc_reserves(
	struct myxfs_mount	*mp,
	struct myxfs_trans	*tp,
	struct myxfs_perag	*pag,
	myxfs_extlen_t		*ask,
	myxfs_extlen_t		*used)
{
	struct myxfs_buf		*agbp;
	struct myxfs_agf		*agf;
	myxfs_agblock_t		agblocks;
	myxfs_extlen_t		tree_len;
	int			error;

	if (!myxfs_has_rmapbt(mp))
		return 0;

	error = myxfs_alloc_read_agf(pag, tp, 0, &agbp);
	if (error)
		return error;

	agf = agbp->b_addr;
	agblocks = be32_to_cpu(agf->agf_length);
	tree_len = be32_to_cpu(agf->agf_rmap_blocks);
	myxfs_trans_brelse(tp, agbp);

	/*
	 * The log is permanently allocated, so the space it occupies will
	 * never be available for the kinds of things that would require btree
	 * expansion.  We therefore can pretend the space isn't there.
	 */
	if (myxfs_ag_contains_log(mp, pag_agno(pag)))
		agblocks -= mp->m_sb.sb_logblocks;

	/* Reserve 1% of the AG or enough for 1 block per record. */
	*ask += max(agblocks / 100, myxfs_rmapbt_max_size(mp, agblocks));
	*used += tree_len;

	return error;
}

int __init
myxfs_rmapbt_init_cur_cache(void)
{
	myxfs_rmapbt_cur_cache = kmem_cache_create("myxfs_rmapbt_cur",
			myxfs_btree_cur_sizeof(myxfs_rmapbt_maxlevels_ondisk()),
			0, 0, NULL);

	if (!myxfs_rmapbt_cur_cache)
		return -ENOMEM;
	return 0;
}

void
myxfs_rmapbt_destroy_cur_cache(void)
{
	kmem_cache_destroy(myxfs_rmapbt_cur_cache);
	myxfs_rmapbt_cur_cache = NULL;
}
