/* SPDX-License-Identifier: GPL-2.0 */
/*
 * Copyright (c) 2013 Red Hat, Inc.
 * All Rights Reserved.
 */
#ifndef __MYXFS_ATTR_REMOTE_H__
#define	__MYXFS_ATTR_REMOTE_H__

unsigned int myxfs_attr3_rmt_blocks(struct myxfs_mount *mp, unsigned int attrlen);

/* Number of rmt blocks needed to store the maximally sized attr value */
static inline unsigned int myxfs_attr3_max_rmt_blocks(struct myxfs_mount *mp)
{
	return myxfs_attr3_rmt_blocks(mp, MYXFS_XATTR_SIZE_MAX);
}

int myxfs_attr_rmtval_get(struct myxfs_da_args *args);
int myxfs_attr_rmtval_stale(struct myxfs_inode *ip, struct myxfs_bmbt_irec *map,
		myxfs_buf_flags_t incore_flags);
int myxfs_attr_rmtval_invalidate(struct myxfs_da_args *args);
int myxfs_attr_rmtval_remove(struct myxfs_attr_intent *attr);
int myxfs_attr_rmt_find_hole(struct myxfs_da_args *args);
int myxfs_attr_rmtval_set_value(struct myxfs_da_args *args);
int myxfs_attr_rmtval_set_blk(struct myxfs_attr_intent *attr);
int myxfs_attr_rmtval_find_space(struct myxfs_attr_intent *attr);
#endif /* __MYXFS_ATTR_REMOTE_H__ */
