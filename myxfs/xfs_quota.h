// SPDX-License-Identifier: GPL-2.0
/*
 * Copyright (c) 2000-2005 Silicon Graphics, Inc.
 * All Rights Reserved.
 */
#ifndef __MYXFS_QUOTA_H__
#define __MYXFS_QUOTA_H__

#include "xfs_quota_defs.h"

/*
 * Kernel only quota definitions and functions
 */

struct myxfs_trans;
struct myxfs_buf;

/*
 * This check is done typically without holding the inode lock;
 * that may seem racy, but it is harmless in the context that it is used.
 * The inode cannot go inactive as long a reference is kept, and
 * therefore if dquot(s) were attached, they'll stay consistent.
 * If, for example, the ownership of the inode changes while
 * we didn't have the inode locked, the appropriate dquot(s) will be
 * attached atomically.
 */
#define MYXFS_NOT_DQATTACHED(mp, ip) \
	((MYXFS_IS_UQUOTA_ON(mp) && (ip)->i_udquot == NULL) || \
	 (MYXFS_IS_GQUOTA_ON(mp) && (ip)->i_gdquot == NULL) || \
	 (MYXFS_IS_PQUOTA_ON(mp) && (ip)->i_pdquot == NULL))

#define MYXFS_IS_DQDETACHED(ip) \
	((ip)->i_udquot == NULL && \
	 (ip)->i_gdquot == NULL && \
	 (ip)->i_pdquot == NULL)

#define MYXFS_QM_NEED_QUOTACHECK(mp) \
	((MYXFS_IS_UQUOTA_ON(mp) && \
		(mp->m_sb.sb_qflags & MYXFS_UQUOTA_CHKD) == 0) || \
	 (MYXFS_IS_GQUOTA_ON(mp) && \
		(mp->m_sb.sb_qflags & MYXFS_GQUOTA_CHKD) == 0) || \
	 (MYXFS_IS_PQUOTA_ON(mp) && \
		(mp->m_sb.sb_qflags & MYXFS_PQUOTA_CHKD) == 0))

static inline uint
myxfs_quota_chkd_flag(
	myxfs_dqtype_t		type)
{
	switch (type) {
	case MYXFS_DQTYPE_USER:
		return MYXFS_UQUOTA_CHKD;
	case MYXFS_DQTYPE_GROUP:
		return MYXFS_GQUOTA_CHKD;
	case MYXFS_DQTYPE_PROJ:
		return MYXFS_PQUOTA_CHKD;
	default:
		return 0;
	}
}

/*
 * The structure kept inside the myxfs_trans_t keep track of dquot changes
 * within a transaction and apply them later.
 */
struct myxfs_dqtrx {
	struct myxfs_dquot *qt_dquot;	  /* the dquot this refers to */

	uint64_t	qt_blk_res;	  /* blks reserved on a dquot */
	int64_t		qt_bcount_delta;  /* dquot blk count changes */
	int64_t		qt_delbcnt_delta; /* delayed dquot blk count changes */

	uint64_t	qt_rtblk_res;	  /* # blks reserved on a dquot */
	uint64_t	qt_rtblk_res_used;/* # blks used from reservation */
	int64_t		qt_rtbcount_delta;/* dquot realtime blk changes */
	int64_t		qt_delrtb_delta;  /* delayed RT blk count changes */

	uint64_t	qt_ino_res;	  /* inode reserved on a dquot */
	uint64_t	qt_ino_res_used;  /* inodes used from the reservation */
	int64_t		qt_icount_delta;  /* dquot inode count changes */
};

enum myxfs_apply_dqtrx_type {
	MYXFS_APPLY_DQTRX_COMMIT = 0,
	MYXFS_APPLY_DQTRX_UNRESERVE,
};

/*
 * Parameters for applying dqtrx changes to a dquot.  The hook function arg
 * parameter is enum myxfs_apply_dqtrx_type.
 */
