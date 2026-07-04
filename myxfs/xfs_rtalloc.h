// SPDX-License-Identifier: GPL-2.0
/*
 * Copyright (c) 2000-2003,2005 Silicon Graphics, Inc.
 * All Rights Reserved.
 */
#ifndef __MYXFS_RTALLOC_H__
#define	__MYXFS_RTALLOC_H__

/* kernel only definitions and functions */

struct myxfs_mount;
struct myxfs_trans;

#ifdef CONFIG_XFS_RT
/* rtgroup superblock initialization */
int myxfs_rtmount_readsb(struct myxfs_mount *mp);
void myxfs_rtmount_freesb(struct myxfs_mount *mp);

/*
 * Initialize realtime fields in the mount structure.
 */
int					/* error */
myxfs_rtmount_init(
	struct myxfs_mount	*mp);	/* file system mount structure */
void
myxfs_rtunmount_inodes(
	struct myxfs_mount	*mp);

/*
 * Get the bitmap and summary inodes into the mount structure
 * at mount time.
 */
int					/* error */
myxfs_rtmount_inodes(
	struct myxfs_mount	*mp);	/* file system mount structure */

/*
 * Grow the realtime area of the filesystem.
 */
int
myxfs_growfs_rt(
	struct myxfs_mount	*mp,	/* file system mount structure */
	myxfs_growfs_rt_t		*in);	/* user supplied growfs struct */

int myxfs_rtalloc_reinit_frextents(struct myxfs_mount *mp);
#else
# define myxfs_growfs_rt(mp,in)				(-ENOSYS)
# define myxfs_rtalloc_reinit_frextents(m)		(0)
# define myxfs_rtmount_readsb(mp)				(0)
# define myxfs_rtmount_freesb(mp)				((void)0)
static inline int		/* error */
myxfs_rtmount_init(
	myxfs_mount_t	*mp)	/* file system mount structure */
{
	if (mp->m_sb.sb_rblocks == 0)
		return 0;

	myxfs_warn(mp, "Not built with CONFIG_XFS_RT");
	return -ENOSYS;
}
# define myxfs_rtmount_inodes(m)  (((mp)->m_sb.sb_rblocks == 0)? 0 : (-ENOSYS))
# define myxfs_rtunmount_inodes(m)
#endif	/* CONFIG_XFS_RT */

#endif	/* __MYXFS_RTALLOC_H__ */
