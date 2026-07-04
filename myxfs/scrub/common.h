// SPDX-License-Identifier: GPL-2.0-or-later
/*
 * Copyright (C) 2017-2023 Oracle.  All Rights Reserved.
 * Author: Darrick J. Wong <djwong@kernel.org>
 */
#ifndef __MYXFS_SCRUB_COMMON_H__
#define __MYXFS_SCRUB_COMMON_H__

int xchk_trans_alloc(struct myxfs_scrub *sc, uint resblks);
int xchk_trans_alloc_empty(struct myxfs_scrub *sc);
void xchk_trans_cancel(struct myxfs_scrub *sc);

bool xchk_process_error(struct myxfs_scrub *sc, myxfs_agnumber_t agno,
		myxfs_agblock_t bno, int *error);
bool xchk_process_rt_error(struct myxfs_scrub *sc, myxfs_rgnumber_t rgno,
		myxfs_rgblock_t rgbno, int *error);
bool xchk_fblock_process_error(struct myxfs_scrub *sc, int whichfork,
		myxfs_fileoff_t offset, int *error);

bool xchk_xref_process_error(struct myxfs_scrub *sc,
		myxfs_agnumber_t agno, myxfs_agblock_t bno, int *error);
bool xchk_fblock_xref_process_error(struct myxfs_scrub *sc,
		int whichfork, myxfs_fileoff_t offset, int *error);

void xchk_block_set_preen(struct myxfs_scrub *sc,
		struct myxfs_buf *bp);
void xchk_ino_set_preen(struct myxfs_scrub *sc, myxfs_ino_t ino);

void xchk_set_corrupt(struct myxfs_scrub *sc);
void xchk_block_set_corrupt(struct myxfs_scrub *sc,
		struct myxfs_buf *bp);
void xchk_ino_set_corrupt(struct myxfs_scrub *sc, myxfs_ino_t ino);
void xchk_fblock_set_corrupt(struct myxfs_scrub *sc, int whichfork,
		myxfs_fileoff_t offset);
#ifdef CONFIG_XFS_QUOTA
void xchk_qcheck_set_corrupt(struct myxfs_scrub *sc, unsigned int dqtype,
		myxfs_dqid_t id);
#endif

void xchk_block_xref_set_corrupt(struct myxfs_scrub *sc,
		struct myxfs_buf *bp);
void xchk_ino_xref_set_corrupt(struct myxfs_scrub *sc,
		myxfs_ino_t ino);
void xchk_fblock_xref_set_corrupt(struct myxfs_scrub *sc,
		int whichfork, myxfs_fileoff_t offset);

void xchk_ino_set_warning(struct myxfs_scrub *sc, myxfs_ino_t ino);
void xchk_fblock_set_warning(struct myxfs_scrub *sc, int whichfork,
		myxfs_fileoff_t offset);

void xchk_set_incomplete(struct myxfs_scrub *sc);
int xchk_checkpoint_log(struct myxfs_mount *mp);

/* Are we set up for a cross-referencing check? */
bool xchk_should_check_xref(struct myxfs_scrub *sc, int *error,
			   struct myxfs_btree_cur **curpp);

static inline int xchk_setup_nothing(struct myxfs_scrub *sc)
{
	return -ENOENT;
}

/* Setup functions */
int xchk_setup_agheader(struct myxfs_scrub *sc);
int xchk_setup_fs(struct myxfs_scrub *sc);
int xchk_setup_ag_allocbt(struct myxfs_scrub *sc);
int xchk_setup_ag_iallocbt(struct myxfs_scrub *sc);
int xchk_setup_ag_rmapbt(struct myxfs_scrub *sc);
int xchk_setup_ag_refcountbt(struct myxfs_scrub *sc);
int xchk_setup_inode(struct myxfs_scrub *sc);
int xchk_setup_inode_bmap(struct myxfs_scrub *sc);
int xchk_setup_inode_bmap_data(struct myxfs_scrub *sc);
int xchk_setup_directory(struct myxfs_scrub *sc);
int xchk_setup_xattr(struct myxfs_scrub *sc);
int xchk_setup_symlink(struct myxfs_scrub *sc);
int xchk_setup_parent(struct myxfs_scrub *sc);
int xchk_setup_dirtree(struct myxfs_scrub *sc);
int xchk_setup_metapath(struct myxfs_scrub *sc);
#ifdef CONFIG_XFS_RT
int xchk_setup_rtbitmap(struct myxfs_scrub *sc);
int xchk_setup_rtsummary(struct myxfs_scrub *sc);
int xchk_setup_rgsuperblock(struct myxfs_scrub *sc);
#else
# define xchk_setup_rtbitmap		xchk_setup_nothing
# define xchk_setup_rtsummary		xchk_setup_nothing
# define xchk_setup_rgsuperblock	xchk_setup_nothing
#endif
#ifdef CONFIG_XFS_QUOTA
int xchk_ino_dqattach(struct myxfs_scrub *sc);
int xchk_setup_quota(struct myxfs_scrub *sc);
int xchk_setup_quotacheck(struct myxfs_scrub *sc);
#else
static inline int
xchk_ino_dqattach(struct myxfs_scrub *sc)
{
	return 0;
}
# define xchk_setup_quota		xchk_setup_nothing
# define xchk_setup_quotacheck		xchk_setup_nothing
#endif
int xchk_setup_fscounters(struct myxfs_scrub *sc);
int xchk_setup_nlinks(struct myxfs_scrub *sc);

