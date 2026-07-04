/* SPDX-License-Identifier: GPL-2.0 */
/*
 * Copyright (c) 2000,2002-2005 Silicon Graphics, Inc.
 * All Rights Reserved.
 */
#ifndef __MYXFS_BMAP_BTREE_H__
#define __MYXFS_BMAP_BTREE_H__

struct myxfs_btree_cur;
struct myxfs_btree_block;
struct myxfs_mount;
struct myxfs_inode;
struct myxfs_trans;
struct xbtree_ifakeroot;

/*
 * Maximum number of bmap btree levels.
 */
#define MYXFS_BM_MAXLEVELS(mp,w)		((mp)->m_bm_maxlevels[(w)])

/*
 * Prototypes for myxfs_bmap.c to call.
 */
extern void myxfs_bmdr_to_bmbt(struct myxfs_inode *, myxfs_bmdr_block_t *, int,
			struct myxfs_btree_block *, int);

void myxfs_bmbt_disk_set_all(struct myxfs_bmbt_rec *r, struct myxfs_bmbt_irec *s);
extern myxfs_filblks_t myxfs_bmbt_disk_get_blockcount(const struct myxfs_bmbt_rec *r);
extern myxfs_fileoff_t myxfs_bmbt_disk_get_startoff(const struct myxfs_bmbt_rec *r);
void myxfs_bmbt_disk_get_all(const struct myxfs_bmbt_rec *r,
		struct myxfs_bmbt_irec *s);

extern void myxfs_bmbt_to_bmdr(struct myxfs_mount *, struct myxfs_btree_block *, int,
			myxfs_bmdr_block_t *, int);

extern int myxfs_bmbt_get_maxrecs(struct myxfs_btree_cur *, int level);
extern int myxfs_bmdr_maxrecs(int blocklen, int leaf);
unsigned int myxfs_bmbt_maxrecs(struct myxfs_mount *mp, unsigned int blocklen,
		bool leaf);

extern int myxfs_bmbt_change_owner(struct myxfs_trans *tp, struct myxfs_inode *ip,
				 int whichfork, myxfs_ino_t new_owner,
				 struct list_head *buffer_list);

extern struct myxfs_btree_cur *myxfs_bmbt_init_cursor(struct myxfs_mount *,
		struct myxfs_trans *, struct myxfs_inode *, int);
void myxfs_bmbt_commit_staged_btree(struct myxfs_btree_cur *cur,
		struct myxfs_trans *tp, int whichfork);

extern unsigned long long myxfs_bmbt_calc_size(struct myxfs_mount *mp,
		unsigned long long len);

unsigned int myxfs_bmbt_maxlevels_ondisk(void);

int __init myxfs_bmbt_init_cur_cache(void);
void myxfs_bmbt_destroy_cur_cache(void);

void myxfs_bmbt_init_block(struct myxfs_inode *ip, struct myxfs_btree_block *buf,
		struct myxfs_buf *bp, __u16 level, __u16 numrecs);

/*
 * Btree block header size depends on a superblock flag.
 */
static inline size_t
myxfs_bmbt_block_len(struct myxfs_mount *mp)
{
	return myxfs_has_crc(mp) ?
			MYXFS_BTREE_LBLOCK_CRC_LEN : MYXFS_BTREE_LBLOCK_LEN;
}

/* Addresses of key, pointers, and records within an incore bmbt block. */

static inline struct myxfs_bmbt_rec *
myxfs_bmbt_rec_addr(
	struct myxfs_mount	*mp,
	struct myxfs_btree_block	*block,
	unsigned int		index)
{
	return (struct myxfs_bmbt_rec *)
		((char *)block + myxfs_bmbt_block_len(mp) +
		 (index - 1) * sizeof(struct myxfs_bmbt_rec));
}

