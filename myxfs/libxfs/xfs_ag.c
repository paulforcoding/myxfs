/* SPDX-License-Identifier: GPL-2.0 */
/*
 * Copyright (c) 2000-2005 Silicon Graphics, Inc.
 * Copyright (c) 2018 Red Hat, Inc.
 * All rights reserved.
 */

#include "xfs.h"
#include "xfs_fs.h"
#include "xfs_shared.h"
#include "xfs_format.h"
#include "xfs_trans_resv.h"
#include "xfs_bit.h"
#include "xfs_sb.h"
#include "xfs_mount.h"
#include "xfs_btree.h"
#include "xfs_alloc_btree.h"
#include "xfs_rmap_btree.h"
#include "xfs_alloc.h"
#include "xfs_ialloc.h"
#include "xfs_rmap.h"
#include "xfs_ag.h"
#include "xfs_ag_resv.h"
#include "xfs_health.h"
#include "xfs_error.h"
#include "xfs_bmap.h"
#include "xfs_defer.h"
#include "xfs_log_format.h"
#include "xfs_trans.h"
#include "xfs_trace.h"
#include "xfs_inode.h"
#include "xfs_icache.h"
#include "xfs_group.h"

/*
 * myxfs_initialize_perag_data
 *
 * Read in each per-ag structure so we can count up the number of
 * allocated inodes, free inodes and used filesystem blocks as this
 * information is no longer persistent in the superblock. Once we have
 * this information, write it into the in-core superblock structure.
 */
int
myxfs_initialize_perag_data(
	struct myxfs_mount	*mp,
	myxfs_agnumber_t		agcount)
{
	myxfs_agnumber_t		index;
	struct myxfs_perag	*pag;
	struct myxfs_sb		*sbp = &mp->m_sb;
	uint64_t		ifree = 0;
	uint64_t		ialloc = 0;
	uint64_t		bfree = 0;
	uint64_t		bfreelst = 0;
	uint64_t		btree = 0;
	uint64_t		fdblocks;
	int			error = 0;

	for (index = 0; index < agcount; index++) {
		/*
		 * Read the AGF and AGI buffers to populate the per-ag
		 * structures for us.
		 */
		pag = myxfs_perag_get(mp, index);
		error = myxfs_alloc_read_agf(pag, NULL, 0, NULL);
		if (!error)
			error = myxfs_ialloc_read_agi(pag, NULL, 0, NULL);
		if (error) {
			myxfs_perag_put(pag);
			return error;
		}

		ifree += pag->pagi_freecount;
		ialloc += pag->pagi_count;
		bfree += pag->pagf_freeblks;
		bfreelst += pag->pagf_flcount;
		btree += pag->pagf_btreeblks;
		myxfs_perag_put(pag);
	}
	fdblocks = bfree + bfreelst + btree;

	/*
	 * If the new summary counts are obviously incorrect, fail the
	 * mount operation because that implies the AGFs are also corrupt.
	 * Clear FS_COUNTERS so that we don't unmount with a dirty log, which
	 * will prevent myxfs_repair from fixing anything.
	 */
	if (fdblocks > sbp->sb_dblocks || ifree > ialloc) {
		myxfs_alert(mp, "AGF corruption. Please run myxfs_repair.");
		myxfs_fs_mark_sick(mp, MYXFS_SICK_FS_COUNTERS);
		error = -EFSCORRUPTED;
		goto out;
	}

	/* Overwrite incore superblock counters with just-read data */
	spin_lock(&mp->m_sb_lock);
	sbp->sb_ifree = ifree;
	sbp->sb_icount = ialloc;
	sbp->sb_fdblocks = fdblocks;
	spin_unlock(&mp->m_sb_lock);

	myxfs_reinit_percpu_counters(mp);
out:
	myxfs_fs_mark_healthy(mp, MYXFS_SICK_FS_COUNTERS);
	return error;
}

static void
myxfs_perag_uninit(
	struct myxfs_group	*xg)
{
#ifdef __KERNEL__
	struct myxfs_perag	*pag = to_perag(xg);

	cancel_delayed_work_sync(&pag->pag_blockgc_work);
	myxfs_buf_cache_destroy(&pag->pag_bcache);
#endif
}

/*
 * Free up the per-ag resources  within the specified AG range.
 */
void
myxfs_free_perag_range(
	struct myxfs_mount	*mp,
	myxfs_agnumber_t		first_agno,
	myxfs_agnumber_t		end_agno)

{
	myxfs_agnumber_t		agno;

	for (agno = first_agno; agno < end_agno; agno++)
		myxfs_group_free(mp, agno, XG_TYPE_AG, myxfs_perag_uninit);
}

