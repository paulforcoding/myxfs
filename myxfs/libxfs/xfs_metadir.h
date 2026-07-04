/* SPDX-License-Identifier: GPL-2.0-or-later */
/*
 * Copyright (c) 2018-2024 Oracle.  All Rights Reserved.
 * Author: Darrick J. Wong <djwong@kernel.org>
 */
#ifndef __MYXFS_METADIR_H__
#define __MYXFS_METADIR_H__

/* Cleanup widget for metadata inode creation and deletion. */
struct myxfs_metadir_update {
	/* Parent directory */
	struct myxfs_inode	*dp;

	/* Path to metadata file */
	const char		*path;

	/* Parent pointer update context */
	struct myxfs_parent_args	*ppargs;

	/* Child metadata file */
	struct myxfs_inode	*ip;

	struct myxfs_trans	*tp;

	enum myxfs_metafile_type	metafile_type;

	unsigned int		dp_locked:1;
	unsigned int		ip_locked:1;
};

int myxfs_metadir_load(struct myxfs_trans *tp, struct myxfs_inode *dp,
		const char *path, enum myxfs_metafile_type metafile_type,
		struct myxfs_inode **ipp);

int myxfs_metadir_start_create(struct myxfs_metadir_update *upd);
int myxfs_metadir_create(struct myxfs_metadir_update *upd, umode_t mode);

int myxfs_metadir_start_link(struct myxfs_metadir_update *upd);
int myxfs_metadir_link(struct myxfs_metadir_update *upd);

int myxfs_metadir_commit(struct myxfs_metadir_update *upd);
void myxfs_metadir_cancel(struct myxfs_metadir_update *upd, int error);

int myxfs_metadir_mkdir(struct myxfs_inode *dp, const char *path,
		struct myxfs_inode **ipp);

#endif /* __MYXFS_METADIR_H__ */
