// SPDX-License-Identifier: GPL-2.0-or-later
/*
 * Copyright (C) 2018-2023 Oracle.  All Rights Reserved.
 * Author: Darrick J. Wong <djwong@kernel.org>
 */
#ifndef __MYXFS_SCRUB_REPAIR_H__
#define __MYXFS_SCRUB_REPAIR_H__

#include "xfs_quota_defs.h"

struct myxfs_rtgroup;
struct xchk_stats_run;

static inline int xrep_notsupported(struct myxfs_scrub *sc)
{
	return -EOPNOTSUPP;
}

#ifdef CONFIG_XFS_ONLINE_REPAIR

/*
 * This is the maximum number of deferred extent freeing item extents (EFIs)
 * that we'll attach to a transaction without rolling the transaction to avoid
 * overrunning a tr_itruncate reservation.
 */
#define XREP_MAX_ITRUNCATE_EFIS	(128)


/* Repair helpers */

int xrep_attempt(struct myxfs_scrub *sc, struct xchk_stats_run *run);
bool xrep_will_attempt(struct myxfs_scrub *sc);
void xrep_failure(struct myxfs_mount *mp);
int xrep_roll_ag_trans(struct myxfs_scrub *sc);
int xrep_roll_trans(struct myxfs_scrub *sc);
int xrep_defer_finish(struct myxfs_scrub *sc);
bool xrep_ag_has_space(struct myxfs_perag *pag, myxfs_extlen_t nr_blocks,
		enum myxfs_ag_resv_type type);
myxfs_extlen_t xrep_calc_ag_resblks(struct myxfs_scrub *sc);

static inline int
xrep_trans_commit(
	struct myxfs_scrub	*sc)
{
	int error = myxfs_trans_commit(sc->tp);

	sc->tp = NULL;
	return error;
}

struct xbitmap;
struct xagb_bitmap;
struct myxfsb_bitmap;

int xrep_fix_freelist(struct myxfs_scrub *sc, int alloc_flags);

struct xrep_find_ag_btree {
	/* in: rmap owner of the btree we're looking for */
	uint64_t			rmap_owner;

	/* in: buffer ops */
	const struct myxfs_buf_ops	*buf_ops;

	/* in: maximum btree height */
	unsigned int			maxlevels;

	/* out: the highest btree block found and the tree height */
	myxfs_agblock_t			root;
	unsigned int			height;
};

int xrep_find_ag_btree_roots(struct myxfs_scrub *sc, struct myxfs_buf *agf_bp,
		struct xrep_find_ag_btree *btree_info, struct myxfs_buf *agfl_bp);

#ifdef CONFIG_XFS_QUOTA
void xrep_update_qflags(struct myxfs_scrub *sc, unsigned int clear_flags,
		unsigned int set_flags);
void xrep_force_quotacheck(struct myxfs_scrub *sc, myxfs_dqtype_t type);
int xrep_ino_dqattach(struct myxfs_scrub *sc);
#else
# define xrep_force_quotacheck(sc, type)	((void)0)
# define xrep_ino_dqattach(sc)			(0)
#endif /* CONFIG_XFS_QUOTA */

int xrep_setup_xfbtree(struct myxfs_scrub *sc, const char *descr);

int xrep_ino_ensure_extent_count(struct myxfs_scrub *sc, int whichfork,
		myxfs_extnum_t nextents);
int xrep_reset_perag_resv(struct myxfs_scrub *sc);
int xrep_bmap(struct myxfs_scrub *sc, int whichfork, bool allow_unwritten);
int xrep_metadata_inode_forks(struct myxfs_scrub *sc);
int xrep_setup_ag_rmapbt(struct myxfs_scrub *sc);
int xrep_setup_ag_refcountbt(struct myxfs_scrub *sc);
int xrep_setup_xattr(struct myxfs_scrub *sc);
int xrep_setup_directory(struct myxfs_scrub *sc);
int xrep_setup_parent(struct myxfs_scrub *sc);
int xrep_setup_nlinks(struct myxfs_scrub *sc);
int xrep_setup_symlink(struct myxfs_scrub *sc, unsigned int *resblks);
int xrep_setup_dirtree(struct myxfs_scrub *sc);

/* Repair setup functions */
int xrep_setup_ag_allocbt(struct myxfs_scrub *sc);

struct myxfs_imap;
int xrep_setup_inode(struct myxfs_scrub *sc, const struct myxfs_imap *imap);

void xrep_ag_btcur_init(struct myxfs_scrub *sc, struct xchk_ag *sa);
int xrep_ag_init(struct myxfs_scrub *sc, struct myxfs_perag *pag,
		struct xchk_ag *sa);
#ifdef CONFIG_XFS_RT
int xrep_rtgroup_init(struct myxfs_scrub *sc, struct myxfs_rtgroup *rtg,
		struct xchk_rt *sr, unsigned int rtglock_flags);
#else
# define xrep_rtgroup_init(sc, rtg, sr, lockflags)	(-ENOSYS)
#endif /* CONFIG_XFS_RT */

/* Metadata revalidators */

int xrep_revalidate_allocbt(struct myxfs_scrub *sc);
int xrep_revalidate_iallocbt(struct myxfs_scrub *sc);

/* Metadata repairers */

