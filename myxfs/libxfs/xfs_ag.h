/* SPDX-License-Identifier: GPL-2.0 */
/*
 * Copyright (c) 2018 Red Hat, Inc.
 * All rights reserved.
 */

#ifndef __LIBMYXFS_AG_H
#define __LIBMYXFS_AG_H 1

#include "xfs_group.h"

struct myxfs_mount;
struct myxfs_trans;
struct myxfs_perag;

/*
 * Per-ag infrastructure
 */

/* per-AG block reservation data structures*/
struct myxfs_ag_resv {
	/* number of blocks originally reserved here */
	myxfs_extlen_t			ar_orig_reserved;
	/* number of blocks reserved here */
	myxfs_extlen_t			ar_reserved;
	/* number of blocks originally asked for */
	myxfs_extlen_t			ar_asked;
};

/*
 * Per-ag incore structure, copies of information in agf and agi, to improve the
 * performance of allocation group selection.
 */
struct myxfs_perag {
	struct myxfs_group pag_group;
	unsigned long	pag_opstate;
	uint8_t		pagf_bno_level;	/* # of levels in bno btree */
	uint8_t		pagf_cnt_level;	/* # of levels in cnt btree */
	uint8_t		pagf_rmap_level;/* # of levels in rmap btree */
	uint32_t	pagf_flcount;	/* count of blocks in freelist */
	myxfs_extlen_t	pagf_freeblks;	/* total free blocks */
	myxfs_extlen_t	pagf_longest;	/* longest free space */
	uint32_t	pagf_btreeblks;	/* # of blocks held in AGF btrees */
	myxfs_agino_t	pagi_freecount;	/* number of free inodes */
	myxfs_agino_t	pagi_count;	/* number of allocated inodes */

	/*
	 * Inode allocation search lookup optimisation.
	 * If the pagino matches, the search for new inodes
	 * doesn't need to search the near ones again straight away
	 */
	myxfs_agino_t	pagl_pagino;
	myxfs_agino_t	pagl_leftrec;
	myxfs_agino_t	pagl_rightrec;

	uint8_t		pagf_refcount_level; /* recount btree height */

	/* Blocks reserved for all kinds of metadata. */
	struct myxfs_ag_resv	pag_meta_resv;
	/* Blocks reserved for the reverse mapping btree. */
	struct myxfs_ag_resv	pag_rmapbt_resv;

	/* Precalculated geometry info */
	myxfs_agino_t		agino_min;
	myxfs_agino_t		agino_max;

#ifdef __KERNEL__
	/* -- kernel only structures below this line -- */

#ifdef CONFIG_XFS_ONLINE_REPAIR
	/*
	 * Alternate btree heights so that online repair won't trip the write
	 * verifiers while rebuilding the AG btrees.
	 */
	uint8_t		pagf_repair_bno_level;
	uint8_t		pagf_repair_cnt_level;
	uint8_t		pagf_repair_refcount_level;
	uint8_t		pagf_repair_rmap_level;
#endif

	atomic_t        pagf_fstrms;    /* # of filestreams active in this AG */

	spinlock_t	pag_ici_lock;	/* incore inode cache lock */
	struct radix_tree_root pag_ici_root;	/* incore inode cache root */
	int		pag_ici_reclaimable;	/* reclaimable inodes */
	unsigned long	pag_ici_reclaim_cursor;	/* reclaim restart point */

	struct myxfs_buf_cache	pag_bcache;

	/* background prealloc block trimming */
	struct delayed_work	pag_blockgc_work;
#endif /* __KERNEL__ */
};

static inline struct myxfs_perag *to_perag(struct myxfs_group *xg)
{
	return container_of(xg, struct myxfs_perag, pag_group);
}

static inline struct myxfs_group *pag_group(struct myxfs_perag *pag)
{
	return &pag->pag_group;
}

static inline struct myxfs_mount *pag_mount(const struct myxfs_perag *pag)
{
	return pag->pag_group.xg_mount;
}

static inline myxfs_agnumber_t pag_agno(const struct myxfs_perag *pag)
{
	return pag->pag_group.xg_gno;
}

/*
 * Per-AG operational state. These are atomic flag bits.
 */
#define MYXFS_AGSTATE_AGF_INIT		0
#define MYXFS_AGSTATE_AGI_INIT		1
#define MYXFS_AGSTATE_PREFERS_METADATA	2
#define MYXFS_AGSTATE_ALLOWS_INODES	3
#define MYXFS_AGSTATE_AGFL_NEEDS_RESET	4

