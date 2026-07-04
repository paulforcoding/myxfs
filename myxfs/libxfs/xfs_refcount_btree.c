// SPDX-License-Identifier: GPL-2.0+
/*
 * Copyright (C) 2016 Oracle.  All Rights Reserved.
 * Author: Darrick J. Wong <darrick.wong@oracle.com>
 */
#include "xfs.h"
#include "xfs_fs.h"
#include "xfs_shared.h"
#include "xfs_format.h"
#include "xfs_log_format.h"
#include "xfs_trans_resv.h"
#include "xfs_mount.h"
#include "xfs_btree.h"
#include "xfs_btree_staging.h"
#include "xfs_refcount_btree.h"
#include "xfs_refcount.h"
#include "xfs_alloc.h"
#include "xfs_error.h"
#include "xfs_health.h"
#include "xfs_trace.h"
#include "xfs_trans.h"
#include "xfs_bit.h"
#include "xfs_rmap.h"
#include "xfs_ag.h"

static struct kmem_cache	*myxfs_refcountbt_cur_cache;

static struct myxfs_btree_cur *
myxfs_refcountbt_dup_cursor(
	struct myxfs_btree_cur	*cur)
{
	return myxfs_refcountbt_init_cursor(cur->bc_mp, cur->bc_tp,
			cur->bc_ag.agbp, to_perag(cur->bc_group));
}

STATIC void
myxfs_refcountbt_set_root(
	struct myxfs_btree_cur		*cur,
	const union myxfs_btree_ptr	*ptr,
	int				inc)
{
	struct myxfs_buf		*agbp = cur->bc_ag.agbp;
	struct myxfs_agf		*agf = agbp->b_addr;
	struct myxfs_perag	*pag = agbp->b_pag;

	ASSERT(ptr->s != 0);

	agf->agf_refcount_root = ptr->s;
	be32_add_cpu(&agf->agf_refcount_level, inc);
	pag->pagf_refcount_level += inc;

	myxfs_alloc_log_agf(cur->bc_tp, agbp,
			MYXFS_AGF_REFCOUNT_ROOT | MYXFS_AGF_REFCOUNT_LEVEL);
}

STATIC int
myxfs_refcountbt_alloc_block(
	struct myxfs_btree_cur		*cur,
	const union myxfs_btree_ptr	*start,
	union myxfs_btree_ptr		*new,
	int				*stat)
{
	struct myxfs_buf		*agbp = cur->bc_ag.agbp;
	struct myxfs_agf		*agf = agbp->b_addr;
	struct myxfs_alloc_arg	args;		/* block allocation args */
	int			error;		/* error return value */

	memset(&args, 0, sizeof(args));
	args.tp = cur->bc_tp;
	args.mp = cur->bc_mp;
	args.pag = to_perag(cur->bc_group);
	args.oinfo = MYXFS_RMAP_OINFO_REFC;
	args.minlen = args.maxlen = args.prod = 1;
	args.resv = MYXFS_AG_RESV_METADATA;

	error = myxfs_alloc_vextent_near_bno(&args,
			myxfs_agbno_to_fsb(args.pag, myxfs_refc_block(args.mp)));
	if (error)
		goto out_error;
	if (args.fsbno == NULLFSBLOCK) {
		*stat = 0;
		return 0;
	}
	ASSERT(args.agno == cur->bc_group->xg_gno);
	ASSERT(args.len == 1);

	new->s = cpu_to_be32(args.agbno);
	be32_add_cpu(&agf->agf_refcount_blocks, 1);
	myxfs_alloc_log_agf(cur->bc_tp, agbp, MYXFS_AGF_REFCOUNT_BLOCKS);

	*stat = 1;
	return 0;

out_error:
	return error;
}

STATIC int
myxfs_refcountbt_free_block(
	struct myxfs_btree_cur	*cur,
	struct myxfs_buf		*bp)
{
	struct myxfs_mount	*mp = cur->bc_mp;
	struct myxfs_buf		*agbp = cur->bc_ag.agbp;
	struct myxfs_agf		*agf = agbp->b_addr;
	myxfs_fsblock_t		fsbno = MYXFS_DADDR_TO_FSB(mp, myxfs_buf_daddr(bp));

