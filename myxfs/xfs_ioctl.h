// SPDX-License-Identifier: GPL-2.0
/*
 * Copyright (c) 2008 Silicon Graphics, Inc.
 * All Rights Reserved.
 */
#ifndef __MYXFS_IOCTL_H__
#define __MYXFS_IOCTL_H__

struct myxfs_bstat;
struct myxfs_ibulk;
struct myxfs_inogrp;

int
myxfs_ioc_swapext(
	myxfs_swapext_t	*sxp);

extern int
myxfs_fileattr_get(
	struct dentry		*dentry,
	struct fileattr		*fa);

extern int
myxfs_fileattr_set(
	struct mnt_idmap	*idmap,
	struct dentry		*dentry,
	struct fileattr		*fa);

extern long
myxfs_file_ioctl(
	struct file		*filp,
	unsigned int		cmd,
	unsigned long		p);

extern long
myxfs_file_compat_ioctl(
	struct file		*file,
	unsigned int		cmd,
	unsigned long		arg);

int myxfs_fsbulkstat_one_fmt(struct myxfs_ibulk *breq,
			   const struct myxfs_bulkstat *bstat);
int myxfs_fsinumbers_fmt(struct myxfs_ibulk *breq, const struct myxfs_inumbers *igrp);

#endif
