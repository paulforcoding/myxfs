// SPDX-License-Identifier: GPL-2.0+
/*
 * Copyright (C) 2016 Oracle.  All Rights Reserved.
 * Author: Darrick J. Wong <darrick.wong@oracle.com>
 */
#ifndef __MYXFS_REFLINK_H
#define __MYXFS_REFLINK_H 1

/*
 * Check whether it is safe to free COW fork blocks from an inode. It is unsafe
 * to do so when an inode has dirty cache or I/O in-flight, even if no shared
 * extents exist in the data fork, because outstanding I/O may target blocks
 * that were speculatively allocated to the COW fork.
 */
static inline bool
myxfs_can_free_cowblocks(struct myxfs_inode *ip)
{
	struct inode *inode = VFS_I(ip);

	if ((inode->i_state & I_DIRTY_PAGES) ||
	    mapping_tagged(inode->i_mapping, PAGECACHE_TAG_DIRTY) ||
	    mapping_tagged(inode->i_mapping, PAGECACHE_TAG_WRITEBACK) ||
	    atomic_read(&inode->i_dio_count))
		return false;
	return true;
}

extern int myxfs_reflink_trim_around_shared(struct myxfs_inode *ip,
		struct myxfs_bmbt_irec *irec, bool *shared);
int myxfs_bmap_trim_cow(struct myxfs_inode *ip, struct myxfs_bmbt_irec *imap,
		bool *shared);

int myxfs_reflink_allocate_cow(struct myxfs_inode *ip, struct myxfs_bmbt_irec *imap,
		struct myxfs_bmbt_irec *cmap, bool *shared, uint *lockmode,
		bool convert_now);
extern int myxfs_reflink_convert_cow(struct myxfs_inode *ip, myxfs_off_t offset,
		myxfs_off_t count);

extern int myxfs_reflink_cancel_cow_blocks(struct myxfs_inode *ip,
		struct myxfs_trans **tpp, myxfs_fileoff_t offset_fsb,
		myxfs_fileoff_t end_fsb, bool cancel_real);
extern int myxfs_reflink_cancel_cow_range(struct myxfs_inode *ip, myxfs_off_t offset,
		myxfs_off_t count, bool cancel_real);
extern int myxfs_reflink_end_cow(struct myxfs_inode *ip, myxfs_off_t offset,
		myxfs_off_t count);
extern int myxfs_reflink_recover_cow(struct myxfs_mount *mp);
extern loff_t myxfs_reflink_remap_range(struct file *file_in, loff_t pos_in,
		struct file *file_out, loff_t pos_out, loff_t len,
		unsigned int remap_flags);
extern int myxfs_reflink_inode_has_shared_extents(struct myxfs_trans *tp,
		struct myxfs_inode *ip, bool *has_shared);
extern int myxfs_reflink_clear_inode_flag(struct myxfs_inode *ip,
		struct myxfs_trans **tpp);
extern int myxfs_reflink_unshare(struct myxfs_inode *ip, myxfs_off_t offset,
		myxfs_off_t len);
extern int myxfs_reflink_remap_prep(struct file *file_in, loff_t pos_in,
		struct file *file_out, loff_t pos_out, loff_t *len,
		unsigned int remap_flags);
extern int myxfs_reflink_remap_blocks(struct myxfs_inode *src, loff_t pos_in,
		struct myxfs_inode *dest, loff_t pos_out, loff_t remap_len,
		loff_t *remapped);
extern int myxfs_reflink_update_dest(struct myxfs_inode *dest, myxfs_off_t newlen,
		myxfs_extlen_t cowextsize, unsigned int remap_flags);

#endif /* __MYXFS_REFLINK_H */
