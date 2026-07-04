// SPDX-License-Identifier: GPL-2.0
/*
 * Copyright (c) 2000-2005 Silicon Graphics, Inc.
 * All Rights Reserved.
 */
#ifndef __MYXFS_DQUOT_H__
#define __MYXFS_DQUOT_H__

/*
 * Dquots are structures that hold quota information about a user or a group,
 * much like inodes are for files. In fact, dquots share many characteristics
 * with inodes. However, dquots can also be a centralized resource, relative
 * to a collection of inodes. In this respect, dquots share some characteristics
 * of the superblock.
 * MYXFS dquots exploit both those in its algorithms. They make every attempt
 * to not be a bottleneck when quotas are on and have minimal impact, if any,
 * when quotas are off.
 */

struct myxfs_mount;
struct myxfs_trans;

enum {
	MYXFS_QLOWSP_1_PCNT = 0,
	MYXFS_QLOWSP_3_PCNT,
	MYXFS_QLOWSP_5_PCNT,
	MYXFS_QLOWSP_MAX
};

struct myxfs_dquot_res {
	/* Total resources allocated and reserved. */
	myxfs_qcnt_t		reserved;

	/* Total resources allocated. */
	myxfs_qcnt_t		count;

	/* Absolute and preferred limits. */
	myxfs_qcnt_t		hardlimit;
	myxfs_qcnt_t		softlimit;

	/*
	 * For root dquots, this is the default grace period, in seconds.
	 * Otherwise, this is when the quota grace period expires,
	 * in seconds since the Unix epoch.
	 */
	time64_t		timer;
};

static inline bool
myxfs_dquot_res_over_limits(
	const struct myxfs_dquot_res	*qres)
{
	if ((qres->softlimit && qres->softlimit < qres->reserved) ||
	    (qres->hardlimit && qres->hardlimit < qres->reserved))
		return true;
	return false;
}

struct myxfs_dquot_pre {
	myxfs_qcnt_t		q_prealloc_lo_wmark;
	myxfs_qcnt_t		q_prealloc_hi_wmark;
	int64_t			q_low_space[MYXFS_QLOWSP_MAX];
};

/*
 * The incore dquot structure
 */
struct myxfs_dquot {
	struct list_head	q_lru;
	struct myxfs_mount	*q_mount;
	myxfs_dqtype_t		q_type;
	uint16_t		q_flags;
	myxfs_dqid_t		q_id;
	uint			q_nrefs;
	int			q_bufoffset;
	myxfs_daddr_t		q_blkno;
	myxfs_fileoff_t		q_fileoffset;

	struct myxfs_dquot_res	q_blk;	/* regular blocks */
	struct myxfs_dquot_res	q_ino;	/* inodes */
	struct myxfs_dquot_res	q_rtb;	/* realtime blocks */

	struct myxfs_dq_logitem	q_logitem;

	struct myxfs_dquot_pre	q_blk_prealloc;
	struct myxfs_dquot_pre	q_rtb_prealloc;

	struct mutex		q_qlock;
	struct completion	q_flush;
	atomic_t		q_pincount;
	struct wait_queue_head	q_pinwait;
};

/*
 * Lock hierarchy for q_qlock:
 *	MYXFS_QLOCK_NORMAL is the implicit default,
 *	MYXFS_QLOCK_NESTED is the dquot with the higher id in myxfs_dqlock2
 */
enum {
	MYXFS_QLOCK_NORMAL = 0,
	MYXFS_QLOCK_NESTED,
};

/*
 * Manage the q_flush completion queue embedded in the dquot. This completion
 * queue synchronizes processes attempting to flush the in-core dquot back to
 * disk.
 */
static inline void myxfs_dqflock(struct myxfs_dquot *dqp)
{
	wait_for_completion(&dqp->q_flush);
}

static inline bool myxfs_dqflock_nowait(struct myxfs_dquot *dqp)
{
	return try_wait_for_completion(&dqp->q_flush);
}

static inline void myxfs_dqfunlock(struct myxfs_dquot *dqp)
{
	complete(&dqp->q_flush);
}

static inline int myxfs_dqlock_nowait(struct myxfs_dquot *dqp)
{
	return mutex_trylock(&dqp->q_qlock);
}

static inline void myxfs_dqlock(struct myxfs_dquot *dqp)
{
	mutex_lock(&dqp->q_qlock);
}

static inline void myxfs_dqunlock(struct myxfs_dquot *dqp)
{
	mutex_unlock(&dqp->q_qlock);
}

static inline int
myxfs_dquot_type(const struct myxfs_dquot *dqp)
{
	return dqp->q_type & MYXFS_DQTYPE_REC_MASK;
}

static inline int myxfs_this_quota_on(struct myxfs_mount *mp, myxfs_dqtype_t type)
{
	switch (type) {
	case MYXFS_DQTYPE_USER:
		return MYXFS_IS_UQUOTA_ON(mp);
	case MYXFS_DQTYPE_GROUP:
		return MYXFS_IS_GQUOTA_ON(mp);
	case MYXFS_DQTYPE_PROJ:
		return MYXFS_IS_PQUOTA_ON(mp);
	default:
		return 0;
	}
}

