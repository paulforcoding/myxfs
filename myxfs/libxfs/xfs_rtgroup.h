/* SPDX-License-Identifier: GPL-2.0-or-later */
/*
 * Copyright (c) 2022-2024 Oracle.  All Rights Reserved.
 * Author: Darrick J. Wong <djwong@kernel.org>
 */
#ifndef __LIBMYXFS_RTGROUP_H
#define __LIBMYXFS_RTGROUP_H 1

#include "xfs_group.h"

struct myxfs_mount;
struct myxfs_trans;

enum myxfs_rtg_inodes {
	MYXFS_RTGI_BITMAP,	/* allocation bitmap */
	MYXFS_RTGI_SUMMARY,	/* allocation summary */

	MYXFS_RTGI_MAX,
};

#ifdef MAX_LOCKDEP_SUBCLASSES
static_assert(MYXFS_RTGI_MAX <= MAX_LOCKDEP_SUBCLASSES);
#endif

/*
 * Realtime group incore structure, similar to the per-AG structure.
 */
struct myxfs_rtgroup {
	struct myxfs_group	rtg_group;

	/* per-rtgroup metadata inodes */
	struct myxfs_inode	*rtg_inodes[MYXFS_RTGI_MAX];

	/* Number of blocks in this group */
	myxfs_rtxnum_t		rtg_extents;

	/*
	 * Cache of rt summary level per bitmap block with the invariant that
	 * rtg_rsum_cache[bbno] > the maximum i for which rsum[i][bbno] != 0,
	 * or 0 if rsum[i][bbno] == 0 for all i.
	 *
	 * Reads and writes are serialized by the rsumip inode lock.
	 */
	uint8_t			*rtg_rsum_cache;
};

static inline struct myxfs_rtgroup *to_rtg(struct myxfs_group *xg)
{
	return container_of(xg, struct myxfs_rtgroup, rtg_group);
}

static inline struct myxfs_group *rtg_group(struct myxfs_rtgroup *rtg)
{
	return &rtg->rtg_group;
}

static inline struct myxfs_mount *rtg_mount(const struct myxfs_rtgroup *rtg)
{
	return rtg->rtg_group.xg_mount;
}

static inline myxfs_rgnumber_t rtg_rgno(const struct myxfs_rtgroup *rtg)
{
	return rtg->rtg_group.xg_gno;
}

/* Passive rtgroup references */
static inline struct myxfs_rtgroup *
myxfs_rtgroup_get(
	struct myxfs_mount	*mp,
	myxfs_rgnumber_t		rgno)
{
	return to_rtg(myxfs_group_get(mp, rgno, XG_TYPE_RTG));
}

static inline struct myxfs_rtgroup *
myxfs_rtgroup_hold(
	struct myxfs_rtgroup	*rtg)
{
	return to_rtg(myxfs_group_hold(rtg_group(rtg)));
}

static inline void
myxfs_rtgroup_put(
	struct myxfs_rtgroup	*rtg)
{
	myxfs_group_put(rtg_group(rtg));
}

/* Active rtgroup references */
static inline struct myxfs_rtgroup *
myxfs_rtgroup_grab(
	struct myxfs_mount	*mp,
	myxfs_rgnumber_t		rgno)
{
	return to_rtg(myxfs_group_grab(mp, rgno, XG_TYPE_RTG));
}

static inline void
myxfs_rtgroup_rele(
	struct myxfs_rtgroup	*rtg)
{
	myxfs_group_rele(rtg_group(rtg));
}

static inline struct myxfs_rtgroup *
myxfs_rtgroup_next_range(
	struct myxfs_mount	*mp,
	struct myxfs_rtgroup	*rtg,
	myxfs_rgnumber_t		start_rgno,
	myxfs_rgnumber_t		end_rgno)
{
	return to_rtg(myxfs_group_next_range(mp, rtg ? rtg_group(rtg) : NULL,
			start_rgno, end_rgno, XG_TYPE_RTG));
}

static inline struct myxfs_rtgroup *
myxfs_rtgroup_next(
	struct myxfs_mount	*mp,
	struct myxfs_rtgroup	*rtg)
{
	return myxfs_rtgroup_next_range(mp, rtg, 0, mp->m_sb.sb_rgcount - 1);
}

