/* SPDX-License-Identifier: GPL-2.0 */
/*
 * Copyright (c) 2018 Red Hat, Inc.
 */
#ifndef __LIBMYXFS_GROUP_H
#define __LIBMYXFS_GROUP_H 1

struct myxfs_group {
	struct myxfs_mount	*xg_mount;
	uint32_t		xg_gno;
	enum myxfs_group_type	xg_type;
	atomic_t		xg_ref;		/* passive reference count */
	atomic_t		xg_active_ref;	/* active reference count */

	/* Precalculated geometry info */
	uint32_t		xg_block_count;	/* max usable gbno */
	uint32_t		xg_min_gbno;	/* min usable gbno */

#ifdef __KERNEL__
	/* -- kernel only structures below this line -- */

	/*
	 * Track freed but not yet committed extents.
	 */
	struct myxfs_extent_busy_tree *xg_busy_extents;

	/*
	 * Bitsets of per-ag metadata that have been checked and/or are sick.
	 * Callers should hold xg_state_lock before accessing this field.
	 */
	uint16_t		xg_checked;
	uint16_t		xg_sick;
	spinlock_t		xg_state_lock;

	/*
	 * We use myxfs_drain to track the number of deferred log intent items
	 * that have been queued (but not yet processed) so that waiters (e.g.
	 * scrub) will not lock resources when other threads are in the middle
	 * of processing a chain of intent items only to find momentary
	 * inconsistencies.
	 */
	struct myxfs_defer_drain	xg_intents_drain;

	/*
	 * Hook to feed rmapbt updates to an active online repair.
	 */
	struct myxfs_hooks	xg_rmap_update_hooks;
#endif /* __KERNEL__ */
};

struct myxfs_group *myxfs_group_get(struct myxfs_mount *mp, uint32_t index,
		enum myxfs_group_type type);
struct myxfs_group *myxfs_group_get_by_fsb(struct myxfs_mount *mp,
		myxfs_fsblock_t fsbno, enum myxfs_group_type type);
struct myxfs_group *myxfs_group_hold(struct myxfs_group *xg);
void myxfs_group_put(struct myxfs_group *xg);

struct myxfs_group *myxfs_group_grab(struct myxfs_mount *mp, uint32_t index,
		enum myxfs_group_type type);
struct myxfs_group *myxfs_group_next_range(struct myxfs_mount *mp,
		struct myxfs_group *xg, uint32_t start_index, uint32_t end_index,
		enum myxfs_group_type type);
struct myxfs_group *myxfs_group_grab_next_mark(struct myxfs_mount *mp,
		struct myxfs_group *xg, xa_mark_t mark, enum myxfs_group_type type);
void myxfs_group_rele(struct myxfs_group *xg);

void myxfs_group_free(struct myxfs_mount *mp, uint32_t index,
		enum myxfs_group_type type, void (*uninit)(struct myxfs_group *xg));
int myxfs_group_insert(struct myxfs_mount *mp, struct myxfs_group *xg,
		uint32_t index, enum myxfs_group_type);

#define myxfs_group_set_mark(_xg, _mark) \
	xa_set_mark(&(_xg)->xg_mount->m_groups[(_xg)->xg_type].xa, \
			(_xg)->xg_gno, (_mark))
#define myxfs_group_clear_mark(_xg, _mark) \
	xa_clear_mark(&(_xg)->xg_mount->m_groups[(_xg)->xg_type].xa, \
			(_xg)->xg_gno, (_mark))
#define myxfs_group_marked(_mp, _type, _mark) \
	xa_marked(&(_mp)->m_groups[(_type)].xa, (_mark))

static inline myxfs_agblock_t
myxfs_group_max_blocks(
	struct myxfs_group	*xg)
{
	return xg->xg_mount->m_groups[xg->xg_type].blocks;
}

static inline myxfs_fsblock_t
myxfs_group_start_fsb(
	struct myxfs_group	*xg)
{
	return ((myxfs_fsblock_t)xg->xg_gno) <<
		xg->xg_mount->m_groups[xg->xg_type].blklog;
}

static inline myxfs_fsblock_t
myxfs_gbno_to_fsb(
	struct myxfs_group	*xg,
	myxfs_agblock_t		gbno)
{
	return myxfs_group_start_fsb(xg) | gbno;
}

static inline myxfs_daddr_t
myxfs_gbno_to_daddr(
	struct myxfs_group	*xg,
	myxfs_agblock_t		gbno)
{
	struct myxfs_mount	*mp = xg->xg_mount;
	uint32_t		blocks = mp->m_groups[xg->xg_type].blocks;

	return MYXFS_FSB_TO_BB(mp, (myxfs_fsblock_t)xg->xg_gno * blocks + gbno);
}

static inline uint32_t
myxfs_fsb_to_gno(
	struct myxfs_mount	*mp,
	myxfs_fsblock_t		fsbno,
	enum myxfs_group_type	type)
{
	if (!mp->m_groups[type].blklog)
		return 0;
	return fsbno >> mp->m_groups[type].blklog;
}

static inline myxfs_agblock_t
myxfs_fsb_to_gbno(
	struct myxfs_mount	*mp,
	myxfs_fsblock_t		fsbno,
	enum myxfs_group_type	type)
{
	return fsbno & mp->m_groups[type].blkmask;
}

static inline bool
myxfs_verify_gbno(
	struct myxfs_group	*xg,
	uint32_t		gbno)
{
	if (gbno >= xg->xg_block_count)
		return false;
	if (gbno < xg->xg_min_gbno)
		return false;
	return true;
}

static inline bool
myxfs_verify_gbext(
	struct myxfs_group	*xg,
	uint32_t		gbno,
	uint32_t		glen)
{
	uint32_t		end;

	if (!myxfs_verify_gbno(xg, gbno))
		return false;
	if (glen == 0 || check_add_overflow(gbno, glen - 1, &end))
		return false;
	if (!myxfs_verify_gbno(xg, end))
		return false;
	return true;
}

#endif /* __LIBMYXFS_GROUP_H */