/* Find the size of the AG, in blocks. */
static myxfs_agblock_t
__myxfs_ag_block_count(
	struct myxfs_mount	*mp,
	myxfs_agnumber_t		agno,
	myxfs_agnumber_t		agcount,
	myxfs_rfsblock_t		dblocks)
{
	ASSERT(agno < agcount);

	if (agno < agcount - 1)
		return mp->m_sb.sb_agblocks;
	return dblocks - (agno * mp->m_sb.sb_agblocks);
}

myxfs_agblock_t
myxfs_ag_block_count(
	struct myxfs_mount	*mp,
	myxfs_agnumber_t		agno)
{
	return __myxfs_ag_block_count(mp, agno, mp->m_sb.sb_agcount,
			mp->m_sb.sb_dblocks);
}

/* Calculate the first and last possible inode number in an AG. */
static void
__myxfs_agino_range(
	struct myxfs_mount	*mp,
	myxfs_agblock_t		eoag,
	myxfs_agino_t		*first,
	myxfs_agino_t		*last)
{
	myxfs_agblock_t		bno;

	/*
	 * Calculate the first inode, which will be in the first
	 * cluster-aligned block after the AGFL.
	 */
	bno = round_up(MYXFS_AGFL_BLOCK(mp) + 1, M_IGEO(mp)->cluster_align);
	*first = MYXFS_AGB_TO_AGINO(mp, bno);

	/*
	 * Calculate the last inode, which will be at the end of the
	 * last (aligned) cluster that can be allocated in the AG.
	 */
	bno = round_down(eoag, M_IGEO(mp)->cluster_align);
	*last = MYXFS_AGB_TO_AGINO(mp, bno) - 1;
}

void
myxfs_agino_range(
	struct myxfs_mount	*mp,
	myxfs_agnumber_t		agno,
	myxfs_agino_t		*first,
	myxfs_agino_t		*last)
{
	return __myxfs_agino_range(mp, myxfs_ag_block_count(mp, agno), first, last);
}

/*
 * Update the perag of the previous tail AG if it has been changed during
 * recovery (i.e. recovery of a growfs).
 */
int
myxfs_update_last_ag_size(
	struct myxfs_mount	*mp,
	myxfs_agnumber_t		prev_agcount)
{
	struct myxfs_perag	*pag = myxfs_perag_grab(mp, prev_agcount - 1);

	if (!pag)
		return -EFSCORRUPTED;
	pag_group(pag)->xg_block_count = __myxfs_ag_block_count(mp,
			prev_agcount - 1, mp->m_sb.sb_agcount,
			mp->m_sb.sb_dblocks);
	__myxfs_agino_range(mp, pag_group(pag)->xg_block_count, &pag->agino_min,
			&pag->agino_max);
	myxfs_perag_rele(pag);
	return 0;
}

static int
myxfs_perag_alloc(
	struct myxfs_mount	*mp,
	myxfs_agnumber_t		index,
	myxfs_agnumber_t		agcount,
	myxfs_rfsblock_t		dblocks)
{
	struct myxfs_perag	*pag;
	int			error;

	pag = kzalloc(sizeof(*pag), GFP_KERNEL);
	if (!pag)
		return -ENOMEM;

#ifdef __KERNEL__
	/* Place kernel structure only init below this point. */
	spin_lock_init(&pag->pag_ici_lock);
	INIT_DELAYED_WORK(&pag->pag_blockgc_work, myxfs_blockgc_worker);
	INIT_RADIX_TREE(&pag->pag_ici_root, GFP_ATOMIC);
#endif /* __KERNEL__ */

	error = myxfs_buf_cache_init(&pag->pag_bcache);
	if (error)
		goto out_free_perag;

	/*
	 * Pre-calculated geometry
	 */
	pag_group(pag)->xg_block_count = __myxfs_ag_block_count(mp, index, agcount,
				dblocks);
	pag_group(pag)->xg_min_gbno = MYXFS_AGFL_BLOCK(mp) + 1;
	__myxfs_agino_range(mp, pag_group(pag)->xg_block_count, &pag->agino_min,
			&pag->agino_max);

	error = myxfs_group_insert(mp, pag_group(pag), index, XG_TYPE_AG);
	if (error)
		goto out_buf_cache_destroy;

	return 0;

out_buf_cache_destroy:
	myxfs_buf_cache_destroy(&pag->pag_bcache);
out_free_perag:
	kfree(pag);
	return error;
}