	be32_add_cpu(&agf->agf_refcount_blocks, -1);
	myxfs_alloc_log_agf(cur->bc_tp, agbp, MYXFS_AGF_REFCOUNT_BLOCKS);
	return myxfs_free_extent_later(cur->bc_tp, fsbno, 1,
			&MYXFS_RMAP_OINFO_REFC, MYXFS_AG_RESV_METADATA, 0);
}

STATIC int
myxfs_refcountbt_get_minrecs(
	struct myxfs_btree_cur	*cur,
	int			level)
{
	return cur->bc_mp->m_refc_mnr[level != 0];
}

STATIC int
myxfs_refcountbt_get_maxrecs(
	struct myxfs_btree_cur	*cur,
	int			level)
{
	return cur->bc_mp->m_refc_mxr[level != 0];
}

STATIC void
myxfs_refcountbt_init_key_from_rec(
	union myxfs_btree_key		*key,
	const union myxfs_btree_rec	*rec)
{
	key->refc.rc_startblock = rec->refc.rc_startblock;
}

STATIC void
myxfs_refcountbt_init_high_key_from_rec(
	union myxfs_btree_key		*key,
	const union myxfs_btree_rec	*rec)
{
	__u32				x;

	x = be32_to_cpu(rec->refc.rc_startblock);
	x += be32_to_cpu(rec->refc.rc_blockcount) - 1;
	key->refc.rc_startblock = cpu_to_be32(x);
}

STATIC void
myxfs_refcountbt_init_rec_from_cur(
	struct myxfs_btree_cur	*cur,
	union myxfs_btree_rec	*rec)
{
	const struct myxfs_refcount_irec *irec = &cur->bc_rec.rc;
	uint32_t		start;

	start = myxfs_refcount_encode_startblock(irec->rc_startblock,
			irec->rc_domain);
	rec->refc.rc_startblock = cpu_to_be32(start);
	rec->refc.rc_blockcount = cpu_to_be32(cur->bc_rec.rc.rc_blockcount);
	rec->refc.rc_refcount = cpu_to_be32(cur->bc_rec.rc.rc_refcount);
}

STATIC void
myxfs_refcountbt_init_ptr_from_cur(
	struct myxfs_btree_cur	*cur,
	union myxfs_btree_ptr	*ptr)
{
	struct myxfs_agf		*agf = cur->bc_ag.agbp->b_addr;

	ASSERT(cur->bc_group->xg_gno == be32_to_cpu(agf->agf_seqno));

	ptr->s = agf->agf_refcount_root;
}

STATIC int64_t
myxfs_refcountbt_key_diff(
	struct myxfs_btree_cur		*cur,
	const union myxfs_btree_key	*key)
{
	const struct myxfs_refcount_key	*kp = &key->refc;
	const struct myxfs_refcount_irec	*irec = &cur->bc_rec.rc;
	uint32_t			start;

	start = myxfs_refcount_encode_startblock(irec->rc_startblock,
			irec->rc_domain);
	return (int64_t)be32_to_cpu(kp->rc_startblock) - start;
}

STATIC int64_t
myxfs_refcountbt_diff_two_keys(
	struct myxfs_btree_cur		*cur,
	const union myxfs_btree_key	*k1,
	const union myxfs_btree_key	*k2,
	const union myxfs_btree_key	*mask)
{
	ASSERT(!mask || mask->refc.rc_startblock);

	return (int64_t)be32_to_cpu(k1->refc.rc_startblock) -
			be32_to_cpu(k2->refc.rc_startblock);
}

STATIC myxfs_failaddr_t
myxfs_refcountbt_verify(
	struct myxfs_buf		*bp)
{
	struct myxfs_mount	*mp = bp->b_mount;
	struct myxfs_btree_block	*block = MYXFS_BUF_TO_BLOCK(bp);
	struct myxfs_perag	*pag = bp->b_pag;
	myxfs_failaddr_t		fa;
	unsigned int		level;

