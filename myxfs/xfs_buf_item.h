// SPDX-License-Identifier: GPL-2.0
/*
 * Copyright (c) 2000-2001,2005 Silicon Graphics, Inc.
 * All Rights Reserved.
 */
#ifndef	__MYXFS_BUF_ITEM_H__
#define	__MYXFS_BUF_ITEM_H__

/* kernel only definitions */

struct myxfs_buf;
struct myxfs_mount;

/* buf log item flags */
#define	MYXFS_BLI_HOLD		(1u << 0)
#define	MYXFS_BLI_DIRTY		(1u << 1)
#define	MYXFS_BLI_STALE		(1u << 2)
#define	MYXFS_BLI_LOGGED		(1u << 3)
#define	MYXFS_BLI_INODE_ALLOC_BUF	(1u << 4)
#define MYXFS_BLI_STALE_INODE	(1u << 5)
#define	MYXFS_BLI_INODE_BUF	(1u << 6)
#define	MYXFS_BLI_ORDERED		(1u << 7)

#define MYXFS_BLI_FLAGS \
	{ MYXFS_BLI_HOLD,		"HOLD" }, \
	{ MYXFS_BLI_DIRTY,	"DIRTY" }, \
	{ MYXFS_BLI_STALE,	"STALE" }, \
	{ MYXFS_BLI_LOGGED,	"LOGGED" }, \
	{ MYXFS_BLI_INODE_ALLOC_BUF, "INODE_ALLOC" }, \
	{ MYXFS_BLI_STALE_INODE,	"STALE_INODE" }, \
	{ MYXFS_BLI_INODE_BUF,	"INODE_BUF" }, \
	{ MYXFS_BLI_ORDERED,	"ORDERED" }

/*
 * This is the in core log item structure used to track information
 * needed to log buffers.  It tracks how many times the lock has been
 * locked, and which 128 byte chunks of the buffer are dirty.
 */
struct myxfs_buf_log_item {
	struct myxfs_log_item	bli_item;	/* common item structure */
	struct myxfs_buf		*bli_buf;	/* real buffer pointer */
	unsigned int		bli_flags;	/* misc flags */
	unsigned int		bli_recur;	/* lock recursion count */
	atomic_t		bli_refcount;	/* cnt of tp refs */
	int			bli_format_count;	/* count of headers */
	struct myxfs_buf_log_format *bli_formats;	/* array of in-log header ptrs */
	struct myxfs_buf_log_format __bli_format;	/* embedded in-log header */
};

int	myxfs_buf_item_init(struct myxfs_buf *, struct myxfs_mount *);
void	myxfs_buf_item_done(struct myxfs_buf *bp);
void	myxfs_buf_item_put(struct myxfs_buf_log_item *bip);
void	myxfs_buf_item_log(struct myxfs_buf_log_item *, uint, uint);
bool	myxfs_buf_item_dirty_format(struct myxfs_buf_log_item *);
void	myxfs_buf_inode_iodone(struct myxfs_buf *);
void	myxfs_buf_inode_io_fail(struct myxfs_buf *bp);
#ifdef CONFIG_XFS_QUOTA
void	myxfs_buf_dquot_iodone(struct myxfs_buf *);
void	myxfs_buf_dquot_io_fail(struct myxfs_buf *bp);
#else
static inline void myxfs_buf_dquot_iodone(struct myxfs_buf *bp)
{
}
static inline void myxfs_buf_dquot_io_fail(struct myxfs_buf *bp)
{
}
#endif /* CONFIG_XFS_QUOTA */
void	myxfs_buf_iodone(struct myxfs_buf *);
bool	myxfs_buf_log_check_iovec(struct myxfs_log_iovec *iovec);

extern struct kmem_cache	*myxfs_buf_item_cache;

#endif	/* __MYXFS_BUF_ITEM_H__ */
