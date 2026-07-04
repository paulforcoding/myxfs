// SPDX-License-Identifier: GPL-2.0
/*
 * Copyright (c) 2000-2006 Silicon Graphics, Inc.
 * Copyright (c) 2013 Red Hat, Inc.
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
#include "xfs_qm.h"
#include "xfs_error.h"
#include "xfs_health.h"
#include "xfs_metadir.h"
#include "xfs_metafile.h"

int
myxfs_calc_dquots_per_chunk(
	unsigned int		nbblks)	/* basic block units */
{
	ASSERT(nbblks > 0);
	return BBTOB(nbblks) / sizeof(struct myxfs_dqblk);
}

/*
 * Do some primitive error checking on ondisk dquot data structures.
 *
 * The myxfs_dqblk structure /contains/ the myxfs_disk_dquot structure;
 * we verify them separately because at some points we have only the
 * smaller myxfs_disk_dquot structure available.
 */

myxfs_failaddr_t
myxfs_dquot_verify(
	struct myxfs_mount	*mp,
	struct myxfs_disk_dquot	*ddq,
	myxfs_dqid_t		id)	/* used only during quotacheck */
{
	__u8			ddq_type;

	/*
	 * We can encounter an uninitialized dquot buffer for 2 reasons:
	 * 1. If we crash while deleting the quotainode(s), and those blks got
	 *    used for user data. This is because we take the path of regular
	 *    file deletion; however, the size field of quotainodes is never
	 *    updated, so all the tricks that we play in itruncate_finish
	 *    don't quite matter.
	 *
	 * 2. We don't play the quota buffers when there's a quotaoff logitem.
	 *    But the allocation will be replayed so we'll end up with an
	 *    uninitialized quota block.
	 *
	 * This is all fine; things are still consistent, and we haven't lost
	 * any quota information. Just don't complain about bad dquot blks.
	 */
	if (ddq->d_magic != cpu_to_be16(MYXFS_DQUOT_MAGIC))
		return __this_address;
	if (ddq->d_version != MYXFS_DQUOT_VERSION)
		return __this_address;

	if (ddq->d_type & ~MYXFS_DQTYPE_ANY)
		return __this_address;
	ddq_type = ddq->d_type & MYXFS_DQTYPE_REC_MASK;
	if (ddq_type != MYXFS_DQTYPE_USER &&
	    ddq_type != MYXFS_DQTYPE_PROJ &&
	    ddq_type != MYXFS_DQTYPE_GROUP)
		return __this_address;

	if ((ddq->d_type & MYXFS_DQTYPE_BIGTIME) &&
	    !myxfs_has_bigtime(mp))
		return __this_address;

	if ((ddq->d_type & MYXFS_DQTYPE_BIGTIME) && !ddq->d_id)
		return __this_address;

	if (id != -1 && id != be32_to_cpu(ddq->d_id))
		return __this_address;

	if (!ddq->d_id)
		return NULL;

	if (ddq->d_blk_softlimit &&
	    be64_to_cpu(ddq->d_bcount) > be64_to_cpu(ddq->d_blk_softlimit) &&
	    !ddq->d_btimer)
		return __this_address;

	if (ddq->d_ino_softlimit &&
	    be64_to_cpu(ddq->d_icount) > be64_to_cpu(ddq->d_ino_softlimit) &&
	    !ddq->d_itimer)
		return __this_address;

	if (ddq->d_rtb_softlimit &&
	    be64_to_cpu(ddq->d_rtbcount) > be64_to_cpu(ddq->d_rtb_softlimit) &&
	    !ddq->d_rtbtimer)
		return __this_address;

	return NULL;
}

myxfs_failaddr_t
myxfs_dqblk_verify(
	struct myxfs_mount	*mp,
	struct myxfs_dqblk	*dqb,
	myxfs_dqid_t		id)	/* used only during quotacheck */
{
	if (myxfs_has_crc(mp) &&
	    !uuid_equal(&dqb->dd_uuid, &mp->m_sb.sb_meta_uuid))
		return __this_address;

	return myxfs_dquot_verify(mp, &dqb->dd_diskdq, id);
}

/*
 * Do some primitive error checking on ondisk dquot data structures.
 */
