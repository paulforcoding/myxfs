/* SPDX-License-Identifier: GPL-2.0-or-later */
/*
 * Copyright (c) 2020-2024 Oracle.  All Rights Reserved.
 * Author: Darrick J. Wong <djwong@kernel.org>
 */
#ifndef __MYXFS_EXCHRANGE_H__
#define __MYXFS_EXCHRANGE_H__

/* Update the mtime/cmtime of file1 and file2 */
#define __MYXFS_EXCHANGE_RANGE_UPD_CMTIME1	(1ULL << 63)
#define __MYXFS_EXCHANGE_RANGE_UPD_CMTIME2	(1ULL << 62)

#define MYXFS_EXCHANGE_RANGE_PRIV_FLAGS	(__MYXFS_EXCHANGE_RANGE_UPD_CMTIME1 | \
					 __MYXFS_EXCHANGE_RANGE_UPD_CMTIME2)

struct myxfs_exchrange {
	struct file		*file1;
	struct file		*file2;

	loff_t			file1_offset;
	loff_t			file2_offset;
	u64			length;

	u64			flags;	/* MYXFS_EXCHANGE_RANGE flags */
};

long myxfs_ioc_exchange_range(struct file *file,
		struct myxfs_exchange_range __user *argp);

struct myxfs_exchmaps_req;

void myxfs_exchrange_ilock(struct myxfs_trans *tp, struct myxfs_inode *ip1,
		struct myxfs_inode *ip2);
void myxfs_exchrange_iunlock(struct myxfs_inode *ip1, struct myxfs_inode *ip2);

int myxfs_exchrange_estimate(struct myxfs_exchmaps_req *req);

#endif /* __MYXFS_EXCHRANGE_H__ */
