// SPDX-License-Identifier: GPL-2.0
/*
 * Copyright (c) 2000-2003 Silicon Graphics, Inc.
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
#include "xfs_quota.h"
#include "xfs_trans.h"
#include "xfs_buf_item.h"
#include "xfs_trans_priv.h"
#include "xfs_qm.h"
#include "xfs_log.h"
#include "xfs_error.h"

static inline struct myxfs_dq_logitem *DQUOT_ITEM(struct myxfs_log_item *lip)
{
	return container_of(lip, struct myxfs_dq_logitem, qli_item);
}

/*
 * returns the number of iovecs needed to log the given dquot item.
 */
STATIC void
myxfs_qm_dquot_logitem_size(
	struct myxfs_log_item	*lip,
	int			*nvecs,
	int			*nbytes)
{
	*nvecs += 2;
	*nbytes += sizeof(struct myxfs_dq_logformat) +
		   sizeof(struct myxfs_disk_dquot);
}

/*
 * fills in the vector of log iovecs for the given dquot log item.
 */
STATIC void
myxfs_qm_dquot_logitem_format(
	struct myxfs_log_item	*lip,
	struct myxfs_log_vec	*lv)
{
	struct myxfs_disk_dquot	ddq;
	struct myxfs_dq_logitem	*qlip = DQUOT_ITEM(lip);
	struct myxfs_log_iovec	*vecp = NULL;
	struct myxfs_dq_logformat	*qlf;

	qlf = xlog_prepare_iovec(lv, &vecp, XLOG_REG_TYPE_QFORMAT);
	qlf->qlf_type = MYXFS_LI_DQUOT;
	qlf->qlf_size = 2;
	qlf->qlf_id = qlip->qli_dquot->q_id;
	qlf->qlf_blkno = qlip->qli_dquot->q_blkno;
	qlf->qlf_len = 1;
	qlf->qlf_boffset = qlip->qli_dquot->q_bufoffset;
	xlog_finish_iovec(lv, vecp, sizeof(struct myxfs_dq_logformat));

	myxfs_dquot_to_disk(&ddq, qlip->qli_dquot);

	xlog_copy_iovec(lv, &vecp, XLOG_REG_TYPE_DQUOT, &ddq,
			sizeof(struct myxfs_disk_dquot));
}

/*
 * Increment the pin count of the given dquot.
 */
STATIC void
myxfs_qm_dquot_logitem_pin(
	struct myxfs_log_item	*lip)
{
	struct myxfs_dquot	*dqp = DQUOT_ITEM(lip)->qli_dquot;

	ASSERT(MYXFS_DQ_IS_LOCKED(dqp));
	atomic_inc(&dqp->q_pincount);
}

/*
 * Decrement the pin count of the given dquot, and wake up
 * anyone in myxfs_dqwait_unpin() if the count goes to 0.	 The
 * dquot must have been previously pinned with a call to
 * myxfs_qm_dquot_logitem_pin().
 */
STATIC void
myxfs_qm_dquot_logitem_unpin(
	struct myxfs_log_item	*lip,
	int			remove)
{
	struct myxfs_dquot	*dqp = DQUOT_ITEM(lip)->qli_dquot;

	ASSERT(atomic_read(&dqp->q_pincount) > 0);
	if (atomic_dec_and_test(&dqp->q_pincount))
		wake_up(&dqp->q_pinwait);
}

/*
 * This is called to wait for the given dquot to be unpinned.
 * Most of these pin/unpin routines are plagiarized from inode code.
 */
void
myxfs_qm_dqunpin_wait(
	struct myxfs_dquot	*dqp)
{
	ASSERT(MYXFS_DQ_IS_LOCKED(dqp));
	if (atomic_read(&dqp->q_pincount) == 0)
		return;

	/*
	 * Give the log a push so we don't wait here too long.
	 */
	myxfs_log_force(dqp->q_mount, 0);
	wait_event(dqp->q_pinwait, (atomic_read(&dqp->q_pincount) == 0));
}