int
myxfs_initialize_perag(
	struct myxfs_mount	*mp,
	myxfs_agnumber_t		orig_agcount,
	myxfs_agnumber_t		new_agcount,
	myxfs_rfsblock_t		dblocks,
	myxfs_agnumber_t		*maxagi)
{
	myxfs_agnumber_t		index;
	int			error;

	if (orig_agcount >= new_agcount)
		return 0;

	for (index = orig_agcount; index < new_agcount; index++) {
		error = myxfs_perag_alloc(mp, index, new_agcount, dblocks);
		if (error)
			goto out_unwind_new_pags;
	}

	*maxagi = myxfs_set_inode_alloc(mp, new_agcount);
	mp->m_ag_prealloc_blocks = myxfs_prealloc_blocks(mp);
	return 0;

out_unwind_new_pags:
	myxfs_free_perag_range(mp, orig_agcount, index);
	return error;
}

static int
myxfs_get_aghdr_buf(
	struct myxfs_mount	*mp,
	myxfs_daddr_t		blkno,
	size_t			numblks,
	struct myxfs_buf		**bpp,
	const struct myxfs_buf_ops *ops)
{
	struct myxfs_buf		*bp;
	int			error;

	error = myxfs_buf_get_uncached(mp->m_ddev_targp, numblks, 0, &bp);
	if (error)
		return error;

	bp->b_maps[0].bm_bn = blkno;
	bp->b_ops = ops;

	*bpp = bp;
	return 0;
}

/*
 * Generic btree root block init function
 */
static void
myxfs_btroot_init(
	struct myxfs_mount	*mp,
	struct myxfs_buf		*bp,
	struct aghdr_init_data	*id)
{
	myxfs_btree_init_buf(mp, bp, id->bc_ops, 0, 0, id->agno);
}

/* Finish initializing a free space btree. */
static void
myxfs_freesp_init_recs(
	struct myxfs_mount	*mp,
	struct myxfs_buf		*bp,
	struct aghdr_init_data	*id)
{
	struct myxfs_alloc_rec	*arec;
	struct myxfs_btree_block	*block = MYXFS_BUF_TO_BLOCK(bp);

	arec = MYXFS_ALLOC_REC_ADDR(mp, MYXFS_BUF_TO_BLOCK(bp), 1);
	arec->ar_startblock = cpu_to_be32(mp->m_ag_prealloc_blocks);

	if (myxfs_ag_contains_log(mp, id->agno)) {
		struct myxfs_alloc_rec	*nrec;
		myxfs_agblock_t		start = MYXFS_FSB_TO_AGBNO(mp,
							mp->m_sb.sb_logstart);

		ASSERT(start >= mp->m_ag_prealloc_blocks);
		if (start != mp->m_ag_prealloc_blocks) {
			/*
			 * Modify first record to pad stripe align of log and
			 * bump the record count.
			 */
			arec->ar_blockcount = cpu_to_be32(start -
						mp->m_ag_prealloc_blocks);
			be16_add_cpu(&block->bb_numrecs, 1);
			nrec = arec + 1;

			/*
			 * Insert second record at start of internal log
			 * which then gets trimmed.
			 */
			nrec->ar_startblock = cpu_to_be32(
					be32_to_cpu(arec->ar_startblock) +
					be32_to_cpu(arec->ar_blockcount));
			arec = nrec;
		}
		/*
		 * Change record start to after the internal log
		 */
		be32_add_cpu(&arec->ar_startblock, mp->m_sb.sb_logblocks);
	}

	/*
	 * Calculate the block count of this record; if it is nonzero,
	 * increment the record count.
	 */
	arec->ar_blockcount = cpu_to_be32(id->agsize -
					  be32_to_cpu(arec->ar_startblock));
	if (arec->ar_blockcount)
		be16_add_cpu(&block->bb_numrecs, 1);
}

/*
 * bnobt/cntbt btree root block init functions
 */
static void
myxfs_bnoroot_init(
	struct myxfs_mount	*mp,
	struct myxfs_buf		*bp,
	struct aghdr_init_data	*id)
{
	myxfs_btree_init_buf(mp, bp, id->bc_ops, 0, 0, id->agno);
	myxfs_freesp_init_recs(mp, bp, id);
}

/*
 * Reverse map root block init
 */
static void
myxfs_rmaproot_init(
	struct myxfs_mount	*mp,
	struct myxfs_buf		*bp,
	struct aghdr_init_data	*id)
{
	struct myxfs_btree_block	*block = MYXFS_BUF_TO_BLOCK(bp);
	struct myxfs_rmap_rec	*rrec;

	myxfs_btree_init_buf(mp, bp, id->bc_ops, 0, 4, id->agno);

	/*
	 * mark the AG header regions as static metadata The BNO
	 * btree block is the first block after the headers, so
	 * it's location defines the size of region the static
	 * metadata consumes.
	 *
	 * Note: unlike mkfs, we never have to account for log
	 * space when growing the data regions
	 */
	rrec = MYXFS_RMAP_REC_ADDR(block, 1);
	rrec->rm_startblock = 0;
	rrec->rm_blockcount = cpu_to_be32(MYXFS_BNO_BLOCK(mp));
	rrec->rm_owner = cpu_to_be64(MYXFS_RMAP_OWN_FS);
	rrec->rm_offset = 0;