struct myxfs_apply_dqtrx_params {
	uintptr_t		tx_id;
	myxfs_ino_t		ino;
	myxfs_dqtype_t		q_type;
	myxfs_dqid_t		q_id;
};

#ifdef CONFIG_XFS_QUOTA
extern void myxfs_trans_dup_dqinfo(struct myxfs_trans *, struct myxfs_trans *);
extern void myxfs_trans_free_dqinfo(struct myxfs_trans *);
extern void myxfs_trans_mod_dquot_byino(struct myxfs_trans *, struct myxfs_inode *,
		uint, int64_t);
extern void myxfs_trans_apply_dquot_deltas(struct myxfs_trans *);
void myxfs_trans_unreserve_and_mod_dquots(struct myxfs_trans *tp,
		bool already_locked);
int myxfs_trans_reserve_quota_nblks(struct myxfs_trans *tp, struct myxfs_inode *ip,
		int64_t dblocks, int64_t rblocks, bool force);
extern int myxfs_trans_reserve_quota_bydquots(struct myxfs_trans *,
		struct myxfs_mount *, struct myxfs_dquot *,
		struct myxfs_dquot *, struct myxfs_dquot *, int64_t, long, uint);
int myxfs_trans_reserve_quota_icreate(struct myxfs_trans *tp,
		struct myxfs_dquot *udqp, struct myxfs_dquot *gdqp,
		struct myxfs_dquot *pdqp, int64_t dblocks);

extern int myxfs_qm_vop_dqalloc(struct myxfs_inode *, kuid_t, kgid_t,
		prid_t, uint, struct myxfs_dquot **, struct myxfs_dquot **,
		struct myxfs_dquot **);
extern void myxfs_qm_vop_create_dqattach(struct myxfs_trans *, struct myxfs_inode *,
		struct myxfs_dquot *, struct myxfs_dquot *, struct myxfs_dquot *);
extern int myxfs_qm_vop_rename_dqattach(struct myxfs_inode **);
extern struct myxfs_dquot *myxfs_qm_vop_chown(struct myxfs_trans *,
		struct myxfs_inode *, struct myxfs_dquot **, struct myxfs_dquot *);
extern int myxfs_qm_dqattach(struct myxfs_inode *);
extern int myxfs_qm_dqattach_locked(struct myxfs_inode *ip, bool doalloc);
extern void myxfs_qm_dqdetach(struct myxfs_inode *);
extern void myxfs_qm_dqrele(struct myxfs_dquot *);
extern void myxfs_qm_statvfs(struct myxfs_inode *, struct kstatfs *);
extern int myxfs_qm_newmount(struct myxfs_mount *, uint *, uint *);
void myxfs_qm_resume_quotaon(struct myxfs_mount *mp);
extern void myxfs_qm_mount_quotas(struct myxfs_mount *);
extern void myxfs_qm_unmount(struct myxfs_mount *);
extern void myxfs_qm_unmount_quotas(struct myxfs_mount *);
bool myxfs_inode_near_dquot_enforcement(struct myxfs_inode *ip, myxfs_dqtype_t type);
int myxfs_quota_reserve_blkres(struct myxfs_inode *ip, int64_t blocks);

# ifdef CONFIG_XFS_LIVE_HOOKS
void myxfs_trans_mod_ino_dquot(struct myxfs_trans *tp, struct myxfs_inode *ip,
		struct myxfs_dquot *dqp, unsigned int field, int64_t delta);

struct myxfs_quotainfo;

struct myxfs_dqtrx_hook {
	struct myxfs_hook		mod_hook;
	struct myxfs_hook		apply_hook;
};

void myxfs_dqtrx_hook_disable(void);
void myxfs_dqtrx_hook_enable(void);

int myxfs_dqtrx_hook_add(struct myxfs_quotainfo *qi, struct myxfs_dqtrx_hook *hook);
void myxfs_dqtrx_hook_del(struct myxfs_quotainfo *qi, struct myxfs_dqtrx_hook *hook);
void myxfs_dqtrx_hook_setup(struct myxfs_dqtrx_hook *hook, notifier_fn_t mod_fn,
		notifier_fn_t apply_fn);
