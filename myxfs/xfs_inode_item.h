// SPDX-License-Identifier: GPL-2.0
/*
 * Copyright (c) 2000,2005 Silicon Graphics, Inc.
 * All Rights Reserved.
 */
#ifndef	__MYXFS_INODE_ITEM_H__
#define	__MYXFS_INODE_ITEM_H__

/* kernel only definitions */

struct myxfs_buf;
struct myxfs_bmbt_rec;
struct myxfs_inode;
struct myxfs_mount;

struct myxfs_inode_log_item {
	struct myxfs_log_item	ili_item;	   /* common portion */
	struct myxfs_inode	*ili_inode;	   /* inode ptr */
	unsigned short		ili_lock_flags;	   /* inode lock flags */
	unsigned int		ili_dirty_flags;   /* dirty in current tx */
	/*
	 * The ili_lock protects the interactions between the dirty state and
	 * the flush state of the inode log item. This allows us to do atomic
	 * modifications of multiple state fields without having to hold a
	 * specific inode lock to serialise them.
	 *
	 * We need atomic changes between inode dirtying, inode flushing and
	 * inode completion, but these all hold different combinations of
	 * ILOCK and IFLUSHING and hence we need some other method of
	 * serialising updates to the flush state.
	 */
	spinlock_t		ili_lock;	   /* flush state lock */
	unsigned int		ili_last_fields;   /* fields when flushed */
	unsigned int		ili_fields;	   /* fields to be logged */
	myxfs_lsn_t		ili_flush_lsn;	   /* lsn at last flush */

	/*
	 * We record the sequence number for every inode modification, as
	 * well as those that only require fdatasync operations for data
	 * integrity. This allows optimisation of the O_DSYNC/fdatasync path
	 * without needing to track what modifications the journal is currently
	 * carrying for the inode. These are protected by the above ili_lock.
	 */
	myxfs_csn_t		ili_commit_seq;	   /* last transaction commit */
	myxfs_csn_t		ili_datasync_seq;  /* for datasync optimisation */
};

static inline int myxfs_inode_clean(struct myxfs_inode *ip)
{
	return !ip->i_itemp || !(ip->i_itemp->ili_fields & MYXFS_ILOG_ALL);
}

extern void myxfs_inode_item_init(struct myxfs_inode *, struct myxfs_mount *);
extern void myxfs_inode_item_destroy(struct myxfs_inode *);
extern void myxfs_iflush_abort(struct myxfs_inode *);
extern void myxfs_iflush_shutdown_abort(struct myxfs_inode *);
extern int myxfs_inode_item_format_convert(myxfs_log_iovec_t *,
					 struct myxfs_inode_log_format *);

extern struct kmem_cache	*myxfs_ili_cache;

#endif	/* __MYXFS_INODE_ITEM_H__ */
