// SPDX-License-Identifier: GPL-2.0
/*
 * Copyright (c) 2012 Red Hat, Inc. All rights reserved.
 */
#ifndef __MYXFS_SYMLINK_H
#define __MYXFS_SYMLINK_H 1

/* Kernel only symlink definitions */

int myxfs_symlink(struct mnt_idmap *idmap, struct myxfs_inode *dp,
		struct myxfs_name *link_name, const char *target_path,
		umode_t mode, struct myxfs_inode **ipp);
int myxfs_readlink(struct myxfs_inode *ip, char *link);
int myxfs_inactive_symlink(struct myxfs_inode *ip);

#endif /* __MYXFS_SYMLINK_H */