	/* account freespace btree root blocks */
	rrec = MYXFS_RMAP_REC_ADDR(block, 2);
	rrec->rm_startblock = cpu_to_be32(MYXFS_BNO_BLOCK(mp));
	rrec->rm_blockcount = cpu_to_be32(2);
	rrec->rm_owner = cpu_to_be64(MYXFS_RMAP_OWN_AG);
	rrec->rm_offset = 0;

	/* account inode btree root blocks */
	rrec = MYXFS_RMAP_REC_ADDR(block, 3);
	rrec->rm_startblock = cpu_to_be32(MYXFS_IBT_BLOCK(mp));
	rrec->rm_blockcount = cpu_to_be32(MYXFS_RMAP_BLOCK(mp) -
					  MYXFS_IBT_BLOCK(mp));
	rrec->rm_owner = cpu_to_be64(MYXFS_RMAP_OWN_INOBT);
	rrec->rm_offset = 0;

	/* account for rmap btree root */
	rrec = MYXFS_RMAP_REC_ADDR(block, 4);
	rrec->rm_startblock = cpu_to_be32(MYXFS_RMAP_BLOCK(mp));
	rrec->rm_blockcount = cpu_to_be32(1);
	rrec->rm_owner = cpu_to_be64(MYXFS_RMAP_OWN_AG);
	rrec->rm_offset = 0;

	/* account for refc btree root */
	if (myxfs_has_reflink(mp)) {
		rrec = MYXFS_RMAP_REC_ADDR(block, 5);
		rrec->rm_startblock = cpu_to_be32(myxfs_refc_block(mp));
		rrec->rm_blockcount = cpu_to_be32(1);
		rrec->rm_owner = cpu_to_be64(MYXFS_RMAP_OWN_REFC);
		rrec->rm_offset = 0;
		be16_add_cpu(&block->bb_numrecs, 1);
	}

	/* account for the log space */
	if (myxfs_ag_contains_log(mp, id->agno)) {
		rrec = MYXFS_RMAP_REC_ADDR(block,
				be16_to_cpu(block->bb_numrecs) + 1);
		rrec->rm_startblock = cpu_to_be32(
				MYXFS_FSB_TO_AGBNO(mp, mp->m_sb.sb_logstart));
		rrec->rm_blockcount = cpu_to_be32(mp->m_sb.sb_logblocks);
		rrec->rm_owner = cpu_to_be64(MYXFS_RMAP_OWN_LOG);
		rrec->rm_offset = 0;
		be16_add_cpu(&block->bb_numrecs, 1);
	}
}

/*
 * Initialise new secondary superblocks with the pre-grow geometry, but mark
 * them as "in progress" so we know they haven't yet been activated. This will
 * get cleared when the update with the new geometry information is done after
 * changes to the primary are committed. This isn't strictly necessary, but we
 * get it for free with the delayed buffer write lists and it means we can tell
 * if a grow operation didn't complete properly after the fact.
 */
static void
myxfs_sbblock_init(
	struct myxfs_mount	*mp,
	struct myxfs_buf		*bp,
	struct aghdr_init_data	*id)
{
	struct myxfs_dsb		*dsb = bp->b_addr;

	myxfs_sb_to_disk(dsb, &mp->m_sb);
	dsb->sb_inprogress = 1;
}

static void
myxfs_agfblock_init(
	struct myxfs_mount	*mp,
	struct myxfs_buf		*bp,
	struct aghdr_init_data	*id)
{
	struct myxfs_agf		*agf = bp->b_addr;
	myxfs_extlen_t		tmpsize;

	agf->agf_magicnum = cpu_to_be32(MYXFS_AGF_MAGIC);
	agf->agf_versionnum = cpu_to_be32(MYXFS_AGF_VERSION);
	agf->agf_seqno = cpu_to_be32(id->agno);
	agf->agf_length = cpu_to_be32(id->agsize);
	agf->agf_bno_root = cpu_to_be32(MYXFS_BNO_BLOCK(mp));
	agf->agf_cnt_root = cpu_to_be32(MYXFS_CNT_BLOCK(mp));
	agf->agf_bno_level = cpu_to_be32(1);
	agf->agf_cnt_level = cpu_to_be32(1);
	if (myxfs_has_rmapbt(mp)) {
		agf->agf_rmap_root = cpu_to_be32(MYXFS_RMAP_BLOCK(mp));
		agf->agf_rmap_level = cpu_to_be32(1);
		agf->agf_rmap_blocks = cpu_to_be32(1);
	}

