// SPDX-License-Identifier: GPL-2.0
/*
 * Copyright (c) 2000-2003 Silicon Graphics, Inc.
 * All Rights Reserved.
 */
#ifndef __MYXFS_DQUOT_ITEM_H__
#define __MYXFS_DQUOT_ITEM_H__

struct myxfs_dquot;
struct myxfs_trans;
struct myxfs_mount;

struct myxfs_dq_logitem {
	struct myxfs_log_item	qli_item;	/* common portion */
	struct myxfs_dquot	*qli_dquot;	/* dquot ptr */
	myxfs_lsn_t		qli_flush_lsn;	/* lsn at last flush */

	/*
	 * We use this spinlock to coordinate access to the li_buf pointer in
	 * the log item and the qli_dirty flag.
	 */
	spinlock_t		qli_lock;
	bool			qli_dirty;	/* dirtied since last flush? */
};

void myxfs_qm_dquot_logitem_init(struct myxfs_dquot *dqp);

#endif	/* __MYXFS_DQUOT_ITEM_H__ */
