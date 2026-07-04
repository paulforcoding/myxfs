/* SPDX-License-Identifier: GPL-2.0+ */
/*
 * Copyright (C) 2019 Oracle.  All Rights Reserved.
 * Author: Darrick J. Wong <darrick.wong@oracle.com>
 */
#ifndef __MYXFS_HEALTH_H__
#define __MYXFS_HEALTH_H__

struct myxfs_group;

/*
 * In-Core Filesystem Health Assessments
 * =====================================
 *
 * We'd like to be able to summarize the current health status of the
 * filesystem so that the administrator knows when it's necessary to schedule
 * some downtime for repairs.  Until then, we would also like to avoid abrupt
 * shutdowns due to corrupt metadata.
 *
 * The online scrub feature evaluates the health of all filesystem metadata.
 * When scrub detects corruption in a piece of metadata it will set the
 * corresponding sickness flag, and repair will clear it if successful.  If
 * problems remain at unmount time, we can also request manual intervention by
 * logging a notice to run myxfs_repair.
 *
 * Each health tracking group uses a pair of fields for reporting.  The
 * "checked" field tell us if a given piece of metadata has ever been examined,
 * and the "sick" field tells us if that piece was found to need repairs.
 * Therefore we can conclude that for a given sick flag value:
 *
 *  - checked && sick   => metadata needs repair
 *  - checked && !sick  => metadata is ok
 *  - !checked && sick  => errors have been observed during normal operation,
 *                         but the metadata has not been checked thoroughly
 *  - !checked && !sick => has not been examined since mount
 *
 * Evidence of health problems can be sorted into three basic categories:
 *
 * a) Primary evidence, which signals that something is defective within the
 *    general grouping of metadata.
 *
 * b) Secondary evidence, which are side effects of primary problem but are
 *    not themselves problems.  These can be forgotten when the primary
 *    health problems are addressed.
 *
 * c) Indirect evidence, which points to something being wrong in another
 *    group, but we had to release resources and this is all that's left of
 *    that state.
 */

struct myxfs_mount;
struct myxfs_perag;
struct myxfs_inode;
struct myxfs_fsop_geom;
struct myxfs_btree_cur;
struct myxfs_da_args;
struct myxfs_rtgroup;

/* Observable health issues for metadata spanning the entire filesystem. */
#define MYXFS_SICK_FS_COUNTERS	(1 << 0)  /* summary counters */
#define MYXFS_SICK_FS_UQUOTA	(1 << 1)  /* user quota */
#define MYXFS_SICK_FS_GQUOTA	(1 << 2)  /* group quota */
#define MYXFS_SICK_FS_PQUOTA	(1 << 3)  /* project quota */
#define MYXFS_SICK_FS_QUOTACHECK	(1 << 4)  /* quota counts */
#define MYXFS_SICK_FS_NLINKS	(1 << 5)  /* inode link counts */
#define MYXFS_SICK_FS_METADIR	(1 << 6)  /* metadata directory tree */
#define MYXFS_SICK_FS_METAPATH	(1 << 7)  /* metadata directory tree path */

/* Observable health issues for realtime group metadata. */
#define MYXFS_SICK_RG_SUPER	(1 << 0)  /* rt group superblock */
#define MYXFS_SICK_RG_BITMAP	(1 << 1)  /* rt group bitmap */
#define MYXFS_SICK_RG_SUMMARY	(1 << 2)  /* rt groups summary */

/* Observable health issues for AG metadata. */
#define MYXFS_SICK_AG_SB		(1 << 0)  /* superblock */
#define MYXFS_SICK_AG_AGF		(1 << 1)  /* AGF header */
#define MYXFS_SICK_AG_AGFL	(1 << 2)  /* AGFL header */
#define MYXFS_SICK_AG_AGI		(1 << 3)  /* AGI header */
#define MYXFS_SICK_AG_BNOBT	(1 << 4)  /* free space by block */
#define MYXFS_SICK_AG_CNTBT	(1 << 5)  /* free space by length */
#define MYXFS_SICK_AG_INOBT	(1 << 6)  /* inode index */
#define MYXFS_SICK_AG_FINOBT	(1 << 7)  /* free inode index */
#define MYXFS_SICK_AG_RMAPBT	(1 << 8)  /* reverse mappings */
#define MYXFS_SICK_AG_REFCNTBT	(1 << 9)  /* reference counts */
#define MYXFS_SICK_AG_INODES	(1 << 10) /* inactivated bad inodes */

/* Observable health issues for inode metadata. */
#define MYXFS_SICK_INO_CORE	(1 << 0)  /* inode core */
#define MYXFS_SICK_INO_BMBTD	(1 << 1)  /* data fork */
#define MYXFS_SICK_INO_BMBTA	(1 << 2)  /* attr fork */
#define MYXFS_SICK_INO_BMBTC	(1 << 3)  /* cow fork */
#define MYXFS_SICK_INO_DIR	(1 << 4)  /* directory */
#define MYXFS_SICK_INO_XATTR	(1 << 5)  /* extended attributes */
#define MYXFS_SICK_INO_SYMLINK	(1 << 6)  /* symbolic link remote target */
#define MYXFS_SICK_INO_PARENT	(1 << 7)  /* parent pointers */

