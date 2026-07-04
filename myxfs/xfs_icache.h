// SPDX-License-Identifier: GPL-2.0
/*
 * Copyright (c) 2000-2006 Silicon Graphics, Inc.
 * All Rights Reserved.
 */
#ifndef MYXFS_SYNC_H
#define MYXFS_SYNC_H 1

struct myxfs_mount;
struct myxfs_perag;

struct myxfs_icwalk {
	__u32		icw_flags;
	kuid_t		icw_uid;
	kgid_t		icw_gid;
	prid_t		icw_prid;
	__u64		icw_min_file_size;
	long		icw_scan_limit;
};

/* Flags that reflect myxfs_fs_eofblocks functionality. */
#define MYXFS_ICWALK_FLAG_SYNC		(1U << 0) /* sync/wait mode scan */
#define MYXFS_ICWALK_FLAG_UID		(1U << 1) /* filter by uid */
#define MYXFS_ICWALK_FLAG_GID		(1U << 2) /* filter by gid */
#define MYXFS_ICWALK_FLAG_PRID		(1U << 3) /* filter by project id */
#define MYXFS_ICWALK_FLAG_MINFILESIZE	(1U << 4) /* filter by min file size */

#define MYXFS_ICWALK_FLAGS_VALID		(MYXFS_ICWALK_FLAG_SYNC | \
					 MYXFS_ICWALK_FLAG_UID | \
					 MYXFS_ICWALK_FLAG_GID | \
					 MYXFS_ICWALK_FLAG_PRID | \
					 MYXFS_ICWALK_FLAG_MINFILESIZE)

/*
 * Flags for myxfs_iget()
 */
#define MYXFS_IGET_CREATE		(1U << 0)
#define MYXFS_IGET_UNTRUSTED	(1U << 1)
#define MYXFS_IGET_DONTCACHE	(1U << 2)
/* don't read from disk or reinit */
#define MYXFS_IGET_INCORE		(1U << 3)
/* Return -EAGAIN immediately if the inode is unavailable. */
#define MYXFS_IGET_NORETRY	(1U << 4)

int myxfs_iget(struct myxfs_mount *mp, struct myxfs_trans *tp, myxfs_ino_t ino,
	     uint flags, uint lock_flags, myxfs_inode_t **ipp);

/* recovery needs direct inode allocation capability */
struct myxfs_inode * myxfs_inode_alloc(struct myxfs_mount *mp, myxfs_ino_t ino);
void myxfs_inode_free(struct myxfs_inode *ip);

void myxfs_reclaim_worker(struct work_struct *work);

void myxfs_reclaim_inodes(struct myxfs_mount *mp);
long myxfs_reclaim_inodes_count(struct myxfs_mount *mp);
long myxfs_reclaim_inodes_nr(struct myxfs_mount *mp, unsigned long nr_to_scan);

void myxfs_inode_mark_reclaimable(struct myxfs_inode *ip);

int myxfs_blockgc_free_dquots(struct myxfs_mount *mp, struct myxfs_dquot *udqp,
		struct myxfs_dquot *gdqp, struct myxfs_dquot *pdqp,
		unsigned int iwalk_flags);
int myxfs_blockgc_free_quota(struct myxfs_inode *ip, unsigned int iwalk_flags);
int myxfs_blockgc_free_space(struct myxfs_mount *mp, struct myxfs_icwalk *icm);
int myxfs_blockgc_flush_all(struct myxfs_mount *mp);

void myxfs_inode_set_eofblocks_tag(struct myxfs_inode *ip);
void myxfs_inode_clear_eofblocks_tag(struct myxfs_inode *ip);

void myxfs_inode_set_cowblocks_tag(struct myxfs_inode *ip);
void myxfs_inode_clear_cowblocks_tag(struct myxfs_inode *ip);

void myxfs_blockgc_worker(struct work_struct *work);
void myxfs_blockgc_stop(struct myxfs_mount *mp);
void myxfs_blockgc_start(struct myxfs_mount *mp);

void myxfs_inodegc_worker(struct work_struct *work);
void myxfs_inodegc_push(struct myxfs_mount *mp);
int myxfs_inodegc_flush(struct myxfs_mount *mp);
void myxfs_inodegc_stop(struct myxfs_mount *mp);
void myxfs_inodegc_start(struct myxfs_mount *mp);
int myxfs_inodegc_register_shrinker(struct myxfs_mount *mp);

#endif