#define __MYXFS_AG_OPSTATE(name, NAME) \
static inline bool myxfs_perag_ ## name (struct myxfs_perag *pag) \
{ \
	return test_bit(MYXFS_AGSTATE_ ## NAME, &pag->pag_opstate); \
}

__MYXFS_AG_OPSTATE(initialised_agf, AGF_INIT)
__MYXFS_AG_OPSTATE(initialised_agi, AGI_INIT)
__MYXFS_AG_OPSTATE(prefers_metadata, PREFERS_METADATA)
__MYXFS_AG_OPSTATE(allows_inodes, ALLOWS_INODES)
__MYXFS_AG_OPSTATE(agfl_needs_reset, AGFL_NEEDS_RESET)

int myxfs_initialize_perag(struct myxfs_mount *mp, myxfs_agnumber_t orig_agcount,
		myxfs_agnumber_t new_agcount, myxfs_rfsblock_t dcount,
		myxfs_agnumber_t *maxagi);
void myxfs_free_perag_range(struct myxfs_mount *mp, myxfs_agnumber_t first_agno,
		myxfs_agnumber_t end_agno);
int myxfs_initialize_perag_data(struct myxfs_mount *mp, myxfs_agnumber_t agno);
int myxfs_update_last_ag_size(struct myxfs_mount *mp, myxfs_agnumber_t prev_agcount);

/* Passive AG references */
static inline struct myxfs_perag *
myxfs_perag_get(
	struct myxfs_mount	*mp,
	myxfs_agnumber_t		agno)
{
	return to_perag(myxfs_group_get(mp, agno, XG_TYPE_AG));
}

static inline struct myxfs_perag *
myxfs_perag_hold(
	struct myxfs_perag	*pag)
{
	return to_perag(myxfs_group_hold(pag_group(pag)));
}

static inline void
myxfs_perag_put(
	struct myxfs_perag	*pag)
{
	myxfs_group_put(pag_group(pag));
}

/* Active AG references */
static inline struct myxfs_perag *
myxfs_perag_grab(
	struct myxfs_mount	*mp,
	myxfs_agnumber_t		agno)
{
	return to_perag(myxfs_group_grab(mp, agno, XG_TYPE_AG));
}

static inline void
myxfs_perag_rele(
	struct myxfs_perag	*pag)
{
	myxfs_group_rele(pag_group(pag));
}

static inline struct myxfs_perag *
myxfs_perag_next_range(
	struct myxfs_mount	*mp,
	struct myxfs_perag	*pag,
	myxfs_agnumber_t		start_agno,
	myxfs_agnumber_t		end_agno)
{
	return to_perag(myxfs_group_next_range(mp, pag ? pag_group(pag) : NULL,
			start_agno, end_agno, XG_TYPE_AG));
}

static inline struct myxfs_perag *
myxfs_perag_next_from(
	struct myxfs_mount	*mp,
	struct myxfs_perag	*pag,
	myxfs_agnumber_t		start_agno)
{
	return myxfs_perag_next_range(mp, pag, start_agno, mp->m_sb.sb_agcount - 1);
}

static inline struct myxfs_perag *
myxfs_perag_next(
	struct myxfs_mount	*mp,
	struct myxfs_perag	*pag)
{
	return myxfs_perag_next_from(mp, pag, 0);
}

/*
 * Per-ag geometry infomation and validation
 */
myxfs_agblock_t myxfs_ag_block_count(struct myxfs_mount *mp, myxfs_agnumber_t agno);
void myxfs_agino_range(struct myxfs_mount *mp, myxfs_agnumber_t agno,
		myxfs_agino_t *first, myxfs_agino_t *last);

static inline bool
myxfs_verify_agbno(struct myxfs_perag *pag, myxfs_agblock_t agbno)
{
	return myxfs_verify_gbno(pag_group(pag), agbno);
}

static inline bool
myxfs_verify_agbext(
	struct myxfs_perag	*pag,
	myxfs_agblock_t		agbno,
	myxfs_agblock_t		len)
{
	return myxfs_verify_gbext(pag_group(pag), agbno, len);
}

/*
 * Verify that an AG inode number pointer neither points outside the AG
 * nor points at static metadata.
 */
static inline bool
myxfs_verify_agino(struct myxfs_perag *pag, myxfs_agino_t agino)
{
	if (agino < pag->agino_min)
		return false;
	if (agino > pag->agino_max)
		return false;
	return true;
}

/*
 * Verify that an AG inode number pointer neither points outside the AG
 * nor points at static metadata, or is NULLAGINO.
 */
static inline bool
myxfs_verify_agino_or_null(struct myxfs_perag *pag, myxfs_agino_t agino)
{
	if (agino == NULLAGINO)
		return true;
	return myxfs_verify_agino(pag, agino);
}

static inline bool
myxfs_ag_contains_log(struct myxfs_mount *mp, myxfs_agnumber_t agno)
{
	return mp->m_sb.sb_logstart > 0 &&
	       agno == MYXFS_FSB_TO_AGNO(mp, mp->m_sb.sb_logstart);
}

static inline struct myxfs_perag *
myxfs_perag_next_wrap(
	struct myxfs_perag	*pag,
	myxfs_agnumber_t		*agno,
	myxfs_agnumber_t		stop_agno,
	myxfs_agnumber_t		restart_agno,
	myxfs_agnumber_t		wrap_agno)
{
	struct myxfs_mount	*mp = pag_mount(pag);

	*agno = pag_agno(pag) + 1;
	myxfs_perag_rele(pag);
	while (*agno != stop_agno) {
		if (*agno >= wrap_agno) {
			if (restart_agno >= stop_agno)
				break;
			*agno = restart_agno;
		}

		pag = myxfs_perag_grab(mp, *agno);
		if (pag)
			return pag;
		(*agno)++;
	}
	return NULL;
}

/*
 * Iterate all AGs from start_agno through wrap_agno, then restart_agno through
 * (start_agno - 1).
 */
#define for_each_perag_wrap_range(mp, start_agno, restart_agno, wrap_agno, agno, pag) \
	for ((agno) = (start_agno), (pag) = myxfs_perag_grab((mp), (agno)); \
		(pag) != NULL; \
		(pag) = myxfs_perag_next_wrap((pag), &(agno), (start_agno), \
				(restart_agno), (wrap_agno)))
/*
 * Iterate all AGs from start_agno through wrap_agno, then 0 through
 * (start_agno - 1).
 */
#define for_each_perag_wrap_at(mp, start_agno, wrap_agno, agno, pag) \
	for_each_perag_wrap_range((mp), (start_agno), 0, (wrap_agno), (agno), (pag))

/*
 * Iterate all AGs from start_agno through to the end of the filesystem, then 0
 * through (start_agno - 1).
 */
#define for_each_perag_wrap(mp, start_agno, agno, pag) \
	for_each_perag_wrap_at((mp), (start_agno), (mp)->m_sb.sb_agcount, \
				(agno), (pag))


struct aghdr_init_data {
	/* per ag data */
	myxfs_agblock_t		agno;		/* ag to init */
	myxfs_extlen_t		agsize;		/* new AG size */
	struct list_head	buffer_list;	/* buffer writeback list */
	myxfs_rfsblock_t		nfree;		/* cumulative new free space */

	/* per header data */
	myxfs_daddr_t		daddr;		/* header location */
	size_t			numblks;	/* size of header */
	const struct myxfs_btree_ops *bc_ops;	/* btree ops */
};

int myxfs_ag_init_headers(struct myxfs_mount *mp, struct aghdr_init_data *id);
int myxfs_ag_shrink_space(struct myxfs_perag *pag, struct myxfs_trans **tpp,
			myxfs_extlen_t delta);
int myxfs_ag_extend_space(struct myxfs_perag *pag, struct myxfs_trans *tp,
			myxfs_extlen_t len);
int myxfs_ag_get_geometry(struct myxfs_perag *pag, struct myxfs_ag_geometry *ageo);

static inline myxfs_fsblock_t
myxfs_agbno_to_fsb(
	struct myxfs_perag	*pag,
	myxfs_agblock_t		agbno)
{
	return MYXFS_AGB_TO_FSB(pag_mount(pag), pag_agno(pag), agbno);
}

static inline myxfs_daddr_t
myxfs_agbno_to_daddr(
	struct myxfs_perag	*pag,
	myxfs_agblock_t		agbno)
{
	return MYXFS_AGB_TO_DADDR(pag_mount(pag), pag_agno(pag), agbno);
}

static inline myxfs_ino_t
myxfs_agino_to_ino(
	struct myxfs_perag	*pag,
	myxfs_agino_t		agino)
{
	return MYXFS_AGINO_TO_INO(pag_mount(pag), pag_agno(pag), agino);
}

#endif /* __LIBMYXFS_AG_H */
