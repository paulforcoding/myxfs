// SPDX-License-Identifier: GPL-2.0
/*
 * Copyright (c) 2000,2005 Silicon Graphics, Inc.
 * All Rights Reserved.
 */
#ifndef __MYXFS_IALLOC_H__
#define	__MYXFS_IALLOC_H__

struct myxfs_buf;
struct myxfs_dinode;
struct myxfs_imap;
struct myxfs_mount;
struct myxfs_trans;
struct myxfs_btree_cur;
struct myxfs_perag;

/* Move inodes in clusters of this size */
#define	MYXFS_INODE_BIG_CLUSTER_SIZE	8192

struct myxfs_icluster {
	bool		deleted;	/* record is deleted */
	myxfs_ino_t	first_ino;	/* first inode number */
	uint64_t	alloc;		/* inode phys. allocation bitmap for
					 * sparse chunks */
};

/*
 * Make an inode pointer out of the buffer/offset.
 */
static inline struct myxfs_dinode *
myxfs_make_iptr(struct myxfs_mount *mp, struct myxfs_buf *b, int o)
{
	return myxfs_buf_offset(b, o << (mp)->m_sb.sb_inodelog);
}

struct myxfs_icreate_args;

/*
 * Allocate an inode on disk.  Mode is used to tell whether the new inode will
 * need space, and whether it is a directory.
 */
int myxfs_dialloc(struct myxfs_trans **tpp, const struct myxfs_icreate_args *args,
		myxfs_ino_t *new_ino);

int myxfs_difree(struct myxfs_trans *tp, struct myxfs_perag *pag,
		myxfs_ino_t ino, struct myxfs_icluster *ifree);

/*
 * Return the location of the inode in imap, for mapping it into a buffer.
 */
int
myxfs_imap(
	struct myxfs_perag *pag,
	struct myxfs_trans *tp,		/* transaction pointer */
	myxfs_ino_t	ino,		/* inode to locate */
	struct myxfs_imap	*imap,		/* location map structure */
	uint		flags);		/* flags for inode btree lookup */

/*
 * Log specified fields for the ag hdr (inode section)
 */
void
myxfs_ialloc_log_agi(
	struct myxfs_trans *tp,		/* transaction pointer */
	struct myxfs_buf	*bp,		/* allocation group header buffer */
	uint32_t	fields);	/* bitmask of fields to log */

int myxfs_read_agi(struct myxfs_perag *pag, struct myxfs_trans *tp, myxfs_buf_flags_t flags,
		struct myxfs_buf **agibpp);
int myxfs_ialloc_read_agi(struct myxfs_perag *pag, struct myxfs_trans *tp,
		int flags, struct myxfs_buf **agibpp);
#define	MYXFS_IALLOC_FLAG_TRYLOCK	(1U << 0)  /* use trylock for buffer locking */

/*
 * Lookup a record by ino in the btree given by cur.
 */
int myxfs_inobt_lookup(struct myxfs_btree_cur *cur, myxfs_agino_t ino,
		myxfs_lookup_t dir, int *stat);

/*
 * Get the data from the pointed-to record.
 */
int myxfs_inobt_get_rec(struct myxfs_btree_cur *cur,
		myxfs_inobt_rec_incore_t *rec, int *stat);
uint8_t myxfs_inobt_rec_freecount(const struct myxfs_inobt_rec_incore *irec);

/*
 * Inode chunk initialisation routine
 */
int myxfs_ialloc_inode_init(struct myxfs_mount *mp, struct myxfs_trans *tp,
			  struct list_head *buffer_list, int icount,
			  myxfs_agnumber_t agno, myxfs_agblock_t agbno,
			  myxfs_agblock_t length, unsigned int gen);


union myxfs_btree_rec;
void myxfs_inobt_btrec_to_irec(struct myxfs_mount *mp,
		const union myxfs_btree_rec *rec,
		struct myxfs_inobt_rec_incore *irec);
myxfs_failaddr_t myxfs_inobt_check_irec(struct myxfs_perag *pag,
		const struct myxfs_inobt_rec_incore *irec);
int myxfs_ialloc_has_inodes_at_extent(struct myxfs_btree_cur *cur,
		myxfs_agblock_t bno, myxfs_extlen_t len,
		enum xbtree_recpacking *outcome);
int myxfs_ialloc_count_inodes(struct myxfs_btree_cur *cur, myxfs_agino_t *count,
		myxfs_agino_t *freecount);
int myxfs_inobt_insert_rec(struct myxfs_btree_cur *cur, uint16_t holemask,
		uint8_t count, int32_t freecount, myxfs_inofree_t free,
		int *stat);

int myxfs_ialloc_cluster_alignment(struct myxfs_mount *mp);
void myxfs_ialloc_setup_geometry(struct myxfs_mount *mp);
myxfs_ino_t myxfs_ialloc_calc_rootino(struct myxfs_mount *mp, int sunit);

int myxfs_ialloc_check_shrink(struct myxfs_perag *pag, struct myxfs_trans *tp,
		struct myxfs_buf *agibp, myxfs_agblock_t new_length);

#endif	/* __MYXFS_IALLOC_H__ */