static inline struct myxfs_dquot *myxfs_inode_dquot(
	struct myxfs_inode	*ip,
	myxfs_dqtype_t		type)
{
	switch (type) {
	case MYXFS_DQTYPE_USER:
		return ip->i_udquot;
	case MYXFS_DQTYPE_GROUP:
		return ip->i_gdquot;
	case MYXFS_DQTYPE_PROJ:
		return ip->i_pdquot;
	default:
		return NULL;
	}
}

/* Decide if the dquot's limits are actually being enforced. */
static inline bool
myxfs_dquot_is_enforced(
	const struct myxfs_dquot	*dqp)
{
	switch (myxfs_dquot_type(dqp)) {
	case MYXFS_DQTYPE_USER:
		return MYXFS_IS_UQUOTA_ENFORCED(dqp->q_mount);
	case MYXFS_DQTYPE_GROUP:
		return MYXFS_IS_GQUOTA_ENFORCED(dqp->q_mount);
	case MYXFS_DQTYPE_PROJ:
		return MYXFS_IS_PQUOTA_ENFORCED(dqp->q_mount);
	}
	ASSERT(0);
	return false;
}

/*
 * Check whether a dquot is under low free space conditions. We assume the quota
 * is enabled and enforced.
 */
static inline bool myxfs_dquot_lowsp(struct myxfs_dquot *dqp)
{
	int64_t freesp;

	freesp = dqp->q_blk.hardlimit - dqp->q_blk.reserved;
	if (freesp < dqp->q_blk_prealloc.q_low_space[MYXFS_QLOWSP_1_PCNT])
		return true;

	freesp = dqp->q_rtb.hardlimit - dqp->q_rtb.reserved;
	if (freesp < dqp->q_rtb_prealloc.q_low_space[MYXFS_QLOWSP_1_PCNT])
		return true;

	return false;
}

void myxfs_dquot_to_disk(struct myxfs_disk_dquot *ddqp, struct myxfs_dquot *dqp);

#define MYXFS_DQ_IS_LOCKED(dqp)	(mutex_is_locked(&((dqp)->q_qlock)))
#define MYXFS_DQ_IS_DIRTY(dqp)	((dqp)->q_flags & MYXFS_DQFLAG_DIRTY)

void		myxfs_qm_dqdestroy(struct myxfs_dquot *dqp);
int		myxfs_qm_dqflush(struct myxfs_dquot *dqp, struct myxfs_buf *bp);
void		myxfs_qm_dqunpin_wait(struct myxfs_dquot *dqp);
void		myxfs_qm_adjust_dqtimers(struct myxfs_dquot *d);
void		myxfs_qm_adjust_dqlimits(struct myxfs_dquot *d);
myxfs_dqid_t	myxfs_qm_id_for_quotatype(struct myxfs_inode *ip,
				myxfs_dqtype_t type);
int		myxfs_qm_dqget(struct myxfs_mount *mp, myxfs_dqid_t id,
				myxfs_dqtype_t type, bool can_alloc,
				struct myxfs_dquot **dqpp);
int		myxfs_qm_dqget_inode(struct myxfs_inode *ip, myxfs_dqtype_t type,
				bool can_alloc, struct myxfs_dquot **dqpp);
int		myxfs_qm_dqget_next(struct myxfs_mount *mp, myxfs_dqid_t id,
				myxfs_dqtype_t type, struct myxfs_dquot **dqpp);
int		myxfs_qm_dqget_uncached(struct myxfs_mount *mp,
				myxfs_dqid_t id, myxfs_dqtype_t type,
				struct myxfs_dquot **dqpp);
void		myxfs_qm_dqput(struct myxfs_dquot *dqp);

void		myxfs_dqlock2(struct myxfs_dquot *, struct myxfs_dquot *);
void		myxfs_dqlockn(struct myxfs_dqtrx *q);

void		myxfs_dquot_set_prealloc_limits(struct myxfs_dquot *);

int myxfs_dquot_attach_buf(struct myxfs_trans *tp, struct myxfs_dquot *dqp);
int myxfs_dquot_use_attached_buf(struct myxfs_dquot *dqp, struct myxfs_buf **bpp);
void myxfs_dquot_detach_buf(struct myxfs_dquot *dqp);

static inline struct myxfs_dquot *myxfs_qm_dqhold(struct myxfs_dquot *dqp)
{
	myxfs_dqlock(dqp);
	dqp->q_nrefs++;
	myxfs_dqunlock(dqp);
	return dqp;
}

time64_t myxfs_dquot_set_timeout(struct myxfs_mount *mp, time64_t timeout);
time64_t myxfs_dquot_set_grace_period(time64_t grace);

void myxfs_qm_init_dquot_blk(struct myxfs_trans *tp, myxfs_dqid_t id, myxfs_dqtype_t
		type, struct myxfs_buf *bp);

#endif /* __MYXFS_DQUOT_H__ */
