// SPDX-License-Identifier: GPL-2.0
/*
 * Copyright (c) 2000-2005 Silicon Graphics, Inc.
 * All Rights Reserved.
 */
#ifndef __MYXFS_QUOTA_DEFS_H__
#define __MYXFS_QUOTA_DEFS_H__

/*
 * Quota definitions shared between user and kernel source trees.
 */

/*
 * Even though users may not have quota limits occupying all 64-bits,
 * they may need 64-bit accounting. Hence, 64-bit quota-counters,
 * and quota-limits. This is a waste in the common case, but hey ...
 */
typedef uint64_t	myxfs_qcnt_t;

typedef uint8_t		myxfs_dqtype_t;

#define MYXFS_DQTYPE_STRINGS \
	{ MYXFS_DQTYPE_USER,	"USER" }, \
	{ MYXFS_DQTYPE_PROJ,	"PROJ" }, \
	{ MYXFS_DQTYPE_GROUP,	"GROUP" }, \
	{ MYXFS_DQTYPE_BIGTIME,	"BIGTIME" }

/*
 * flags for q_flags field in the dquot.
 */
#define MYXFS_DQFLAG_DIRTY	(1u << 0)	/* dquot is dirty */
#define MYXFS_DQFLAG_FREEING	(1u << 1)	/* dquot is being torn down */

#define MYXFS_DQFLAG_STRINGS \
	{ MYXFS_DQFLAG_DIRTY,	"DIRTY" }, \
	{ MYXFS_DQFLAG_FREEING,	"FREEING" }

/*
 * We have the possibility of all three quota types being active at once, and
 * hence free space modification requires modification of all three current
 * dquots in a single transaction. For this case we need to have a reservation
 * of at least 3 dquots.
 *
 * However, a chmod operation can change both UID and GID in a single
 * transaction, resulting in requiring {old, new} x {uid, gid} dquots to be
 * modified. Hence for this case we need to reserve space for at least 4 dquots.
 *
 * And in the worst case, there's a rename operation that can be modifying up to
 * 4 inodes with dquots attached to them. In reality, the only inodes that can
 * have their dquots modified are the source and destination directory inodes
 * due to directory name creation and removal. That can require space allocation
 * and/or freeing on both directory inodes, and hence all three dquots on each
 * inode can be modified. And if the directories are world writeable, all the
 * dquots can be unique and so 6 dquots can be modified....
 *
 * And, of course, we also need to take into account the dquot log format item
 * used to describe each dquot.
 */
#define MYXFS_DQUOT_LOGRES	\
	((sizeof(struct myxfs_dq_logformat) + sizeof(struct myxfs_disk_dquot)) * 6)

#define MYXFS_IS_QUOTA_ON(mp)		((mp)->m_qflags & MYXFS_ALL_QUOTA_ACCT)
#define MYXFS_IS_UQUOTA_ON(mp)		((mp)->m_qflags & MYXFS_UQUOTA_ACCT)
#define MYXFS_IS_PQUOTA_ON(mp)		((mp)->m_qflags & MYXFS_PQUOTA_ACCT)
#define MYXFS_IS_GQUOTA_ON(mp)		((mp)->m_qflags & MYXFS_GQUOTA_ACCT)
#define MYXFS_IS_UQUOTA_ENFORCED(mp)	((mp)->m_qflags & MYXFS_UQUOTA_ENFD)
#define MYXFS_IS_GQUOTA_ENFORCED(mp)	((mp)->m_qflags & MYXFS_GQUOTA_ENFD)
#define MYXFS_IS_PQUOTA_ENFORCED(mp)	((mp)->m_qflags & MYXFS_PQUOTA_ENFD)

/*
 * Flags to tell various functions what to do. Not all of these are meaningful
 * to a single function. None of these MYXFS_QMOPT_* flags are meant to have
 * persistent values (ie. their values can and will change between versions)
 */
#define MYXFS_QMOPT_UQUOTA	(1u << 0) /* user dquot requested */
#define MYXFS_QMOPT_GQUOTA	(1u << 1) /* group dquot requested */
#define MYXFS_QMOPT_PQUOTA	(1u << 2) /* project dquot requested */
#define MYXFS_QMOPT_FORCE_RES	(1u << 3) /* ignore quota limits */
#define MYXFS_QMOPT_SBVERSION	(1u << 4) /* change superblock version num */

/*
 * flags to myxfs_trans_mod_dquot to indicate which field needs to be
 * modified.
 */
#define MYXFS_QMOPT_RES_REGBLKS	(1u << 7)
#define MYXFS_QMOPT_RES_RTBLKS	(1u << 8)
#define MYXFS_QMOPT_BCOUNT	(1u << 9)
#define MYXFS_QMOPT_ICOUNT	(1u << 10)
#define MYXFS_QMOPT_RTBCOUNT	(1u << 11)
#define MYXFS_QMOPT_DELBCOUNT	(1u << 12)
#define MYXFS_QMOPT_DELRTBCOUNT	(1u << 13)
#define MYXFS_QMOPT_RES_INOS	(1u << 14)

/*
 * flags for dqalloc.
 */
#define MYXFS_QMOPT_INHERIT	(1u << 31)

