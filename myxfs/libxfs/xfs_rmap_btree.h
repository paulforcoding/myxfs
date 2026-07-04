// SPDX-License-Identifier: GPL-2.0
/*
 * Copyright (c) 2014 Red Hat, Inc.
 * All Rights Reserved.
 */
#ifndef __MYXFS_RMAP_BTREE_H__
#define __MYXFS_RMAP_BTREE_H__

struct myxfs_buf;
struct myxfs_btree_cur;
struct myxfs_mount;
struct xbtree_afakeroot;
struct xfbtree;

/* rmaps only exist on crc enabled filesystems */
#define MYXFS_RMAP_BLOCK_LEN	MYXFS_BTREE_SBLOCK_CRC_LEN

/*
 * Record, key, and pointer address macros for btree blocks.
 *
 * (note that some of these may appear unused, but they are used in userspace)
 */
#define MYXFS_RMAP_REC_ADDR(block, index) \
	((struct myxfs_rmap_rec *) \
		((char *)(block) + MYXFS_RMAP_BLOCK_LEN + \
		 (((index) - 1) * sizeof(struct myxfs_rmap_rec))))

#define MYXFS_RMAP_KEY_ADDR(block, index) \
	((struct myxfs_rmap_key *) \
		((char *)(block) + MYXFS_RMAP_BLOCK_LEN + \
		 ((index) - 1) * 2 * sizeof(struct myxfs_rmap_key)))

#define MYXFS_RMAP_HIGH_KEY_ADDR(block, index) \
	((struct myxfs_rmap_key *) \
		((char *)(block) + MYXFS_RMAP_BLOCK_LEN + \
		 sizeof(struct myxfs_rmap_key) + \
		 ((index) - 1) * 2 * sizeof(struct myxfs_rmap_key)))

#define MYXFS_RMAP_PTR_ADDR(block, index, maxrecs) \
	((myxfs_rmap_ptr_t *) \
		((char *)(block) + MYXFS_RMAP_BLOCK_LEN + \
		 (maxrecs) * 2 * sizeof(struct myxfs_rmap_key) + \
		 ((index) - 1) * sizeof(myxfs_rmap_ptr_t)))

struct myxfs_btree_cur *myxfs_rmapbt_init_cursor(struct myxfs_mount *mp,
				struct myxfs_trans *tp, struct myxfs_buf *bp,
				struct myxfs_perag *pag);
void myxfs_rmapbt_commit_staged_btree(struct myxfs_btree_cur *cur,
		struct myxfs_trans *tp, struct myxfs_buf *agbp);
unsigned int myxfs_rmapbt_maxrecs(struct myxfs_mount *mp, unsigned int blocklen,
		bool leaf);
extern void myxfs_rmapbt_compute_maxlevels(struct myxfs_mount *mp);

extern myxfs_extlen_t myxfs_rmapbt_calc_size(struct myxfs_mount *mp,
		unsigned long long len);
extern myxfs_extlen_t myxfs_rmapbt_max_size(struct myxfs_mount *mp,
		myxfs_agblock_t agblocks);

extern int myxfs_rmapbt_calc_reserves(struct myxfs_mount *mp, struct myxfs_trans *tp,
		struct myxfs_perag *pag, myxfs_extlen_t *ask, myxfs_extlen_t *used);

unsigned int myxfs_rmapbt_maxlevels_ondisk(void);

int __init myxfs_rmapbt_init_cur_cache(void);
void myxfs_rmapbt_destroy_cur_cache(void);

struct myxfs_btree_cur *myxfs_rmapbt_mem_cursor(struct myxfs_perag *pag,
		struct myxfs_trans *tp, struct xfbtree *xfbtree);
int myxfs_rmapbt_mem_init(struct myxfs_mount *mp, struct xfbtree *xfbtree,
		struct myxfs_buftarg *btp, myxfs_agnumber_t agno);

#endif /* __MYXFS_RMAP_BTREE_H__ */
