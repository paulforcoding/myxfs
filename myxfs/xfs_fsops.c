// SPDX-License-Identifier: GPL-2.0
/*
 * Copyright (c) 2000-2005 Silicon Graphics, Inc.
 * All Rights Reserved.
 */
#include "xfs.h"
#include "xfs_fs.h"
#include "xfs_shared.h"
#include "xfs_format.h"
#include "xfs_log_format.h"
#include "xfs_trans_resv.h"
#include "xfs_sb.h"
#include "xfs_mount.h"
#include "xfs_trans.h"
#include "xfs_error.h"
#include "xfs_alloc.h"
#include "xfs_fsops.h"
#include "xfs_trans_space.h"
#include "xfs_log.h"
#include "xfs_log_priv.h"
#include "xfs_ag.h"
#include "xfs_ag_resv.h"
#include "xfs_trace.h"

/*
 * Write new AG headers to disk. Non-transactional, but need to be
 * written and completed prior to the growfs transaction being logged.
 * To do this, we use a delayed write buffer list and wait for
 * submission and IO completion of the list as a whole. This allows the
 * IO subsystem to merge all the AG headers in a single AG into a single
 * IO and hide most of the latency of the IO from us.
 *
 * This also means that if we get an error whilst building the buffer
 * list to write, we can cancel the entire list without having written
 * anything.
 */
static int
myxfs_resizefs_init_new_ags(
	struct myxfs_trans	*tp,
	struct aghdr_init_data	*id,
	myxfs_agnumber_t		oagcount,
	myxfs_agnumber_t		nagcount,
	myxfs_rfsblock_t		delta,
	struct myxfs_perag	*last_pag,
	bool			*lastag_extended)
{
	struct myxfs_mount	*mp = tp->t_mountp;
	myxfs_rfsblock_t		nb = mp->m_sb.sb_dblocks + delta;
	int			error;

	*lastag_extended = false;

	INIT_LIST_HEAD(&id->buffer_list);
	for (id->agno = nagcount - 1;
	     id->agno >= oagcount;
	     id->agno--, delta -= id->agsize) {

		if (id->agno == nagcount - 1)
			id->agsize = nb - (id->agno *
					(myxfs_rfsblock_t)mp->m_sb.sb_agblocks);
		else
			id->agsize = mp->m_sb.sb_agblocks;

		error = myxfs_ag_init_headers(mp, id);
		if (error) {
			myxfs_buf_delwri_cancel(&id->buffer_list);
			return error;
		}
	}

	error = myxfs_buf_delwri_submit(&id->buffer_list);
	if (error)
		return error;

	if (delta) {
		*lastag_extended = true;
		error = myxfs_ag_extend_space(last_pag, tp, delta);
	}
	return error;
}

/*
 * growfs operations
 */
static int
myxfs_growfs_data_private(
	struct myxfs_mount	*mp,		/* mount point for filesystem */
	struct myxfs_growfs_data	*in)		/* growfs data input struct */
{
	myxfs_agnumber_t		oagcount = mp->m_sb.sb_agcount;
	struct myxfs_buf		*bp;
	int			error;
	myxfs_agnumber_t		nagcount;
	myxfs_agnumber_t		nagimax = 0;
	myxfs_rfsblock_t		nb, nb_div, nb_mod;
	int64_t			delta;
	bool			lastag_extended = false;
	struct myxfs_trans	*tp;
	struct aghdr_init_data	id = {};
	struct myxfs_perag	*last_pag;
	static bool 		printed = false;

	nb = in->newblocks;
	error = myxfs_sb_validate_fsb_count(&mp->m_sb, nb);
	if (error)
		return error;

	if (nb > mp->m_sb.sb_dblocks) {
		error = myxfs_buf_read_uncached(mp->m_ddev_targp,
				MYXFS_FSB_TO_BB(mp, nb) - MYXFS_FSS_TO_BB(mp, 1),
				MYXFS_FSS_TO_BB(mp, 1), 0, &bp, NULL);
		if (error)
			return error;
		myxfs_buf_relse(bp);
	}

