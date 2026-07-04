// SPDX-License-Identifier: GPL-2.0
/*
 * Copyright (c) 2000-2005 Silicon Graphics, Inc.
 * All Rights Reserved.
 */
#ifndef __MYXFS_FILE_H__
#define __MYXFS_FILE_H__

extern const struct file_operations myxfs_file_operations;
extern const struct file_operations myxfs_dir_file_operations;

bool myxfs_is_falloc_aligned(struct myxfs_inode *ip, loff_t pos,
		long long int len);

#endif /* __MYXFS_FILE_H__ */