#define MYXFS_SICK_INO_BMBTD_ZAPPED	(1 << 8)  /* data fork erased */
#define MYXFS_SICK_INO_BMBTA_ZAPPED	(1 << 9)  /* attr fork erased */
#define MYXFS_SICK_INO_DIR_ZAPPED		(1 << 10) /* directory erased */
#define MYXFS_SICK_INO_SYMLINK_ZAPPED	(1 << 11) /* symlink erased */

/* Don't propagate sick status to ag health summary during inactivation */
#define MYXFS_SICK_INO_FORGET	(1 << 12)
#define MYXFS_SICK_INO_DIRTREE	(1 << 13)  /* directory tree structure */

/* Primary evidence of health problems in a given group. */
#define MYXFS_SICK_FS_PRIMARY	(MYXFS_SICK_FS_COUNTERS | \
				 MYXFS_SICK_FS_UQUOTA | \
				 MYXFS_SICK_FS_GQUOTA | \
				 MYXFS_SICK_FS_PQUOTA | \
				 MYXFS_SICK_FS_QUOTACHECK | \
				 MYXFS_SICK_FS_NLINKS | \
				 MYXFS_SICK_FS_METADIR | \
				 MYXFS_SICK_FS_METAPATH)

#define MYXFS_SICK_RG_PRIMARY	(MYXFS_SICK_RG_SUPER | \
				 MYXFS_SICK_RG_BITMAP | \
				 MYXFS_SICK_RG_SUMMARY)

#define MYXFS_SICK_AG_PRIMARY	(MYXFS_SICK_AG_SB | \
				 MYXFS_SICK_AG_AGF | \
				 MYXFS_SICK_AG_AGFL | \
				 MYXFS_SICK_AG_AGI | \
				 MYXFS_SICK_AG_BNOBT | \
				 MYXFS_SICK_AG_CNTBT | \
				 MYXFS_SICK_AG_INOBT | \
				 MYXFS_SICK_AG_FINOBT | \
				 MYXFS_SICK_AG_RMAPBT | \
				 MYXFS_SICK_AG_REFCNTBT)

#define MYXFS_SICK_INO_PRIMARY	(MYXFS_SICK_INO_CORE | \
				 MYXFS_SICK_INO_BMBTD | \
				 MYXFS_SICK_INO_BMBTA | \
				 MYXFS_SICK_INO_BMBTC | \
				 MYXFS_SICK_INO_DIR | \
				 MYXFS_SICK_INO_XATTR | \
				 MYXFS_SICK_INO_SYMLINK | \
				 MYXFS_SICK_INO_PARENT | \
				 MYXFS_SICK_INO_DIRTREE)

#define MYXFS_SICK_INO_ZAPPED	(MYXFS_SICK_INO_BMBTD_ZAPPED | \
				 MYXFS_SICK_INO_BMBTA_ZAPPED | \
				 MYXFS_SICK_INO_DIR_ZAPPED | \
				 MYXFS_SICK_INO_SYMLINK_ZAPPED)

/* Secondary state related to (but not primary evidence of) health problems. */
#define MYXFS_SICK_FS_SECONDARY	(0)
#define MYXFS_SICK_RG_SECONDARY	(0)
#define MYXFS_SICK_AG_SECONDARY	(0)
#define MYXFS_SICK_INO_SECONDARY	(MYXFS_SICK_INO_FORGET)

/* Evidence of health problems elsewhere. */
#define MYXFS_SICK_FS_INDIRECT	(0)
#define MYXFS_SICK_RG_INDIRECT	(0)
#define MYXFS_SICK_AG_INDIRECT	(MYXFS_SICK_AG_INODES)
#define MYXFS_SICK_INO_INDIRECT	(0)

/* All health masks. */
#define MYXFS_SICK_FS_ALL		(MYXFS_SICK_FS_PRIMARY | \
				 MYXFS_SICK_FS_SECONDARY | \
				 MYXFS_SICK_FS_INDIRECT)

#define MYXFS_SICK_RG_ALL		(MYXFS_SICK_RG_PRIMARY | \
				 MYXFS_SICK_RG_SECONDARY | \
				 MYXFS_SICK_RG_INDIRECT)

#define MYXFS_SICK_AG_ALL		(MYXFS_SICK_AG_PRIMARY | \
				 MYXFS_SICK_AG_SECONDARY | \
				 MYXFS_SICK_AG_INDIRECT)

#define MYXFS_SICK_INO_ALL	(MYXFS_SICK_INO_PRIMARY | \
				 MYXFS_SICK_INO_SECONDARY | \
				 MYXFS_SICK_INO_INDIRECT | \
				 MYXFS_SICK_INO_ZAPPED)

