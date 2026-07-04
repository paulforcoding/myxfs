// SPDX-License-Identifier: GPL-2.0
/*
 * Copyright (c) 2008, Christoph Hellwig
 * All Rights Reserved.
 */
#include "xfs.h"
#include "xfs_shared.h"
#include "xfs_format.h"
#include "xfs_log_format.h"
#include "xfs_trans_resv.h"
#include "xfs_mount.h"
#include "xfs_inode.h"
#include "xfs_quota.h"
#include "xfs_trans.h"
#include "xfs_icache.h"
#include "xfs_qm.h"


static int
myxfs_qm_fill_state(
	struct qc_type_state	*tstate,
	struct myxfs_mount	*mp,
	myxfs_dqtype_t		type)
{
	struct myxfs_inode	*ip;
	struct myxfs_def_quota	*defq;
	int			error;

	error = myxfs_qm_qino_load(mp, type, &ip);
	if (error) {
		tstate->ino = NULLFSINO;
		return error != -ENOENT ? error : 0;
	}

	defq = myxfs_get_defquota(mp->m_quotainfo, type);

	tstate->ino = ip->i_ino;
	tstate->flags |= QCI_SYSFILE;
	tstate->blocks = ip->i_nblocks;
	tstate->nextents = ip->i_df.if_nextents;
	tstate->spc_timelimit = (u32)defq->blk.time;
	tstate->ino_timelimit = (u32)defq->ino.time;
	tstate->rt_spc_timelimit = (u32)defq->rtb.time;
	tstate->spc_warnlimit = 0;
	tstate->ino_warnlimit = 0;
	tstate->rt_spc_warnlimit = 0;
	myxfs_irele(ip);

	return 0;
}

/*
 * Return quota status information, such as enforcements, quota file inode
 * numbers etc.
 */
static int
myxfs_fs_get_quota_state(
	struct super_block	*sb,
	struct qc_state		*state)
{
	struct myxfs_mount	*mp = MYXFS_M(sb);
	struct myxfs_quotainfo	*q = mp->m_quotainfo;
	int			error;

	memset(state, 0, sizeof(*state));
	if (!MYXFS_IS_QUOTA_ON(mp))
		return 0;
	state->s_incoredqs = q->qi_dquots;
	if (MYXFS_IS_UQUOTA_ON(mp))
		state->s_state[USRQUOTA].flags |= QCI_ACCT_ENABLED;
	if (MYXFS_IS_UQUOTA_ENFORCED(mp))
		state->s_state[USRQUOTA].flags |= QCI_LIMITS_ENFORCED;
	if (MYXFS_IS_GQUOTA_ON(mp))
		state->s_state[GRPQUOTA].flags |= QCI_ACCT_ENABLED;
	if (MYXFS_IS_GQUOTA_ENFORCED(mp))
		state->s_state[GRPQUOTA].flags |= QCI_LIMITS_ENFORCED;
	if (MYXFS_IS_PQUOTA_ON(mp))
		state->s_state[PRJQUOTA].flags |= QCI_ACCT_ENABLED;
	if (MYXFS_IS_PQUOTA_ENFORCED(mp))
		state->s_state[PRJQUOTA].flags |= QCI_LIMITS_ENFORCED;

	error = myxfs_qm_fill_state(&state->s_state[USRQUOTA], mp,
			MYXFS_DQTYPE_USER);
	if (error)
		return error;
	error = myxfs_qm_fill_state(&state->s_state[GRPQUOTA], mp,
			MYXFS_DQTYPE_GROUP);
	if (error)
		return error;
	error = myxfs_qm_fill_state(&state->s_state[PRJQUOTA], mp,
			MYXFS_DQTYPE_PROJ);
	if (error)
		return error;
	return 0;
}

STATIC myxfs_dqtype_t
myxfs_quota_type(int type)
{
	switch (type) {
	case USRQUOTA:
		return MYXFS_DQTYPE_USER;
	case GRPQUOTA:
		return MYXFS_DQTYPE_GROUP;
	default:
		return MYXFS_DQTYPE_PROJ;
	}
}

#define MYXFS_QC_SETINFO_MASK (QC_TIMER_MASK)

/*
 * Adjust quota timers & warnings
 */
static int
myxfs_fs_set_info(
	struct super_block	*sb,
	int			type,
	struct qc_info		*info)
{
	struct myxfs_mount	*mp = MYXFS_M(sb);
	struct qc_dqblk		newlim;

	if (sb_rdonly(sb))
		return -EROFS;
	if (!MYXFS_IS_QUOTA_ON(mp))
		return -ENOSYS;
	if (info->i_fieldmask & ~MYXFS_QC_SETINFO_MASK)
		return -EINVAL;
	if ((info->i_fieldmask & MYXFS_QC_SETINFO_MASK) == 0)
		return 0;

	newlim.d_fieldmask = info->i_fieldmask;
	newlim.d_spc_timer = info->i_spc_timelimit;
	newlim.d_ino_timer = info->i_ino_timelimit;
	newlim.d_rt_spc_timer = info->i_rt_spc_timelimit;
	newlim.d_ino_warns = info->i_ino_warnlimit;
	newlim.d_spc_warns = info->i_spc_warnlimit;
	newlim.d_rt_spc_warns = info->i_rt_spc_warnlimit;

