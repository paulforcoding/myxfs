/* SPDX-License-Identifier: GPL-2.0-or-later */
/*
 * Copyright (c) 2020-2024 Oracle.  All Rights Reserved.
 * Author: Darrick J. Wong <djwong@kernel.org>
 */
#ifndef __MYXFS_EXCHMAPS_H__
#define __MYXFS_EXCHMAPS_H__

/* In-core deferred operation info about a file mapping exchange request. */
struct myxfs_exchmaps_intent {
	/* List of other incore deferred work. */
	struct list_head	xmi_list;

	/* Inodes participating in the operation. */
	struct myxfs_inode	*xmi_ip1;
	struct myxfs_inode	*xmi_ip2;

	/* File offset range information. */
	myxfs_fileoff_t		xmi_startoff1;
	myxfs_fileoff_t		xmi_startoff2;
	myxfs_filblks_t		xmi_blockcount;

	/* Set these file sizes after the operation, unless negative. */
	myxfs_fsize_t		xmi_isize1;
	myxfs_fsize_t		xmi_isize2;

	uint64_t		xmi_flags;	/* MYXFS_EXCHMAPS_* flags */
};

/* Try to convert inode2 from block to short format at the end, if possible. */
#define __MYXFS_EXCHMAPS_INO2_SHORTFORM	(1ULL << 63)

#define MYXFS_EXCHMAPS_INTERNAL_FLAGS	(__MYXFS_EXCHMAPS_INO2_SHORTFORM)

/* flags that can be passed to myxfs_exchmaps_{estimate,mappings} */
#define MYXFS_EXCHMAPS_PARAMS		(MYXFS_EXCHMAPS_ATTR_FORK | \
					 MYXFS_EXCHMAPS_SET_SIZES | \
					 MYXFS_EXCHMAPS_INO1_WRITTEN)

static inline int
myxfs_exchmaps_whichfork(const struct myxfs_exchmaps_intent *xmi)
{
	if (xmi->xmi_flags & MYXFS_EXCHMAPS_ATTR_FORK)
		return MYXFS_ATTR_FORK;
	return MYXFS_DATA_FORK;
}

/* Parameters for a mapping exchange request. */
struct myxfs_exchmaps_req {
	/* Inodes participating in the operation. */
	struct myxfs_inode	*ip1;
	struct myxfs_inode	*ip2;

	/* File offset range information. */
	myxfs_fileoff_t		startoff1;
	myxfs_fileoff_t		startoff2;
	myxfs_filblks_t		blockcount;

	/* MYXFS_EXCHMAPS_* operation flags */
	uint64_t		flags;

	/*
	 * Fields below this line are filled out by myxfs_exchmaps_estimate;
	 * callers should initialize this part of the struct to zero.
	 */

	/*
	 * Data device blocks to be moved out of ip1, and free space needed to
	 * handle the bmbt changes.
	 */
	myxfs_filblks_t		ip1_bcount;

	/*
	 * Data device blocks to be moved out of ip2, and free space needed to
	 * handle the bmbt changes.
	 */
	myxfs_filblks_t		ip2_bcount;

	/* rt blocks to be moved out of ip1. */
	myxfs_filblks_t		ip1_rtbcount;

	/* rt blocks to be moved out of ip2. */
	myxfs_filblks_t		ip2_rtbcount;

	/* Free space needed to handle the bmbt changes */
	unsigned long long	resblks;

	/* Number of exchanges needed to complete the operation */
	unsigned long long	nr_exchanges;
};

static inline int
myxfs_exchmaps_reqfork(const struct myxfs_exchmaps_req *req)
{
	if (req->flags & MYXFS_EXCHMAPS_ATTR_FORK)
		return MYXFS_ATTR_FORK;
	return MYXFS_DATA_FORK;
}

int myxfs_exchmaps_estimate_overhead(struct myxfs_exchmaps_req *req);
int myxfs_exchmaps_estimate(struct myxfs_exchmaps_req *req);

extern struct kmem_cache	*myxfs_exchmaps_intent_cache;

int __init myxfs_exchmaps_intent_init_cache(void);
void myxfs_exchmaps_intent_destroy_cache(void);

struct myxfs_exchmaps_intent *myxfs_exchmaps_init_intent(
		const struct myxfs_exchmaps_req *req);
void myxfs_exchmaps_ensure_reflink(struct myxfs_trans *tp,
		const struct myxfs_exchmaps_intent *xmi);
void myxfs_exchmaps_upgrade_extent_counts(struct myxfs_trans *tp,
		const struct myxfs_exchmaps_intent *xmi);

int myxfs_exchmaps_finish_one(struct myxfs_trans *tp,
		struct myxfs_exchmaps_intent *xmi);

int myxfs_exchmaps_check_forks(struct myxfs_mount *mp,
		const struct myxfs_exchmaps_req *req);

void myxfs_exchange_mappings(struct myxfs_trans *tp,
		const struct myxfs_exchmaps_req *req);

#endif /* __MYXFS_EXCHMAPS_H__ */
