// SPDX-License-Identifier: GPL-2.0
/*
 * Copyright (c) 2000-2005 Silicon Graphics, Inc.
 * All Rights Reserved.
 */
#ifndef __MYXFS_QM_H__
#define __MYXFS_QM_H__

#include "xfs_dquot_item.h"
#include "xfs_dquot.h"

struct myxfs_inode;

extern struct kmem_cache	*myxfs_dqtrx_cache;

/*
 * Number of bmaps that we ask from bmapi when doing a quotacheck.
 * We make this restriction to keep the memory usage to a minimum.
 */
#define MYXFS_DQITER_MAP_SIZE	10

#define MYXFS_IS_DQUOT_UNINITIALIZED(dqp) ( \
	!dqp->q_blk.hardlimit && \
	!dqp->q_blk.softlimit && \
	!dqp->q_rtb.hardlimit && \
	!dqp->q_rtb.softlimit && \
	!dqp->q_ino.hardlimit && \
	!dqp->q_ino.softlimit && \
	!dqp->q_blk.count && \
	!dqp->q_rtb.count && \
	!dqp->q_ino.count)

struct myxfs_quota_limits {
	myxfs_qcnt_t		hard;	/* default hard limit */
	myxfs_qcnt_t		soft;	/* default soft limit */
	time64_t		time;	/* limit for timers */
};

/* Defaults for each quota type: time limits, warn limits, usage limits */
struct myxfs_def_quota {
	struct myxfs_quota_limits	blk;
	struct myxfs_quota_limits	ino;
	struct myxfs_quota_limits	rtb;
};

/*
 * Various quota information for individual filesystems.
 * The mount structure keeps a pointer to this.
 */
struct myxfs_quotainfo {
	struct radix_tree_root	qi_uquota_tree;
	struct radix_tree_root	qi_gquota_tree;
	struct radix_tree_root	qi_pquota_tree;
	struct mutex		qi_tree_lock;
	struct myxfs_inode	*qi_uquotaip;	/* user quota inode */
	struct myxfs_inode	*qi_gquotaip;	/* group quota inode */
	struct myxfs_inode	*qi_pquotaip;	/* project quota inode */
	struct myxfs_inode	*qi_dirip;	/* quota metadir */
	struct list_lru		qi_lru;
	int			qi_dquots;
	struct mutex		qi_quotaofflock;/* to serialize quotaoff */
	myxfs_filblks_t		qi_dqchunklen;	/* # BBs in a chunk of dqs */
	uint			qi_dqperchunk;	/* # ondisk dq in above chunk */
	struct myxfs_def_quota	qi_usr_default;
	struct myxfs_def_quota	qi_grp_default;
	struct myxfs_def_quota	qi_prj_default;
	struct shrinker		*qi_shrinker;

	/* Minimum and maximum quota expiration timestamp values. */
	time64_t		qi_expiry_min;
	time64_t		qi_expiry_max;

	/* Hook to feed quota counter updates to an active online repair. */
	struct myxfs_hooks	qi_mod_ino_dqtrx_hooks;
	struct myxfs_hooks	qi_apply_dqtrx_hooks;
};

static inline struct radix_tree_root *
myxfs_dquot_tree(
	struct myxfs_quotainfo	*qi,
	myxfs_dqtype_t		type)
{
	switch (type) {
	case MYXFS_DQTYPE_USER:
		return &qi->qi_uquota_tree;
	case MYXFS_DQTYPE_GROUP:
		return &qi->qi_gquota_tree;
	case MYXFS_DQTYPE_PROJ:
		return &qi->qi_pquota_tree;
	default:
		ASSERT(0);
	}
	return NULL;
}

