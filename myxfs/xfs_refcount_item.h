// SPDX-License-Identifier: GPL-2.0+
/*
 * Copyright (C) 2016 Oracle.  All Rights Reserved.
 * Author: Darrick J. Wong <darrick.wong@oracle.com>
 */
#ifndef	__MYXFS_REFCOUNT_ITEM_H__
#define	__MYXFS_REFCOUNT_ITEM_H__

/*
 * There are (currently) two pairs of refcount btree redo item types:
 * increase and decrease.  The log items for these are CUI (refcount
 * update intent) and CUD (refcount update done).  The redo item type
 * is encoded in the flags field of each myxfs_map_extent.
 *
 * *I items should be recorded in the *first* of a series of rolled
 * transactions, and the *D items should be recorded in the same
 * transaction that records the associated refcountbt updates.
 *
 * Should the system crash after the commit of the first transaction
 * but before the commit of the final transaction in a series, log
 * recovery will use the redo information recorded by the intent items
 * to replay the refcountbt metadata updates.
 */

/* kernel only CUI/CUD definitions */

struct myxfs_mount;
struct kmem_cache;

/*
 * Max number of extents in fast allocation path.
 */
#define	MYXFS_CUI_MAX_FAST_EXTENTS	16

/*
 * This is the "refcount update intent" log item.  It is used to log
 * the fact that some reverse mappings need to change.  It is used in
 * conjunction with the "refcount update done" log item described
 * below.
 *
 * These log items follow the same rules as struct myxfs_efi_log_item;
 * see the comments about that structure (in myxfs_extfree_item.h) for
 * more details.
 */
struct myxfs_cui_log_item {
	struct myxfs_log_item		cui_item;
	atomic_t			cui_refcount;
	atomic_t			cui_next_extent;
	struct myxfs_cui_log_format	cui_format;
};

static inline size_t
myxfs_cui_log_item_sizeof(
	unsigned int		nr)
{
	return offsetof(struct myxfs_cui_log_item, cui_format) +
			myxfs_cui_log_format_sizeof(nr);
}

/*
 * This is the "refcount update done" log item.  It is used to log the
 * fact that some refcountbt updates mentioned in an earlier cui item
 * have been performed.
 */
struct myxfs_cud_log_item {
	struct myxfs_log_item		cud_item;
	struct myxfs_cui_log_item		*cud_cuip;
	struct myxfs_cud_log_format	cud_format;
};

extern struct kmem_cache	*myxfs_cui_cache;
extern struct kmem_cache	*myxfs_cud_cache;

struct myxfs_refcount_intent;

void myxfs_refcount_defer_add(struct myxfs_trans *tp,
		struct myxfs_refcount_intent *ri);

#endif	/* __MYXFS_REFCOUNT_ITEM_H__ */
