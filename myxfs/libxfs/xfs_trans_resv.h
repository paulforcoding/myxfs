// SPDX-License-Identifier: GPL-2.0
/*
 * Copyright (c) 2000-2002,2005 Silicon Graphics, Inc.
 * All Rights Reserved.
 */
#ifndef	__MYXFS_TRANS_RESV_H__
#define	__MYXFS_TRANS_RESV_H__

struct myxfs_mount;

/*
 * structure for maintaining pre-calculated transaction reservations.
 */
struct myxfs_trans_res {
	uint	tr_logres;	/* log space unit in bytes per log ticket */
	int	tr_logcount;	/* number of log operations per log ticket */
	int	tr_logflags;	/* log flags, currently only used for indicating
				 * a reservation request is permanent or not */
};

struct myxfs_trans_resv {
	struct myxfs_trans_res	tr_write;	/* extent alloc trans */
	struct myxfs_trans_res	tr_itruncate;	/* truncate trans */
	struct myxfs_trans_res	tr_rename;	/* rename trans */
	struct myxfs_trans_res	tr_link;	/* link trans */
	struct myxfs_trans_res	tr_remove;	/* unlink trans */
	struct myxfs_trans_res	tr_symlink;	/* symlink trans */
	struct myxfs_trans_res	tr_create;	/* create trans */
	struct myxfs_trans_res	tr_create_tmpfile; /* create O_TMPFILE trans */
	struct myxfs_trans_res	tr_mkdir;	/* mkdir trans */
	struct myxfs_trans_res	tr_ifree;	/* inode free trans */
	struct myxfs_trans_res	tr_ichange;	/* inode update trans */
	struct myxfs_trans_res	tr_growdata;	/* fs data section grow trans */
	struct myxfs_trans_res	tr_addafork;	/* add inode attr fork trans */
	struct myxfs_trans_res	tr_writeid;	/* write setuid/setgid file */
	struct myxfs_trans_res	tr_attrinval;	/* attr fork buffer
						 * invalidation */
	struct myxfs_trans_res	tr_attrsetm;	/* set/create an attribute at
						 * mount time */
	struct myxfs_trans_res	tr_attrsetrt;	/* set/create an attribute at
						 * runtime */
	struct myxfs_trans_res	tr_attrrm;	/* remove an attribute */
	struct myxfs_trans_res	tr_clearagi;	/* clear agi unlinked bucket */
	struct myxfs_trans_res	tr_growrtalloc;	/* grow realtime allocations */
	struct myxfs_trans_res	tr_growrtzero;	/* grow realtime zeroing */
	struct myxfs_trans_res	tr_growrtfree;	/* grow realtime freeing */
	struct myxfs_trans_res	tr_qm_setqlim;	/* adjust quota limits */
	struct myxfs_trans_res	tr_qm_dqalloc;	/* allocate quota on disk */
	struct myxfs_trans_res	tr_sb;		/* modify superblock */
	struct myxfs_trans_res	tr_fsyncts;	/* update timestamps on fsync */
};

/* shorthand way of accessing reservation structure */
#define M_RES(mp)	(&(mp)->m_resv)

/*
 * Per-directory log reservation for any directory change.
 * dir blocks: (1 btree block per level + data block + free block) * dblock size
 * bmap btree: (levels + 2) * max depth * block size
 * v2 directory blocks can be fragmented below the dirblksize down to the fsb
 * size, so account for that in the DAENTER macros.
 */
#define	MYXFS_DIROP_LOG_RES(mp)	\
	(MYXFS_FSB_TO_B(mp, MYXFS_DAENTER_BLOCKS(mp, MYXFS_DATA_FORK)) + \
	 (MYXFS_FSB_TO_B(mp, MYXFS_DAENTER_BMAPS(mp, MYXFS_DATA_FORK) + 1)))
#define	MYXFS_DIROP_LOG_COUNT(mp)	\
	(MYXFS_DAENTER_BLOCKS(mp, MYXFS_DATA_FORK) + \
	 MYXFS_DAENTER_BMAPS(mp, MYXFS_DATA_FORK) + 1)

/*
 * Various log count values.
 */
#define	MYXFS_DEFAULT_LOG_COUNT		1
#define	MYXFS_DEFAULT_PERM_LOG_COUNT	2
#define	MYXFS_ITRUNCATE_LOG_COUNT		2
#define MYXFS_INACTIVE_LOG_COUNT		2
#define	MYXFS_CREATE_LOG_COUNT		2
#define	MYXFS_CREATE_TMPFILE_LOG_COUNT	2
#define	MYXFS_MKDIR_LOG_COUNT		3
#define	MYXFS_SYMLINK_LOG_COUNT		3
#define	MYXFS_REMOVE_LOG_COUNT		2
#define	MYXFS_LINK_LOG_COUNT		2
#define	MYXFS_RENAME_LOG_COUNT		2
#define	MYXFS_WRITE_LOG_COUNT		2
#define	MYXFS_ADDAFORK_LOG_COUNT		2
#define	MYXFS_ATTRINVAL_LOG_COUNT		1
#define	MYXFS_ATTRSET_LOG_COUNT		3
#define	MYXFS_ATTRRM_LOG_COUNT		3

/*
 * Original log operation counts were overestimated in the early days of
 * reflink.  These are retained here purely for minimum log size calculations
 * and must not be used for runtime reservations.
 */
#define	MYXFS_ITRUNCATE_LOG_COUNT_REFLINK	8
#define	MYXFS_WRITE_LOG_COUNT_REFLINK	8

void myxfs_trans_resv_calc(struct myxfs_mount *mp, struct myxfs_trans_resv *resp);
uint myxfs_allocfree_block_count(struct myxfs_mount *mp, uint num_ops);

unsigned int myxfs_calc_itruncate_reservation_minlogsize(struct myxfs_mount *mp);
unsigned int myxfs_calc_write_reservation_minlogsize(struct myxfs_mount *mp);
unsigned int myxfs_calc_qm_dqalloc_reservation_minlogsize(struct myxfs_mount *mp);

#endif	/* __MYXFS_TRANS_RESV_H__ */