void
myxfs_dqblk_repair(
	struct myxfs_mount	*mp,
	struct myxfs_dqblk	*dqb,
	myxfs_dqid_t		id,
	myxfs_dqtype_t		type)
{
	/*
	 * Typically, a repair is only requested by quotacheck.
	 */
	ASSERT(id != -1);
	memset(dqb, 0, sizeof(struct myxfs_dqblk));

	dqb->dd_diskdq.d_magic = cpu_to_be16(MYXFS_DQUOT_MAGIC);
	dqb->dd_diskdq.d_version = MYXFS_DQUOT_VERSION;
	dqb->dd_diskdq.d_type = type;
	dqb->dd_diskdq.d_id = cpu_to_be32(id);

	if (myxfs_has_crc(mp)) {
		uuid_copy(&dqb->dd_uuid, &mp->m_sb.sb_meta_uuid);
		myxfs_update_cksum((char *)dqb, sizeof(struct myxfs_dqblk),
				 MYXFS_DQUOT_CRC_OFF);
	}
}

STATIC bool
myxfs_dquot_buf_verify_crc(
	struct myxfs_mount	*mp,
	struct myxfs_buf		*bp,
	bool			readahead)
{
	struct myxfs_dqblk	*d = (struct myxfs_dqblk *)bp->b_addr;
	int			ndquots;
	int			i;

	if (!myxfs_has_crc(mp))
		return true;

	/*
	 * if we are in log recovery, the quota subsystem has not been
	 * initialised so we have no quotainfo structure. In that case, we need
	 * to manually calculate the number of dquots in the buffer.
	 */
	if (mp->m_quotainfo)
		ndquots = mp->m_quotainfo->qi_dqperchunk;
	else
		ndquots = myxfs_calc_dquots_per_chunk(bp->b_length);

	for (i = 0; i < ndquots; i++, d++) {
		if (!myxfs_verify_cksum((char *)d, sizeof(struct myxfs_dqblk),
				 MYXFS_DQUOT_CRC_OFF)) {
			if (!readahead)
				myxfs_buf_verifier_error(bp, -EFSBADCRC, __func__,
					d, sizeof(*d), __this_address);
			return false;
		}
	}
	return true;
}

STATIC myxfs_failaddr_t
myxfs_dquot_buf_verify(
	struct myxfs_mount	*mp,
	struct myxfs_buf		*bp,
	bool			readahead)
{
	struct myxfs_dqblk	*dqb = bp->b_addr;
	myxfs_failaddr_t		fa;
	myxfs_dqid_t		id = 0;
	int			ndquots;
	int			i;

	/*
	 * if we are in log recovery, the quota subsystem has not been
	 * initialised so we have no quotainfo structure. In that case, we need
	 * to manually calculate the number of dquots in the buffer.
	 */
	if (mp->m_quotainfo)
		ndquots = mp->m_quotainfo->qi_dqperchunk;
	else
		ndquots = myxfs_calc_dquots_per_chunk(bp->b_length);

	/*
	 * On the first read of the buffer, verify that each dquot is valid.
	 * We don't know what the id of the dquot is supposed to be, just that
	 * they should be increasing monotonically within the buffer. If the
	 * first id is corrupt, then it will fail on the second dquot in the
	 * buffer so corruptions could point to the wrong dquot in this case.
	 */
	for (i = 0; i < ndquots; i++) {
		struct myxfs_disk_dquot	*ddq;

		ddq = &dqb[i].dd_diskdq;

		if (i == 0)
			id = be32_to_cpu(ddq->d_id);

		fa = myxfs_dqblk_verify(mp, &dqb[i], id + i);
		if (fa) {
			if (!readahead)
				myxfs_buf_verifier_error(bp, -EFSCORRUPTED,
					__func__, &dqb[i],
					sizeof(struct myxfs_dqblk), fa);
			return fa;
		}
	}

	return NULL;
}

static myxfs_failaddr_t
myxfs_dquot_buf_verify_struct(
	struct myxfs_buf		*bp)
{
	struct myxfs_mount	*mp = bp->b_mount;

	return myxfs_dquot_buf_verify(mp, bp, false);
}

static void
myxfs_dquot_buf_read_verify(
	struct myxfs_buf		*bp)
{
	struct myxfs_mount	*mp = bp->b_mount;

	if (!myxfs_dquot_buf_verify_crc(mp, bp, false))
		return;
	myxfs_dquot_buf_verify(mp, bp, false);
}

/*
 * readahead errors are silent and simply leave the buffer as !done so a real
 * read will then be run with the myxfs_dquot_buf_ops verifier. See
 * myxfs_inode_buf_verify() for why we use EIO and ~XBF_DONE here rather than
 * reporting the failure.
 */