	agf->agf_flfirst = cpu_to_be32(1);
	agf->agf_fllast = 0;
	agf->agf_flcount = 0;
	tmpsize = id->agsize - mp->m_ag_prealloc_blocks;
	agf->agf_freeblks = cpu_to_be32(tmpsize);
	agf->agf_longest = cpu_to_be32(tmpsize);
	if (myxfs_has_crc(mp))
		uuid_copy(&agf->agf_uuid, &mp->m_sb.sb_meta_uuid);
	if (myxfs_has_reflink(mp)) {
		agf->agf_refcount_root = cpu_to_be32(
				myxfs_refc_block(mp));
		agf->agf_refcount_level = cpu_to_be32(1);
		agf->agf_refcount_blocks = cpu_to_be32(1);
	}

	if (myxfs_ag_contains_log(mp, id->agno)) {
		int64_t	logblocks = mp->m_sb.sb_logblocks;

		be32_add_cpu(&agf->agf_freeblks, -logblocks);
		agf->agf_longest = cpu_to_be32(id->agsize -
			MYXFS_FSB_TO_AGBNO(mp, mp->m_sb.sb_logstart) - logblocks);
	}
}

static void
myxfs_agflblock_init(
	struct myxfs_mount	*mp,
	struct myxfs_buf		*bp,
	struct aghdr_init_data	*id)
{
	struct myxfs_agfl		*agfl = MYXFS_BUF_TO_AGFL(bp);
	__be32			*agfl_bno;
	int			bucket;

	if (myxfs_has_crc(mp)) {
		agfl->agfl_magicnum = cpu_to_be32(MYXFS_AGFL_MAGIC);
		agfl->agfl_seqno = cpu_to_be32(id->agno);
		uuid_copy(&agfl->agfl_uuid, &mp->m_sb.sb_meta_uuid);
	}

	agfl_bno = myxfs_buf_to_agfl_bno(bp);
	for (bucket = 0; bucket < myxfs_agfl_size(mp); bucket++)
		agfl_bno[bucket] = cpu_to_be32(NULLAGBLOCK);
}

static void
myxfs_agiblock_init(
	struct myxfs_mount	*mp,
	struct myxfs_buf		*bp,
	struct aghdr_init_data	*id)
{
	struct myxfs_agi		*agi = bp->b_addr;
	int			bucket;

	agi->agi_magicnum = cpu_to_be32(MYXFS_AGI_MAGIC);
	agi->agi_versionnum = cpu_to_be32(MYXFS_AGI_VERSION);
	agi->agi_seqno = cpu_to_be32(id->agno);
	agi->agi_length = cpu_to_be32(id->agsize);
	agi->agi_count = 0;
	agi->agi_root = cpu_to_be32(MYXFS_IBT_BLOCK(mp));
	agi->agi_level = cpu_to_be32(1);
	agi->agi_freecount = 0;
	agi->agi_newino = cpu_to_be32(NULLAGINO);
	agi->agi_dirino = cpu_to_be32(NULLAGINO);
	if (myxfs_has_crc(mp))
		uuid_copy(&agi->agi_uuid, &mp->m_sb.sb_meta_uuid);
	if (myxfs_has_finobt(mp)) {
		agi->agi_free_root = cpu_to_be32(MYXFS_FIBT_BLOCK(mp));
		agi->agi_free_level = cpu_to_be32(1);
	}
	for (bucket = 0; bucket < MYXFS_AGI_UNLINKED_BUCKETS; bucket++)
		agi->agi_unlinked[bucket] = cpu_to_be32(NULLAGINO);
	if (myxfs_has_inobtcounts(mp)) {
		agi->agi_iblocks = cpu_to_be32(1);
		if (myxfs_has_finobt(mp))
			agi->agi_fblocks = cpu_to_be32(1);
	}
}

typedef void (*aghdr_init_work_f)(struct myxfs_mount *mp, struct myxfs_buf *bp,
				  struct aghdr_init_data *id);
static int
myxfs_ag_init_hdr(
	struct myxfs_mount	*mp,
	struct aghdr_init_data	*id,
	aghdr_init_work_f	work,
	const struct myxfs_buf_ops *ops)
{
	struct myxfs_buf		*bp;
	int			error;

	error = myxfs_get_aghdr_buf(mp, id->daddr, id->numblks, &bp, ops);
	if (error)
		return error;

	(*work)(mp, bp, id);

	myxfs_buf_delwri_queue(bp, &id->buffer_list);
	myxfs_buf_relse(bp);
	return 0;
}

struct myxfs_aghdr_grow_data {
	myxfs_daddr_t		daddr;
	size_t			numblks;
	const struct myxfs_buf_ops *ops;
	aghdr_init_work_f	work;
	const struct myxfs_btree_ops *bc_ops;
	bool			need_init;
};

