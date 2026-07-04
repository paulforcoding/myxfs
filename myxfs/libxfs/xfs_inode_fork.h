// SPDX-License-Identifier: GPL-2.0
/*
 * Copyright (c) 2000-2003,2005 Silicon Graphics, Inc.
 * All Rights Reserved.
 */
#ifndef	__MYXFS_INODE_FORK_H__
#define	__MYXFS_INODE_FORK_H__

struct myxfs_inode_log_item;
struct myxfs_dinode;

/*
 * File incore extent information, present for each of data & attr forks.
 */
struct myxfs_ifork {
	int64_t			if_bytes;	/* bytes in if_data */
	struct myxfs_btree_block	*if_broot;	/* file's incore btree root */
	unsigned int		if_seq;		/* fork mod counter */
	int			if_height;	/* height of the extent tree */
	void			*if_data;	/* extent tree root or
						   inline data */
	myxfs_extnum_t		if_nextents;	/* # of extents in this fork */
	short			if_broot_bytes;	/* bytes allocated for root */
	int8_t			if_format;	/* format of this fork */
	uint8_t			if_needextents;	/* extents have not been read */
};

/*
 * Worst-case increase in the fork extent count when we're adding a single
 * extent to a fork and there's no possibility of splitting an existing mapping.
 */
#define MYXFS_IEXT_ADD_NOSPLIT_CNT	(1)

/*
 * Punching out an extent from the middle of an existing extent can cause the
 * extent count to increase by 1.
 * i.e. | Old extent | Hole | Old extent |
 */
#define MYXFS_IEXT_PUNCH_HOLE_CNT		(1)

/*
 * Adding/removing an xattr can cause MYXFS_DA_NODE_MAXDEPTH extents to
 * be added. One extra extent for dabtree in case a local attr is
 * large enough to cause a double split.  It can also cause extent
 * count to increase proportional to the size of a remote xattr's
 * value.
 */
#define MYXFS_IEXT_ATTR_MANIP_CNT(rmt_blks) \
	(MYXFS_DA_NODE_MAXDEPTH + max(1, rmt_blks))

/*
 * A write to a sub-interval of an existing unwritten extent causes the original
 * extent to be split into 3 extents
 * i.e. | Unwritten | Real | Unwritten |
 * Hence extent count can increase by 2.
 */
#define MYXFS_IEXT_WRITE_UNWRITTEN_CNT	(2)


/*
 * Moving an extent to data fork can cause a sub-interval of an existing extent
 * to be unmapped. This will increase extent count by 1. Mapping in the new
 * extent can increase the extent count by 1 again i.e.
 * | Old extent | New extent | Old extent |
 * Hence number of extents increases by 2.
 */
#define MYXFS_IEXT_REFLINK_END_COW_CNT	(2)

/*
 * Removing an initial range of source/donor file's extent and adding a new
 * extent (from donor/source file) in its place will cause extent count to
 * increase by 1.
 */
#define MYXFS_IEXT_SWAP_RMAP_CNT		(1)

/*
 * Fork handling.
 */
#define MYXFS_IFORK_MAXEXT(ip, w) \
	(myxfs_inode_fork_size(ip, w) / sizeof(myxfs_bmbt_rec_t))

static inline bool myxfs_ifork_has_extents(struct myxfs_ifork *ifp)
{
	return ifp->if_format == MYXFS_DINODE_FMT_EXTENTS ||
		ifp->if_format == MYXFS_DINODE_FMT_BTREE;
}

static inline myxfs_extnum_t myxfs_ifork_nextents(struct myxfs_ifork *ifp)
{
	if (!ifp)
		return 0;
	return ifp->if_nextents;
}

static inline int8_t myxfs_ifork_format(struct myxfs_ifork *ifp)
{
	if (!ifp)
		return MYXFS_DINODE_FMT_EXTENTS;
	return ifp->if_format;
}

static inline myxfs_extnum_t myxfs_iext_max_nextents(bool has_large_extent_counts,
				int whichfork)
{
	switch (whichfork) {
	case MYXFS_DATA_FORK:
	case MYXFS_COW_FORK:
		if (has_large_extent_counts)
			return MYXFS_MAX_EXTCNT_DATA_FORK_LARGE;
		return MYXFS_MAX_EXTCNT_DATA_FORK_SMALL;

	case MYXFS_ATTR_FORK:
		if (has_large_extent_counts)
			return MYXFS_MAX_EXTCNT_ATTR_FORK_LARGE;
		return MYXFS_MAX_EXTCNT_ATTR_FORK_SMALL;

	default:
		ASSERT(0);
		return 0;
	}
}

static inline myxfs_extnum_t
myxfs_dfork_data_extents(
	struct myxfs_dinode	*dip)
{
	if (myxfs_dinode_has_large_extent_counts(dip))
		return be64_to_cpu(dip->di_big_nextents);

	return be32_to_cpu(dip->di_nextents);
}

static inline myxfs_extnum_t
myxfs_dfork_attr_extents(
	struct myxfs_dinode	*dip)
{
	if (myxfs_dinode_has_large_extent_counts(dip))
		return be32_to_cpu(dip->di_big_anextents);

	return be16_to_cpu(dip->di_anextents);
}

static inline myxfs_extnum_t
myxfs_dfork_nextents(
	struct myxfs_dinode	*dip,
	int			whichfork)
{
	switch (whichfork) {
	case MYXFS_DATA_FORK:
		return myxfs_dfork_data_extents(dip);
	case MYXFS_ATTR_FORK:
		return myxfs_dfork_attr_extents(dip);
	default:
		ASSERT(0);
		break;
	}

	return 0;
}