	if (!myxfs_verify_magic(bp, block->bb_magic))
		return __this_address;

	if (!myxfs_has_reflink(mp))
		return __this_address;
	fa = myxfs_btree_agblock_v5hdr_verify(bp);
	if (fa)
		return fa;

	level = be16_to_cpu(block->bb_level);
	if (pag && myxfs_perag_initialised_agf(pag)) {
		unsigned int	maxlevel = pag->pagf_refcount_level;

#ifdef CONFIG_XFS_ONLINE_REPAIR
		/*
		 * Online repair could be rewriting the refcount btree, so
		 * we'll validate against the larger of either tree while this
		 * is going on.
		 */
		maxlevel = max_t(unsigned int, maxlevel,
				pag->pagf_repair_refcount_level);
#endif
		if (level >= maxlevel)
			return __this_address;
	} else if (level >= mp->m_refc_maxlevels)
		return __this_address;

	return myxfs_btree_agblock_verify(bp, mp->m_refc_mxr[level != 0]);
}

STATIC void
myxfs_refcountbt_read_verify(
	struct myxfs_buf	*bp)
{
	myxfs_failaddr_t	fa;

	if (!myxfs_btree_agblock_verify_crc(bp))
		myxfs_verifier_error(bp, -EFSBADCRC, __this_address);
	else {
		fa = myxfs_refcountbt_verify(bp);
		if (fa)
			myxfs_verifier_error(bp, -EFSCORRUPTED, fa);
	}

	if (bp->b_error)
		trace_myxfs_btree_corrupt(bp, _RET_IP_);
}

STATIC void
myxfs_refcountbt_write_verify(
	struct myxfs_buf	*bp)
{
	myxfs_failaddr_t	fa;

	fa = myxfs_refcountbt_verify(bp);
	if (fa) {
		trace_myxfs_btree_corrupt(bp, _RET_IP_);
		myxfs_verifier_error(bp, -EFSCORRUPTED, fa);
		return;
	}
	myxfs_btree_agblock_calc_crc(bp);

}

const struct myxfs_buf_ops myxfs_refcountbt_buf_ops = {
	.name			= "myxfs_refcountbt",
	.magic			= { 0, cpu_to_be32(MYXFS_REFC_CRC_MAGIC) },
	.verify_read		= myxfs_refcountbt_read_verify,
	.verify_write		= myxfs_refcountbt_write_verify,
	.verify_struct		= myxfs_refcountbt_verify,
};

STATIC int
myxfs_refcountbt_keys_inorder(
	struct myxfs_btree_cur		*cur,
	const union myxfs_btree_key	*k1,
	const union myxfs_btree_key	*k2)
{
	return be32_to_cpu(k1->refc.rc_startblock) <
	       be32_to_cpu(k2->refc.rc_startblock);
}

STATIC int
myxfs_refcountbt_recs_inorder(
	struct myxfs_btree_cur		*cur,
	const union myxfs_btree_rec	*r1,
	const union myxfs_btree_rec	*r2)
{
	return  be32_to_cpu(r1->refc.rc_startblock) +
		be32_to_cpu(r1->refc.rc_blockcount) <=
		be32_to_cpu(r2->refc.rc_startblock);
}

STATIC enum xbtree_key_contig
myxfs_refcountbt_keys_contiguous(
	struct myxfs_btree_cur		*cur,
	const union myxfs_btree_key	*key1,
	const union myxfs_btree_key	*key2,
	const union myxfs_btree_key	*mask)
{
	ASSERT(!mask || mask->refc.rc_startblock);

	return xbtree_key_contig(be32_to_cpu(key1->refc.rc_startblock),
				 be32_to_cpu(key2->refc.rc_startblock));
}