	nb_div = nb;
	nb_mod = do_div(nb_div, mp->m_sb.sb_agblocks);
	if (nb_mod && nb_mod >= MYXFS_MIN_AG_BLOCKS)
		nb_div++;
	else if (nb_mod)
		nb = nb_div * mp->m_sb.sb_agblocks;

	if (nb_div > MYXFS_MAX_AGNUMBER + 1) {
		nb_div = MYXFS_MAX_AGNUMBER + 1;
		nb = nb_div * mp->m_sb.sb_agblocks;
	}
	nagcount = nb_div;
	delta = nb - mp->m_sb.sb_dblocks;
	/*
	 * Reject filesystems with a single AG because they are not
	 * supported, and reject a shrink operation that would cause a
	 * filesystem to become unsupported.
	 */
	if (delta < 0 && nagcount < 2)
		return -EINVAL;

	/* No work to do */
	if (delta == 0)
		return 0;

	/* TODO: shrinking the entire AGs hasn't yet completed */
	if (nagcount < oagcount)
		return -EINVAL;

	/* allocate the new per-ag structures */
	error = myxfs_initialize_perag(mp, oagcount, nagcount, nb, &nagimax);
	if (error)
		return error;

	if (delta > 0)
		error = myxfs_trans_alloc(mp, &M_RES(mp)->tr_growdata,
				MYXFS_GROWFS_SPACE_RES(mp), 0, MYXFS_TRANS_RESERVE,
				&tp);
	else
		error = myxfs_trans_alloc(mp, &M_RES(mp)->tr_growdata, -delta, 0,
				0, &tp);
	if (error)
		goto out_free_unused_perag;

	last_pag = myxfs_perag_get(mp, oagcount - 1);
	if (delta > 0) {
		error = myxfs_resizefs_init_new_ags(tp, &id, oagcount, nagcount,
				delta, last_pag, &lastag_extended);
	} else {
		myxfs_warn_experimental(mp, MYXFS_EXPERIMENTAL_SHRINK);
		if (!printed) {
			mark_tech_preview("Online shrink feature", THIS_MODULE);
			printed = true;
		}
		error = myxfs_ag_shrink_space(last_pag, &tp, -delta);
	}
	myxfs_perag_put(last_pag);
	if (error)
		goto out_trans_cancel;

	/*
	 * Update changed superblock fields transactionally. These are not
	 * seen by the rest of the world until the transaction commit applies
	 * them atomically to the superblock.
	 */
	if (nagcount > oagcount)
		myxfs_trans_mod_sb(tp, MYXFS_TRANS_SB_AGCOUNT, nagcount - oagcount);
	if (delta)
		myxfs_trans_mod_sb(tp, MYXFS_TRANS_SB_DBLOCKS, delta);
	if (id.nfree)
		myxfs_trans_mod_sb(tp, MYXFS_TRANS_SB_FDBLOCKS, id.nfree);

	/*
	 * Sync sb counters now to reflect the updated values. This is
	 * particularly important for shrink because the write verifier
	 * will fail if sb_fdblocks is ever larger than sb_dblocks.
	 */
	if (myxfs_has_lazysbcount(mp))
		myxfs_log_sb(tp);

	myxfs_trans_set_sync(tp);
	error = myxfs_trans_commit(tp);
	if (error)
		return error;

	/* New allocation groups fully initialized, so update mount struct */
	if (nagimax)
		mp->m_maxagi = nagimax;
	myxfs_set_low_space_thresholds(mp);
	mp->m_alloc_set_aside = myxfs_alloc_set_aside(mp);