int xrep_probe(struct myxfs_scrub *sc);
int xrep_superblock(struct myxfs_scrub *sc);
int xrep_agf(struct myxfs_scrub *sc);
int xrep_agfl(struct myxfs_scrub *sc);
int xrep_agi(struct myxfs_scrub *sc);
int xrep_allocbt(struct myxfs_scrub *sc);
int xrep_iallocbt(struct myxfs_scrub *sc);
int xrep_rmapbt(struct myxfs_scrub *sc);
int xrep_refcountbt(struct myxfs_scrub *sc);
int xrep_inode(struct myxfs_scrub *sc);
int xrep_bmap_data(struct myxfs_scrub *sc);
int xrep_bmap_attr(struct myxfs_scrub *sc);
int xrep_bmap_cow(struct myxfs_scrub *sc);
int xrep_nlinks(struct myxfs_scrub *sc);
int xrep_fscounters(struct myxfs_scrub *sc);
int xrep_xattr(struct myxfs_scrub *sc);
int xrep_directory(struct myxfs_scrub *sc);
int xrep_parent(struct myxfs_scrub *sc);
int xrep_symlink(struct myxfs_scrub *sc);
int xrep_dirtree(struct myxfs_scrub *sc);
int xrep_metapath(struct myxfs_scrub *sc);

#ifdef CONFIG_XFS_RT
int xrep_rtbitmap(struct myxfs_scrub *sc);
int xrep_rtsummary(struct myxfs_scrub *sc);
int xrep_rgsuperblock(struct myxfs_scrub *sc);
#else
# define xrep_rtbitmap			xrep_notsupported
# define xrep_rtsummary			xrep_notsupported
# define xrep_rgsuperblock		xrep_notsupported
#endif /* CONFIG_XFS_RT */

#ifdef CONFIG_XFS_QUOTA
int xrep_quota(struct myxfs_scrub *sc);
int xrep_quotacheck(struct myxfs_scrub *sc);
#else
# define xrep_quota			xrep_notsupported
# define xrep_quotacheck		xrep_notsupported
#endif /* CONFIG_XFS_QUOTA */

int xrep_reinit_pagf(struct myxfs_scrub *sc);
int xrep_reinit_pagi(struct myxfs_scrub *sc);

int xrep_trans_alloc_hook_dummy(struct myxfs_mount *mp, void **cookiep,
		struct myxfs_trans **tpp);
void xrep_trans_cancel_hook_dummy(void **cookiep, struct myxfs_trans *tp);

bool xrep_buf_verify_struct(struct myxfs_buf *bp, const struct myxfs_buf_ops *ops);

#else

#define xrep_ino_dqattach(sc)	(0)

/*
 * When online repair is not built into the kernel, we still want to attempt
 * the repair so that the stub xrep_attempt below will return EOPNOTSUPP.
 */
static inline bool xrep_will_attempt(const struct myxfs_scrub *sc)
{
	return (sc->sm->sm_flags & MYXFS_SCRUB_IFLAG_FORCE_REBUILD) ||
		xchk_needs_repair(sc->sm);
}

static inline int
xrep_attempt(
	struct myxfs_scrub	*sc,
	struct xchk_stats_run	*run)
{
	return -EOPNOTSUPP;
}

static inline void xrep_failure(struct myxfs_mount *mp) {}

static inline myxfs_extlen_t
xrep_calc_ag_resblks(
	struct myxfs_scrub	*sc)
{
	return 0;
}

static inline int
xrep_reset_perag_resv(
	struct myxfs_scrub	*sc)
{
	if (!(sc->flags & XREP_RESET_PERAG_RESV))
		return 0;

	ASSERT(0);
	return -EOPNOTSUPP;
}

/* repair setup functions for no-repair */
static inline int
xrep_setup_nothing(
	struct myxfs_scrub	*sc)
{
	return 0;
}
#define xrep_setup_ag_allocbt		xrep_setup_nothing
#define xrep_setup_ag_rmapbt		xrep_setup_nothing
#define xrep_setup_ag_refcountbt	xrep_setup_nothing
#define xrep_setup_xattr		xrep_setup_nothing
#define xrep_setup_directory		xrep_setup_nothing
#define xrep_setup_parent		xrep_setup_nothing
#define xrep_setup_nlinks		xrep_setup_nothing
#define xrep_setup_dirtree		xrep_setup_nothing
#define xrep_setup_metapath		xrep_setup_nothing

#define xrep_setup_inode(sc, imap)	((void)0)

static inline int xrep_setup_symlink(struct myxfs_scrub *sc, unsigned int *x)
{
	return 0;
}

#define xrep_revalidate_allocbt		(NULL)
#define xrep_revalidate_iallocbt	(NULL)

#define xrep_probe			xrep_notsupported
#define xrep_superblock			xrep_notsupported
#define xrep_agf			xrep_notsupported
#define xrep_agfl			xrep_notsupported
#define xrep_agi			xrep_notsupported
#define xrep_allocbt			xrep_notsupported
#define xrep_iallocbt			xrep_notsupported
#define xrep_rmapbt			xrep_notsupported
#define xrep_refcountbt			xrep_notsupported
#define xrep_inode			xrep_notsupported
#define xrep_bmap_data			xrep_notsupported
#define xrep_bmap_attr			xrep_notsupported
#define xrep_bmap_cow			xrep_notsupported
#define xrep_rtbitmap			xrep_notsupported
#define xrep_quota			xrep_notsupported
#define xrep_quotacheck			xrep_notsupported
#define xrep_nlinks			xrep_notsupported
#define xrep_fscounters			xrep_notsupported
#define xrep_rtsummary			xrep_notsupported
#define xrep_xattr			xrep_notsupported
#define xrep_directory			xrep_notsupported
#define xrep_parent			xrep_notsupported
#define xrep_symlink			xrep_notsupported
#define xrep_dirtree			xrep_notsupported
#define xrep_metapath			xrep_notsupported
#define xrep_rgsuperblock		xrep_notsupported

#endif /* CONFIG_XFS_ONLINE_REPAIR */

#endif	/* __MYXFS_SCRUB_REPAIR_H__ */