/*
 * Prepare new AG headers to be written to disk. We use uncached buffers here,
 * as it is assumed these new AG headers are currently beyond the currently
 * valid filesystem address space. Using cached buffers would trip over EOFS
 * corruption detection alogrithms in the buffer cache lookup routines.
 *
 * This is a non-transactional function, but the prepared buffers are added to a
 * delayed write buffer list supplied by the caller so they can submit them to
 * disk and wait on them as required.
 */
int
myxfs_ag_init_headers(
	struct myxfs_mount	*mp,
	struct aghdr_init_data	*id)

{
	struct myxfs_aghdr_grow_data aghdr_data[] = {
	{ /* SB */
		.daddr = MYXFS_AG_DADDR(mp, id->agno, MYXFS_SB_DADDR),
		.numblks = MYXFS_FSS_TO_BB(mp, 1),
		.ops = &myxfs_sb_buf_ops,
		.work = &myxfs_sbblock_init,
		.need_init = true
	},
	{ /* AGF */
		.daddr = MYXFS_AG_DADDR(mp, id->agno, MYXFS_AGF_DADDR(mp)),
		.numblks = MYXFS_FSS_TO_BB(mp, 1),
		.ops = &myxfs_agf_buf_ops,
		.work = &myxfs_agfblock_init,
		.need_init = true
	},
	{ /* AGFL */
		.daddr = MYXFS_AG_DADDR(mp, id->agno, MYXFS_AGFL_DADDR(mp)),
		.numblks = MYXFS_FSS_TO_BB(mp, 1),
		.ops = &myxfs_agfl_buf_ops,
		.work = &myxfs_agflblock_init,
		.need_init = true
	},
	{ /* AGI */
		.daddr = MYXFS_AG_DADDR(mp, id->agno, MYXFS_AGI_DADDR(mp)),
		.numblks = MYXFS_FSS_TO_BB(mp, 1),
		.ops = &myxfs_agi_buf_ops,
		.work = &myxfs_agiblock_init,
		.need_init = true
	},
	{ /* BNO root block */
		.daddr = MYXFS_AGB_TO_DADDR(mp, id->agno, MYXFS_BNO_BLOCK(mp)),
		.numblks = BTOBB(mp->m_sb.sb_blocksize),
		.ops = &myxfs_bnobt_buf_ops,
		.work = &myxfs_bnoroot_init,
		.bc_ops = &myxfs_bnobt_ops,
		.need_init = true
	},
	{ /* CNT root block */
		.daddr = MYXFS_AGB_TO_DADDR(mp, id->agno, MYXFS_CNT_BLOCK(mp)),
		.numblks = BTOBB(mp->m_sb.sb_blocksize),
		.ops = &myxfs_cntbt_buf_ops,
		.work = &myxfs_bnoroot_init,
		.bc_ops = &myxfs_cntbt_ops,
		.need_init = true
	},
	{ /* INO root block */
		.daddr = MYXFS_AGB_TO_DADDR(mp, id->agno, MYXFS_IBT_BLOCK(mp)),
		.numblks = BTOBB(mp->m_sb.sb_blocksize),
		.ops = &myxfs_inobt_buf_ops,
		.work = &myxfs_btroot_init,
		.bc_ops = &myxfs_inobt_ops,
		.need_init = true
	},
	{ /* FINO root block */
		.daddr = MYXFS_AGB_TO_DADDR(mp, id->agno, MYXFS_FIBT_BLOCK(mp)),
		.numblks = BTOBB(mp->m_sb.sb_blocksize),
		.ops = &myxfs_finobt_buf_ops,
		.work = &myxfs_btroot_init,
		.bc_ops = &myxfs_finobt_ops,
		.need_init =  myxfs_has_finobt(mp)
	},
	{ /* RMAP root block */
		.daddr = MYXFS_AGB_TO_DADDR(mp, id->agno, MYXFS_RMAP_BLOCK(mp)),
		.numblks = BTOBB(mp->m_sb.sb_blocksize),
		.ops = &myxfs_rmapbt_buf_ops,
		.work = &myxfs_rmaproot_init,
		.bc_ops = &myxfs_rmapbt_ops,
		.need_init = myxfs_has_rmapbt(mp)
	},
	{ /* REFC root block */
		.daddr = MYXFS_AGB_TO_DADDR(mp, id->agno, myxfs_refc_block(mp)),
		.numblks = BTOBB(mp->m_sb.sb_blocksize),
		.ops = &myxfs_refcountbt_buf_ops,
		.work = &myxfs_btroot_init,
		.bc_ops = &myxfs_refcountbt_ops,
		.need_init = myxfs_has_reflink(mp)
	},
	{ /* NULL terminating block */
		.daddr = MYXFS_BUF_DADDR_NULL,
	}
	};
	struct  myxfs_aghdr_grow_data *dp;
	int			error = 0;

