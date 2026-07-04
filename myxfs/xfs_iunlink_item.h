// SPDX-License-Identifier: GPL-2.0
/*
 * Copyright (c) 2020-2022, Red Hat, Inc.
 * All Rights Reserved.
 */
#ifndef MYXFS_IUNLINK_ITEM_H
#define MYXFS_IUNLINK_ITEM_H	1

struct myxfs_trans;
struct myxfs_inode;
struct myxfs_perag;

/* in memory log item structure */
struct myxfs_iunlink_item {
	struct myxfs_log_item	item;
	struct myxfs_inode	*ip;
	struct myxfs_perag	*pag;
	myxfs_agino_t		next_agino;
	myxfs_agino_t		old_agino;
};

extern struct kmem_cache *myxfs_iunlink_cache;

int myxfs_iunlink_log_inode(struct myxfs_trans *tp, struct myxfs_inode *ip,
			struct myxfs_perag *pag, myxfs_agino_t next_agino);

#endif	/* MYXFS_IUNLINK_ITEM_H */
