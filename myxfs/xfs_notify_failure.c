// SPDX-License-Identifier: GPL-2.0
/*
 * Copyright (c) 2022 Fujitsu.  All Rights Reserved.
 */

#include "xfs.h"
#include "xfs_shared.h"
#include "xfs_format.h"
#include "xfs_log_format.h"
#include "xfs_trans_resv.h"
#include "xfs_mount.h"
#include "xfs_alloc.h"
#include "xfs_bit.h"
#include "xfs_btree.h"
#include "xfs_inode.h"
#include "xfs_icache.h"
#include "xfs_rmap.h"
#include "xfs_rmap_btree.h"
#include "xfs_rtalloc.h"
#include "xfs_trans.h"
#include "xfs_ag.h"

#include <linux/mm.h>
#include <linux/dax.h>
#include <linux/fs.h>

struct myxfs_failure_info {
	myxfs_agblock_t		startblock;
	myxfs_extlen_t		blockcount;
	int			mf_flags;
	bool			want_shutdown;
};

static pgoff_t
myxfs_failure_pgoff(
	struct myxfs_mount		*mp,
	const struct myxfs_rmap_irec	*rec,
	const struct myxfs_failure_info	*notify)
{
	loff_t				pos = MYXFS_FSB_TO_B(mp, rec->rm_offset);

	if (notify->startblock > rec->rm_startblock)
		pos += MYXFS_FSB_TO_B(mp,
				notify->startblock - rec->rm_startblock);
	return pos >> PAGE_SHIFT;
}

static unsigned long
myxfs_failure_pgcnt(
	struct myxfs_mount		*mp,
	const struct myxfs_rmap_irec	*rec,
	const struct myxfs_failure_info	*notify)
{
	myxfs_agblock_t			end_rec;
	myxfs_agblock_t			end_notify;
	myxfs_agblock_t			start_cross;
	myxfs_agblock_t			end_cross;

	start_cross = max(rec->rm_startblock, notify->startblock);

	end_rec = rec->rm_startblock + rec->rm_blockcount;
	end_notify = notify->startblock + notify->blockcount;
	end_cross = min(end_rec, end_notify);

	return MYXFS_FSB_TO_B(mp, end_cross - start_cross) >> PAGE_SHIFT;
}

static int
myxfs_dax_failure_fn(
	struct myxfs_btree_cur		*cur,
	const struct myxfs_rmap_irec	*rec,
	void				*data)
{
	struct myxfs_mount		*mp = cur->bc_mp;
	struct myxfs_inode		*ip;
	struct myxfs_failure_info		*notify = data;
	struct address_space		*mapping;
	pgoff_t				pgoff;
	unsigned long			pgcnt;
	int				error = 0;

	if (MYXFS_RMAP_NON_INODE_OWNER(rec->rm_owner) ||
	    (rec->rm_flags & (MYXFS_RMAP_ATTR_FORK | MYXFS_RMAP_BMBT_BLOCK))) {
		/* Continue the query because this isn't a failure. */
		if (notify->mf_flags & MF_MEM_PRE_REMOVE)
			return 0;
		notify->want_shutdown = true;
		return 0;
	}

	/* Get files that incore, filter out others that are not in use. */
	error = myxfs_iget(mp, cur->bc_tp, rec->rm_owner, MYXFS_IGET_INCORE,
			 0, &ip);
	/* Continue the rmap query if the inode isn't incore */
	if (error == -ENODATA)
		return 0;
	if (error) {
		notify->want_shutdown = true;
		return 0;
	}

	mapping = VFS_I(ip)->i_mapping;
	pgoff = myxfs_failure_pgoff(mp, rec, notify);
	pgcnt = myxfs_failure_pgcnt(mp, rec, notify);

	/* Continue the rmap query if the inode isn't a dax file. */
	if (dax_mapping(mapping))
		error = mf_dax_kill_procs(mapping, pgoff, pgcnt,
					  notify->mf_flags);

	/* Invalidate the cache in dax pages. */
	if (notify->mf_flags & MF_MEM_PRE_REMOVE)
		invalidate_inode_pages2_range(mapping, pgoff,
					      pgoff + pgcnt - 1);

	myxfs_irele(ip);
	return error;
}

static int
myxfs_dax_notify_failure_freeze(
	struct myxfs_mount	*mp)
{
	struct super_block	*sb = mp->m_super;
	int			error;