STATIC uint
myxfs_qm_dquot_logitem_push(
	struct myxfs_log_item	*lip,
	struct list_head	*buffer_list)
		__releases(&lip->li_ailp->ail_lock)
		__acquires(&lip->li_ailp->ail_lock)
{
	struct myxfs_dq_logitem	*qlip = DQUOT_ITEM(lip);
	struct myxfs_dquot	*dqp = qlip->qli_dquot;
	struct myxfs_buf		*bp;
	uint			rval = MYXFS_ITEM_SUCCESS;
	int			error;

	if (atomic_read(&dqp->q_pincount) > 0)
		return MYXFS_ITEM_PINNED;

	if (!myxfs_dqlock_nowait(dqp))
		return MYXFS_ITEM_LOCKED;

	/*
	 * Re-check the pincount now that we stabilized the value by
	 * taking the quota lock.
	 */
	if (atomic_read(&dqp->q_pincount) > 0) {
		rval = MYXFS_ITEM_PINNED;
		goto out_unlock;
	}

	/*
	 * Someone else is already flushing the dquot.  Nothing we can do
	 * here but wait for the flush to finish and remove the item from
	 * the AIL.
	 */
	if (!myxfs_dqflock_nowait(dqp)) {
		rval = MYXFS_ITEM_FLUSHING;
		goto out_unlock;
	}

	spin_unlock(&lip->li_ailp->ail_lock);

	error = myxfs_dquot_use_attached_buf(dqp, &bp);
	if (error == -EAGAIN) {
		myxfs_dqfunlock(dqp);
		rval = MYXFS_ITEM_LOCKED;
		goto out_relock_ail;
	}

	/*
	 * dqflush completes dqflock on error, and the delwri ioend does it on
	 * success.
	 */
	error = myxfs_qm_dqflush(dqp, bp);
	if (!error) {
		if (!myxfs_buf_delwri_queue(bp, buffer_list))
			rval = MYXFS_ITEM_FLUSHING;
	}
	myxfs_buf_relse(bp);

out_relock_ail:
	spin_lock(&lip->li_ailp->ail_lock);
out_unlock:
	myxfs_dqunlock(dqp);
	return rval;
}

STATIC void
myxfs_qm_dquot_logitem_release(
	struct myxfs_log_item	*lip)
{
	struct myxfs_dquot	*dqp = DQUOT_ITEM(lip)->qli_dquot;

	ASSERT(MYXFS_DQ_IS_LOCKED(dqp));

	/*
	 * dquots are never 'held' from getting unlocked at the end of
	 * a transaction.  Their locking and unlocking is hidden inside the
	 * transaction layer, within trans_commit. Hence, no LI_HOLD flag
	 * for the logitem.
	 */
	myxfs_dqunlock(dqp);
}

STATIC void
myxfs_qm_dquot_logitem_committing(
	struct myxfs_log_item	*lip,
	myxfs_csn_t		seq)
{
	return myxfs_qm_dquot_logitem_release(lip);
}

#ifdef DEBUG_EXPENSIVE
static void
myxfs_qm_dquot_logitem_precommit_check(
	struct myxfs_dquot	*dqp)
{
	struct myxfs_mount	*mp = dqp->q_mount;
	struct myxfs_disk_dquot	ddq = { };
	myxfs_failaddr_t		fa;

	myxfs_dquot_to_disk(&ddq, dqp);
	fa = myxfs_dquot_verify(mp, &ddq, dqp->q_id);
	if (fa) {
		MYXFS_CORRUPTION_ERROR("Bad dquot during logging",
				MYXFS_ERRLEVEL_LOW, mp, &ddq, sizeof(ddq));
		myxfs_alert(mp,
 "Metadata corruption detected at %pS, dquot 0x%x",
				fa, dqp->q_id);
		myxfs_force_shutdown(mp, SHUTDOWN_CORRUPT_INCORE);
		ASSERT(fa == NULL);
	}
}
#else
# define myxfs_qm_dquot_logitem_precommit_check(...)	((void)0)
#endif

static int
myxfs_qm_dquot_logitem_precommit(
	struct myxfs_trans	*tp,
	struct myxfs_log_item	*lip)
{
	struct myxfs_dq_logitem	*qlip = DQUOT_ITEM(lip);
	struct myxfs_dquot	*dqp = qlip->qli_dquot;

	myxfs_qm_dquot_logitem_precommit_check(dqp);

	return myxfs_dquot_attach_buf(tp, dqp);
}

static const struct myxfs_item_ops myxfs_dquot_item_ops = {
	.iop_size	= myxfs_qm_dquot_logitem_size,
	.iop_precommit	= myxfs_qm_dquot_logitem_precommit,
	.iop_format	= myxfs_qm_dquot_logitem_format,
	.iop_pin	= myxfs_qm_dquot_logitem_pin,
	.iop_unpin	= myxfs_qm_dquot_logitem_unpin,
	.iop_release	= myxfs_qm_dquot_logitem_release,
	.iop_committing	= myxfs_qm_dquot_logitem_committing,
	.iop_push	= myxfs_qm_dquot_logitem_push,
};

/*
 * Initialize the dquot log item for a newly allocated dquot.
 * The dquot isn't locked at this point, but it isn't on any of the lists
 * either, so we don't care.
 */
void
myxfs_qm_dquot_logitem_init(
	struct myxfs_dquot	*dqp)
{
	struct myxfs_dq_logitem	*lp = &dqp->q_logitem;

	myxfs_log_item_init(dqp->q_mount, &lp->qli_item, MYXFS_LI_DQUOT,
					&myxfs_dquot_item_ops);
	spin_lock_init(&lp->qli_lock);
	lp->qli_dquot = dqp;
	lp->qli_dirty = false;
}
