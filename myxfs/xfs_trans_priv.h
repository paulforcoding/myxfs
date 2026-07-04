// SPDX-License-Identifier: GPL-2.0
/*
 * Copyright (c) 2000,2002,2005 Silicon Graphics, Inc.
 * All Rights Reserved.
 */
#ifndef __MYXFS_TRANS_PRIV_H__
#define	__MYXFS_TRANS_PRIV_H__

struct xlog;
struct myxfs_log_item;
struct myxfs_mount;
struct myxfs_trans;
struct myxfs_ail;
struct myxfs_log_vec;


void	myxfs_trans_init(struct myxfs_mount *);
void	myxfs_trans_add_item(struct myxfs_trans *, struct myxfs_log_item *);
void	myxfs_trans_del_item(struct myxfs_log_item *);
void	myxfs_trans_unreserve_and_mod_sb(struct myxfs_trans *tp);

/*
 * AIL traversal cursor.
 *
 * Rather than using a generation number for detecting changes in the ail, use
 * a cursor that is protected by the ail lock. The aild cursor exists in the
 * struct myxfs_ail, but other traversals can declare it on the stack and link it
 * to the ail list.
 *
 * When an object is deleted from or moved int the AIL, the cursor list is
 * searched to see if the object is a designated cursor item. If it is, it is
 * deleted from the cursor so that the next time the cursor is used traversal
 * will return to the start.
 *
 * This means a traversal colliding with a removal will cause a restart of the
 * list scan, rather than any insertion or deletion anywhere in the list. The
 * low bit of the item pointer is set if the cursor has been invalidated so
 * that we can tell the difference between invalidation and reaching the end
 * of the list to trigger traversal restarts.
 */
struct myxfs_ail_cursor {
	struct list_head	list;
	struct myxfs_log_item	*item;
};

/*
 * Private AIL structures.
 *
 * Eventually we need to drive the locking in here as well.
 */
struct myxfs_ail {
	struct xlog		*ail_log;
	struct task_struct	*ail_task;
	struct list_head	ail_head;
	struct list_head	ail_cursors;
	spinlock_t		ail_lock;
	myxfs_lsn_t		ail_last_pushed_lsn;
	myxfs_lsn_t		ail_head_lsn;
	int			ail_log_flush;
	unsigned long		ail_opstate;
	struct list_head	ail_buf_list;
	wait_queue_head_t	ail_empty;
	myxfs_lsn_t		ail_target;
};

/* Push all items out of the AIL immediately. */
#define MYXFS_AIL_OPSTATE_PUSH_ALL	0u

/*
 * From myxfs_trans_ail.c
 */
void	myxfs_trans_ail_update_bulk(struct myxfs_ail *ailp,
				struct myxfs_ail_cursor *cur,
				struct myxfs_log_item **log_items, int nr_items,
				myxfs_lsn_t lsn) __releases(ailp->ail_lock);
/*
 * Return a pointer to the first item in the AIL.  If the AIL is empty, then
 * return NULL.
 */
static inline struct myxfs_log_item *
myxfs_ail_min(
	struct myxfs_ail  *ailp)
{
	return list_first_entry_or_null(&ailp->ail_head, struct myxfs_log_item,
					li_ail);
}

static inline void
myxfs_trans_ail_update(
	struct myxfs_ail		*ailp,
	struct myxfs_log_item	*lip,
	myxfs_lsn_t		lsn) __releases(ailp->ail_lock)
{
	myxfs_trans_ail_update_bulk(ailp, NULL, &lip, 1, lsn);
}

void myxfs_trans_ail_insert(struct myxfs_ail *ailp, struct myxfs_log_item *lip,
		myxfs_lsn_t lsn);

myxfs_lsn_t myxfs_ail_delete_one(struct myxfs_ail *ailp, struct myxfs_log_item *lip);
void myxfs_ail_update_finish(struct myxfs_ail *ailp, myxfs_lsn_t old_lsn)
			__releases(ailp->ail_lock);
void myxfs_trans_ail_delete(struct myxfs_log_item *lip, int shutdown_type);

static inline void myxfs_ail_push(struct myxfs_ail *ailp)
{
	wake_up_process(ailp->ail_task);
}

static inline void myxfs_ail_push_all(struct myxfs_ail *ailp)
{
	if (!test_and_set_bit(MYXFS_AIL_OPSTATE_PUSH_ALL, &ailp->ail_opstate))
		myxfs_ail_push(ailp);
}

static inline myxfs_lsn_t myxfs_ail_get_push_target(struct myxfs_ail *ailp)
{
	return READ_ONCE(ailp->ail_target);
}

void			myxfs_ail_push_all_sync(struct myxfs_ail *ailp);
myxfs_lsn_t		myxfs_ail_min_lsn(struct myxfs_ail *ailp);

struct myxfs_log_item *	myxfs_trans_ail_cursor_first(struct myxfs_ail *ailp,
					struct myxfs_ail_cursor *cur,
					myxfs_lsn_t lsn);
struct myxfs_log_item *	myxfs_trans_ail_cursor_last(struct myxfs_ail *ailp,
					struct myxfs_ail_cursor *cur,
					myxfs_lsn_t lsn);
struct myxfs_log_item *	myxfs_trans_ail_cursor_next(struct myxfs_ail *ailp,
					struct myxfs_ail_cursor *cur);
void			myxfs_trans_ail_cursor_done(struct myxfs_ail_cursor *cur);

void			__myxfs_ail_assign_tail_lsn(struct myxfs_ail *ailp);

static inline void
myxfs_ail_assign_tail_lsn(
	struct myxfs_ail		*ailp)
{

	spin_lock(&ailp->ail_lock);
	__myxfs_ail_assign_tail_lsn(ailp);
	spin_unlock(&ailp->ail_lock);
}

#if BITS_PER_LONG != 64
static inline void
myxfs_trans_ail_copy_lsn(
	struct myxfs_ail	*ailp,
	myxfs_lsn_t	*dst,
	myxfs_lsn_t	*src)
{
	ASSERT(sizeof(myxfs_lsn_t) == 8);	/* don't lock if it shrinks */
	spin_lock(&ailp->ail_lock);
	*dst = *src;
	spin_unlock(&ailp->ail_lock);
}
#else
static inline void
myxfs_trans_ail_copy_lsn(
	struct myxfs_ail	*ailp,
	myxfs_lsn_t	*dst,
	myxfs_lsn_t	*src)
{
	ASSERT(sizeof(myxfs_lsn_t) == 8);
	*dst = *src;
}
#endif

static inline void
myxfs_clear_li_failed(
	struct myxfs_log_item	*lip)
{
	struct myxfs_buf	*bp = lip->li_buf;

	ASSERT(test_bit(MYXFS_LI_IN_AIL, &lip->li_flags));
	lockdep_assert_held(&lip->li_ailp->ail_lock);

	if (test_and_clear_bit(MYXFS_LI_FAILED, &lip->li_flags)) {
		lip->li_buf = NULL;
		myxfs_buf_rele(bp);
	}
}

static inline void
myxfs_set_li_failed(
	struct myxfs_log_item	*lip,
	struct myxfs_buf		*bp)
{
	lockdep_assert_held(&lip->li_ailp->ail_lock);

	if (!test_and_set_bit(MYXFS_LI_FAILED, &lip->li_flags)) {
		myxfs_buf_hold(bp);
		lip->li_buf = bp;
	}
}

#endif	/* __MYXFS_TRANS_PRIV_H__ */