const struct myxfs_btree_ops myxfs_refcountbt_ops = {
	.name			= "refcount",
	.type			= MYXFS_BTREE_TYPE_AG,

	.rec_len		= sizeof(struct myxfs_refcount_rec),
	.key_len		= sizeof(struct myxfs_refcount_key),
	.ptr_len		= MYXFS_BTREE_SHORT_PTR_LEN,

	.lru_refs		= MYXFS_REFC_BTREE_REF,
	.statoff		= MYXFS_STATS_CALC_INDEX(xs_refcbt_2),
	.sick_mask		= MYXFS_SICK_AG_REFCNTBT,

	.dup_cursor		= myxfs_refcountbt_dup_cursor,
	.set_root		= myxfs_refcountbt_set_root,
	.alloc_block		= myxfs_refcountbt_alloc_block,
	.free_block		= myxfs_refcountbt_free_block,
	.get_minrecs		= myxfs_refcountbt_get_minrecs,
	.get_maxrecs		= myxfs_refcountbt_get_maxrecs,
	.init_key_from_rec	= myxfs_refcountbt_init_key_from_rec,
	.init_high_key_from_rec	= myxfs_refcountbt_init_high_key_from_rec,
	.init_rec_from_cur	= myxfs_refcountbt_init_rec_from_cur,
	.init_ptr_from_cur	= myxfs_refcountbt_init_ptr_from_cur,
	.key_diff		= myxfs_refcountbt_key_diff,
	.buf_ops		= &myxfs_refcountbt_buf_ops,
	.diff_two_keys		= myxfs_refcountbt_diff_two_keys,
	.keys_inorder		= myxfs_refcountbt_keys_inorder,
	.recs_inorder		= myxfs_refcountbt_recs_inorder,
	.keys_contiguous	= myxfs_refcountbt_keys_contiguous,
};

/*
 * Create a new refcount btree cursor.
 *
 * For staging cursors tp and agbp are NULL.
 */
struct myxfs_btree_cur *
myxfs_refcountbt_init_cursor(
	struct myxfs_mount	*mp,
	struct myxfs_trans	*tp,
	struct myxfs_buf		*agbp,
	struct myxfs_perag	*pag)
{
	struct myxfs_btree_cur	*cur;

	ASSERT(pag_agno(pag) < mp->m_sb.sb_agcount);

	cur = myxfs_btree_alloc_cursor(mp, tp, &myxfs_refcountbt_ops,
			mp->m_refc_maxlevels, myxfs_refcountbt_cur_cache);
	cur->bc_group = myxfs_group_hold(pag_group(pag));
	cur->bc_refc.nr_ops = 0;
	cur->bc_refc.shape_changes = 0;
	cur->bc_ag.agbp = agbp;
	if (agbp) {
		struct myxfs_agf		*agf = agbp->b_addr;

		cur->bc_nlevels = be32_to_cpu(agf->agf_refcount_level);
	}
	return cur;
}

/*
 * Swap in the new btree root.  Once we pass this point the newly rebuilt btree
 * is in place and we have to kill off all the old btree blocks.
 */
void
myxfs_refcountbt_commit_staged_btree(
	struct myxfs_btree_cur	*cur,
	struct myxfs_trans	*tp,
	struct myxfs_buf		*agbp)
{
	struct myxfs_agf		*agf = agbp->b_addr;
	struct xbtree_afakeroot	*afake = cur->bc_ag.afake;

	ASSERT(cur->bc_flags & MYXFS_BTREE_STAGING);

	agf->agf_refcount_root = cpu_to_be32(afake->af_root);
	agf->agf_refcount_level = cpu_to_be32(afake->af_levels);
	agf->agf_refcount_blocks = cpu_to_be32(afake->af_blocks);
	myxfs_alloc_log_agf(tp, agbp, MYXFS_AGF_REFCOUNT_BLOCKS |
				    MYXFS_AGF_REFCOUNT_ROOT |
				    MYXFS_AGF_REFCOUNT_LEVEL);
	myxfs_btree_commit_afakeroot(cur, tp, agbp);
}

/* Calculate number of records in a refcount btree block. */
static inline unsigned int
myxfs_refcountbt_block_maxrecs(
	unsigned int		blocklen,
	bool			leaf)
{
	if (leaf)
		return blocklen / sizeof(struct myxfs_refcount_rec);
	return blocklen / (sizeof(struct myxfs_refcount_key) +
			   sizeof(myxfs_refcount_ptr_t));
}

