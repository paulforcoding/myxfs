// SPDX-License-Identifier: GPL-2.0
/*
 * Copyright (c) 2000-2006 Silicon Graphics, Inc.
 * Copyright (c) 2012-2013 Red Hat, Inc.
 * All rights reserved.
 */
#include "xfs.h"
#include "xfs_shared.h"
#include "xfs_fs.h"
#include "xfs_format.h"
#include "xfs_log_format.h"
#include "xfs_trans_resv.h"
#include "xfs_bit.h"
#include "xfs_mount.h"
#include "xfs_dir2.h"
#include "xfs_inode.h"
#include "xfs_bmap.h"
#include "xfs_bmap_btree.h"
#include "xfs_quota.h"
#include "xfs_symlink.h"
#include "xfs_trans_space.h"
#include "xfs_trace.h"
#include "xfs_trans.h"
#include "xfs_ialloc.h"
#include "xfs_error.h"
#include "xfs_health.h"
#include "xfs_symlink_remote.h"
#include "xfs_parent.h"
#include "xfs_defer.h"

int
myxfs_readlink(
	struct myxfs_inode	*ip,
	char			*link)
{
	struct myxfs_mount	*mp = ip->i_mount;
	myxfs_fsize_t		pathlen;
	int			error;

	trace_myxfs_readlink(ip);

	if (myxfs_is_shutdown(mp))
		return -EIO;
	if (myxfs_ifork_zapped(ip, MYXFS_DATA_FORK))
		return -EIO;

	myxfs_ilock(ip, MYXFS_ILOCK_SHARED);

	pathlen = ip->i_disk_size;
	if (!pathlen)
		goto out_corrupt;

	if (pathlen < 0 || pathlen > MYXFS_SYMLINK_MAXLEN) {
		myxfs_alert(mp, "%s: inode (%llu) bad symlink length (%lld)",
			 __func__, (unsigned long long) ip->i_ino,
			 (long long) pathlen);
		ASSERT(0);
		goto out_corrupt;
	}

	if (ip->i_df.if_format == MYXFS_DINODE_FMT_LOCAL) {
		/*
		 * The VFS crashes on a NULL pointer, so return -EFSCORRUPTED
		 * if if_data is junk.
		 */
		if (MYXFS_IS_CORRUPT(ip->i_mount, !ip->i_df.if_data))
			goto out_corrupt;

		memcpy(link, ip->i_df.if_data, pathlen + 1);
		error = 0;
	} else {
		error = myxfs_symlink_remote_read(ip, link);
	}

	myxfs_iunlock(ip, MYXFS_ILOCK_SHARED);
	return error;
 out_corrupt:
	myxfs_iunlock(ip, MYXFS_ILOCK_SHARED);
	myxfs_inode_mark_sick(ip, MYXFS_SICK_INO_SYMLINK);
	return -EFSCORRUPTED;
}

int
myxfs_symlink(
	struct mnt_idmap	*idmap,
	struct myxfs_inode	*dp,
	struct myxfs_name		*link_name,
	const char		*target_path,
	umode_t			mode,
	struct myxfs_inode	**ipp)
{
	struct myxfs_mount	*mp = dp->i_mount;
	struct myxfs_icreate_args	args = {
		.idmap		= idmap,
		.pip		= dp,
		.mode		= S_IFLNK | (mode & ~S_IFMT),
	};
	struct myxfs_dir_update	du = {
		.dp		= dp,
		.name		= link_name,
	};
	struct myxfs_trans	*tp = NULL;
	int			error = 0;
	int			pathlen;
	bool                    unlock_dp_on_error = false;
	myxfs_filblks_t		fs_blocks;
	struct myxfs_dquot	*udqp;
	struct myxfs_dquot	*gdqp;
	struct myxfs_dquot	*pdqp;
	uint			resblks;
	myxfs_ino_t		ino;

	*ipp = NULL;

	trace_myxfs_symlink(dp, link_name);

	if (myxfs_is_shutdown(mp))
		return -EIO;

	/*
	 * Check component lengths of the target path name.
	 */
	pathlen = strlen(target_path);
	if (pathlen >= MYXFS_SYMLINK_MAXLEN)      /* total string too long */
		return -ENAMETOOLONG;
	ASSERT(pathlen > 0);

