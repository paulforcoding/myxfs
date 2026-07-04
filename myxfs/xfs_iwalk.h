/* SPDX-License-Identifier: GPL-2.0-or-later */
/*
 * Copyright (C) 2019 Oracle.  All Rights Reserved.
 * Author: Darrick J. Wong <darrick.wong@oracle.com>
 */
#ifndef __MYXFS_IWALK_H__
#define __MYXFS_IWALK_H__

/*
 * Return codes for the inode/inobt walk function are 0 to continue iterating,
 * and non-zero to stop iterating.  Any non-zero value will be passed up to the
 * iwalk or inobt_walk caller.  The special value -ECANCELED can be used to
 * stop iteration, as neither iwalk nor inobt_walk will ever generate that
 * error code on their own.
 */

/* Walk all inodes in the filesystem starting from @startino. */
typedef int (*myxfs_iwalk_fn)(struct myxfs_mount *mp, struct myxfs_trans *tp,
			    myxfs_ino_t ino, void *data);

int myxfs_iwalk(struct myxfs_mount *mp, struct myxfs_trans *tp, myxfs_ino_t startino,
		unsigned int flags, myxfs_iwalk_fn iwalk_fn,
		unsigned int inode_records, void *data);
int myxfs_iwalk_threaded(struct myxfs_mount *mp, myxfs_ino_t startino,
		unsigned int flags, myxfs_iwalk_fn iwalk_fn,
		unsigned int inode_records, bool poll, void *data);

/* Only iterate within the same AG as @startino. */
#define MYXFS_IWALK_SAME_AG	(1U << 0)

#define MYXFS_IWALK_FLAGS_ALL	(MYXFS_IWALK_SAME_AG)

/* Walk all inode btree records in the filesystem starting from @startino. */
typedef int (*myxfs_inobt_walk_fn)(struct myxfs_mount *mp, struct myxfs_trans *tp,
				 myxfs_agnumber_t agno,
				 const struct myxfs_inobt_rec_incore *irec,
				 void *data);

int myxfs_inobt_walk(struct myxfs_mount *mp, struct myxfs_trans *tp,
		myxfs_ino_t startino, unsigned int flags,
		myxfs_inobt_walk_fn inobt_walk_fn, unsigned int inobt_records,
		void *data);

#endif /* __MYXFS_IWALK_H__ */
