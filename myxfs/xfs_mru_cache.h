// SPDX-License-Identifier: GPL-2.0
/*
 * Copyright (c) 2006-2007 Silicon Graphics, Inc.
 * All Rights Reserved.
 */
#ifndef __MYXFS_MRU_CACHE_H__
#define __MYXFS_MRU_CACHE_H__

struct myxfs_mru_cache;

struct myxfs_mru_cache_elem {
	struct list_head list_node;
	unsigned long	key;
};

/* Function pointer type for callback to free a client's data pointer. */
typedef void (*myxfs_mru_cache_free_func_t)(void *, struct myxfs_mru_cache_elem *);

int myxfs_mru_cache_init(void);
void myxfs_mru_cache_uninit(void);
int myxfs_mru_cache_create(struct myxfs_mru_cache **mrup, void *data,
		unsigned int lifetime_ms, unsigned int grp_count,
		myxfs_mru_cache_free_func_t free_func);
void myxfs_mru_cache_destroy(struct myxfs_mru_cache *mru);
int myxfs_mru_cache_insert(struct myxfs_mru_cache *mru, unsigned long key,
		struct myxfs_mru_cache_elem *elem);
struct myxfs_mru_cache_elem *
myxfs_mru_cache_remove(struct myxfs_mru_cache *mru, unsigned long key);
void myxfs_mru_cache_delete(struct myxfs_mru_cache *mru, unsigned long key);
struct myxfs_mru_cache_elem *
myxfs_mru_cache_lookup(struct myxfs_mru_cache *mru, unsigned long key);
void myxfs_mru_cache_done(struct myxfs_mru_cache *mru);

#endif /* __MYXFS_MRU_CACHE_H__ */