	if (delta > 0) {
		/*
		 * If we expanded the last AG, free the per-AG reservation
		 * so we can reinitialize it with the new size.
		 */
		if (lastag_extended) {
			struct myxfs_perag	*pag;

			pag = myxfs_perag_get(mp, id.agno);
			myxfs_ag_resv_free(pag);
			myxfs_perag_put(pag);
		}
		/*
		 * Reserve AG metadata blocks. ENOSPC here does not mean there
		 * was a growfs failure, just that there still isn't space for
		 * new user data after the grow has been run.
		 */
		error = myxfs_fs_reserve_ag_blocks(mp);
		if (error == -ENOSPC)
			error = 0;
	}
	return error;

out_trans_cancel:
	myxfs_trans_cancel(tp);
out_free_unused_perag:
	if (nagcount > oagcount)
		myxfs_free_perag_range(mp, oagcount, nagcount);
	return error;
}

static int
myxfs_growfs_log_private(
	struct myxfs_mount	*mp,	/* mount point for filesystem */
	struct myxfs_growfs_log	*in)	/* growfs log input struct */
{
	myxfs_extlen_t		nb;

	nb = in->newblocks;
	if (nb < MYXFS_MIN_LOG_BLOCKS || nb < MYXFS_B_TO_FSB(mp, MYXFS_MIN_LOG_BYTES))
		return -EINVAL;
	if (nb == mp->m_sb.sb_logblocks &&
	    in->isint == (mp->m_sb.sb_logstart != 0))
		return -EINVAL;
	/*
	 * Moving the log is hard, need new interfaces to sync
	 * the log first, hold off all activity while moving it.
	 * Can have shorter or longer log in the same space,
	 * or transform internal to external log or vice versa.
	 */
	return -ENOSYS;
}

static int
myxfs_growfs_imaxpct(
	struct myxfs_mount	*mp,
	__u32			imaxpct)
{
	struct myxfs_trans	*tp;
	int			dpct;
	int			error;

	if (imaxpct > 100)
		return -EINVAL;

	error = myxfs_trans_alloc(mp, &M_RES(mp)->tr_growdata,
			MYXFS_GROWFS_SPACE_RES(mp), 0, MYXFS_TRANS_RESERVE, &tp);
	if (error)
		return error;

	dpct = imaxpct - mp->m_sb.sb_imax_pct;
	myxfs_trans_mod_sb(tp, MYXFS_TRANS_SB_IMAXPCT, dpct);
	myxfs_trans_set_sync(tp);
	return myxfs_trans_commit(tp);
}

/*
 * protected versions of growfs function acquire and release locks on the mount
 * point - exported through ioctls: MYXFS_IOC_FSGROWFSDATA, MYXFS_IOC_FSGROWFSLOG,
 * MYXFS_IOC_FSGROWFSRT
 */
int
myxfs_growfs_data(
	struct myxfs_mount	*mp,
	struct myxfs_growfs_data	*in)
{
	int			error = 0;

	if (!capable(CAP_SYS_ADMIN))
		return -EPERM;
	if (!mutex_trylock(&mp->m_growlock))
		return -EWOULDBLOCK;

	/* update imaxpct separately to the physical grow of the filesystem */
	if (in->imaxpct != mp->m_sb.sb_imax_pct) {
		error = myxfs_growfs_imaxpct(mp, in->imaxpct);
		if (error)
			goto out_unlock;
	}

	if (in->newblocks != mp->m_sb.sb_dblocks) {
		error = myxfs_growfs_data_private(mp, in);
		if (error)
			goto out_unlock;
	}

	/* Post growfs calculations needed to reflect new state in operations */
	if (mp->m_sb.sb_imax_pct) {
		uint64_t icount = mp->m_sb.sb_dblocks * mp->m_sb.sb_imax_pct;
		do_div(icount, 100);
		M_IGEO(mp)->maxicount = MYXFS_FSB_TO_INO(mp, icount);
	} else
		M_IGEO(mp)->maxicount = 0;

	/* Update secondary superblocks now the physical grow has completed */
	error = myxfs_update_secondary_sbs(mp);

	/*
	 * Increment the generation unconditionally, after trying to update the
	 * secondary superblocks, as the new size is live already at this point.
	 */
	mp->m_generation++;
out_unlock:
	mutex_unlock(&mp->m_growlock);
	return error;
}