/*
 * Calculate the number of records in a refcount btree block.
 */
unsigned int
myxfs_refcountbt_maxrecs(
	struct myxfs_mount	*mp,
	unsigned int		blocklen,
	bool			leaf)
{
	blocklen -= MYXFS_REFCOUNT_BLOCK_LEN;
	return myxfs_refcountbt_block_maxrecs(blocklen, leaf);
}

/* Compute the max possible height of the maximally sized refcount btree. */
unsigned int
myxfs_refcountbt_maxlevels_ondisk(void)
{
	unsigned int		minrecs[2];
	unsigned int		blocklen;

	blocklen = MYXFS_MIN_CRC_BLOCKSIZE - MYXFS_BTREE_SBLOCK_CRC_LEN;

	minrecs[0] = myxfs_refcountbt_block_maxrecs(blocklen, true) / 2;
	minrecs[1] = myxfs_refcountbt_block_maxrecs(blocklen, false) / 2;

	return myxfs_btree_compute_maxlevels(minrecs, MYXFS_MAX_CRC_AG_BLOCKS);
}

/* Compute the maximum height of a refcount btree. */
void
myxfs_refcountbt_compute_maxlevels(
	struct myxfs_mount		*mp)
{
	if (!myxfs_has_reflink(mp)) {
		mp->m_refc_maxlevels = 0;
		return;
	}

	mp->m_refc_maxlevels = myxfs_btree_compute_maxlevels(
			mp->m_refc_mnr, mp->m_sb.sb_agblocks);
	ASSERT(mp->m_refc_maxlevels <= myxfs_refcountbt_maxlevels_ondisk());
}

/* Calculate the refcount btree size for some records. */
myxfs_extlen_t
myxfs_refcountbt_calc_size(
	struct myxfs_mount	*mp,
	unsigned long long	len)
{
	return myxfs_btree_calc_size(mp->m_refc_mnr, len);
}

/*
 * Calculate the maximum refcount btree size.
 */
myxfs_extlen_t
myxfs_refcountbt_max_size(
	struct myxfs_mount	*mp,
	myxfs_agblock_t		agblocks)
{
	/* Bail out if we're uninitialized, which can happen in mkfs. */
	if (mp->m_refc_mxr[0] == 0)
		return 0;

	return myxfs_refcountbt_calc_size(mp, agblocks);
}

/*
 * Figure out how many blocks to reserve and how many are used by this btree.
 */
int
myxfs_refcountbt_calc_reserves(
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

	if (!myxfs_has_reflink(mp))
		return 0;

	error = myxfs_alloc_read_agf(pag, tp, 0, &agbp);
	if (error)
		return error;

	agf = agbp->b_addr;
	agblocks = be32_to_cpu(agf->agf_length);
	tree_len = be32_to_cpu(agf->agf_refcount_blocks);
	myxfs_trans_brelse(tp, agbp);

	/*
	 * The log is permanently allocated, so the space it occupies will
	 * never be available for the kinds of things that would require btree
	 * expansion.  We therefore can pretend the space isn't there.
	 */
	if (myxfs_ag_contains_log(mp, pag_agno(pag)))
		agblocks -= mp->m_sb.sb_logblocks;

	*ask += myxfs_refcountbt_max_size(mp, agblocks);
	*used += tree_len;

	return error;
}

int __init
myxfs_refcountbt_init_cur_cache(void)
{
	myxfs_refcountbt_cur_cache = kmem_cache_create("myxfs_refcbt_cur",
			myxfs_btree_cur_sizeof(myxfs_refcountbt_maxlevels_ondisk()),
			0, 0, NULL);

	if (!myxfs_refcountbt_cur_cache)
		return -ENOMEM;
	return 0;
}

void
myxfs_refcountbt_destroy_cur_cache(void)
{
	kmem_cache_destroy(myxfs_refcountbt_cur_cache);
	myxfs_refcountbt_cur_cache = NULL;
}
