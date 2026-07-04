/* SPDX-License-Identifier: GPL-2.0-or-later */
/*
 * Copyright (C) 2019 Oracle.  All Rights Reserved.
 * Author: Darrick J. Wong <darrick.wong@oracle.com>
 */
#ifndef __MYXFS_PWORK_H__
#define __MYXFS_PWORK_H__

struct myxfs_pwork;
struct myxfs_mount;

typedef int (*myxfs_pwork_work_fn)(struct myxfs_mount *mp, struct myxfs_pwork *pwork);

/*
 * Parallel work coordination structure.
 */
struct myxfs_pwork_ctl {
	struct workqueue_struct	*wq;
	struct myxfs_mount	*mp;
	myxfs_pwork_work_fn	work_fn;
	struct wait_queue_head	poll_wait;
	atomic_t		nr_work;
	int			error;
};

/*
 * Embed this parallel work control item inside your own work structure,
 * then queue work with it.
 */
struct myxfs_pwork {
	struct work_struct	work;
	struct myxfs_pwork_ctl	*pctl;
};

#define MYXFS_PWORK_SINGLE_THREADED	{ .pctl = NULL }

/* Have we been told to abort? */
static inline bool
myxfs_pwork_ctl_want_abort(
	struct myxfs_pwork_ctl	*pctl)
{
	return pctl && pctl->error;
}

/* Have we been told to abort? */
static inline bool
myxfs_pwork_want_abort(
	struct myxfs_pwork	*pwork)
{
	return myxfs_pwork_ctl_want_abort(pwork->pctl);
}

int myxfs_pwork_init(struct myxfs_mount *mp, struct myxfs_pwork_ctl *pctl,
		myxfs_pwork_work_fn work_fn, const char *tag);
void myxfs_pwork_queue(struct myxfs_pwork_ctl *pctl, struct myxfs_pwork *pwork);
int myxfs_pwork_destroy(struct myxfs_pwork_ctl *pctl);
void myxfs_pwork_poll(struct myxfs_pwork_ctl *pctl);

#endif /* __MYXFS_PWORK_H__ */
