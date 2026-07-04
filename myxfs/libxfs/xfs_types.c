// SPDX-License-Identifier: GPL-2.0
/*
 * Copyright (c) 2000-2002,2005 Silicon Graphics, Inc.
 * Copyright (C) 2017 Oracle.
 * All Rights Reserved.
 */
#include "xfs.h"
#include "xfs_fs.h"
#include "xfs_format.h"
#include "xfs_shared.h"
#include "xfs_trans_resv.h"
#include "xfs_bit.h"
#include "xfs_mount.h"
#include "xfs_ag.h"
#include "xfs_rtbitmap.h"
#include "xfs_rtgroup.h"


/*
 * Verify that an AG block number pointer neither points outside the AG
 * nor points at static metadata.
 */
static inline bool
myxfs_verify_agno_agbno(
	struct myxfs_mount	*mp,
	myxfs_agnumber_t		agno,
	myxfs_agblock_t		agbno)
{
	myxfs_agblock_t		eoag;

	eoag = myxfs_ag_block_count(mp, agno);
	if (agbno >= eoag)
		return false;
	if (agbno <= MYXFS_AGFL_BLOCK(mp))
		return false;
	return true;
}

/*
 * Verify that an FS block number pointer neither points outside the
 * filesystem nor points at static AG metadata.
 */
inline bool
myxfs_verify_fsbno(
	struct myxfs_mount	*mp,
	myxfs_fsblock_t		fsbno)
{
	myxfs_agnumber_t		agno = MYXFS_FSB_TO_AGNO(mp, fsbno);

	if (agno >= mp->m_sb.sb_agcount)
		return false;
	return myxfs_verify_agno_agbno(mp, agno, MYXFS_FSB_TO_AGBNO(mp, fsbno));
}

/*
 * Verify that a data device extent is fully contained inside the filesystem,
 * does not cross an AG boundary, and does not point at static metadata.
 */
bool
myxfs_verify_fsbext(
	struct myxfs_mount	*mp,
	myxfs_fsblock_t		fsbno,
	myxfs_fsblock_t		len)
{
	if (fsbno + len <= fsbno)
		return false;

	if (!myxfs_verify_fsbno(mp, fsbno))
		return false;

	if (!myxfs_verify_fsbno(mp, fsbno + len - 1))
		return false;

	return  MYXFS_FSB_TO_AGNO(mp, fsbno) ==
		MYXFS_FSB_TO_AGNO(mp, fsbno + len - 1);
}

/*
 * Verify that an AG inode number pointer neither points outside the AG
 * nor points at static metadata.
 */
static inline bool
myxfs_verify_agno_agino(
	struct myxfs_mount	*mp,
	myxfs_agnumber_t		agno,
	myxfs_agino_t		agino)
{
	myxfs_agino_t		first;
	myxfs_agino_t		last;

	myxfs_agino_range(mp, agno, &first, &last);
	return agino >= first && agino <= last;
}

/*
 * Verify that an FS inode number pointer neither points outside the
 * filesystem nor points at static AG metadata.
 */
inline bool
myxfs_verify_ino(
	struct myxfs_mount	*mp,
	myxfs_ino_t		ino)
{
	myxfs_agnumber_t		agno = MYXFS_INO_TO_AGNO(mp, ino);
	myxfs_agino_t		agino = MYXFS_INO_TO_AGINO(mp, ino);

	if (agno >= mp->m_sb.sb_agcount)
		return false;
	if (MYXFS_AGINO_TO_INO(mp, agno, agino) != ino)
		return false;
	return myxfs_verify_agno_agino(mp, agno, agino);
}

/* Is this an internal inode number? */
inline bool
myxfs_is_sb_inum(
	struct myxfs_mount	*mp,
	myxfs_ino_t		ino)
{
	return ino == mp->m_sb.sb_rbmino || ino == mp->m_sb.sb_rsumino ||
		(myxfs_has_quota(mp) &&
		 myxfs_is_quota_inode(&mp->m_sb, ino));
}

