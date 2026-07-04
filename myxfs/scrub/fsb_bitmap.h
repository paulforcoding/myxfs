// SPDX-License-Identifier: GPL-2.0-or-later
/*
 * Copyright (C) 2018-2023 Oracle.  All Rights Reserved.
 * Author: Darrick J. Wong <djwong@kernel.org>
 */
#ifndef __MYXFS_SCRUB_FSB_BITMAP_H__
#define __MYXFS_SCRUB_FSB_BITMAP_H__

/* Bitmaps, but for type-checked for myxfs_fsblock_t */

struct myxfsb_bitmap {
	struct xbitmap64	fsbitmap;
};

static inline void myxfsb_bitmap_init(struct myxfsb_bitmap *bitmap)
{
	xbitmap64_init(&bitmap->fsbitmap);
}

static inline void myxfsb_bitmap_destroy(struct myxfsb_bitmap *bitmap)
{
	xbitmap64_destroy(&bitmap->fsbitmap);
}

static inline int myxfsb_bitmap_set(struct myxfsb_bitmap *bitmap,
		myxfs_fsblock_t start, myxfs_filblks_t len)
{
	return xbitmap64_set(&bitmap->fsbitmap, start, len);
}

static inline int myxfsb_bitmap_walk(struct myxfsb_bitmap *bitmap,
		xbitmap64_walk_fn fn, void *priv)
{
	return xbitmap64_walk(&bitmap->fsbitmap, fn, priv);
}

#endif	/* __MYXFS_SCRUB_FSB_BITMAP_H__ */
