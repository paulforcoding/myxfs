/* SPDX-License-Identifier: GPL-2.0 */
/*
 * Copyright (c) 2000,2005 Silicon Graphics, Inc.
 * All Rights Reserved.
 */
#ifndef __MYXFS_ALLOC_BTREE_H__
#define	__MYXFS_ALLOC_BTREE_H__

/*
 * Freespace on-disk structures
 */

struct myxfs_buf;
struct myxfs_btree_cur;
struct myxfs_mount;
struct myxfs_perag;
struct xbtree_afakeroot;

/*
 * Btree block header size depends on a superblock flag.
 */
#define MYXFS_ALLOC_BLOCK_LEN(mp) \
	(myxfs_has_crc(((mp))) ? \
		MYXFS_BTREE_SBLOCK_CRC_LEN : MYXFS_BTREE_SBLOCK_LEN)

/*
 * Record, key, and pointer address macros for btree blocks.
 *
 * (note that some of these may appear unused, but they are used in userspace)
 */
#define MYXFS_ALLOC_REC_ADDR(mp, block, index) \
	((myxfs_alloc_rec_t *) \
		((char *)(block) + \
		 MYXFS_ALLOC_BLOCK_LEN(mp) + \
		 (((index) - 1) * sizeof(myxfs_alloc_rec_t))))

#define MYXFS_ALLOC_KEY_ADDR(mp, block, index) \
	((myxfs_alloc_key_t *) \
		((char *)(block) + \
		 MYXFS_ALLOC_BLOCK_LEN(mp) + \
		 ((index) - 1) * sizeof(myxfs_alloc_key_t)))

#define MYXFS_ALLOC_PTR_ADDR(mp, block, index, maxrecs) \
	((myxfs_alloc_ptr_t *) \
		((char *)(block) + \
		 MYXFS_ALLOC_BLOCK_LEN(mp) + \
		 (maxrecs) * sizeof(myxfs_alloc_key_t) + \
		 ((index) - 1) * sizeof(myxfs_alloc_ptr_t)))

struct myxfs_btree_cur *myxfs_bnobt_init_cursor(struct myxfs_mount *mp,
		struct myxfs_trans *tp, struct myxfs_buf *bp,
		struct myxfs_perag *pag);
struct myxfs_btree_cur *myxfs_cntbt_init_cursor(struct myxfs_mount *mp,
		struct myxfs_trans *tp, struct myxfs_buf *bp,
		struct myxfs_perag *pag);
unsigned int myxfs_allocbt_maxrecs(struct myxfs_mount *mp, unsigned int blocklen,
		bool leaf);
extern myxfs_extlen_t myxfs_allocbt_calc_size(struct myxfs_mount *mp,
		unsigned long long len);

void myxfs_allocbt_commit_staged_btree(struct myxfs_btree_cur *cur,
		struct myxfs_trans *tp, struct myxfs_buf *agbp);

unsigned int myxfs_allocbt_maxlevels_ondisk(void);

int __init myxfs_allocbt_init_cur_cache(void);
void myxfs_allocbt_destroy_cur_cache(void);

#endif	/* __MYXFS_ALLOC_BTREE_H__ */