	error = freeze_super(sb, FREEZE_HOLDER_KERNEL);
	if (error)
		myxfs_emerg(mp, "already frozen by kernel, err=%d", error);

	return error;
}

static void
myxfs_dax_notify_failure_thaw(
	struct myxfs_mount	*mp,
	bool			kernel_frozen)
{
	struct super_block	*sb = mp->m_super;
	int			error;

	if (kernel_frozen) {
		error = thaw_super(sb, FREEZE_HOLDER_KERNEL);
		if (error)
			myxfs_emerg(mp, "still frozen after notify failure, err=%d",
				error);
	}

	/*
	 * Also thaw userspace call anyway because the device is about to be
	 * removed immediately.
	 */
	thaw_super(sb, FREEZE_HOLDER_USERSPACE);
}

static int
myxfs_dax_translate_range(
	struct myxfs_buftarg	*btp,
	u64			offset,
	u64			len,
	myxfs_daddr_t		*daddr,
	uint64_t		*bblen)
{
	u64			dev_start = btp->bt_dax_part_off;
	u64			dev_len = bdev_nr_bytes(btp->bt_bdev);
	u64			dev_end = dev_start + dev_len - 1;

	/* Notify failure on the whole device. */
	if (offset == 0 && len == U64_MAX) {
		offset = dev_start;
		len = dev_len;
	}

	/* Ignore the range out of filesystem area */
	if (offset + len - 1 < dev_start)
		return -ENXIO;
	if (offset > dev_end)
		return -ENXIO;

	/* Calculate the real range when it touches the boundary */
	if (offset > dev_start)
		offset -= dev_start;
	else {
		len -= dev_start - offset;
		offset = 0;
	}
	if (offset + len - 1 > dev_end)
		len = dev_end - offset + 1;

	*daddr = BTOBB(offset);
	*bblen = BTOBB(len);
	return 0;
}

static int
myxfs_dax_notify_logdev_failure(
	struct myxfs_mount	*mp,
	u64			offset,
	u64			len,
	int			mf_flags)
{
	myxfs_daddr_t		daddr;
	uint64_t		bblen;
	int			error;

	/*
	 * Return ENXIO instead of shutting down the filesystem if the failed
	 * region is beyond the end of the log.
	 */
	error = myxfs_dax_translate_range(mp->m_logdev_targp,
			offset, len, &daddr, &bblen);
	if (error)
		return error;

	/*
	 * In the pre-remove case the failure notification is attempting to
	 * trigger a force unmount.  The expectation is that the device is
	 * still present, but its removal is in progress and can not be
	 * cancelled, proceed with accessing the log device.
	 */
	if (mf_flags & MF_MEM_PRE_REMOVE)
		return 0;

	myxfs_err(mp, "ondisk log corrupt, shutting down fs!");
	myxfs_force_shutdown(mp, SHUTDOWN_CORRUPT_ONDISK);
	return -EFSCORRUPTED;
}

