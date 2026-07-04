// SPDX-License-Identifier: GPL-2.0
/*
 * Copyright (c) 2000-2003,2005 Silicon Graphics, Inc.
 * All Rights Reserved.
 */
#ifndef __MYXFS_IOPS_H__
#define __MYXFS_IOPS_H__

struct myxfs_inode;

extern ssize_t myxfs_vn_listxattr(struct dentry *, char *data, size_t size);

int myxfs_vn_setattr_size(struct mnt_idmap *idmap,
		struct dentry *dentry, struct iattr *vap);

int myxfs_inode_init_security(struct inode *inode, struct inode *dir,
		const struct qstr *qstr);

extern void myxfs_setup_inode(struct myxfs_inode *ip);
extern void myxfs_setup_iops(struct myxfs_inode *ip);
extern void myxfs_diflags_to_iflags(struct myxfs_inode *ip, bool init);

#endif /* __MYXFS_IOPS_H__ */
