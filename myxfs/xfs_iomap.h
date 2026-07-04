// SPDX-License-Identifier: GPL-2.0
/*
 * Copyright (c) 2003-2005 Silicon Graphics, Inc.
 * All Rights Reserved.
 */
#ifndef __MYXFS_IOMAP_H__
#define __MYXFS_IOMAP_H__

#include <linux/iomap.h>

struct myxfs_inode;
struct myxfs_bmbt_irec;

int myxfs_iomap_write_direct(struct myxfs_inode *ip, myxfs_fileoff_t offset_fsb,
		myxfs_fileoff_t count_fsb, unsigned int flags,
		struct myxfs_bmbt_irec *imap, u64 *sequence);
int myxfs_iomap_write_unwritten(struct myxfs_inode *, myxfs_off_t, myxfs_off_t, bool);
myxfs_fileoff_t myxfs_iomap_eof_align_last_fsb(struct myxfs_inode *ip,
		myxfs_fileoff_t end_fsb);

u64 myxfs_iomap_inode_sequence(struct myxfs_inode *ip, u16 iomap_flags);
int myxfs_bmbt_to_iomap(struct myxfs_inode *ip, struct iomap *iomap,
		struct myxfs_bmbt_irec *imap, unsigned int mapping_flags,
		u16 iomap_flags, u64 sequence_cookie);

int myxfs_zero_range(struct myxfs_inode *ip, loff_t pos, loff_t len,
		bool *did_zero);
int myxfs_truncate_page(struct myxfs_inode *ip, loff_t pos, bool *did_zero);

static inline myxfs_filblks_t
myxfs_aligned_fsb_count(
	myxfs_fileoff_t		offset_fsb,
	myxfs_filblks_t		count_fsb,
	myxfs_extlen_t		extsz)
{
	if (extsz) {
		myxfs_extlen_t	align;

		div_u64_rem(offset_fsb, extsz, &align);
		if (align)
			count_fsb += align;
		div_u64_rem(count_fsb, extsz, &align);
		if (align)
			count_fsb += extsz - align;
	}

	return count_fsb;
}

extern const struct iomap_ops myxfs_buffered_write_iomap_ops;
extern const struct iomap_ops myxfs_direct_write_iomap_ops;
extern const struct iomap_ops myxfs_read_iomap_ops;
extern const struct iomap_ops myxfs_seek_iomap_ops;
extern const struct iomap_ops myxfs_xattr_iomap_ops;
extern const struct iomap_ops myxfs_dax_write_iomap_ops;

#endif /* __MYXFS_IOMAP_H__*/