static inline myxfs_rtblock_t
myxfs_rgbno_to_rtb(
	struct myxfs_rtgroup	*rtg,
	myxfs_rgblock_t		rgbno)
{
	return myxfs_gbno_to_fsb(rtg_group(rtg), rgbno);
}

static inline myxfs_rgnumber_t
myxfs_rtb_to_rgno(
	struct myxfs_mount	*mp,
	myxfs_rtblock_t		rtbno)
{
	return myxfs_fsb_to_gno(mp, rtbno, XG_TYPE_RTG);
}

static inline myxfs_rgblock_t
myxfs_rtb_to_rgbno(
	struct myxfs_mount	*mp,
	myxfs_rtblock_t		rtbno)
{
	return myxfs_fsb_to_gbno(mp, rtbno, XG_TYPE_RTG);
}

/* Is rtbno the start of a RT group? */
static inline bool
myxfs_rtbno_is_group_start(
	struct myxfs_mount	*mp,
	myxfs_rtblock_t		rtbno)
{
	return (rtbno & mp->m_groups[XG_TYPE_RTG].blkmask) == 0;
}

/* Convert an rtgroups rt extent number into an rgbno. */
static inline myxfs_rgblock_t
myxfs_rtx_to_rgbno(
	struct myxfs_rtgroup	*rtg,
	myxfs_rtxnum_t		rtx)
{
	struct myxfs_mount	*mp = rtg_mount(rtg);

	if (likely(mp->m_rtxblklog >= 0))
		return rtx << mp->m_rtxblklog;
	return rtx * mp->m_sb.sb_rextsize;
}

static inline myxfs_daddr_t
myxfs_rtb_to_daddr(
	struct myxfs_mount	*mp,
	myxfs_rtblock_t		rtbno)
{
	struct myxfs_groups	*g = &mp->m_groups[XG_TYPE_RTG];
	myxfs_rgnumber_t		rgno = myxfs_rtb_to_rgno(mp, rtbno);
	uint64_t		start_bno = (myxfs_rtblock_t)rgno * g->blocks;

	return MYXFS_FSB_TO_BB(mp, start_bno + (rtbno & g->blkmask));
}

static inline myxfs_rtblock_t
myxfs_daddr_to_rtb(
	struct myxfs_mount	*mp,
	myxfs_daddr_t		daddr)
{
	myxfs_rfsblock_t		bno = MYXFS_BB_TO_FSBT(mp, daddr);

	if (myxfs_has_rtgroups(mp)) {
		struct myxfs_groups *g = &mp->m_groups[XG_TYPE_RTG];
		myxfs_rgnumber_t	rgno;
		uint32_t	rgbno;

		rgno = div_u64_rem(bno, g->blocks, &rgbno);
		return ((myxfs_rtblock_t)rgno << g->blklog) + rgbno;
	}

	return bno;
}

#ifdef CONFIG_XFS_RT
int myxfs_rtgroup_alloc(struct myxfs_mount *mp, myxfs_rgnumber_t rgno,
		myxfs_rgnumber_t rgcount, myxfs_rtbxlen_t rextents);
void myxfs_rtgroup_free(struct myxfs_mount *mp, myxfs_rgnumber_t rgno);

void myxfs_free_rtgroups(struct myxfs_mount *mp, myxfs_rgnumber_t first_rgno,
		myxfs_rgnumber_t end_rgno);
int myxfs_initialize_rtgroups(struct myxfs_mount *mp, myxfs_rgnumber_t first_rgno,
		myxfs_rgnumber_t end_rgno, myxfs_rtbxlen_t rextents);

myxfs_rtxnum_t __myxfs_rtgroup_extents(struct myxfs_mount *mp, myxfs_rgnumber_t rgno,
		myxfs_rgnumber_t rgcount, myxfs_rtbxlen_t rextents);