	/* Make sure that we have allocated dquot(s) on disk. */
	error = myxfs_icreate_dqalloc(&args, &udqp, &gdqp, &pdqp);
	if (error)
		return error;

	/*
	 * The symlink will fit into the inode data fork?
	 * If there are no parent pointers, then there wont't be any attributes.
	 * So we get the whole variable part, and do not need to reserve extra
	 * blocks.  Otherwise, we need to reserve the blocks.
	 */
	if (pathlen <= MYXFS_LITINO(mp) && !myxfs_has_parent(mp))
		fs_blocks = 0;
	else
		fs_blocks = myxfs_symlink_blocks(mp, pathlen);
	resblks = myxfs_symlink_space_res(mp, link_name->len, fs_blocks);

	error = myxfs_parent_start(mp, &du.ppargs);
	if (error)
		goto out_release_dquots;

	error = myxfs_trans_alloc_icreate(mp, &M_RES(mp)->tr_symlink, udqp, gdqp,
			pdqp, resblks, &tp);
	if (error)
		goto out_parent;

	myxfs_ilock(dp, MYXFS_ILOCK_EXCL | MYXFS_ILOCK_PARENT);
	unlock_dp_on_error = true;

	/*
	 * Check whether the directory allows new symlinks or not.
	 */
	if (dp->i_diflags & MYXFS_DIFLAG_NOSYMLINKS) {
		error = -EPERM;
		goto out_trans_cancel;
	}

	/*
	 * Allocate an inode for the symlink.
	 */
	error = myxfs_dialloc(&tp, &args, &ino);
	if (!error)
		error = myxfs_icreate(tp, ino, &args, &du.ip);
	if (error)
		goto out_trans_cancel;

	/*
	 * Now we join the directory inode to the transaction.  We do not do it
	 * earlier because myxfs_dir_ialloc might commit the previous transaction
	 * (and release all the locks).  An error from here on will result in
	 * the transaction cancel unlocking dp so don't do it explicitly in the
	 * error path.
	 */
	myxfs_trans_ijoin(tp, dp, 0);

	/*
	 * Also attach the dquot(s) to it, if applicable.
	 */
	myxfs_qm_vop_create_dqattach(tp, du.ip, udqp, gdqp, pdqp);

	resblks -= MYXFS_IALLOC_SPACE_RES(mp);
	error = myxfs_symlink_write_target(tp, du.ip, du.ip->i_ino, target_path,
			pathlen, fs_blocks, resblks);
	if (error)
		goto out_trans_cancel;
	resblks -= fs_blocks;
	i_size_write(VFS_I(du.ip), du.ip->i_disk_size);

	/*
	 * Create the directory entry for the symlink.
	 */
	error = myxfs_dir_create_child(tp, resblks, &du);
	if (error)
		goto out_trans_cancel;

	/*
	 * If this is a synchronous mount, make sure that the
	 * symlink transaction goes to disk before returning to
	 * the user.
	 */
	if (myxfs_has_wsync(mp) || myxfs_has_dirsync(mp))
		myxfs_trans_set_sync(tp);

	error = myxfs_trans_commit(tp);
	if (error)
		goto out_release_inode;

	myxfs_qm_dqrele(udqp);
	myxfs_qm_dqrele(gdqp);
	myxfs_qm_dqrele(pdqp);

	*ipp = du.ip;
	myxfs_iunlock(du.ip, MYXFS_ILOCK_EXCL);
	myxfs_iunlock(dp, MYXFS_ILOCK_EXCL);
	myxfs_parent_finish(mp, du.ppargs);
	return 0;

out_trans_cancel:
	myxfs_trans_cancel(tp);
out_release_inode:
	/*
	 * Wait until after the current transaction is aborted to finish the
	 * setup of the inode and release the inode.  This prevents recursive
	 * transactions and deadlocks from myxfs_inactive.
	 */
	if (du.ip) {
		myxfs_iunlock(du.ip, MYXFS_ILOCK_EXCL);
		myxfs_finish_inode_setup(du.ip);
		myxfs_irele(du.ip);
	}
out_parent:
	myxfs_parent_finish(mp, du.ppargs);
out_release_dquots:
	myxfs_qm_dqrele(udqp);
	myxfs_qm_dqrele(gdqp);
	myxfs_qm_dqrele(pdqp);

