// SPDX-License-Identifier: GPL-2.0-or-later
/*
 * Copyright (C) 2022-2023 Oracle.  All Rights Reserved.
 * Author: Darrick J. Wong <djwong@kernel.org>
 */
#include "xfs.h"
#include "xfs_fs.h"
#include "xfs_shared.h"
#include "xfs_format.h"
#include "xfs_trans_resv.h"
#include "xfs_mount.h"
#include "xfs_ag.h"
#include "xfs_trace.h"

/*
 * Use a static key here to reduce the overhead of myxfs_drain_rele.  If the
 * compiler supports jump labels, the static branch will be replaced by a nop
 * sled when there are no myxfs_drain_wait callers.  Online fsck is currently
 * the only caller, so this is a reasonable tradeoff.
 *
 * Note: Patching the kernel code requires taking the cpu hotplug lock.  Other
 * parts of the kernel allocate memory with that lock held, which means that
 * MYXFS callers cannot hold any locks that might be used by memory reclaim or
 * writeback when calling the static_branch_{inc,dec} functions.
 */
static DEFINE_STATIC_KEY_FALSE(myxfs_drain_waiter_gate);

void
myxfs_drain_wait_disable(void)
{
	static_branch_dec(&myxfs_drain_waiter_gate);
}

void
myxfs_drain_wait_enable(void)
{
	static_branch_inc(&myxfs_drain_waiter_gate);
}

void
myxfs_defer_drain_init(
	struct myxfs_defer_drain	*dr)
{
	atomic_set(&dr->dr_count, 0);
	init_waitqueue_head(&dr->dr_waiters);
}

void
myxfs_defer_drain_free(struct myxfs_defer_drain	*dr)
{
	ASSERT(atomic_read(&dr->dr_count) == 0);
}

/* Increase the pending intent count. */
static inline void myxfs_defer_drain_grab(struct myxfs_defer_drain *dr)
{
	atomic_inc(&dr->dr_count);
}

static inline bool has_waiters(struct wait_queue_head *wq_head)
{
	/*
	 * This memory barrier is paired with the one in set_current_state on
	 * the waiting side.
	 */
	smp_mb__after_atomic();
	return waitqueue_active(wq_head);
}

/* Decrease the pending intent count, and wake any waiters, if appropriate. */
static inline void myxfs_defer_drain_rele(struct myxfs_defer_drain *dr)
{
	if (atomic_dec_and_test(&dr->dr_count) &&
	    static_branch_unlikely(&myxfs_drain_waiter_gate) &&
	    has_waiters(&dr->dr_waiters))
		wake_up(&dr->dr_waiters);
}

/* Are there intents pending? */
static inline bool myxfs_defer_drain_busy(struct myxfs_defer_drain *dr)
{
	return atomic_read(&dr->dr_count) > 0;
}

/*
 * Wait for the pending intent count for a drain to hit zero.
 *
 * Callers must not hold any locks that would prevent intents from being
 * finished.
 */
static inline int myxfs_defer_drain_wait(struct myxfs_defer_drain *dr)
{
	return wait_event_killable(dr->dr_waiters, !myxfs_defer_drain_busy(dr));
}

/*
 * Get a passive reference to the group that contains a fsbno and declare an
 * intent to update its metadata.
 *
 * Other threads that need exclusive access can decide to back off if they see
 * declared intentions.
 */
struct myxfs_group *
myxfs_group_intent_get(
	struct myxfs_mount	*mp,
	myxfs_fsblock_t		fsbno,
	enum myxfs_group_type	type)
{
	struct myxfs_group	*xg;

	xg = myxfs_group_get_by_fsb(mp, fsbno, type);
	if (!xg)
		return NULL;
	trace_myxfs_group_intent_hold(xg, __return_address);
	myxfs_defer_drain_grab(&xg->xg_intents_drain);
	return xg;
}

/*
 * Release our intent to update this groups metadata, and then release our
 * passive ref to it.
 */
void
myxfs_group_intent_put(
	struct myxfs_group	*xg)
{
	trace_myxfs_group_intent_rele(xg, __return_address);
	myxfs_defer_drain_rele(&xg->xg_intents_drain);
	myxfs_group_put(xg);
}

/*
 * Wait for the intent update count for this AG to hit zero.
 * Callers must not hold any AG header buffers.
 */
int
myxfs_group_intent_drain(
	struct myxfs_group	*xg)
{
	trace_myxfs_group_wait_intents(xg, __return_address);
	return myxfs_defer_drain_wait(&xg->xg_intents_drain);
}

/*
 * Has anyone declared an intent to update this group?
 */
bool
myxfs_group_intent_busy(
	struct myxfs_group	*xg)
{
	return myxfs_defer_drain_busy(&xg->xg_intents_drain);
}