# else
#  define myxfs_trans_mod_ino_dquot(tp, ip, dqp, field, delta) \
		myxfs_trans_mod_dquot((tp), (dqp), (field), (delta))
# endif /* CONFIG_XFS_LIVE_HOOKS */

#else
static inline int
myxfs_qm_vop_dqalloc(struct myxfs_inode *ip, kuid_t kuid, kgid_t kgid,
		prid_t prid, uint flags, struct myxfs_dquot **udqp,
		struct myxfs_dquot **gdqp, struct myxfs_dquot **pdqp)
{
	*udqp = NULL;
	*gdqp = NULL;
	*pdqp = NULL;
	return 0;
}
#define myxfs_trans_dup_dqinfo(tp, tp2)
#define myxfs_trans_free_dqinfo(tp)
static inline void myxfs_trans_mod_dquot_byino(struct myxfs_trans *tp,
		struct myxfs_inode *ip, uint field, int64_t delta)
{
}
#define myxfs_trans_apply_dquot_deltas(tp)
#define myxfs_trans_unreserve_and_mod_dquots(tp, a)
static inline int myxfs_trans_reserve_quota_nblks(struct myxfs_trans *tp,
		struct myxfs_inode *ip, int64_t dblocks, int64_t rblocks,
		bool force)
{
	return 0;
}
static inline int myxfs_trans_reserve_quota_bydquots(struct myxfs_trans *tp,
		struct myxfs_mount *mp, struct myxfs_dquot *udqp,
		struct myxfs_dquot *gdqp, struct myxfs_dquot *pdqp,
		int64_t nblks, long nions, uint flags)
{
	return 0;
}

static inline int
myxfs_trans_reserve_quota_icreate(struct myxfs_trans *tp, struct myxfs_dquot *udqp,
		struct myxfs_dquot *gdqp, struct myxfs_dquot *pdqp, int64_t dblocks)
{
	return 0;
}

#define myxfs_qm_vop_create_dqattach(tp, ip, u, g, p)
#define myxfs_qm_vop_rename_dqattach(it)					(0)
#define myxfs_qm_vop_chown(tp, ip, old, new)				(NULL)
#define myxfs_qm_dqattach(ip)						(0)
#define myxfs_qm_dqattach_locked(ip, fl)					(0)
#define myxfs_qm_dqdetach(ip)
#define myxfs_qm_dqrele(d)			do { (d) = (d); } while(0)
#define myxfs_qm_statvfs(ip, s)			do { } while(0)
#define myxfs_qm_newmount(mp, a, b)					(0)
#define myxfs_qm_resume_quotaon(mp)		((void)0)
#define myxfs_qm_mount_quotas(mp)
#define myxfs_qm_unmount(mp)
#define myxfs_qm_unmount_quotas(mp)
#define myxfs_inode_near_dquot_enforcement(ip, type)			(false)

static inline int myxfs_quota_reserve_blkres(struct myxfs_inode *ip, int64_t blocks)
{
	return 0;
}

# ifdef CONFIG_XFS_LIVE_HOOKS
#  define myxfs_dqtrx_hook_enable()		((void)0)
#  define myxfs_dqtrx_hook_disable()		((void)0)
# endif /* CONFIG_XFS_LIVE_HOOKS */

#endif /* CONFIG_XFS_QUOTA */

static inline void
myxfs_quota_unreserve_blkres(struct myxfs_inode *ip, uint64_t blocks)
{
	/* don't return an error as unreserving quotas can't fail */
	myxfs_quota_reserve_blkres(ip, -(int64_t)blocks);
}

extern int myxfs_mount_reset_sbqflags(struct myxfs_mount *);

#endif	/* __MYXFS_QUOTA_H__ */