	return myxfs_qm_scall_setqlim(mp, 0, myxfs_quota_type(type), &newlim);
}

static unsigned int
myxfs_quota_flags(unsigned int uflags)
{
	unsigned int flags = 0;

	if (uflags & FS_QUOTA_UDQ_ACCT)
		flags |= MYXFS_UQUOTA_ACCT;
	if (uflags & FS_QUOTA_PDQ_ACCT)
		flags |= MYXFS_PQUOTA_ACCT;
	if (uflags & FS_QUOTA_GDQ_ACCT)
		flags |= MYXFS_GQUOTA_ACCT;
	if (uflags & FS_QUOTA_UDQ_ENFD)
		flags |= MYXFS_UQUOTA_ENFD;
	if (uflags & FS_QUOTA_GDQ_ENFD)
		flags |= MYXFS_GQUOTA_ENFD;
	if (uflags & FS_QUOTA_PDQ_ENFD)
		flags |= MYXFS_PQUOTA_ENFD;

	return flags;
}

STATIC int
myxfs_quota_enable(
	struct super_block	*sb,
	unsigned int		uflags)
{
	struct myxfs_mount	*mp = MYXFS_M(sb);

	if (sb_rdonly(sb))
		return -EROFS;
	if (!MYXFS_IS_QUOTA_ON(mp))
		return -ENOSYS;

	return myxfs_qm_scall_quotaon(mp, myxfs_quota_flags(uflags));
}

STATIC int
myxfs_quota_disable(
	struct super_block	*sb,
	unsigned int		uflags)
{
	struct myxfs_mount	*mp = MYXFS_M(sb);

	if (sb_rdonly(sb))
		return -EROFS;
	if (!MYXFS_IS_QUOTA_ON(mp))
		return -ENOSYS;

	return myxfs_qm_scall_quotaoff(mp, myxfs_quota_flags(uflags));
}

STATIC int
myxfs_fs_rm_xquota(
	struct super_block	*sb,
	unsigned int		uflags)
{
	struct myxfs_mount	*mp = MYXFS_M(sb);
	unsigned int		flags = 0;

	if (sb_rdonly(sb))
		return -EROFS;

	if (MYXFS_IS_QUOTA_ON(mp))
		return -EINVAL;

	if (uflags & ~(FS_USER_QUOTA | FS_GROUP_QUOTA | FS_PROJ_QUOTA))
		return -EINVAL;

	if (uflags & FS_USER_QUOTA)
		flags |= MYXFS_QMOPT_UQUOTA;
	if (uflags & FS_GROUP_QUOTA)
		flags |= MYXFS_QMOPT_GQUOTA;
	if (uflags & FS_PROJ_QUOTA)
		flags |= MYXFS_QMOPT_PQUOTA;

	return myxfs_qm_scall_trunc_qfiles(mp, flags);
}

STATIC int
myxfs_fs_get_dqblk(
	struct super_block	*sb,
	struct kqid		qid,
	struct qc_dqblk		*qdq)
{
	struct myxfs_mount	*mp = MYXFS_M(sb);
	myxfs_dqid_t		id;

	if (!MYXFS_IS_QUOTA_ON(mp))
		return -ENOSYS;

	id = from_kqid(&init_user_ns, qid);
	return myxfs_qm_scall_getquota(mp, id, myxfs_quota_type(qid.type), qdq);
}

/* Return quota info for active quota >= this qid */
STATIC int
myxfs_fs_get_nextdqblk(
	struct super_block	*sb,
	struct kqid		*qid,
	struct qc_dqblk		*qdq)
{
	int			ret;
	struct myxfs_mount	*mp = MYXFS_M(sb);
	myxfs_dqid_t		id;

	if (!MYXFS_IS_QUOTA_ON(mp))
		return -ENOSYS;

	id = from_kqid(&init_user_ns, *qid);
	ret = myxfs_qm_scall_getquota_next(mp, &id, myxfs_quota_type(qid->type),
			qdq);
	if (ret)
		return ret;

	/* ID may be different, so convert back what we got */
	*qid = make_kqid(current_user_ns(), qid->type, id);
	return 0;
}

STATIC int
myxfs_fs_set_dqblk(
	struct super_block	*sb,
	struct kqid		qid,
	struct qc_dqblk		*qdq)
{
	struct myxfs_mount	*mp = MYXFS_M(sb);

	if (sb_rdonly(sb))
		return -EROFS;
	if (!MYXFS_IS_QUOTA_ON(mp))
		return -ENOSYS;

	return myxfs_qm_scall_setqlim(mp, from_kqid(&init_user_ns, qid),
				     myxfs_quota_type(qid.type), qdq);
}

const struct quotactl_ops myxfs_quotactl_operations = {
	.get_state		= myxfs_fs_get_quota_state,
	.set_info		= myxfs_fs_set_info,
	.quota_enable		= myxfs_quota_enable,
	.quota_disable		= myxfs_quota_disable,
	.rm_xquota		= myxfs_fs_rm_xquota,
	.get_dqblk		= myxfs_fs_get_dqblk,
	.get_nextdqblk		= myxfs_fs_get_nextdqblk,
	.set_dqblk		= myxfs_fs_set_dqblk,
};