void xchk_ag_free(struct myxfs_scrub *sc, struct xchk_ag *sa);
int xchk_ag_init(struct myxfs_scrub *sc, myxfs_agnumber_t agno,
		struct xchk_ag *sa);
int xchk_perag_drain_and_lock(struct myxfs_scrub *sc);

/*
 * Grab all AG resources, treating the inability to grab the perag structure as
 * a fs corruption.  This is intended for callers checking an ondisk reference
 * to a given AG, which means that the AG must still exist.
 */
static inline int
xchk_ag_init_existing(
	struct myxfs_scrub	*sc,
	myxfs_agnumber_t		agno,
	struct xchk_ag		*sa)
{
	int			error = xchk_ag_init(sc, agno, sa);

	return error == -ENOENT ? -EFSCORRUPTED : error;
}

#ifdef CONFIG_XFS_RT

/* All the locks we need to check an rtgroup. */
#define XCHK_RTGLOCK_ALL	(MYXFS_RTGLOCK_BITMAP)

int xchk_rtgroup_init(struct myxfs_scrub *sc, myxfs_rgnumber_t rgno,
		struct xchk_rt *sr);

static inline int
xchk_rtgroup_init_existing(
	struct myxfs_scrub	*sc,
	myxfs_rgnumber_t		rgno,
	struct xchk_rt		*sr)
{
	int			error = xchk_rtgroup_init(sc, rgno, sr);

	return error == -ENOENT ? -EFSCORRUPTED : error;
}

void xchk_rtgroup_lock(struct xchk_rt *sr, unsigned int rtglock_flags);
void xchk_rtgroup_free(struct myxfs_scrub *sc, struct xchk_rt *sr);
#else
# define xchk_rtgroup_init(sc, rgno, sr)		(-EFSCORRUPTED)
# define xchk_rtgroup_init_existing(sc, rgno, sr)	(-EFSCORRUPTED)
# define xchk_rtgroup_lock(sc, lockflags)		do { } while (0)
# define xchk_rtgroup_free(sc, sr)			do { } while (0)
#endif /* CONFIG_XFS_RT */

int xchk_ag_read_headers(struct myxfs_scrub *sc, myxfs_agnumber_t agno,
		struct xchk_ag *sa);
void xchk_ag_btcur_free(struct xchk_ag *sa);
void xchk_ag_btcur_init(struct myxfs_scrub *sc, struct xchk_ag *sa);
int xchk_count_rmap_ownedby_ag(struct myxfs_scrub *sc, struct myxfs_btree_cur *cur,
		const struct myxfs_owner_info *oinfo, myxfs_filblks_t *blocks);

int xchk_setup_ag_btree(struct myxfs_scrub *sc, bool force_log);
int xchk_iget_for_scrubbing(struct myxfs_scrub *sc);
int xchk_setup_inode_contents(struct myxfs_scrub *sc, unsigned int resblks);
int xchk_install_live_inode(struct myxfs_scrub *sc, struct myxfs_inode *ip);

void xchk_ilock(struct myxfs_scrub *sc, unsigned int ilock_flags);
bool xchk_ilock_nowait(struct myxfs_scrub *sc, unsigned int ilock_flags);
void xchk_iunlock(struct myxfs_scrub *sc, unsigned int ilock_flags);

void xchk_buffer_recheck(struct myxfs_scrub *sc, struct myxfs_buf *bp);

/*
 * Grab the inode at @inum.  The caller must have created a scrub transaction
 * so that we can confirm the inumber by walking the inobt and not deadlock on
 * a loop in the inobt.
 */