static inline struct myxfs_bmbt_key *
myxfs_bmbt_key_addr(
	struct myxfs_mount	*mp,
	struct myxfs_btree_block	*block,
	unsigned int		index)
{
	return (struct myxfs_bmbt_key *)
		((char *)block + myxfs_bmbt_block_len(mp) +
		 (index - 1) * sizeof(struct myxfs_bmbt_key *));
}

static inline myxfs_bmbt_ptr_t *
myxfs_bmbt_ptr_addr(
	struct myxfs_mount	*mp,
	struct myxfs_btree_block	*block,
	unsigned int		index,
	unsigned int		maxrecs)
{
	return (myxfs_bmbt_ptr_t *)
		((char *)block + myxfs_bmbt_block_len(mp) +
		 maxrecs * sizeof(struct myxfs_bmbt_key) +
		 (index - 1) * sizeof(myxfs_bmbt_ptr_t));
}

/* Addresses of key, pointers, and records within an ondisk bmbt block. */

static inline struct myxfs_bmbt_rec *
myxfs_bmdr_rec_addr(
	struct myxfs_bmdr_block	*block,
	unsigned int		index)
{
	return (struct myxfs_bmbt_rec *)
		((char *)(block + 1) +
		 (index - 1) * sizeof(struct myxfs_bmbt_rec));
}

static inline struct myxfs_bmbt_key *
myxfs_bmdr_key_addr(
	struct myxfs_bmdr_block	*block,
	unsigned int		index)
{
	return (struct myxfs_bmbt_key *)
		((char *)(block + 1) +
		 (index - 1) * sizeof(struct myxfs_bmbt_key));
}

static inline myxfs_bmbt_ptr_t *
myxfs_bmdr_ptr_addr(
	struct myxfs_bmdr_block	*block,
	unsigned int		index,
	unsigned int		maxrecs)
{
	return (myxfs_bmbt_ptr_t *)
		((char *)(block + 1) +
		 maxrecs * sizeof(struct myxfs_bmbt_key) +
		 (index - 1) * sizeof(myxfs_bmbt_ptr_t));
}

/*
 * Address of pointers within the incore btree root.
 *
 * These are to be used when we know the size of the block and
 * we don't have a cursor.
 */
static inline myxfs_bmbt_ptr_t *
myxfs_bmap_broot_ptr_addr(
	struct myxfs_mount	*mp,
	struct myxfs_btree_block	*bb,
	unsigned int		i,
	unsigned int		sz)
{
	return myxfs_bmbt_ptr_addr(mp, bb, i, myxfs_bmbt_maxrecs(mp, sz, false));
}

/*
 * Compute the space required for the incore btree root containing the given
 * number of records.
 */
static inline size_t
myxfs_bmap_broot_space_calc(
	struct myxfs_mount	*mp,
	unsigned int		nrecs)
{
	return myxfs_bmbt_block_len(mp) +
	       (nrecs * (sizeof(struct myxfs_bmbt_key) + sizeof(myxfs_bmbt_ptr_t)));
}

/*
 * Compute the space required for the incore btree root given the ondisk
 * btree root block.
 */
static inline size_t
myxfs_bmap_broot_space(
	struct myxfs_mount	*mp,
	struct myxfs_bmdr_block	*bb)
{
	return myxfs_bmap_broot_space_calc(mp, be16_to_cpu(bb->bb_numrecs));
}

/* Compute the space required for the ondisk root block. */
static inline size_t
myxfs_bmdr_space_calc(unsigned int nrecs)
{
	return sizeof(struct myxfs_bmdr_block) +
	       (nrecs * (sizeof(struct myxfs_bmbt_key) + sizeof(myxfs_bmbt_ptr_t)));
}

/*
 * Compute the space required for the ondisk root block given an incore root
 * block.
 */
static inline size_t
myxfs_bmap_bmdr_space(struct myxfs_btree_block *bb)
{
	return myxfs_bmdr_space_calc(be16_to_cpu(bb->bb_numrecs));
}

#endif	/* __MYXFS_BMAP_BTREE_H__ */
