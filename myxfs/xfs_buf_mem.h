// SPDX-License-Identifier: GPL-2.0-or-later
/*
 * Copyright (c) 2023-2024 Oracle.  All Rights Reserved.
 * Author: Darrick J. Wong <djwong@kernel.org>
 */
#ifndef __MYXFS_BUF_MEM_H__
#define __MYXFS_BUF_MEM_H__

#define XMBUF_BLOCKSIZE			(PAGE_SIZE)
#define XMBUF_BLOCKSHIFT		(PAGE_SHIFT)

#ifdef CONFIG_XFS_MEMORY_BUFS
static inline bool myxfs_buftarg_is_mem(const struct myxfs_buftarg *btp)
{
	return btp->bt_bdev == NULL;
}

int xmbuf_alloc(struct myxfs_mount *mp, const char *descr,
		struct myxfs_buftarg **btpp);
void xmbuf_free(struct myxfs_buftarg *btp);

int xmbuf_map_page(struct myxfs_buf *bp);
void xmbuf_unmap_page(struct myxfs_buf *bp);
bool xmbuf_verify_daddr(struct myxfs_buftarg *btp, myxfs_daddr_t daddr);
void xmbuf_trans_bdetach(struct myxfs_trans *tp, struct myxfs_buf *bp);
int xmbuf_finalize(struct myxfs_buf *bp);
#else
# define myxfs_buftarg_is_mem(...)	(false)
# define xmbuf_map_page(...)		(-ENOMEM)
# define xmbuf_unmap_page(...)		((void)0)
# define xmbuf_verify_daddr(...)	(false)
#endif /* CONFIG_XFS_MEMORY_BUFS */

#endif /* __MYXFS_BUF_MEM_H__ */