int xchk_iget(struct myxfs_scrub *sc, myxfs_ino_t inum, struct myxfs_inode **ipp);
int xchk_iget_agi(struct myxfs_scrub *sc, myxfs_ino_t inum,
		struct myxfs_buf **agi_bpp, struct myxfs_inode **ipp);
void xchk_irele(struct myxfs_scrub *sc, struct myxfs_inode *ip);
int xchk_install_handle_inode(struct myxfs_scrub *sc, struct myxfs_inode *ip);

/*
 * Safe version of (untrusted) xchk_iget that uses an empty transaction to
 * avoid deadlocking on loops in the inobt.  This should only be used in a
 * scrub or repair setup routine, and only prior to grabbing a transaction.
 */
static inline int
xchk_iget_safe(struct myxfs_scrub *sc, myxfs_ino_t inum, struct myxfs_inode **ipp)
{
	int	error;

	ASSERT(sc->tp == NULL);

	error = xchk_trans_alloc(sc, 0);
	if (error)
		return error;
	error = xchk_iget(sc, inum, ipp);
	xchk_trans_cancel(sc);
	return error;
}

/*
 * Don't bother cross-referencing if we already found corruption or cross
 * referencing discrepancies.
 */
static inline bool xchk_skip_xref(struct myxfs_scrub_metadata *sm)
{
	return sm->sm_flags & (MYXFS_SCRUB_OFLAG_CORRUPT |
			       MYXFS_SCRUB_OFLAG_XCORRUPT);
}

bool xchk_dir_looks_zapped(struct myxfs_inode *dp);
bool xchk_pptr_looks_zapped(struct myxfs_inode *ip);

/* Decide if a repair is required. */
static inline bool xchk_needs_repair(const struct myxfs_scrub_metadata *sm)
{
	return sm->sm_flags & (MYXFS_SCRUB_OFLAG_CORRUPT |
			       MYXFS_SCRUB_OFLAG_XCORRUPT |
			       MYXFS_SCRUB_OFLAG_PREEN);
}

/*
 * "Should we prepare for a repair?"
 *
 * Return true if the caller permits us to repair metadata and we're not
 * setting up for a post-repair evaluation.
 */
static inline bool xchk_could_repair(const struct myxfs_scrub *sc)
{
	return (sc->sm->sm_flags & MYXFS_SCRUB_IFLAG_REPAIR) &&
		!(sc->flags & XREP_ALREADY_FIXED);
}

int xchk_metadata_inode_forks(struct myxfs_scrub *sc);

/*
 * Helper macros to allocate and format xfile description strings.
 * Callers must kfree the pointer returned.
 */
#define xchk_xfile_descr(sc, fmt, ...) \
	kasprintf(XCHK_GFP_FLAGS, "MYXFS (%s): " fmt, \
			(sc)->mp->m_super->s_id, ##__VA_ARGS__)
#define xchk_xfile_ag_descr(sc, fmt, ...) \
	kasprintf(XCHK_GFP_FLAGS, "MYXFS (%s): AG 0x%x " fmt, \
			(sc)->mp->m_super->s_id, \
			(sc)->sa.pag ? \
				pag_agno((sc)->sa.pag) : (sc)->sm->sm_agno, \
			##__VA_ARGS__)
#define xchk_xfile_ino_descr(sc, fmt, ...) \
	kasprintf(XCHK_GFP_FLAGS, "MYXFS (%s): inode 0x%llx " fmt, \
			(sc)->mp->m_super->s_id, \
			(sc)->ip ? (sc)->ip->i_ino : (sc)->sm->sm_ino, \
			##__VA_ARGS__)

/*
 * Setting up a hook to wait for intents to drain is costly -- we have to take
 * the CPU hotplug lock and force an i-cache flush on all CPUs once to set it
 * up, and again to tear it down.  These costs add up quickly, so we only want
 * to enable the drain waiter if the drain actually detected a conflict with
 * running intent chains.
 */
static inline bool xchk_need_intent_drain(struct myxfs_scrub *sc)
{
	return sc->flags & XCHK_NEED_DRAIN;
}

void xchk_fsgates_enable(struct myxfs_scrub *sc, unsigned int scrub_fshooks);

int xchk_inode_is_allocated(struct myxfs_scrub *sc, myxfs_agino_t agino,
		bool *inuse);

bool xchk_inode_is_dirtree_root(const struct myxfs_inode *ip);
bool xchk_inode_is_sb_rooted(const struct myxfs_inode *ip);
myxfs_ino_t xchk_inode_rootdir_inum(const struct myxfs_inode *ip);

#endif	/* __MYXFS_SCRUB_COMMON_H__ */
