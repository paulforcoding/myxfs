// SPDX-License-Identifier: GPL-2.0+
/*
 * Copyright (C) 2016 Oracle.  All Rights Reserved.
 * Author: Darrick J. Wong <darrick.wong@oracle.com>
 */
#ifndef __MYXFS_REFCOUNT_BTREE_H__
#define	__MYXFS_REFCOUNT_BTREE_H__

/*
 * Reference Count Btree on-disk structures
 */

struct myxfs_buf;
struct myxfs_btree_cur;
struct myxfs_mount;
struct myxfs_perag;
struct xbtree_afakeroot;

/*
 * Btree block header size
 */
#define MYXFS_REFCOUNT_BLOCK_LEN	MYXFS_BTREE_SBLOCK_CRC_LEN

/*
 * Record, key, and pointer address macros for btree blocks.
 *
 * (note that some of these may appear unused, but they are used in userspace)
 */
#define MYXFS_REFCOUNT_REC_ADDR(block, index) \
	((struct myxfs_refcount_rec *) \
		((char *)(block) + \
		 MYXFS_REFCOUNT_BLOCK_LEN + \
		 (((index) - 1) * sizeof(struct myxfs_refcount_rec))))

#define MYXFS_REFCOUNT_KEY_ADDR(block, index) \
	((struct myxfs_refcount_key *) \
		((char *)(block) + \
		 MYXFS_REFCOUNT_BLOCK_LEN + \
		 ((index) - 1) * sizeof(struct myxfs_refcount_key)))

#define MYXFS_REFCOUNT_PTR_ADDR(block, index, maxrecs) \
	((myxfs_refcount_ptr_t *) \
		((char *)(block) + \
		 MYXFS_REFCOUNT_BLOCK_LEN + \
		 (maxrecs) * sizeof(struct myxfs_refcount_key) + \
		 ((index) - 1) * sizeof(myxfs_refcount_ptr_t)))

extern struct myxfs_btree_cur *myxfs_refcountbt_init_cursor(struct myxfs_mount *mp,
		struct myxfs_trans *tp, struct myxfs_buf *agbp,
		struct myxfs_perag *pag);
unsigned int myxfs_refcountbt_maxrecs(struct myxfs_mount *mp, unsigned int blocklen,
		bool leaf);
extern void myxfs_refcountbt_compute_maxlevels(struct myxfs_mount *mp);

extern myxfs_extlen_t myxfs_refcountbt_calc_size(struct myxfs_mount *mp,
		unsigned long long len);
extern myxfs_extlen_t myxfs_refcountbt_max_size(struct myxfs_mount *mp,
		myxfs_agblock_t agblocks);

extern int myxfs_refcountbt_calc_reserves(struct myxfs_mount *mp,
		struct myxfs_trans *tp, struct myxfs_perag *pag, myxfs_extlen_t *ask,
		myxfs_extlen_t *used);

void myxfs_refcountbt_commit_staged_btree(struct myxfs_btree_cur *cur,
		struct myxfs_trans *tp, struct myxfs_buf *agbp);

unsigned int myxfs_refcountbt_maxlevels_ondisk(void);

int __init myxfs_refcountbt_init_cur_cache(void);
void myxfs_refcountbt_destroy_cur_cache(void);

#endif	/* __MYXFS_REFCOUNT_BTREE_H__ */
