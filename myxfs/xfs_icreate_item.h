// SPDX-License-Identifier: GPL-2.0
/*
 * Copyright (c) 2008-2010, Dave Chinner
 * All Rights Reserved.
 */
#ifndef MYXFS_ICREATE_ITEM_H
#define MYXFS_ICREATE_ITEM_H	1

/* in memory log item structure */
struct myxfs_icreate_item {
	struct myxfs_log_item	ic_item;
	struct myxfs_icreate_log	ic_format;
};

extern struct kmem_cache *myxfs_icreate_cache;	/* inode create item */

void myxfs_icreate_log(struct myxfs_trans *tp, myxfs_agnumber_t agno,
			myxfs_agblock_t agbno, unsigned int count,
			unsigned int inode_size, myxfs_agblock_t length,
			unsigned int generation);

#endif	/* MYXFS_ICREATE_ITEM_H */
