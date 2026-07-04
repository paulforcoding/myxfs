// SPDX-License-Identifier: GPL-2.0
/*
 * Copyright (c) 2000,2005 Silicon Graphics, Inc.
 * All Rights Reserved.
 */
#ifndef __MYXFS_IALLOC_BTREE_H__
#define	__MYXFS_IALLOC_BTREE_H__

/*
 * Inode map on-disk structures
 */

struct myxfs_buf;
struct myxfs_btree_cur;
struct myxfs_mount;
struct myxfs_perag;

/*
 * Btree block header size depends on a superblock flag.
 */
#define MYXFS_INOBT_BLOCK_LEN(mp) \
	(myxfs_has_crc(((mp))) ? \
		MYXFS_BTREE_SBLOCK_CRC_LEN : MYXFS_BTREE_SBLOCK_LEN)

/*
 * Record, key, and pointer address macros for btree blocks.
 *
 * (note that some of these may appear unused, but they are used in userspace)
 */
#define MYXFS_INOBT_REC_ADDR(mp, block, index) \
	((myxfs_inobt_rec_t *) \
		((char *)(block) + \
		 MYXFS_INOBT_BLOCK_LEN(mp) + \
		 (((index) - 1) * sizeof(myxfs_inobt_rec_t))))

#define MYXFS_INOBT_KEY_ADDR(mp, block, index) \
	((myxfs_inobt_key_t *) \
		((char *)(block) + \
		 MYXFS_INOBT_BLOCK_LEN(mp) + \
		 ((index) - 1) * sizeof(myxfs_inobt_key_t)))

#define MYXFS_INOBT_PTR_ADDR(mp, block, index, maxrecs) \
	((myxfs_inobt_ptr_t *) \
		((char *)(block) + \
		 MYXFS_INOBT_BLOCK_LEN(mp) + \
		 (maxrecs) * sizeof(myxfs_inobt_key_t) + \
		 ((index) - 1) * sizeof(myxfs_inobt_ptr_t)))

struct myxfs_btree_cur *myxfs_inobt_init_cursor(struct myxfs_perag *pag,
		struct myxfs_trans *tp, struct myxfs_buf *agbp);
struct myxfs_btree_cur *myxfs_finobt_init_cursor(struct myxfs_perag *pag,
		struct myxfs_trans *tp, struct myxfs_buf *agbp);
unsigned int myxfs_inobt_maxrecs(struct myxfs_mount *mp, unsigned int blocklen,
		bool leaf);

/* ir_holemask to inode allocation bitmap conversion */
uint64_t myxfs_inobt_irec_to_allocmask(const struct myxfs_inobt_rec_incore *irec);

#if defined(DEBUG) || defined(MYXFS_WARN)
int myxfs_inobt_rec_check_count(struct myxfs_mount *,
			      struct myxfs_inobt_rec_incore *);
#else
#define myxfs_inobt_rec_check_count(mp, rec)	0
#endif	/* DEBUG */

int myxfs_finobt_calc_reserves(struct myxfs_perag *perag, struct myxfs_trans *tp,
		myxfs_extlen_t *ask, myxfs_extlen_t *used);
extern myxfs_extlen_t myxfs_iallocbt_calc_size(struct myxfs_mount *mp,
		unsigned long long len);

void myxfs_inobt_commit_staged_btree(struct myxfs_btree_cur *cur,
		struct myxfs_trans *tp, struct myxfs_buf *agbp);

unsigned int myxfs_iallocbt_maxlevels_ondisk(void);

int __init myxfs_inobt_init_cur_cache(void);
void myxfs_inobt_destroy_cur_cache(void);

#endif	/* __MYXFS_IALLOC_BTREE_H__ */
