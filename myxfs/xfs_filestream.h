// SPDX-License-Identifier: GPL-2.0
/*
 * Copyright (c) 2006-2007 Silicon Graphics, Inc.
 * All Rights Reserved.
 */
#ifndef __MYXFS_FILESTREAM_H__
#define __MYXFS_FILESTREAM_H__

struct myxfs_mount;
struct myxfs_inode;
struct myxfs_bmalloca;
struct myxfs_alloc_arg;

int myxfs_filestream_mount(struct myxfs_mount *mp);
void myxfs_filestream_unmount(struct myxfs_mount *mp);
void myxfs_filestream_deassociate(struct myxfs_inode *ip);
int myxfs_filestream_select_ag(struct myxfs_bmalloca *ap,
		struct myxfs_alloc_arg *args, myxfs_extlen_t *blen);

static inline int
myxfs_inode_is_filestream(
	struct myxfs_inode	*ip)
{
	return myxfs_has_filestreams(ip->i_mount) ||
		(ip->i_diflags & MYXFS_DIFLAG_FILESTREAM);
}

#endif /* __MYXFS_FILESTREAM_H__ */
