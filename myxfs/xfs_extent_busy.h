// SPDX-License-Identifier: GPL-2.0
/*
 * Copyright (c) 2000-2002,2005 Silicon Graphics, Inc.
 * Copyright (c) 2010 David Chinner.
 * Copyright (c) 2011 Christoph Hellwig.
 * All Rights Reserved.
 */
#ifndef __MYXFS_EXTENT_BUSY_H__
#define	__MYXFS_EXTENT_BUSY_H__

struct myxfs_group;
struct myxfs_mount;
struct myxfs_trans;

/*
 * Busy block/extent entry.  Indexed by a rbtree in the group to mark blocks
 * that have been freed but whose transactions aren't committed to disk yet.
 */
struct myxfs_extent_busy {
	struct rb_node	rb_node;	/* group by-bno indexed search tree */
	struct list_head list;		/* transaction busy extent list */
	struct myxfs_group *group;
	myxfs_agblock_t	bno;
	myxfs_extlen_t	length;
	unsigned int	flags;
#define MYXFS_EXTENT_BUSY_DISCARDED	0x01	/* undergoing a discard op. */
#define MYXFS_EXTENT_BUSY_SKIP_DISCARD	0x02	/* do not discard */
};

/*
 * List used to track groups of related busy extents all the way through
 * to discard completion.
 */
struct myxfs_busy_extents {
	struct list_head	extent_list;
	struct work_struct	endio_work;

	/*
	 * Owner is the object containing the struct myxfs_busy_extents to free
	 * once the busy extents have been processed. If only the
	 * myxfs_busy_extents object needs freeing, then point this at itself.
	 */
	void			*owner;
};

void myxfs_extent_busy_insert(struct myxfs_trans *tp, struct myxfs_group *xg,
		myxfs_agblock_t bno, myxfs_extlen_t len, unsigned int flags);
void myxfs_extent_busy_insert_discard(struct myxfs_group *xg, myxfs_agblock_t bno,
		myxfs_extlen_t len, struct list_head *busy_list);
void myxfs_extent_busy_clear(struct list_head *list, bool do_discard);
int myxfs_extent_busy_search(struct myxfs_group *xg, myxfs_agblock_t bno,
		myxfs_extlen_t len);
void myxfs_extent_busy_reuse(struct myxfs_group *xg, myxfs_agblock_t fbno,
		myxfs_extlen_t flen, bool userdata);
bool myxfs_extent_busy_trim(struct myxfs_group *xg, myxfs_extlen_t minlen,
		myxfs_extlen_t maxlen, myxfs_agblock_t *bno, myxfs_extlen_t *len,
		unsigned *busy_gen);
int myxfs_extent_busy_flush(struct myxfs_trans *tp, struct myxfs_group *xg,
		unsigned busy_gen, uint32_t alloc_flags);
void myxfs_extent_busy_wait_all(struct myxfs_mount *mp);
bool myxfs_extent_busy_list_empty(struct myxfs_group *xg, unsigned int *busy_gen);
struct myxfs_extent_busy_tree *myxfs_extent_busy_alloc(void);

int myxfs_extent_busy_ag_cmp(void *priv, const struct list_head *a,
		const struct list_head *b);
static inline void myxfs_extent_busy_sort(struct list_head *list)
{
	list_sort(NULL, list, myxfs_extent_busy_ag_cmp);
}

#endif /* __MYXFS_EXTENT_BUSY_H__ */