myxfs_rtxnum_t myxfs_rtgroup_extents(struct myxfs_mount *mp, myxfs_rgnumber_t rgno);
void myxfs_rtgroup_calc_geometry(struct myxfs_mount *mp, struct myxfs_rtgroup *rtg,
		myxfs_rgnumber_t rgno, myxfs_rgnumber_t rgcount,
		myxfs_rtbxlen_t rextents);

int myxfs_update_last_rtgroup_size(struct myxfs_mount *mp,
		myxfs_rgnumber_t prev_rgcount);

/* Lock the rt bitmap inode in exclusive mode */
#define MYXFS_RTGLOCK_BITMAP		(1U << 0)
/* Lock the rt bitmap inode in shared mode */
#define MYXFS_RTGLOCK_BITMAP_SHARED	(1U << 1)

#define MYXFS_RTGLOCK_ALL_FLAGS	(MYXFS_RTGLOCK_BITMAP | \
				 MYXFS_RTGLOCK_BITMAP_SHARED)

void myxfs_rtgroup_lock(struct myxfs_rtgroup *rtg, unsigned int rtglock_flags);
void myxfs_rtgroup_unlock(struct myxfs_rtgroup *rtg, unsigned int rtglock_flags);
void myxfs_rtgroup_trans_join(struct myxfs_trans *tp, struct myxfs_rtgroup *rtg,
		unsigned int rtglock_flags);

int myxfs_rtgroup_get_geometry(struct myxfs_rtgroup *rtg,
		struct myxfs_rtgroup_geometry *rgeo);

int myxfs_rtginode_mkdir_parent(struct myxfs_mount *mp);
int myxfs_rtginode_load_parent(struct myxfs_trans *tp);

const char *myxfs_rtginode_name(enum myxfs_rtg_inodes type);
enum myxfs_metafile_type myxfs_rtginode_metafile_type(enum myxfs_rtg_inodes type);
bool myxfs_rtginode_enabled(struct myxfs_rtgroup *rtg, enum myxfs_rtg_inodes type);
void myxfs_rtginode_mark_sick(struct myxfs_rtgroup *rtg, enum myxfs_rtg_inodes type);
int myxfs_rtginode_load(struct myxfs_rtgroup *rtg, enum myxfs_rtg_inodes type,
		struct myxfs_trans *tp);
int myxfs_rtginode_create(struct myxfs_rtgroup *rtg, enum myxfs_rtg_inodes type,
		bool init);
void myxfs_rtginode_irele(struct myxfs_inode **ipp);

static inline const char *myxfs_rtginode_path(myxfs_rgnumber_t rgno,
		enum myxfs_rtg_inodes type)
{
	return kasprintf(GFP_KERNEL, "%u.%s", rgno, myxfs_rtginode_name(type));
}

void myxfs_update_rtsb(struct myxfs_buf *rtsb_bp,
		const struct myxfs_buf *sb_bp);
struct myxfs_buf *myxfs_log_rtsb(struct myxfs_trans *tp,
		const struct myxfs_buf *sb_bp);
#else
static inline void myxfs_free_rtgroups(struct myxfs_mount *mp,
		myxfs_rgnumber_t first_rgno, myxfs_rgnumber_t end_rgno)
{
}

static inline int myxfs_initialize_rtgroups(struct myxfs_mount *mp,
		myxfs_rgnumber_t first_rgno, myxfs_rgnumber_t end_rgno,
		myxfs_rtbxlen_t rextents)
{
	return 0;
}

# define myxfs_rtgroup_extents(mp, rgno)		(0)
# define myxfs_update_last_rtgroup_size(mp, rgno)	(0)
# define myxfs_rtgroup_lock(rtg, gf)		((void)0)
# define myxfs_rtgroup_unlock(rtg, gf)		((void)0)
# define myxfs_rtgroup_trans_join(tp, rtg, gf)	((void)0)
# define myxfs_update_rtsb(bp, sb_bp)	((void)0)
# define myxfs_log_rtsb(tp, sb_bp)	(NULL)
# define myxfs_rtgroup_get_geometry(rtg, rgeo)	(-EOPNOTSUPP)
#endif /* CONFIG_XFS_RT */

#endif /* __LIBMYXFS_RTGROUP_H */
