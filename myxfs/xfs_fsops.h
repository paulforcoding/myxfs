// SPDX-License-Identifier: GPL-2.0
/*
 * Copyright (c) 2000-2001,2005 Silicon Graphics, Inc.
 * All Rights Reserved.
 */
#ifndef __MYXFS_FSOPS_H__
#define	__MYXFS_FSOPS_H__

int myxfs_growfs_data(struct myxfs_mount *mp, struct myxfs_growfs_data *in);
int myxfs_growfs_log(struct myxfs_mount *mp, struct myxfs_growfs_log *in);
int myxfs_reserve_blocks(struct myxfs_mount *mp, uint64_t request);
int myxfs_fs_goingdown(struct myxfs_mount *mp, uint32_t inflags);

int myxfs_fs_reserve_ag_blocks(struct myxfs_mount *mp);
void myxfs_fs_unreserve_ag_blocks(struct myxfs_mount *mp);

#endif	/* __MYXFS_FSOPS_H__ */
