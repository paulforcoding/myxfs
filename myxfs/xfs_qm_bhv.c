// SPDX-License-Identifier: GPL-2.0
/*
 * Copyright (c) 2000-2006 Silicon Graphics, Inc.
 * All Rights Reserved.
 */
#include "xfs.h"
#include "xfs_fs.h"
#include "xfs_shared.h"
#include "xfs_format.h"
#include "xfs_log_format.h"
#include "xfs_trans_resv.h"
#include "xfs_mount.h"
#include "xfs_quota.h"
#include "xfs_inode.h"
#include "xfs_trans.h"
#include "xfs_qm.h"


STATIC void
myxfs_fill_statvfs_from_dquot(
	struct kstatfs		*statp,
	struct myxfs_inode	*ip,
	struct myxfs_dquot	*dqp)
{
	struct myxfs_dquot_res	*blkres = &dqp->q_blk;
	uint64_t		limit;

	if (MYXFS_IS_REALTIME_MOUNT(ip->i_mount) &&
	    (ip->i_diflags & (MYXFS_DIFLAG_RTINHERIT | MYXFS_DIFLAG_REALTIME)))
		blkres = &dqp->q_rtb;

	limit = blkres->softlimit ?
		blkres->softlimit :
		blkres->hardlimit;
	if (limit) {
		uint64_t	remaining = 0;

		if (limit > blkres->reserved)
			remaining = limit - blkres->reserved;

		statp->f_blocks = min(statp->f_blocks, limit);
		statp->f_bfree = min(statp->f_bfree, remaining);
		statp->f_bavail = min(statp->f_bavail, remaining);
	}

	limit = dqp->q_ino.softlimit ?
		dqp->q_ino.softlimit :
		dqp->q_ino.hardlimit;
	if (limit) {
		uint64_t	remaining = 0;

		if (limit > dqp->q_ino.reserved)
			remaining = limit - dqp->q_ino.reserved;

		statp->f_files = min(statp->f_files, limit);
		statp->f_ffree = min(statp->f_ffree, remaining);
	}
}


/*
 * Directory tree accounting is implemented using project quotas, where
 * the project identifier is inherited from parent directories.
 * A statvfs (df, etc.) of a directory that is using project quota should
 * return a statvfs of the project, not the entire filesystem.
 * This makes such trees appear as if they are filesystems in themselves.
 */
void
myxfs_qm_statvfs(
	struct myxfs_inode	*ip,
	struct kstatfs		*statp)
{
	struct myxfs_mount	*mp = ip->i_mount;
	struct myxfs_dquot	*dqp;

	if (!myxfs_qm_dqget(mp, ip->i_projid, MYXFS_DQTYPE_PROJ, false, &dqp)) {
		myxfs_fill_statvfs_from_dquot(statp, ip, dqp);
		myxfs_qm_dqput(dqp);
	}
}

STATIC int
myxfs_qm_validate_state_change(
	struct myxfs_mount	*mp,
	uint			uqd,
	uint			gqd,
	uint			pqd)
{
	int state;

	/* Is quota state changing? */
	state = ((uqd && !MYXFS_IS_UQUOTA_ON(mp)) ||
		(!uqd &&  MYXFS_IS_UQUOTA_ON(mp)) ||
		 (gqd && !MYXFS_IS_GQUOTA_ON(mp)) ||
		(!gqd &&  MYXFS_IS_GQUOTA_ON(mp)) ||
		 (pqd && !MYXFS_IS_PQUOTA_ON(mp)) ||
		(!pqd &&  MYXFS_IS_PQUOTA_ON(mp)));

	return  state &&
		(myxfs_dev_is_read_only(mp, "changing quota state") ||
		myxfs_has_norecovery(mp));
}

int
myxfs_qm_newmount(
	myxfs_mount_t	*mp,
	uint		*needquotamount,
	uint		*quotaflags)
{
	uint		quotaondisk;
	uint		uquotaondisk = 0, gquotaondisk = 0, pquotaondisk = 0;

	quotaondisk = myxfs_has_quota(mp) &&
				(mp->m_sb.sb_qflags & MYXFS_ALL_QUOTA_ACCT);

	if (quotaondisk) {
		uquotaondisk = mp->m_sb.sb_qflags & MYXFS_UQUOTA_ACCT;
		pquotaondisk = mp->m_sb.sb_qflags & MYXFS_PQUOTA_ACCT;
		gquotaondisk = mp->m_sb.sb_qflags & MYXFS_GQUOTA_ACCT;
	}

	/*
	 * If the device itself is read-only and/or in norecovery
	 * mode, we can't allow the user to change the state of
	 * quota on the mount - this would generate a transaction
	 * on the ro device, which would lead to an I/O error and
	 * shutdown.
	 */

	if (myxfs_qm_validate_state_change(mp, uquotaondisk,
			    gquotaondisk, pquotaondisk)) {

		if (myxfs_has_metadir(mp))
			myxfs_warn(mp,
		"metadir enabled, please mount without any quota mount options");
		else
			myxfs_warn(mp, "please mount with%s%s%s%s.",
				(!quotaondisk ? "out quota" : ""),
				(uquotaondisk ? " usrquota" : ""),
				(gquotaondisk ? " grpquota" : ""),
				(pquotaondisk ? " prjquota" : ""));
		return -EPERM;
	}

	if (MYXFS_IS_QUOTA_ON(mp) || quotaondisk) {
		/*
		 * Call mount_quotas at this point only if we won't have to do
		 * a quotacheck.
		 */
		if (quotaondisk && !MYXFS_QM_NEED_QUOTACHECK(mp)) {
			/*
			 * If an error occurred, qm_mount_quotas code
			 * has already disabled quotas. So, just finish
			 * mounting, and get on with the boring life
			 * without disk quotas.
			 */
			myxfs_qm_mount_quotas(mp);
		} else {
			/*
			 * Clear the quota flags, but remember them. This
			 * is so that the quota code doesn't get invoked
			 * before we're ready. This can happen when an
			 * inode goes inactive and wants to free blocks,
			 * or via myxfs_log_mount_finish.
			 */
			*needquotamount = true;
			*quotaflags = mp->m_qflags;
			mp->m_qflags = 0;
		}
	}

	return 0;
}

/*
 * If the sysadmin didn't provide any quota mount options, restore the quota
 * accounting and enforcement state from the ondisk superblock.  Only do this
 * for metadir filesystems because this is a behavior change.
 */
void
myxfs_qm_resume_quotaon(
	struct myxfs_mount	*mp)
{
	if (!myxfs_has_metadir(mp))
		return;
	if (myxfs_has_norecovery(mp))
		return;

	mp->m_qflags = mp->m_sb.sb_qflags & (MYXFS_ALL_QUOTA_ACCT |
					     MYXFS_ALL_QUOTA_ENFD);
}
