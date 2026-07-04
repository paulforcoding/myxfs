// SPDX-License-Identifier: GPL-2.0+
/*
 * Copyright (C) 2016 Oracle.  All Rights Reserved.
 * Author: Darrick J. Wong <darrick.wong@oracle.com>
 */
#ifndef	__MYXFS_RMAP_ITEM_H__
#define	__MYXFS_RMAP_ITEM_H__

/*
 * There are (currently) three pairs of rmap btree redo item types: map, unmap,
 * and convert.  The common abbreviations for these are RUI (rmap update
 * intent) and RUD (rmap update done).  The redo item type is encoded in the
 * flags field of each myxfs_map_extent.
 *
 * *I items should be recorded in the *first* of a series of rolled
 * transactions, and the *D items should be recorded in the same transaction
 * that records the associated rmapbt updates.  Typically, the first
 * transaction will record a bmbt update, followed by some number of
 * transactions containing rmapbt updates, and finally transactions with any
 * bnobt/cntbt updates.
 *
 * Should the system crash after the commit of the first transaction but
 * before the commit of the final transaction in a series, log recovery will
 * use the redo information recorded by the intent items to replay the
 * (rmapbt/bnobt/cntbt) metadata updates in the non-first transaction.
 */

/* kernel only RUI/RUD definitions */

struct myxfs_mount;
struct kmem_cache;

/*
 * Max number of extents in fast allocation path.
 */
#define	MYXFS_RUI_MAX_FAST_EXTENTS	16

/*
 * This is the "rmap update intent" log item.  It is used to log the fact that
 * some reverse mappings need to change.  It is used in conjunction with the
 * "rmap update done" log item described below.
 *
 * These log items follow the same rules as struct myxfs_efi_log_item; see the
 * comments about that structure (in myxfs_extfree_item.h) for more details.
 */
struct myxfs_rui_log_item {
	struct myxfs_log_item		rui_item;
	atomic_t			rui_refcount;
	atomic_t			rui_next_extent;
	struct myxfs_rui_log_format	rui_format;
};

static inline size_t
myxfs_rui_log_item_sizeof(
	unsigned int		nr)
{
	return offsetof(struct myxfs_rui_log_item, rui_format) +
			myxfs_rui_log_format_sizeof(nr);
}

/*
 * This is the "rmap update done" log item.  It is used to log the fact that
 * some rmapbt updates mentioned in an earlier rui item have been performed.
 */
struct myxfs_rud_log_item {
	struct myxfs_log_item		rud_item;
	struct myxfs_rui_log_item		*rud_ruip;
	struct myxfs_rud_log_format	rud_format;
};

extern struct kmem_cache	*myxfs_rui_cache;
extern struct kmem_cache	*myxfs_rud_cache;

struct myxfs_rmap_intent;

void myxfs_rmap_defer_add(struct myxfs_trans *tp, struct myxfs_rmap_intent *ri);

#endif	/* __MYXFS_RMAP_ITEM_H__ */