	/* Account for AG free space in new AG */
	id->nfree += id->agsize - mp->m_ag_prealloc_blocks;
	for (dp = &aghdr_data[0]; dp->daddr != MYXFS_BUF_DADDR_NULL; dp++) {
		if (!dp->need_init)
			continue;

		id->daddr = dp->daddr;
		id->numblks = dp->numblks;
		id->bc_ops = dp->bc_ops;
		error = myxfs_ag_init_hdr(mp, id, dp->work, dp->ops);
		if (error)
			break;
	}
	return error;
}

int
myxfs_ag_shrink_space(
	struct myxfs_perag	*pag,
	struct myxfs_trans	**tpp,
	myxfs_extlen_t		delta)
{
	struct myxfs_mount	*mp = pag_mount(pag);
	struct myxfs_alloc_arg	args = {
		.tp	= *tpp,
		.mp	= mp,
		.pag	= pag,
		.minlen = delta,
		.maxlen = delta,
		.oinfo	= MYXFS_RMAP_OINFO_SKIP_UPDATE,
		.resv	= MYXFS_AG_RESV_NONE,
		.prod	= 1
	};
	struct myxfs_buf		*agibp, *agfbp;
	struct myxfs_agi		*agi;
	struct myxfs_agf		*agf;
	myxfs_agblock_t		aglen;
	int			error, err2;

	ASSERT(pag_agno(pag) == mp->m_sb.sb_agcount - 1);
	error = myxfs_ialloc_read_agi(pag, *tpp, 0, &agibp);
	if (error)
		return error;

	agi = agibp->b_addr;

	error = myxfs_alloc_read_agf(pag, *tpp, 0, &agfbp);
	if (error)
		return error;

	agf = agfbp->b_addr;
	aglen = be32_to_cpu(agi->agi_length);
	/* some extra paranoid checks before we shrink the ag */
	if (MYXFS_IS_CORRUPT(mp, agf->agf_length != agi->agi_length)) {
		myxfs_ag_mark_sick(pag, MYXFS_SICK_AG_AGF);
		return -EFSCORRUPTED;
	}
	if (delta >= aglen)
		return -EINVAL;

	/*
	 * Make sure that the last inode cluster cannot overlap with the new
	 * end of the AG, even if it's sparse.
	 */
	error = myxfs_ialloc_check_shrink(pag, *tpp, agibp, aglen - delta);
	if (error)
		return error;

	/*
	 * Disable perag reservations so it doesn't cause the allocation request
	 * to fail. We'll reestablish reservation before we return.
	 */
	myxfs_ag_resv_free(pag);

	/* internal log shouldn't also show up in the free space btrees */
	error = myxfs_alloc_vextent_exact_bno(&args,
			myxfs_agbno_to_fsb(pag, aglen - delta));
	if (!error && args.agbno == NULLAGBLOCK)
		error = -ENOSPC;

	if (error) {
		/*
		 * If extent allocation fails, need to roll the transaction to
		 * ensure that the AGFL fixup has been committed anyway.
		 *
		 * We need to hold the AGF across the roll to ensure nothing can
		 * access the AG for allocation until the shrink is fully
		 * cleaned up. And due to the resetting of the AG block
		 * reservation space needing to lock the AGI, we also have to
		 * hold that so we don't get AGI/AGF lock order inversions in
		 * the error handling path.
		 */
		myxfs_trans_bhold(*tpp, agfbp);
		myxfs_trans_bhold(*tpp, agibp);
		err2 = myxfs_trans_roll(tpp);
		if (err2)
			return err2;
		myxfs_trans_bjoin(*tpp, agfbp);
		myxfs_trans_bjoin(*tpp, agibp);
		goto resv_init_out;
	}

	/*
	 * if successfully deleted from freespace btrees, need to confirm
	 * per-AG reservation works as expected.
	 */
	be32_add_cpu(&agi->agi_length, -delta);
	be32_add_cpu(&agf->agf_length, -delta);

	err2 = myxfs_ag_resv_init(pag, *tpp);
	if (err2) {
		be32_add_cpu(&agi->agi_length, delta);
		be32_add_cpu(&agf->agf_length, delta);
		if (err2 != -ENOSPC)
			goto resv_err;

		err2 = myxfs_free_extent_later(*tpp, args.fsbno, delta, NULL,
				MYXFS_AG_RESV_NONE, MYXFS_FREE_EXTENT_SKIP_DISCARD);
		if (err2)
			goto resv_err;

		/*
		 * Roll the transaction before trying to re-init the per-ag
		 * reservation. The new transaction is clean so it will cancel
		 * without any side effects.
		 */
		error = myxfs_defer_finish(tpp);
		if (error)
			return error;

		error = -ENOSPC;
		goto resv_init_out;
	}

	/* Update perag geometry */
	pag_group(pag)->xg_block_count -= delta;
	__myxfs_agino_range(mp, pag_group(pag)->xg_block_count, &pag->agino_min,
			&pag->agino_max);

	myxfs_ialloc_log_agi(*tpp, agibp, MYXFS_AGI_LENGTH);
	myxfs_alloc_log_agf(*tpp, agfbp, MYXFS_AGF_LENGTH);
	return 0;

resv_init_out:
	err2 = myxfs_ag_resv_init(pag, *tpp);
	if (!err2)
		return error;
resv_err:
	myxfs_warn(mp, "Error %d reserving per-AG metadata reserve pool.", err2);
	myxfs_force_shutdown(mp, SHUTDOWN_CORRUPT_INCORE);
	return err2;
}

