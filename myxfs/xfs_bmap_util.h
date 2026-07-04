// SPDX-License-Identifier: GPL-2.0
/*
 * Copyright (c) 2000-2006 Silicon Graphics, Inc.
 * All Rights Reserved.
 */
#ifndef __MYXFS_BMAP_UTIL_H__
#define	__MYXFS_BMAP_UTIL_H__

/* Kernel only BMAP related definitions and functions */

struct myxfs_bmbt_irec;
struct myxfs_extent_free_item;
struct myxfs_ifork;
struct myxfs_inode;
struct myxfs_mount;
struct myxfs_trans;
struct myxfs_bmalloca;

#ifdef CONFIG_XFS_RT
int	myxfs_bmap_rtalloc(struct myxfs_bmalloca *ap);
#else /* !CONFIG_XFS_RT */
/*
 * Attempts to allocate RT extents when RT is disable indicates corruption and
 * should trigger a shutdown.
 */
static inline int
myxfs_bmap_rtalloc(struct myxfs_bmalloca *ap)
{
	return -EFSCORRUPTED;
}
#endif /* CONFIG_XFS_RT */

void	myxfs_bmap_punch_delalloc_range(struct myxfs_inode *ip, int whichfork,
		myxfs_off_t start_byte, myxfs_off_t end_byte);

struct kgetbmap {
	__s64		bmv_offset;	/* file offset of segment in blocks */
	__s64		bmv_block;	/* starting block (64-bit daddr_t)  */
	__s64		bmv_length;	/* length of segment, blocks	    */
	__s32		bmv_oflags;	/* output flags */
};
int	myxfs_getbmap(struct myxfs_inode *ip, struct getbmapx *bmv,
		struct kgetbmap *out);

/* functions in myxfs_bmap.c that are only needed by myxfs_bmap_util.c */
int	myxfs_bmap_extsize_align(struct myxfs_mount *mp, struct myxfs_bmbt_irec *gotp,
			       struct myxfs_bmbt_irec *prevp, myxfs_extlen_t extsz,
			       int rt, int eof, int delay, int convert,
			       myxfs_fileoff_t *offp, myxfs_extlen_t *lenp);
bool	myxfs_bmap_adjacent(struct myxfs_bmalloca *ap);
int	myxfs_bmap_last_extent(struct myxfs_trans *tp, struct myxfs_inode *ip,
			     int whichfork, struct myxfs_bmbt_irec *rec,
			     int *is_empty);

/* preallocation and hole punch interface */
int	myxfs_alloc_file_space(struct myxfs_inode *ip, myxfs_off_t offset,
			     myxfs_off_t len);
int	myxfs_free_file_space(struct myxfs_inode *ip, myxfs_off_t offset,
			    myxfs_off_t len);
int	myxfs_collapse_file_space(struct myxfs_inode *, myxfs_off_t offset,
				myxfs_off_t len);
int	myxfs_insert_file_space(struct myxfs_inode *, myxfs_off_t offset,
				myxfs_off_t len);

/* EOF block manipulation functions */
bool	myxfs_can_free_eofblocks(struct myxfs_inode *ip);
int	myxfs_free_eofblocks(struct myxfs_inode *ip);

int	myxfs_swap_extents(struct myxfs_inode *ip, struct myxfs_inode *tip,
			 struct myxfs_swapext *sx);

myxfs_daddr_t myxfs_fsb_to_db(struct myxfs_inode *ip, myxfs_fsblock_t fsb);

myxfs_extnum_t myxfs_bmap_count_leaves(struct myxfs_ifork *ifp, myxfs_filblks_t *count);
int myxfs_bmap_count_blocks(struct myxfs_trans *tp, struct myxfs_inode *ip,
			  int whichfork, myxfs_extnum_t *nextents,
			  myxfs_filblks_t *count);

int	myxfs_flush_unmap_range(struct myxfs_inode *ip, myxfs_off_t offset,
			      myxfs_off_t len);

#endif	/* __MYXFS_BMAP_UTIL_H__ */
