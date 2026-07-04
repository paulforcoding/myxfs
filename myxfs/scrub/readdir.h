/* SPDX-License-Identifier: GPL-2.0-or-later */
/*
 * Copyright (C) 2022-2023 Oracle.  All Rights Reserved.
 * Author: Darrick J. Wong <djwong@kernel.org>
 */
#ifndef __MYXFS_SCRUB_READDIR_H__
#define __MYXFS_SCRUB_READDIR_H__

typedef int (*xchk_dirent_fn)(struct myxfs_scrub *sc, struct myxfs_inode *dp,
		myxfs_dir2_dataptr_t dapos, const struct myxfs_name *name,
		myxfs_ino_t ino, void *priv);

int xchk_dir_walk(struct myxfs_scrub *sc, struct myxfs_inode *dp,
		xchk_dirent_fn dirent_fn, void *priv);

int xchk_dir_lookup(struct myxfs_scrub *sc, struct myxfs_inode *dp,
		const struct myxfs_name *name, myxfs_ino_t *ino);

int xchk_dir_trylock_for_pptrs(struct myxfs_scrub *sc, struct myxfs_inode *ip,
		unsigned int *lockmode);

#endif /* __MYXFS_SCRUB_READDIR_H__ */
