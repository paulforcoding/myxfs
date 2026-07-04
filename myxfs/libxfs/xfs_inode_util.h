/* SPDX-License-Identifier: GPL-2.0 */
/*
 * Copyright (c) 2000-2003,2005 Silicon Graphics, Inc.
 * All Rights Reserved.
 */
#ifndef	__MYXFS_INODE_UTIL_H__
#define	__MYXFS_INODE_UTIL_H__

struct myxfs_icluster;

uint16_t	myxfs_flags2diflags(struct myxfs_inode *ip, unsigned int xflags);
uint64_t	myxfs_flags2diflags2(struct myxfs_inode *ip, unsigned int xflags);
uint32_t	myxfs_dic2xflags(struct myxfs_inode *ip);
uint32_t	myxfs_ip2xflags(struct myxfs_inode *ip);

prid_t		myxfs_get_initial_prid(struct myxfs_inode *dp);

/*
 * File creation context.
 *
 * Due to our only partial reliance on the VFS to propagate uid and gid values
 * according to accepted Unix behaviors, callers must initialize idmap to the
 * correct idmapping structure to get the correct inheritance behaviors when
 * MYXFS_MOUNT_GRPID is set.
 *
 * To create files detached from the directory tree (e.g. quota inodes), set
 * idmap to NULL.  To create a tree root, set pip to NULL.
 */
struct myxfs_icreate_args {
	struct mnt_idmap	*idmap;
	struct myxfs_inode	*pip;	/* parent inode or null */
	dev_t			rdev;
	umode_t			mode;

#define MYXFS_ICREATE_TMPFILE	(1U << 0)  /* create an unlinked file */
#define MYXFS_ICREATE_INIT_XATTRS	(1U << 1)  /* will set xattrs immediately */
#define MYXFS_ICREATE_UNLINKABLE	(1U << 2)  /* cannot link into dir tree */
	uint16_t		flags;
};

/*
 * Flags for myxfs_trans_ichgtime().
 */
#define	MYXFS_ICHGTIME_MOD	0x1	/* data fork modification timestamp */
#define	MYXFS_ICHGTIME_CHG	0x2	/* inode field change timestamp */
#define	MYXFS_ICHGTIME_CREATE	0x4	/* inode create timestamp */
#define	MYXFS_ICHGTIME_ACCESS	0x8	/* last access timestamp */
void myxfs_trans_ichgtime(struct myxfs_trans *tp, struct myxfs_inode *ip, int flags);

void myxfs_inode_init(struct myxfs_trans *tp, const struct myxfs_icreate_args *args,
		struct myxfs_inode *ip);

int myxfs_inode_uninit(struct myxfs_trans *tp, struct myxfs_perag *pag,
		struct myxfs_inode *ip, struct myxfs_icluster *xic);

int myxfs_iunlink(struct myxfs_trans *tp, struct myxfs_inode *ip);
int myxfs_iunlink_remove(struct myxfs_trans *tp, struct myxfs_perag *pag,
		struct myxfs_inode *ip);
int myxfs_droplink(struct myxfs_trans *tp, struct myxfs_inode *ip);
void myxfs_bumplink(struct myxfs_trans *tp, struct myxfs_inode *ip);

#endif /* __MYXFS_INODE_UTIL_H__ */
