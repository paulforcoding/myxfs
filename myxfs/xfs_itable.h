// SPDX-License-Identifier: GPL-2.0
/*
 * Copyright (c) 2000-2001 Silicon Graphics, Inc.  All Rights Reserved.
 */
#ifndef __MYXFS_ITABLE_H__
#define	__MYXFS_ITABLE_H__

/* In-memory representation of a userspace request for batch inode data. */
struct myxfs_ibulk {
	struct myxfs_mount	*mp;
	struct mnt_idmap	*idmap;
	void __user		*ubuffer; /* user output buffer */
	myxfs_ino_t		startino; /* start with this inode */
	unsigned int		icount;   /* number of elements in ubuffer */
	unsigned int		ocount;   /* number of records returned */
	unsigned int		flags;    /* see MYXFS_IBULK_FLAG_* */
};

/* Only iterate within the same AG as startino */
#define MYXFS_IBULK_SAME_AG	(1U << 0)

/* Fill out the bs_extents64 field if set. */
#define MYXFS_IBULK_NREXT64	(1U << 1)

/* Signal that we can return metadata directories. */
#define MYXFS_IBULK_METADIR	(1U << 2)

/*
 * Advance the user buffer pointer by one record of the given size.  If the
 * buffer is now full, return the appropriate error code.
 */
static inline int
myxfs_ibulk_advance(
	struct myxfs_ibulk	*breq,
	size_t			bytes)
{
	char __user		*b = breq->ubuffer;

	breq->ubuffer = b + bytes;
	breq->ocount++;
	return breq->ocount == breq->icount ? -ECANCELED : 0;
}

/*
 * Return stat information in bulk (by-inode) for the filesystem.
 */

/*
 * Return codes for the formatter function are 0 to continue iterating, and
 * non-zero to stop iterating.  Any non-zero value will be passed up to the
 * bulkstat/inumbers caller.  The special value -ECANCELED can be used to stop
 * iteration, as neither bulkstat nor inumbers will ever generate that error
 * code on their own.
 */

typedef int (*bulkstat_one_fmt_pf)(struct myxfs_ibulk *breq,
		const struct myxfs_bulkstat *bstat);

int myxfs_bulkstat_one(struct myxfs_ibulk *breq, bulkstat_one_fmt_pf formatter);
int myxfs_bulkstat(struct myxfs_ibulk *breq, bulkstat_one_fmt_pf formatter);
void myxfs_bulkstat_to_bstat(struct myxfs_mount *mp, struct myxfs_bstat *bs1,
		const struct myxfs_bulkstat *bstat);

typedef int (*inumbers_fmt_pf)(struct myxfs_ibulk *breq,
		const struct myxfs_inumbers *igrp);

int myxfs_inumbers(struct myxfs_ibulk *breq, inumbers_fmt_pf formatter);
void myxfs_inumbers_to_inogrp(struct myxfs_inogrp *ig1,
		const struct myxfs_inumbers *ig);

#endif	/* __MYXFS_ITABLE_H__ */
