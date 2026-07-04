/* SPDX-License-Identifier: GPL-2.0-or-later */
/*
 * Copyright (c) 2018-2024 Oracle.  All Rights Reserved.
 * Author: Darrick J. Wong <djwong@kernel.org>
 */
#ifndef __MYXFS_METAFILE_H__
#define __MYXFS_METAFILE_H__

/* All metadata files must have these flags set. */
#define MYXFS_METAFILE_DIFLAGS	(MYXFS_DIFLAG_IMMUTABLE | \
				 MYXFS_DIFLAG_SYNC | \
				 MYXFS_DIFLAG_NOATIME | \
				 MYXFS_DIFLAG_NODUMP | \
				 MYXFS_DIFLAG_NODEFRAG)

/* All metadata directories must have these flags set. */
#define MYXFS_METADIR_DIFLAGS	(MYXFS_METAFILE_DIFLAGS | \
				 MYXFS_DIFLAG_NOSYMLINKS)

void myxfs_metafile_set_iflag(struct myxfs_trans *tp, struct myxfs_inode *ip,
		enum myxfs_metafile_type metafile_type);
void myxfs_metafile_clear_iflag(struct myxfs_trans *tp, struct myxfs_inode *ip);

/* Code specific to kernel/userspace; must be provided externally. */

int myxfs_trans_metafile_iget(struct myxfs_trans *tp, myxfs_ino_t ino,
		enum myxfs_metafile_type metafile_type, struct myxfs_inode **ipp);
int myxfs_metafile_iget(struct myxfs_mount *mp, myxfs_ino_t ino,
		enum myxfs_metafile_type metafile_type, struct myxfs_inode **ipp);

#endif /* __MYXFS_METAFILE_H__ */