static void
myxfs_dquot_buf_readahead_verify(
	struct myxfs_buf	*bp)
{
	struct myxfs_mount	*mp = bp->b_mount;

	if (!myxfs_dquot_buf_verify_crc(mp, bp, true) ||
	    myxfs_dquot_buf_verify(mp, bp, true) != NULL) {
		myxfs_buf_ioerror(bp, -EIO);
		bp->b_flags &= ~XBF_DONE;
	}
}

/*
 * we don't calculate the CRC here as that is done when the dquot is flushed to
 * the buffer after the update is done. This ensures that the dquot in the
 * buffer always has an up-to-date CRC value.
 */
static void
myxfs_dquot_buf_write_verify(
	struct myxfs_buf		*bp)
{
	struct myxfs_mount	*mp = bp->b_mount;

	myxfs_dquot_buf_verify(mp, bp, false);
}

const struct myxfs_buf_ops myxfs_dquot_buf_ops = {
	.name = "myxfs_dquot",
	.magic16 = { cpu_to_be16(MYXFS_DQUOT_MAGIC),
		     cpu_to_be16(MYXFS_DQUOT_MAGIC) },
	.verify_read = myxfs_dquot_buf_read_verify,
	.verify_write = myxfs_dquot_buf_write_verify,
	.verify_struct = myxfs_dquot_buf_verify_struct,
};

const struct myxfs_buf_ops myxfs_dquot_buf_ra_ops = {
	.name = "myxfs_dquot_ra",
	.magic16 = { cpu_to_be16(MYXFS_DQUOT_MAGIC),
		     cpu_to_be16(MYXFS_DQUOT_MAGIC) },
	.verify_read = myxfs_dquot_buf_readahead_verify,
	.verify_write = myxfs_dquot_buf_write_verify,
};

/* Convert an on-disk timer value into an incore timer value. */
time64_t
myxfs_dquot_from_disk_ts(
	struct myxfs_disk_dquot	*ddq,
	__be32			dtimer)
{
	uint32_t		t = be32_to_cpu(dtimer);

	if (t != 0 && (ddq->d_type & MYXFS_DQTYPE_BIGTIME))
		return myxfs_dq_bigtime_to_unix(t);

	return t;
}

/* Convert an incore timer value into an on-disk timer value. */
__be32
myxfs_dquot_to_disk_ts(
	struct myxfs_dquot	*dqp,
	time64_t		timer)
{
	uint32_t		t = timer;

	if (timer != 0 && (dqp->q_type & MYXFS_DQTYPE_BIGTIME))
		t = myxfs_dq_unix_to_bigtime(timer);

	return cpu_to_be32(t);
}

inline unsigned int
myxfs_dqinode_sick_mask(myxfs_dqtype_t type)
{
	switch (type) {
	case MYXFS_DQTYPE_USER:
		return MYXFS_SICK_FS_UQUOTA;
	case MYXFS_DQTYPE_GROUP:
		return MYXFS_SICK_FS_GQUOTA;
	case MYXFS_DQTYPE_PROJ:
		return MYXFS_SICK_FS_PQUOTA;
	}

	ASSERT(0);
	return 0;
}

/*
 * Load the inode for a given type of quota, assuming that the sb fields have
 * been sorted out.  This is not true when switching quota types on a V4
 * filesystem, so do not use this function for that.  If metadir is enabled,
 * @dp must be the /quota metadir.
 *
 * Returns -ENOENT if the quota inode field is NULLFSINO; 0 and an inode on
 * success; or a negative errno.
 */
int
myxfs_dqinode_load(
	struct myxfs_trans	*tp,
	struct myxfs_inode	*dp,
	myxfs_dqtype_t		type,
	struct myxfs_inode	**ipp)
{
	struct myxfs_mount	*mp = tp->t_mountp;
	struct myxfs_inode	*ip;
	enum myxfs_metafile_type	metafile_type = myxfs_dqinode_metafile_type(type);
	int			error;

