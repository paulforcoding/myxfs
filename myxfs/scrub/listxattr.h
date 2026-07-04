/* SPDX-License-Identifier: GPL-2.0-or-later */
/*
 * Copyright (c) 2022-2024 Oracle.  All Rights Reserved.
 * Author: Darrick J. Wong <djwong@kernel.org>
 */
#ifndef __MYXFS_SCRUB_LISTXATTR_H__
#define __MYXFS_SCRUB_LISTXATTR_H__

typedef int (*xchk_xattr_fn)(struct myxfs_scrub *sc, struct myxfs_inode *ip,
		unsigned int attr_flags, const unsigned char *name,
		unsigned int namelen, const void *value, unsigned int valuelen,
		void *priv);

typedef int (*xchk_xattrleaf_fn)(struct myxfs_scrub *sc, void *priv);

int xchk_xattr_walk(struct myxfs_scrub *sc, struct myxfs_inode *ip,
		xchk_xattr_fn attr_fn, xchk_xattrleaf_fn leaf_fn, void *priv);

#endif /* __MYXFS_SCRUB_LISTXATTR_H__ */
