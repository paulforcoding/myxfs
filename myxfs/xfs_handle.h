// SPDX-License-Identifier: GPL-2.0
/*
 * Copyright (c) 2000-2005 Silicon Graphics, Inc.
 * Copyright (c) 2022-2024 Oracle.
 * All rights reserved.
 */
#ifndef	__MYXFS_HANDLE_H__
#define	__MYXFS_HANDLE_H__

int myxfs_attrlist_by_handle(struct file *parfilp,
		struct myxfs_fsop_attrlist_handlereq __user *p);
int myxfs_attrmulti_by_handle(struct file *parfilp, void __user *arg);

int myxfs_find_handle(unsigned int cmd, struct myxfs_fsop_handlereq *hreq);
int myxfs_open_by_handle(struct file *parfilp, struct myxfs_fsop_handlereq *hreq);
int myxfs_readlink_by_handle(struct file *parfilp,
		struct myxfs_fsop_handlereq *hreq);

int myxfs_ioc_attrmulti_one(struct file *parfilp, struct inode *inode,
		uint32_t opcode, void __user *uname, void __user *value,
		uint32_t *len, uint32_t flags);
int myxfs_ioc_attr_list(struct myxfs_inode *dp, void __user *ubuf,
		      size_t bufsize, int flags,
		      struct myxfs_attrlist_cursor __user *ucursor);

struct dentry *myxfs_handle_to_dentry(struct file *parfilp, void __user *uhandle,
		u32 hlen);

int myxfs_ioc_getparents(struct file *file, struct myxfs_getparents __user *arg);
int myxfs_ioc_getparents_by_handle(struct file *file,
		struct myxfs_getparents_by_handle __user *arg);

#endif	/* __MYXFS_HANDLE_H__ */