/*
 * Verify that a directory entry's inode number doesn't point at an internal
 * inode, empty space, or static AG metadata.
 */
bool
myxfs_verify_dir_ino(
	struct myxfs_mount	*mp,
	myxfs_ino_t		ino)
{
	if (myxfs_is_sb_inum(mp, ino))
		return false;
	return myxfs_verify_ino(mp, ino);
}

/*
 * Verify that a realtime block number pointer neither points outside the
 * allocatable areas of the rtgroup nor off the end of the realtime
 * device.
 */
inline bool
myxfs_verify_rtbno(
	struct myxfs_mount	*mp,
	myxfs_rtblock_t		rtbno)
{
	if (myxfs_has_rtgroups(mp)) {
		myxfs_rgnumber_t	rgno = myxfs_rtb_to_rgno(mp, rtbno);
		myxfs_rtxnum_t	rtx = myxfs_rtb_to_rtx(mp, rtbno);

		if (rgno >= mp->m_sb.sb_rgcount)
			return false;
		if (rtx >= myxfs_rtgroup_extents(mp, rgno))
			return false;
		if (myxfs_has_rtsb(mp) && rgno == 0 && rtx == 0)
			return false;
		return true;
	}

	return rtbno < mp->m_sb.sb_rblocks;
}

/*
 * Verify that an allocated realtime device extent neither points outside
 * allocatable areas of the rtgroup, across an rtgroup boundary, nor off the
 * end of the realtime device.
 */
bool
myxfs_verify_rtbext(
	struct myxfs_mount	*mp,
	myxfs_rtblock_t		rtbno,
	myxfs_filblks_t		len)
{
	if (rtbno + len <= rtbno)
		return false;

	if (!myxfs_verify_rtbno(mp, rtbno))
		return false;

	if (!myxfs_verify_rtbno(mp, rtbno + len - 1))
		return false;

	if (myxfs_has_rtgroups(mp) &&
	    myxfs_rtb_to_rgno(mp, rtbno) != myxfs_rtb_to_rgno(mp, rtbno + len - 1))
		return false;

	return true;
}

/* Calculate the range of valid icount values. */
inline void
myxfs_icount_range(
	struct myxfs_mount	*mp,
	unsigned long long	*min,
	unsigned long long	*max)
{
	unsigned long long	nr_inos = 0;
	struct myxfs_perag	*pag = NULL;

	/* root, rtbitmap, rtsum all live in the first chunk */
	*min = MYXFS_INODES_PER_CHUNK;

	while ((pag = myxfs_perag_next(mp, pag)))
		nr_inos += pag->agino_max - pag->agino_min + 1;
	*max = nr_inos;
}

/* Sanity-checking of inode counts. */
bool
myxfs_verify_icount(
	struct myxfs_mount	*mp,
	unsigned long long	icount)
{
	unsigned long long	min, max;

	myxfs_icount_range(mp, &min, &max);
	return icount >= min && icount <= max;
}

/* Sanity-checking of dir/attr block offsets. */
bool
myxfs_verify_dablk(
	struct myxfs_mount	*mp,
	myxfs_fileoff_t		dabno)
{
	myxfs_dablk_t		max_dablk = -1U;

	return dabno <= max_dablk;
}

/* Check that a file block offset does not exceed the maximum. */
bool
myxfs_verify_fileoff(
	struct myxfs_mount	*mp,
	myxfs_fileoff_t		off)
{
	return off <= MYXFS_MAX_FILEOFF;
}

/* Check that a range of file block offsets do not exceed the maximum. */
bool
myxfs_verify_fileext(
	struct myxfs_mount	*mp,
	myxfs_fileoff_t		off,
	myxfs_fileoff_t		len)
{
	if (off + len <= off)
		return false;

	if (!myxfs_verify_fileoff(mp, off))
		return false;

	return myxfs_verify_fileoff(mp, off + len - 1);
}