/*
 * Extent the AG indicated by the @id by the length passed in
 */
int
myxfs_ag_extend_space(
	struct myxfs_perag	*pag,
	struct myxfs_trans	*tp,
	myxfs_extlen_t		len)
{
	struct myxfs_mount	*mp = pag_mount(pag);
	struct myxfs_buf		*bp;
	struct myxfs_agi		*agi;
	struct myxfs_agf		*agf;
	int			error;

	ASSERT(pag_agno(pag) == mp->m_sb.sb_agcount - 1);

	error = myxfs_ialloc_read_agi(pag, tp, 0, &bp);
	if (error)
		return error;

	agi = bp->b_addr;
	be32_add_cpu(&agi->agi_length, len);
	myxfs_ialloc_log_agi(tp, bp, MYXFS_AGI_LENGTH);

	/*
	 * Change agf length.
	 */
	error = myxfs_alloc_read_agf(pag, tp, 0, &bp);
	if (error)
		return error;

	agf = bp->b_addr;
	be32_add_cpu(&agf->agf_length, len);
	ASSERT(agf->agf_length == agi->agi_length);
	myxfs_alloc_log_agf(tp, bp, MYXFS_AGF_LENGTH);

	/*
	 * Free the new space.
	 *
	 * MYXFS_RMAP_OINFO_SKIP_UPDATE is used here to tell the rmap btree that
	 * this doesn't actually exist in the rmap btree.
	 */
	error = myxfs_rmap_free(tp, bp, pag, be32_to_cpu(agf->agf_length) - len,
				len, &MYXFS_RMAP_OINFO_SKIP_UPDATE);
	if (error)
		return error;

	error = myxfs_free_extent(tp, pag, be32_to_cpu(agf->agf_length) - len,
			len, &MYXFS_RMAP_OINFO_SKIP_UPDATE, MYXFS_AG_RESV_NONE);
	if (error)
		return error;

	/* Update perag geometry */
	pag_group(pag)->xg_block_count = be32_to_cpu(agf->agf_length);
	__myxfs_agino_range(mp, pag_group(pag)->xg_block_count, &pag->agino_min,
			&pag->agino_max);
	return 0;
}

/* Retrieve AG geometry. */
int
myxfs_ag_get_geometry(
	struct myxfs_perag	*pag,
	struct myxfs_ag_geometry	*ageo)
{
	struct myxfs_buf		*agi_bp;
	struct myxfs_buf		*agf_bp;
	struct myxfs_agi		*agi;
	struct myxfs_agf		*agf;
	unsigned int		freeblks;
	int			error;

	/* Lock the AG headers. */
	error = myxfs_ialloc_read_agi(pag, NULL, 0, &agi_bp);
	if (error)
		return error;
	error = myxfs_alloc_read_agf(pag, NULL, 0, &agf_bp);
	if (error)
		goto out_agi;

	/* Fill out form. */
	memset(ageo, 0, sizeof(*ageo));
	ageo->ag_number = pag_agno(pag);

	agi = agi_bp->b_addr;
	ageo->ag_icount = be32_to_cpu(agi->agi_count);
	ageo->ag_ifree = be32_to_cpu(agi->agi_freecount);

	agf = agf_bp->b_addr;
	ageo->ag_length = be32_to_cpu(agf->agf_length);
	freeblks = pag->pagf_freeblks +
		   pag->pagf_flcount +
		   pag->pagf_btreeblks -
		   myxfs_ag_resv_needed(pag, MYXFS_AG_RESV_NONE);
	ageo->ag_freeblks = freeblks;
	myxfs_ag_geom_health(pag, ageo);

	/* Release resources. */
	myxfs_buf_relse(agf_bp);
out_agi:
	myxfs_buf_relse(agi_bp);
	return error;
}
