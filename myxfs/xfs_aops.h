// SPDX-License-Identifier: GPL-2.0
/*
 * Copyright (c) 2005-2006 Silicon Graphics, Inc.
 * All Rights Reserved.
 */
#ifndef __MYXFS_AOPS_H__
#define __MYXFS_AOPS_H__

extern const struct address_space_operations myxfs_address_space_operations;
extern const struct address_space_operations myxfs_dax_aops;

int	myxfs_setfilesize(struct myxfs_inode *ip, myxfs_off_t offset, size_t size);

#endif /* __MYXFS_AOPS_H__ */