int
myxfs_growfs_log(
	myxfs_mount_t		*mp,
	struct myxfs_growfs_log	*in)
{
	int error;

	if (!capable(CAP_SYS_ADMIN))
		return -EPERM;
	if (!mutex_trylock(&mp->m_growlock))
		return -EWOULDBLOCK;
	error = myxfs_growfs_log_private(mp, in);
	mutex_unlock(&mp->m_growlock);
	return error;
}

/*
 * Reserve the requested number of blocks if available. Otherwise return
 * as many as possible to satisfy the request. The actual number
 * reserved are returned in outval.
 */
int
myxfs_reserve_blocks(
	struct myxfs_mount	*mp,
	uint64_t		request)
{
	int64_t			lcounter, delta;
	int64_t			fdblks_delta = 0;
	int64_t			free;
	int			error = 0;

	/*
	 * With per-cpu counters, this becomes an interesting problem. we need
	 * to work out if we are freeing or allocation blocks first, then we can
	 * do the modification as necessary.
	 *
	 * We do this under the m_sb_lock so that if we are near ENOSPC, we will
	 * hold out any changes while we work out what to do. This means that
	 * the amount of free space can change while we do this, so we need to
	 * retry if we end up trying to reserve more space than is available.
	 */
	spin_lock(&mp->m_sb_lock);

	/*
	 * If our previous reservation was larger than the current value,
	 * then move any unused blocks back to the free pool. Modify the resblks
	 * counters directly since we shouldn't have any problems unreserving
	 * space.
	 */
	if (mp->m_resblks > request) {
		lcounter = mp->m_resblks_avail - request;
		if (lcounter > 0) {		/* release unused blocks */
			fdblks_delta = lcounter;
			mp->m_resblks_avail -= lcounter;
		}
		mp->m_resblks = request;
		if (fdblks_delta) {
			spin_unlock(&mp->m_sb_lock);
			myxfs_add_fdblocks(mp, fdblks_delta);
			spin_lock(&mp->m_sb_lock);
		}

		goto out;
	}

	/*
	 * If the request is larger than the current reservation, reserve the
	 * blocks before we update the reserve counters. Sample m_fdblocks and
	 * perform a partial reservation if the request exceeds free space.
	 *
	 * The code below estimates how many blocks it can request from
	 * fdblocks to stash in the reserve pool.  This is a classic TOCTOU
	 * race since fdblocks updates are not always coordinated via
	 * m_sb_lock.  Set the reserve size even if there's not enough free
	 * space to fill it because mod_fdblocks will refill an undersized
	 * reserve when it can.
	 */
	free = percpu_counter_sum(&mp->m_fdblocks) -
						myxfs_fdblocks_unavailable(mp);
	delta = request - mp->m_resblks;
	mp->m_resblks = request;
	if (delta > 0 && free > 0) {
		/*
		 * We'll either succeed in getting space from the free block
		 * count or we'll get an ENOSPC.  Don't set the reserved flag
		 * here - we don't want to reserve the extra reserve blocks
		 * from the reserve.
		 *
		 * The desired reserve size can change after we drop the lock.
		 * Use mod_fdblocks to put the space into the reserve or into
		 * fdblocks as appropriate.
		 */
		fdblks_delta = min(free, delta);
		spin_unlock(&mp->m_sb_lock);
		error = myxfs_dec_fdblocks(mp, fdblks_delta, 0);
		if (!error)
			myxfs_add_fdblocks(mp, fdblks_delta);
		spin_lock(&mp->m_sb_lock);
	}
out:
	spin_unlock(&mp->m_sb_lock);
	return error;
}