#define MYXFS_QMOPT_FLAGS \
	{ MYXFS_QMOPT_UQUOTA,		"UQUOTA" }, \
	{ MYXFS_QMOPT_PQUOTA,		"PQUOTA" }, \
	{ MYXFS_QMOPT_FORCE_RES,		"FORCE_RES" }, \
	{ MYXFS_QMOPT_SBVERSION,		"SBVERSION" }, \
	{ MYXFS_QMOPT_GQUOTA,		"GQUOTA" }, \
	{ MYXFS_QMOPT_INHERIT,		"INHERIT" }, \
	{ MYXFS_QMOPT_RES_REGBLKS,	"RES_REGBLKS" }, \
	{ MYXFS_QMOPT_RES_RTBLKS,		"RES_RTBLKS" }, \
	{ MYXFS_QMOPT_BCOUNT,		"BCOUNT" }, \
	{ MYXFS_QMOPT_ICOUNT,		"ICOUNT" }, \
	{ MYXFS_QMOPT_RTBCOUNT,		"RTBCOUNT" }, \
	{ MYXFS_QMOPT_DELBCOUNT,		"DELBCOUNT" }, \
	{ MYXFS_QMOPT_DELRTBCOUNT,	"DELRTBCOUNT" }, \
	{ MYXFS_QMOPT_RES_INOS,		"RES_INOS" }

/*
 * flags to myxfs_trans_mod_dquot.
 */
#define MYXFS_TRANS_DQ_RES_BLKS	MYXFS_QMOPT_RES_REGBLKS
#define MYXFS_TRANS_DQ_RES_RTBLKS	MYXFS_QMOPT_RES_RTBLKS
#define MYXFS_TRANS_DQ_RES_INOS	MYXFS_QMOPT_RES_INOS
#define MYXFS_TRANS_DQ_BCOUNT	MYXFS_QMOPT_BCOUNT
#define MYXFS_TRANS_DQ_DELBCOUNT	MYXFS_QMOPT_DELBCOUNT
#define MYXFS_TRANS_DQ_ICOUNT	MYXFS_QMOPT_ICOUNT
#define MYXFS_TRANS_DQ_RTBCOUNT	MYXFS_QMOPT_RTBCOUNT
#define MYXFS_TRANS_DQ_DELRTBCOUNT MYXFS_QMOPT_DELRTBCOUNT


#define MYXFS_QMOPT_QUOTALL	\
		(MYXFS_QMOPT_UQUOTA | MYXFS_QMOPT_PQUOTA | MYXFS_QMOPT_GQUOTA)
#define MYXFS_QMOPT_RESBLK_MASK	(MYXFS_QMOPT_RES_REGBLKS | MYXFS_QMOPT_RES_RTBLKS)


extern myxfs_failaddr_t myxfs_dquot_verify(struct myxfs_mount *mp,
		struct myxfs_disk_dquot *ddq, myxfs_dqid_t id);
extern myxfs_failaddr_t myxfs_dqblk_verify(struct myxfs_mount *mp,
		struct myxfs_dqblk *dqb, myxfs_dqid_t id);
extern int myxfs_calc_dquots_per_chunk(unsigned int nbblks);
extern void myxfs_dqblk_repair(struct myxfs_mount *mp, struct myxfs_dqblk *dqb,
		myxfs_dqid_t id, myxfs_dqtype_t type);

struct myxfs_dquot;
time64_t myxfs_dquot_from_disk_ts(struct myxfs_disk_dquot *ddq,
		__be32 dtimer);
__be32 myxfs_dquot_to_disk_ts(struct myxfs_dquot *ddq, time64_t timer);

static inline const char *
myxfs_dqinode_path(myxfs_dqtype_t type)
{
	switch (type) {
	case MYXFS_DQTYPE_USER:
		return "user";
	case MYXFS_DQTYPE_GROUP:
		return "group";
	case MYXFS_DQTYPE_PROJ:
		return "project";
	}

	ASSERT(0);
	return NULL;
}

static inline enum myxfs_metafile_type
myxfs_dqinode_metafile_type(myxfs_dqtype_t type)
{
	switch (type) {
	case MYXFS_DQTYPE_USER:
		return MYXFS_METAFILE_USRQUOTA;
	case MYXFS_DQTYPE_GROUP:
		return MYXFS_METAFILE_GRPQUOTA;
	case MYXFS_DQTYPE_PROJ:
		return MYXFS_METAFILE_PRJQUOTA;
	}

	ASSERT(0);
	return MYXFS_METAFILE_UNKNOWN;
}

unsigned int myxfs_dqinode_sick_mask(myxfs_dqtype_t type);

int myxfs_dqinode_load(struct myxfs_trans *tp, struct myxfs_inode *dp,
		myxfs_dqtype_t type, struct myxfs_inode **ipp);
int myxfs_dqinode_metadir_create(struct myxfs_inode *dp, myxfs_dqtype_t type,
		struct myxfs_inode **ipp);
int myxfs_dqinode_metadir_link(struct myxfs_inode *dp, myxfs_dqtype_t type,
		struct myxfs_inode *ip);
int myxfs_dqinode_mkdir_parent(struct myxfs_mount *mp, struct myxfs_inode **dpp);
int myxfs_dqinode_load_parent(struct myxfs_trans *tp, struct myxfs_inode **dpp);

#endif	/* __MYXFS_QUOTA_H__ */
