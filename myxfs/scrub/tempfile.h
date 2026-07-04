// SPDX-License-Identifier: GPL-2.0-or-later
/*
 * Copyright (c) 2021-2024 Oracle.  All Rights Reserved.
 * Author: Darrick J. Wong <djwong@kernel.org>
 */
#ifndef __MYXFS_SCRUB_TEMPFILE_H__
#define __MYXFS_SCRUB_TEMPFILE_H__

#ifdef CONFIG_XFS_ONLINE_REPAIR
int xrep_tempfile_create(struct myxfs_scrub *sc, uint16_t mode);
void xrep_tempfile_rele(struct myxfs_scrub *sc);

int xrep_tempfile_adjust_directory_tree(struct myxfs_scrub *sc);

bool xrep_tempfile_iolock_nowait(struct myxfs_scrub *sc);
int xrep_tempfile_iolock_polled(struct myxfs_scrub *sc);
void xrep_tempfile_iounlock(struct myxfs_scrub *sc);

void xrep_tempfile_ilock(struct myxfs_scrub *sc);
bool xrep_tempfile_ilock_nowait(struct myxfs_scrub *sc);
void xrep_tempfile_iunlock(struct myxfs_scrub *sc);
void xrep_tempfile_iunlock_both(struct myxfs_scrub *sc);
void xrep_tempfile_ilock_both(struct myxfs_scrub *sc);

int xrep_tempfile_prealloc(struct myxfs_scrub *sc, myxfs_fileoff_t off,
		myxfs_filblks_t len);

enum myxfs_blft;

typedef int (*xrep_tempfile_copyin_fn)(struct myxfs_scrub *sc,
		struct myxfs_buf *bp, void *data);

int xrep_tempfile_copyin(struct myxfs_scrub *sc, myxfs_fileoff_t off,
		myxfs_filblks_t len, xrep_tempfile_copyin_fn fn, void *data);

int xrep_tempfile_set_isize(struct myxfs_scrub *sc, unsigned long long isize);

int xrep_tempfile_roll_trans(struct myxfs_scrub *sc);
void xrep_tempfile_copyout_local(struct myxfs_scrub *sc, int whichfork);
bool xrep_is_tempfile(const struct myxfs_inode *ip);
#else
static inline void xrep_tempfile_iolock_both(struct myxfs_scrub *sc)
{
	xchk_ilock(sc, MYXFS_IOLOCK_EXCL);
}
# define xrep_is_tempfile(ip)		(false)
# define xrep_tempfile_adjust_directory_tree(sc)	(0)
# define xrep_tempfile_rele(sc)
#endif /* CONFIG_XFS_ONLINE_REPAIR */

#endif /* __MYXFS_SCRUB_TEMPFILE_H__ */