int
myxfs_fs_goingdown(
	myxfs_mount_t	*mp,
	uint32_t	inflags)
{
	switch (inflags) {
	case MYXFS_FSOP_GOING_FLAGS_DEFAULT: {
		if (!bdev_freeze(mp->m_super->s_bdev)) {
			myxfs_force_shutdown(mp, SHUTDOWN_FORCE_UMOUNT);
			bdev_thaw(mp->m_super->s_bdev);
		}
		break;
	}
	case MYXFS_FSOP_GOING_FLAGS_LOGFLUSH:
		myxfs_force_shutdown(mp, SHUTDOWN_FORCE_UMOUNT);
		break;
	case MYXFS_FSOP_GOING_FLAGS_NOLOGFLUSH:
		myxfs_force_shutdown(mp,
				SHUTDOWN_FORCE_UMOUNT | SHUTDOWN_LOG_IO_ERROR);
		break;
	default:
		return -EINVAL;
	}

	return 0;
}

/*
 * Force a shutdown of the filesystem instantly while keeping the filesystem
 * consistent. We don't do an unmount here; just shutdown the shop, make sure
 * that absolutely nothing persistent happens to this filesystem after this
 * point.
 *
 * The shutdown state change is atomic, resulting in the first and only the
 * first shutdown call processing the shutdown. This means we only shutdown the
 * log once as it requires, and we don't spam the logs when multiple concurrent
 * shutdowns race to set the shutdown flags.
 */
void
myxfs_do_force_shutdown(
	struct myxfs_mount *mp,
	uint32_t	flags,
	char		*fname,
	int		lnnum)
{
	int		tag;
	const char	*why;


	if (myxfs_set_shutdown(mp)) {
		xlog_shutdown_wait(mp->m_log);
		return;
	}
	if (mp->m_sb_bp)
		mp->m_sb_bp->b_flags |= XBF_DONE;

	if (flags & SHUTDOWN_FORCE_UMOUNT)
		myxfs_alert(mp, "User initiated shutdown received.");

	if (xlog_force_shutdown(mp->m_log, flags)) {
		tag = MYXFS_PTAG_SHUTDOWN_LOGERROR;
		why = "Log I/O Error";
	} else if (flags & SHUTDOWN_CORRUPT_INCORE) {
		tag = MYXFS_PTAG_SHUTDOWN_CORRUPT;
		why = "Corruption of in-memory data";
	} else if (flags & SHUTDOWN_CORRUPT_ONDISK) {
		tag = MYXFS_PTAG_SHUTDOWN_CORRUPT;
		why = "Corruption of on-disk metadata";
	} else if (flags & SHUTDOWN_DEVICE_REMOVED) {
		tag = MYXFS_PTAG_SHUTDOWN_IOERROR;
		why = "Block device removal";
	} else {
		tag = MYXFS_PTAG_SHUTDOWN_IOERROR;
		why = "Metadata I/O Error";
	}

	trace_myxfs_force_shutdown(mp, tag, flags, fname, lnnum);

	myxfs_alert_tag(mp, tag,
"%s (0x%x) detected at %pS (%s:%d).  Shutting down filesystem.",
			why, flags, __return_address, fname, lnnum);
	myxfs_alert(mp,
		"Please unmount the filesystem and rectify the problem(s)");
	if (myxfs_error_level >= MYXFS_ERRLEVEL_HIGH)
		myxfs_stack_trace();
}

/*
 * Reserve free space for per-AG metadata.
 */
int
myxfs_fs_reserve_ag_blocks(
	struct myxfs_mount	*mp)
{
	struct myxfs_perag	*pag = NULL;
	int			error = 0;
	int			err2;

	mp->m_finobt_nores = false;
	while ((pag = myxfs_perag_next(mp, pag))) {
		err2 = myxfs_ag_resv_init(pag, NULL);
		if (err2 && !error)
			error = err2;
	}

	if (error && error != -ENOSPC) {
		myxfs_warn(mp,
	"Error %d reserving per-AG metadata reserve pool.", error);
		myxfs_force_shutdown(mp, SHUTDOWN_CORRUPT_INCORE);
	}

	return error;
}

/*
 * Free space reserved for per-AG metadata.
 */
void
myxfs_fs_unreserve_ag_blocks(
	struct myxfs_mount	*mp)
{
	struct myxfs_perag	*pag = NULL;

	while ((pag = myxfs_perag_next(mp, pag)))
		myxfs_ag_resv_free(pag);
}