	if (!myxfs_has_metadir(mp)) {
		myxfs_ino_t	ino;

		switch (type) {
		case MYXFS_DQTYPE_USER:
			ino = mp->m_sb.sb_uquotino;
			break;
		case MYXFS_DQTYPE_GROUP:
			ino = mp->m_sb.sb_gquotino;
			break;
		case MYXFS_DQTYPE_PROJ:
			ino = mp->m_sb.sb_pquotino;
			break;
		default:
			ASSERT(0);
			return -EFSCORRUPTED;
		}

		/* Should have set 0 to NULLFSINO when loading superblock */
		if (ino == NULLFSINO)
			return -ENOENT;

		error = myxfs_trans_metafile_iget(tp, ino, metafile_type, &ip);
	} else {
		error = myxfs_metadir_load(tp, dp, myxfs_dqinode_path(type),
				metafile_type, &ip);
		if (error == -ENOENT)
			return error;
	}
	if (error) {
		if (myxfs_metadata_is_sick(error))
			myxfs_fs_mark_sick(mp, myxfs_dqinode_sick_mask(type));
		return error;
	}

	if (MYXFS_IS_CORRUPT(mp, ip->i_df.if_format != MYXFS_DINODE_FMT_EXTENTS &&
			       ip->i_df.if_format != MYXFS_DINODE_FMT_BTREE)) {
		myxfs_irele(ip);
		myxfs_fs_mark_sick(mp, myxfs_dqinode_sick_mask(type));
		return -EFSCORRUPTED;
	}

	if (MYXFS_IS_CORRUPT(mp, ip->i_projid != 0)) {
		myxfs_irele(ip);
		myxfs_fs_mark_sick(mp, myxfs_dqinode_sick_mask(type));
		return -EFSCORRUPTED;
	}

	*ipp = ip;
	return 0;
}

/* Create a metadata directory quota inode. */
int
myxfs_dqinode_metadir_create(
	struct myxfs_inode		*dp,
	myxfs_dqtype_t			type,
	struct myxfs_inode		**ipp)
{
	struct myxfs_metadir_update	upd = {
		.dp			= dp,
		.metafile_type		= myxfs_dqinode_metafile_type(type),
		.path			= myxfs_dqinode_path(type),
	};
	int				error;

	error = myxfs_metadir_start_create(&upd);
	if (error)
		return error;

	error = myxfs_metadir_create(&upd, S_IFREG);
	if (error)
		return error;

	myxfs_trans_log_inode(upd.tp, upd.ip, MYXFS_ILOG_CORE);

	error = myxfs_metadir_commit(&upd);
	if (error)
		return error;

	myxfs_finish_inode_setup(upd.ip);
	*ipp = upd.ip;
	return 0;
}

#ifndef __KERNEL__
/* Link a metadata directory quota inode. */
int
myxfs_dqinode_metadir_link(
	struct myxfs_inode		*dp,
	myxfs_dqtype_t			type,
	struct myxfs_inode		*ip)
{
	struct myxfs_metadir_update	upd = {
		.dp			= dp,
		.metafile_type		= myxfs_dqinode_metafile_type(type),
		.path			= myxfs_dqinode_path(type),
		.ip			= ip,
	};
	int				error;

	error = myxfs_metadir_start_link(&upd);
	if (error)
		return error;

	error = myxfs_metadir_link(&upd);
	if (error)
		return error;

	myxfs_trans_log_inode(upd.tp, upd.ip, MYXFS_ILOG_CORE);

	return myxfs_metadir_commit(&upd);
}
#endif /* __KERNEL__ */

/* Create the parent directory for all quota inodes and load it. */
int
myxfs_dqinode_mkdir_parent(
	struct myxfs_mount	*mp,
	struct myxfs_inode	**dpp)
{
	if (!mp->m_metadirip) {
		myxfs_fs_mark_sick(mp, MYXFS_SICK_FS_METADIR);
		return -EFSCORRUPTED;
	}

	return myxfs_metadir_mkdir(mp->m_metadirip, "quota", dpp);
}

/*
 * Load the parent directory of all quota inodes.  Pass the inode to the caller
 * because quota functions (e.g. QUOTARM) can be called on the quota files even
 * if quotas are not enabled.
 */
int
myxfs_dqinode_load_parent(
	struct myxfs_trans	*tp,
	struct myxfs_inode	**dpp)
{
	struct myxfs_mount	*mp = tp->t_mountp;

	if (!mp->m_metadirip) {
		myxfs_fs_mark_sick(mp, MYXFS_SICK_FS_METADIR);
		return -EFSCORRUPTED;
	}

	return myxfs_metadir_load(tp, mp->m_metadirip, "quota", MYXFS_METAFILE_DIR,
			dpp);
}