void myxfs_ifork_zap_attr(struct myxfs_inode *ip);
void myxfs_ifork_init_attr(struct myxfs_inode *ip, enum myxfs_dinode_fmt format,
		myxfs_extnum_t nextents);
struct myxfs_ifork *myxfs_iext_state_to_fork(struct myxfs_inode *ip, int state);

int		myxfs_iformat_data_fork(struct myxfs_inode *, struct myxfs_dinode *);
int		myxfs_iformat_attr_fork(struct myxfs_inode *, struct myxfs_dinode *);
void		myxfs_iflush_fork(struct myxfs_inode *, struct myxfs_dinode *,
				struct myxfs_inode_log_item *, int);
void		myxfs_idestroy_fork(struct myxfs_ifork *ifp);
void *		myxfs_idata_realloc(struct myxfs_inode *ip, int64_t byte_diff,
				int whichfork);
void		myxfs_iroot_realloc(struct myxfs_inode *, int, int);
int		myxfs_iread_extents(struct myxfs_trans *, struct myxfs_inode *, int);
int		myxfs_iextents_copy(struct myxfs_inode *, struct myxfs_bmbt_rec *,
				  int);
void		myxfs_init_local_fork(struct myxfs_inode *ip, int whichfork,
				const void *data, int64_t size);

myxfs_extnum_t	myxfs_iext_count(struct myxfs_ifork *ifp);
void		myxfs_iext_insert_raw(struct myxfs_ifork *ifp,
			struct myxfs_iext_cursor *cur,
			struct myxfs_bmbt_irec *irec);
void		myxfs_iext_insert(struct myxfs_inode *, struct myxfs_iext_cursor *cur,
			struct myxfs_bmbt_irec *, int);
void		myxfs_iext_remove(struct myxfs_inode *, struct myxfs_iext_cursor *,
			int);
void		myxfs_iext_destroy(struct myxfs_ifork *);

bool		myxfs_iext_lookup_extent(struct myxfs_inode *ip,
			struct myxfs_ifork *ifp, myxfs_fileoff_t bno,
			struct myxfs_iext_cursor *cur,
			struct myxfs_bmbt_irec *gotp);
bool		myxfs_iext_lookup_extent_before(struct myxfs_inode *ip,
			struct myxfs_ifork *ifp, myxfs_fileoff_t *end,
			struct myxfs_iext_cursor *cur,
			struct myxfs_bmbt_irec *gotp);
bool		myxfs_iext_get_extent(struct myxfs_ifork *ifp,
			struct myxfs_iext_cursor *cur,
			struct myxfs_bmbt_irec *gotp);
void		myxfs_iext_update_extent(struct myxfs_inode *ip, int state,
			struct myxfs_iext_cursor *cur,
			struct myxfs_bmbt_irec *gotp);

void		myxfs_iext_first(struct myxfs_ifork *, struct myxfs_iext_cursor *);
void		myxfs_iext_last(struct myxfs_ifork *, struct myxfs_iext_cursor *);
void		myxfs_iext_next(struct myxfs_ifork *, struct myxfs_iext_cursor *);
void		myxfs_iext_prev(struct myxfs_ifork *, struct myxfs_iext_cursor *);

static inline bool myxfs_iext_next_extent(struct myxfs_ifork *ifp,
		struct myxfs_iext_cursor *cur, struct myxfs_bmbt_irec *gotp)
{
	myxfs_iext_next(ifp, cur);
	return myxfs_iext_get_extent(ifp, cur, gotp);
}

static inline bool myxfs_iext_prev_extent(struct myxfs_ifork *ifp,
		struct myxfs_iext_cursor *cur, struct myxfs_bmbt_irec *gotp)
{
	myxfs_iext_prev(ifp, cur);
	return myxfs_iext_get_extent(ifp, cur, gotp);
}

/*
 * Return the extent after cur in gotp without updating the cursor.
 */
static inline bool myxfs_iext_peek_next_extent(struct myxfs_ifork *ifp,
		struct myxfs_iext_cursor *cur, struct myxfs_bmbt_irec *gotp)
{
	struct myxfs_iext_cursor ncur = *cur;

	myxfs_iext_next(ifp, &ncur);
	return myxfs_iext_get_extent(ifp, &ncur, gotp);
}

/*
 * Return the extent before cur in gotp without updating the cursor.
 */
static inline bool myxfs_iext_peek_prev_extent(struct myxfs_ifork *ifp,
		struct myxfs_iext_cursor *cur, struct myxfs_bmbt_irec *gotp)
{
	struct myxfs_iext_cursor ncur = *cur;

	myxfs_iext_prev(ifp, &ncur);
	return myxfs_iext_get_extent(ifp, &ncur, gotp);
}

#define for_each_myxfs_iext(ifp, ext, got)		\
	for (myxfs_iext_first((ifp), (ext));		\
	     myxfs_iext_get_extent((ifp), (ext), (got));	\
	     myxfs_iext_next((ifp), (ext)))

extern struct kmem_cache	*myxfs_ifork_cache;

extern void myxfs_ifork_init_cow(struct myxfs_inode *ip);

int myxfs_ifork_verify_local_data(struct myxfs_inode *ip);
int myxfs_ifork_verify_local_attr(struct myxfs_inode *ip);
int myxfs_iext_count_extend(struct myxfs_trans *tp, struct myxfs_inode *ip,
		int whichfork, uint nr_to_add);
bool myxfs_ifork_is_realtime(struct myxfs_inode *ip, int whichfork);

/* returns true if the fork has extents but they are not read in yet. */
static inline bool myxfs_need_iread_extents(const struct myxfs_ifork *ifp)
{
	/* see myxfs_iformat_{data,attr}_fork() for needextents semantics */
	return smp_load_acquire(&ifp->if_needextents) != 0;
}

#endif	/* __MYXFS_INODE_FORK_H__ */
