// SPDX-License-Identifier: GPL-2.0
/*
 * Copyright (c) 2000,2005 Silicon Graphics, Inc.
 * All Rights Reserved.
 */
#ifndef __MYXFS_TRANS_SPACE_H__
#define __MYXFS_TRANS_SPACE_H__

/*
 * Components of space reservations.
 */

/* Worst case number of bmaps that can be held in a block. */
#define MYXFS_MAX_CONTIG_BMAPS_PER_BLOCK(mp)    \
		(((mp)->m_bmap_dmxr[0]) - ((mp)->m_bmap_dmnr[0]))

/* Worst case number of rmaps that can be held in a block. */
#define MYXFS_MAX_CONTIG_RMAPS_PER_BLOCK(mp)    \
		(((mp)->m_rmap_mxr[0]) - ((mp)->m_rmap_mnr[0]))

/* Adding one rmap could split every level up to the top of the tree. */
#define MYXFS_RMAPADD_SPACE_RES(mp) ((mp)->m_rmap_maxlevels)

/*
 * Note that we historically set m_rmap_maxlevels to 9 when reflink is enabled,
 * so we must preserve this behavior to avoid changing the transaction space
 * reservations and minimum log size calculations for existing filesystems.
 */
#define MYXFS_OLD_REFLINK_RMAP_MAXLEVELS		9

/* Blocks we might need to add "b" rmaps to a tree. */
#define MYXFS_NRMAPADD_SPACE_RES(mp, b)\
	(((b + MYXFS_MAX_CONTIG_RMAPS_PER_BLOCK(mp) - 1) / \
	  MYXFS_MAX_CONTIG_RMAPS_PER_BLOCK(mp)) * \
	  MYXFS_RMAPADD_SPACE_RES(mp))

#define MYXFS_MAX_CONTIG_EXTENTS_PER_BLOCK(mp)    \
		(((mp)->m_alloc_mxr[0]) - ((mp)->m_alloc_mnr[0]))
#define	MYXFS_EXTENTADD_SPACE_RES(mp,w)	(MYXFS_BM_MAXLEVELS(mp,w) - 1)
#define MYXFS_NEXTENTADD_SPACE_RES(mp,b,w)\
	(((b + MYXFS_MAX_CONTIG_EXTENTS_PER_BLOCK(mp) - 1) / \
	  MYXFS_MAX_CONTIG_EXTENTS_PER_BLOCK(mp)) * \
	  MYXFS_EXTENTADD_SPACE_RES(mp,w))

/* Blocks we might need to add "b" mappings & rmappings to a file. */
#define MYXFS_SWAP_RMAP_SPACE_RES(mp,b,w)\
	(MYXFS_NEXTENTADD_SPACE_RES((mp), (b), (w)) + \
	 MYXFS_NRMAPADD_SPACE_RES((mp), (b)))

#define	MYXFS_DAENTER_1B(mp,w)	\
	((w) == MYXFS_DATA_FORK ? (mp)->m_dir_geo->fsbcount : 1)
#define	MYXFS_DAENTER_DBS(mp,w)	\
	(MYXFS_DA_NODE_MAXDEPTH + (((w) == MYXFS_DATA_FORK) ? 2 : 0))
#define	MYXFS_DAENTER_BLOCKS(mp,w)	\
	(MYXFS_DAENTER_1B(mp,w) * MYXFS_DAENTER_DBS(mp,w))
#define	MYXFS_DAENTER_BMAP1B(mp,w)	\
	MYXFS_NEXTENTADD_SPACE_RES(mp, MYXFS_DAENTER_1B(mp, w), w)
#define	MYXFS_DAENTER_BMAPS(mp,w)		\
	(MYXFS_DAENTER_DBS(mp,w) * MYXFS_DAENTER_BMAP1B(mp,w))
#define	MYXFS_DAENTER_SPACE_RES(mp,w)	\
	(MYXFS_DAENTER_BLOCKS(mp,w) + MYXFS_DAENTER_BMAPS(mp,w))
#define	MYXFS_DAREMOVE_SPACE_RES(mp,w)	MYXFS_DAENTER_BMAPS(mp,w)
#define	MYXFS_DIRENTER_MAX_SPLIT(mp,nl)	1
#define	MYXFS_DIRENTER_SPACE_RES(mp,nl)	\
	(MYXFS_DAENTER_SPACE_RES(mp, MYXFS_DATA_FORK) * \
	 MYXFS_DIRENTER_MAX_SPLIT(mp,nl))
#define	MYXFS_DIRREMOVE_SPACE_RES(mp)	\
	MYXFS_DAREMOVE_SPACE_RES(mp, MYXFS_DATA_FORK)
#define	MYXFS_IALLOC_SPACE_RES(mp)	\
	(M_IGEO(mp)->ialloc_blks + \
	 ((myxfs_has_finobt(mp) ? 2 : 1) * M_IGEO(mp)->inobt_maxlevels))

/*
 * Space reservation values for various transactions.
 */
#define	MYXFS_ADDAFORK_SPACE_RES(mp)	\
	((mp)->m_dir_geo->fsbcount + MYXFS_DAENTER_BMAP1B(mp, MYXFS_DATA_FORK))
#define	MYXFS_ATTRRM_SPACE_RES(mp)	\
	MYXFS_DAREMOVE_SPACE_RES(mp, MYXFS_ATTR_FORK)
/* This macro is not used - see inline code in myxfs_attr_set */
#define	MYXFS_ATTRSET_SPACE_RES(mp, v)	\
	(MYXFS_DAENTER_SPACE_RES(mp, MYXFS_ATTR_FORK) + MYXFS_B_TO_FSB(mp, v))
#define	MYXFS_DIOSTRAT_SPACE_RES(mp, v)	\
	(MYXFS_EXTENTADD_SPACE_RES(mp, MYXFS_DATA_FORK) + (v))
#define	MYXFS_GROWFS_SPACE_RES(mp)	\
	(2 * (mp)->m_alloc_maxlevels)
#define	MYXFS_GROWFSRT_SPACE_RES(mp,b)	\
	((b) + MYXFS_EXTENTADD_SPACE_RES(mp, MYXFS_DATA_FORK))
#define	MYXFS_QM_DQALLOC_SPACE_RES(mp)	\
	(MYXFS_EXTENTADD_SPACE_RES(mp, MYXFS_DATA_FORK) + \
	 MYXFS_DQUOT_CLUSTER_SIZE_FSB)
#define	MYXFS_QM_QINOCREATE_SPACE_RES(mp)	\
	MYXFS_IALLOC_SPACE_RES(mp)
#define MYXFS_IFREE_SPACE_RES(mp)		\
	(myxfs_has_finobt(mp) ? M_IGEO(mp)->inobt_maxlevels : 0)

unsigned int myxfs_parent_calc_space_res(struct myxfs_mount *mp,
		unsigned int namelen);

unsigned int myxfs_create_space_res(struct myxfs_mount *mp, unsigned int namelen);
unsigned int myxfs_mkdir_space_res(struct myxfs_mount *mp, unsigned int namelen);
unsigned int myxfs_link_space_res(struct myxfs_mount *mp, unsigned int namelen);
unsigned int myxfs_symlink_space_res(struct myxfs_mount *mp, unsigned int namelen,
		unsigned int fsblocks);
unsigned int myxfs_remove_space_res(struct myxfs_mount *mp, unsigned int namelen);

unsigned int myxfs_rename_space_res(struct myxfs_mount *mp,
		unsigned int src_namelen, bool target_exists,
		unsigned int target_namelen, bool has_whiteout);

#endif	/* __MYXFS_TRANS_SPACE_H__ */