static inline struct myxfs_inode *
myxfs_quota_inode(struct myxfs_mount *mp, myxfs_dqtype_t type)
{
	switch (type) {
	case MYXFS_DQTYPE_USER:
		return mp->m_quotainfo->qi_uquotaip;
	case MYXFS_DQTYPE_GROUP:
		return mp->m_quotainfo->qi_gquotaip;
	case MYXFS_DQTYPE_PROJ:
		return mp->m_quotainfo->qi_pquotaip;
	default:
		ASSERT(0);
	}
	return NULL;
}

/*
 * Parameters for tracking dqtrx changes on behalf of an inode.  The hook
 * function arg parameter is the field being updated.
 */
struct myxfs_mod_ino_dqtrx_params {
	uintptr_t		tx_id;
	myxfs_ino_t		ino;
	myxfs_dqtype_t		q_type;
	myxfs_dqid_t		q_id;
	int64_t			delta;
};

extern void	myxfs_trans_mod_dquot(struct myxfs_trans *tp, struct myxfs_dquot *dqp,
				    uint field, int64_t delta);
extern void	myxfs_trans_dqjoin(struct myxfs_trans *, struct myxfs_dquot *);
extern void	myxfs_trans_log_dquot(struct myxfs_trans *, struct myxfs_dquot *);

/*
 * We keep the usr, grp, and prj dquots separately so that locking will be
 * easier to do at commit time. All transactions that we know of at this point
 * affect no more than two dquots of one type. Hence, the TRANS_MAXDQS value.
 */
enum {
	MYXFS_QM_TRANS_USR = 0,
	MYXFS_QM_TRANS_GRP,
	MYXFS_QM_TRANS_PRJ,
	MYXFS_QM_TRANS_DQTYPES
};
#define MYXFS_QM_TRANS_MAXDQS		5
struct myxfs_dquot_acct {
	struct myxfs_dqtrx	dqs[MYXFS_QM_TRANS_DQTYPES][MYXFS_QM_TRANS_MAXDQS];
};

/*
 * Users are allowed to have a usage exceeding their softlimit for
 * a period this long.
 */
#define MYXFS_QM_BTIMELIMIT	(7 * 24*60*60)          /* 1 week */
#define MYXFS_QM_RTBTIMELIMIT	(7 * 24*60*60)          /* 1 week */
#define MYXFS_QM_ITIMELIMIT	(7 * 24*60*60)          /* 1 week */

extern void		myxfs_qm_destroy_quotainfo(struct myxfs_mount *);

/* quota ops */
extern int		myxfs_qm_scall_trunc_qfiles(struct myxfs_mount *, uint);
extern int		myxfs_qm_scall_getquota(struct myxfs_mount *mp,
					myxfs_dqid_t id,
					myxfs_dqtype_t type,
					struct qc_dqblk *dst);
extern int		myxfs_qm_scall_getquota_next(struct myxfs_mount *mp,
					myxfs_dqid_t *id,
					myxfs_dqtype_t type,
					struct qc_dqblk *dst);
extern int		myxfs_qm_scall_setqlim(struct myxfs_mount *mp,
					myxfs_dqid_t id,
					myxfs_dqtype_t type,
					struct qc_dqblk *newlim);
extern int		myxfs_qm_scall_quotaon(struct myxfs_mount *, uint);
extern int		myxfs_qm_scall_quotaoff(struct myxfs_mount *, uint);

static inline struct myxfs_def_quota *
myxfs_get_defquota(struct myxfs_quotainfo *qi, myxfs_dqtype_t type)
{
	switch (type) {
	case MYXFS_DQTYPE_USER:
		return &qi->qi_usr_default;
	case MYXFS_DQTYPE_GROUP:
		return &qi->qi_grp_default;
	case MYXFS_DQTYPE_PROJ:
		return &qi->qi_prj_default;
	default:
		ASSERT(0);
		return NULL;
	}
}

int myxfs_qm_qino_load(struct myxfs_mount *mp, myxfs_dqtype_t type,
		struct myxfs_inode **ipp);

#endif /* __MYXFS_QM_H__ */
