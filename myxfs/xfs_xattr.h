// SPDX-License-Identifier: GPL-2.0
/*
 * Copyright (c) 2000-2005 Silicon Graphics, Inc.
 * All Rights Reserved.
 */
#ifndef __MYXFS_XATTR_H__
#define __MYXFS_XATTR_H__

enum myxfs_attr_update;
int myxfs_attr_change(struct myxfs_da_args *args, enum myxfs_attr_update op);

extern const struct xattr_handler * const myxfs_xattr_handlers[];

#endif /* __MYXFS_XATTR_H__ */