static int
myxfs_dax_notify_ddev_failure(
	struct myxfs_mount	*mp,
	myxfs_daddr_t		daddr,
	myxfs_daddr_t		bblen,
	int			mf_flags)
{
	struct myxfs_failure_info	notify = { .mf_flags = mf_flags };
	struct myxfs_trans	*tp = NULL;
	struct myxfs_btree_cur	*cur = NULL;
	struct myxfs_buf		*agf_bp = NULL;
	int			error = 0;
	bool			kernel_frozen = false;
	myxfs_fsblock_t		fsbno = MYXFS_DADDR_TO_FSB(mp, daddr);
	myxfs_agnumber_t		agno = MYXFS_FSB_TO_AGNO(mp, fsbno);
	myxfs_fsblock_t		end_fsbno = MYXFS_DADDR_TO_FSB(mp,
							     daddr + bblen - 1);
	myxfs_agnumber_t		end_agno = MYXFS_FSB_TO_AGNO(mp, end_fsbno);

	if (mf_flags & MF_MEM_PRE_REMOVE) {
		myxfs_info(mp, "Device is about to be removed!");
		/*
		 * Freeze fs to prevent new mappings from being created.
		 * - Keep going on if others already hold the kernel forzen.
		 * - Keep going on if other errors too because this device is
		 *   starting to fail.
		 * - If kernel frozen state is hold successfully here, thaw it
		 *   here as well at the end.
		 */
		kernel_frozen = myxfs_dax_notify_failure_freeze(mp) == 0;
	}

	error = myxfs_trans_alloc_empty(mp, &tp);
	if (error)
		goto out;

	for (; agno <= end_agno; agno++) {
		struct myxfs_rmap_irec	ri_low = { };
		struct myxfs_rmap_irec	ri_high;
		struct myxfs_agf		*agf;
		struct myxfs_perag	*pag;
		myxfs_agblock_t		range_agend;

		pag = myxfs_perag_get(mp, agno);
		error = myxfs_alloc_read_agf(pag, tp, 0, &agf_bp);
		if (error) {
			myxfs_perag_put(pag);
			break;
		}

		cur = myxfs_rmapbt_init_cursor(mp, tp, agf_bp, pag);

		/*
		 * Set the rmap range from ri_low to ri_high, which represents
		 * a [start, end] where we looking for the files or metadata.
		 */
		memset(&ri_high, 0xFF, sizeof(ri_high));
		ri_low.rm_startblock = MYXFS_FSB_TO_AGBNO(mp, fsbno);
		if (agno == end_agno)
			ri_high.rm_startblock = MYXFS_FSB_TO_AGBNO(mp, end_fsbno);

		agf = agf_bp->b_addr;
		range_agend = min(be32_to_cpu(agf->agf_length) - 1,
				ri_high.rm_startblock);
		notify.startblock = ri_low.rm_startblock;
		notify.blockcount = range_agend + 1 - ri_low.rm_startblock;

		error = myxfs_rmap_query_range(cur, &ri_low, &ri_high,
				myxfs_dax_failure_fn, &notify);
		myxfs_btree_del_cursor(cur, error);
		myxfs_trans_brelse(tp, agf_bp);
		myxfs_perag_put(pag);
		if (error)
			break;

		fsbno = MYXFS_AGB_TO_FSB(mp, agno + 1, 0);
	}

	myxfs_trans_cancel(tp);

	/*
	 * Shutdown fs from a force umount in pre-remove case which won't fail,
	 * so errors can be ignored.  Otherwise, shutdown the filesystem with
	 * CORRUPT flag if error occured or notify.want_shutdown was set during
	 * RMAP querying.
	 */
	if (mf_flags & MF_MEM_PRE_REMOVE)
		myxfs_force_shutdown(mp, SHUTDOWN_FORCE_UMOUNT);
	else if (error || notify.want_shutdown) {
		myxfs_force_shutdown(mp, SHUTDOWN_CORRUPT_ONDISK);
		if (!error)
			error = -EFSCORRUPTED;
	}

out:
	/* Thaw the fs if it has been frozen before. */
	if (mf_flags & MF_MEM_PRE_REMOVE)
		myxfs_dax_notify_failure_thaw(mp, kernel_frozen);

	return error;
}

static int
myxfs_dax_notify_failure(
	struct dax_device	*dax_dev,
	u64			offset,
	u64			len,
	int			mf_flags)
{
	struct myxfs_mount	*mp = dax_holder(dax_dev);
	myxfs_daddr_t		daddr;
	uint64_t		bblen;
	int			error;

	if (!(mp->m_super->s_flags & SB_BORN)) {
		myxfs_warn(mp, "filesystem is not ready for notify_failure()!");
		return -EIO;
	}

	if (mp->m_rtdev_targp && mp->m_rtdev_targp->bt_daxdev == dax_dev) {
		myxfs_debug(mp,
			 "notify_failure() not supported on realtime device!");
		return -EOPNOTSUPP;
	}

	if (mp->m_logdev_targp && mp->m_logdev_targp->bt_daxdev == dax_dev &&
	    mp->m_logdev_targp != mp->m_ddev_targp) {
		return myxfs_dax_notify_logdev_failure(mp, offset, len, mf_flags);
	}

	if (!myxfs_has_rmapbt(mp)) {
		myxfs_debug(mp, "notify_failure() needs rmapbt enabled!");
		return -EOPNOTSUPP;
	}

	error = myxfs_dax_translate_range(mp->m_ddev_targp, offset, len, &daddr,
			&bblen);
	if (error)
		return error;

	return myxfs_dax_notify_ddev_failure(mp, daddr, bblen, mf_flags);
}

const struct dax_holder_operations myxfs_dax_holder_operations = {
	.notify_failure		= myxfs_dax_notify_failure,
};