/*
 * These functions must be provided by the myxfs implementation.  Function
 * behavior with respect to the first argument should be as follows:
 *
 * myxfs_*_mark_sick:        Set the sick flags and do not set checked flags.
 *                         Runtime code should call this upon encountering
 *                         a corruption.
 *
 * myxfs_*_mark_corrupt:     Set the sick and checked flags simultaneously.
 *                         Fsck tools should call this when corruption is
 *                         found.
 *
 * myxfs_*_mark_healthy:     Clear the sick flags and set the checked flags.
 *                         Fsck tools should call this after correcting errors.
 *
 * myxfs_*_measure_sickness: Return the sick and check status in the provided
 *                         out parameters.
 */

void myxfs_fs_mark_sick(struct myxfs_mount *mp, unsigned int mask);
void myxfs_fs_mark_corrupt(struct myxfs_mount *mp, unsigned int mask);
void myxfs_fs_mark_healthy(struct myxfs_mount *mp, unsigned int mask);
void myxfs_fs_measure_sickness(struct myxfs_mount *mp, unsigned int *sick,
		unsigned int *checked);

void myxfs_rgno_mark_sick(struct myxfs_mount *mp, myxfs_rgnumber_t rgno,
		unsigned int mask);

void myxfs_agno_mark_sick(struct myxfs_mount *mp, myxfs_agnumber_t agno,
		unsigned int mask);
void myxfs_group_mark_sick(struct myxfs_group *xg, unsigned int mask);
#define myxfs_ag_mark_sick(pag, mask) \
	myxfs_group_mark_sick(pag_group(pag), (mask))
void myxfs_group_mark_corrupt(struct myxfs_group *xg, unsigned int mask);
void myxfs_group_mark_healthy(struct myxfs_group *xg, unsigned int mask);
void myxfs_group_measure_sickness(struct myxfs_group *xg, unsigned int *sick,
		unsigned int *checked);

void myxfs_inode_mark_sick(struct myxfs_inode *ip, unsigned int mask);
void myxfs_inode_mark_corrupt(struct myxfs_inode *ip, unsigned int mask);
void myxfs_inode_mark_healthy(struct myxfs_inode *ip, unsigned int mask);
void myxfs_inode_measure_sickness(struct myxfs_inode *ip, unsigned int *sick,
		unsigned int *checked);

void myxfs_health_unmount(struct myxfs_mount *mp);
void myxfs_bmap_mark_sick(struct myxfs_inode *ip, int whichfork);
void myxfs_btree_mark_sick(struct myxfs_btree_cur *cur);
void myxfs_dirattr_mark_sick(struct myxfs_inode *ip, int whichfork);
void myxfs_da_mark_sick(struct myxfs_da_args *args);

/* Now some helpers. */

static inline bool
myxfs_fs_has_sickness(struct myxfs_mount *mp, unsigned int mask)
{
	unsigned int	sick, checked;

	myxfs_fs_measure_sickness(mp, &sick, &checked);
	return sick & mask;
}

static inline bool
myxfs_group_has_sickness(
	struct myxfs_group	*xg,
	unsigned int		mask)
{
	unsigned int		sick, checked;

	myxfs_group_measure_sickness(xg, &sick, &checked);
	return sick & mask;
}

#define myxfs_ag_has_sickness(pag, mask) \
	myxfs_group_has_sickness(pag_group(pag), (mask))
#define myxfs_ag_is_healthy(pag) \
	(!myxfs_ag_has_sickness((pag), UINT_MAX))

#define myxfs_rtgroup_has_sickness(rtg, mask) \
	myxfs_group_has_sickness(rtg_group(rtg), (mask))
#define myxfs_rtgroup_is_healthy(rtg) \
	(!myxfs_rtgroup_has_sickness((rtg), UINT_MAX))

static inline bool
myxfs_inode_has_sickness(struct myxfs_inode *ip, unsigned int mask)
{
	unsigned int	sick, checked;

	myxfs_inode_measure_sickness(ip, &sick, &checked);
	return sick & mask;
}

static inline bool
myxfs_fs_is_healthy(struct myxfs_mount *mp)
{
	return !myxfs_fs_has_sickness(mp, -1U);
}

static inline bool
myxfs_inode_is_healthy(struct myxfs_inode *ip)
{
	return !myxfs_inode_has_sickness(ip, -1U);
}

void myxfs_fsop_geom_health(struct myxfs_mount *mp, struct myxfs_fsop_geom *geo);
void myxfs_ag_geom_health(struct myxfs_perag *pag, struct myxfs_ag_geometry *ageo);
void myxfs_rtgroup_geom_health(struct myxfs_rtgroup *rtg,
		struct myxfs_rtgroup_geometry *rgeo);
void myxfs_bulkstat_health(struct myxfs_inode *ip, struct myxfs_bulkstat *bs);

#define myxfs_metadata_is_sick(error) \
	(unlikely((error) == -EFSCORRUPTED || (error) == -EFSBADCRC))

#endif	/* __MYXFS_HEALTH_H__ */
