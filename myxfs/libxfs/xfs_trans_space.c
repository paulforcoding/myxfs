// SPDX-License-Identifier: GPL-2.0
/*
 * Copyright (c) 2000,2005 Silicon Graphics, Inc.
 * All Rights Reserved.
 */
#include "xfs.h"
#include "xfs_fs.h"
#include "xfs_shared.h"
#include "xfs_format.h"
#include "xfs_da_format.h"
#include "xfs_log_format.h"
#include "xfs_trans_resv.h"
#include "xfs_mount.h"
#include "xfs_da_btree.h"
#include "xfs_bmap_btree.h"
#include "xfs_trans_space.h"

/* Calculate the disk space required to add a parent pointer. */
unsigned int
myxfs_parent_calc_space_res(
	struct myxfs_mount	*mp,
	unsigned int		namelen)
{
	/*
	 * Parent pointers are always the first attr in an attr tree, and never
	 * larger than a block
	 */
	return MYXFS_DAENTER_SPACE_RES(mp, MYXFS_ATTR_FORK) +
	       MYXFS_NEXTENTADD_SPACE_RES(mp, namelen, MYXFS_ATTR_FORK);
}

unsigned int
myxfs_create_space_res(
	struct myxfs_mount	*mp,
	unsigned int		namelen)
{
	unsigned int		ret;

	ret = MYXFS_IALLOC_SPACE_RES(mp) + MYXFS_DIRENTER_SPACE_RES(mp, namelen);
	if (myxfs_has_parent(mp))
		ret += myxfs_parent_calc_space_res(mp, namelen);

	return ret;
}

unsigned int
myxfs_mkdir_space_res(
	struct myxfs_mount	*mp,
	unsigned int		namelen)
{
	return myxfs_create_space_res(mp, namelen);
}

unsigned int
myxfs_link_space_res(
	struct myxfs_mount	*mp,
	unsigned int		namelen)
{
	unsigned int		ret;

	ret = MYXFS_DIRENTER_SPACE_RES(mp, namelen);
	if (myxfs_has_parent(mp))
		ret += myxfs_parent_calc_space_res(mp, namelen);

	return ret;
}

unsigned int
myxfs_symlink_space_res(
	struct myxfs_mount	*mp,
	unsigned int		namelen,
	unsigned int		fsblocks)
{
	unsigned int		ret;

	ret = MYXFS_IALLOC_SPACE_RES(mp) + MYXFS_DIRENTER_SPACE_RES(mp, namelen) +
			fsblocks;

	if (myxfs_has_parent(mp))
		ret += myxfs_parent_calc_space_res(mp, namelen);

	return ret;
}

unsigned int
myxfs_remove_space_res(
	struct myxfs_mount	*mp,
	unsigned int		namelen)
{
	unsigned int		ret = MYXFS_DIRREMOVE_SPACE_RES(mp);

	if (myxfs_has_parent(mp))
		ret += myxfs_parent_calc_space_res(mp, namelen);

	return ret;
}

unsigned int
myxfs_rename_space_res(
	struct myxfs_mount	*mp,
	unsigned int		src_namelen,
	bool			target_exists,
	unsigned int		target_namelen,
	bool			has_whiteout)
{
	unsigned int		ret;

	ret = MYXFS_DIRREMOVE_SPACE_RES(mp) +
			MYXFS_DIRENTER_SPACE_RES(mp, target_namelen);

	if (myxfs_has_parent(mp)) {
		if (has_whiteout)
			ret += myxfs_parent_calc_space_res(mp, src_namelen);
		ret += 2 * myxfs_parent_calc_space_res(mp, target_namelen);
	}

	if (target_exists)
		ret += myxfs_parent_calc_space_res(mp, target_namelen);

	return ret;
}