	if (unlock_dp_on_error)
		myxfs_iunlock(dp, MYXFS_ILOCK_EXCL);
	return error;
}

/*
 * Free a symlink that has blocks associated with it.
 *
 * Note: zero length symlinks are not allowed to exist. When we set the size to
 * zero, also change it to a regular file so that it does not get written to
 * disk as a zero length symlink. The inode is on the unlinked list already, so
 * userspace cannot find this inode anymore, so this change is not user visible
 * but allows us to catch corrupt zero-length symlinks in the verifiers.
 */
STATIC int
myxfs_inactive_symlink_rmt(
	struct myxfs_inode	*ip)
{
	struct myxfs_mount	*mp = ip->i_mount;
	struct myxfs_trans	*tp;
	int			error;

	ASSERT(!myxfs_need_iread_extents(&ip->i_df));
	/*
	 * We're freeing a symlink that has some
	 * blocks allocated to it.  Free the
	 * blocks here.  We know that we've got
	 * either 1 or 2 extents and that we can
	 * free them all in one bunmapi call.
	 */
	ASSERT(ip->i_df.if_nextents > 0 && ip->i_df.if_nextents <= 2);

	error = myxfs_trans_alloc(mp, &M_RES(mp)->tr_itruncate, 0, 0, 0, &tp);
	if (error)
		return error;

	myxfs_ilock(ip, MYXFS_ILOCK_EXCL);
	myxfs_trans_ijoin(tp, ip, 0);

	/*
	 * Lock the inode, fix the size, turn it into a regular file and join it
	 * to the transaction.  Hold it so in the normal path, we still have it
	 * locked for the second transaction.  In the error paths we need it
	 * held so the cancel won't rele it, see below.
	 */
	ip->i_disk_size = 0;
	VFS_I(ip)->i_mode = (VFS_I(ip)->i_mode & ~S_IFMT) | S_IFREG;
	myxfs_trans_log_inode(tp, ip, MYXFS_ILOG_CORE);

	error = myxfs_symlink_remote_truncate(tp, ip);
	if (error)
		goto error_trans_cancel;

	error = myxfs_trans_commit(tp);
	if (error) {
		ASSERT(myxfs_is_shutdown(mp));
		goto error_unlock;
	}

	/*
	 * Remove the memory for extent descriptions (just bookkeeping).
	 */
	if (ip->i_df.if_bytes)
		myxfs_idata_realloc(ip, -ip->i_df.if_bytes, MYXFS_DATA_FORK);
	ASSERT(ip->i_df.if_bytes == 0);

	myxfs_iunlock(ip, MYXFS_ILOCK_EXCL);
	return 0;

error_trans_cancel:
	myxfs_trans_cancel(tp);
error_unlock:
	myxfs_iunlock(ip, MYXFS_ILOCK_EXCL);
	return error;
}

/*
 * myxfs_inactive_symlink - free a symlink
 */
int
myxfs_inactive_symlink(
	struct myxfs_inode	*ip)
{
	struct myxfs_mount	*mp = ip->i_mount;
	int			pathlen;

	trace_myxfs_inactive_symlink(ip);

	if (myxfs_is_shutdown(mp))
		return -EIO;

	myxfs_ilock(ip, MYXFS_ILOCK_EXCL);
	pathlen = (int)ip->i_disk_size;
	ASSERT(pathlen);

	if (pathlen <= 0 || pathlen > MYXFS_SYMLINK_MAXLEN) {
		myxfs_alert(mp, "%s: inode (0x%llx) bad symlink length (%d)",
			 __func__, (unsigned long long)ip->i_ino, pathlen);
		myxfs_iunlock(ip, MYXFS_ILOCK_EXCL);
		ASSERT(0);
		myxfs_inode_mark_sick(ip, MYXFS_SICK_INO_SYMLINK);
		return -EFSCORRUPTED;
	}

	/*
	 * Inline fork state gets removed by myxfs_difree() so we have nothing to
	 * do here in that case.
	 */
	if (ip->i_df.if_format == MYXFS_DINODE_FMT_LOCAL) {
		myxfs_iunlock(ip, MYXFS_ILOCK_EXCL);
		return 0;
	}

	myxfs_iunlock(ip, MYXFS_ILOCK_EXCL);

	/* remove the remote symlink */
	return myxfs_inactive_symlink_rmt(ip);
}
