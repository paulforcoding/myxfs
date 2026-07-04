// SPDX-License-Identifier: GPL-2.0-or-later
/*
 * Copyright (C) 2022-2023 Oracle.  All Rights Reserved.
 * Author: Darrick J. Wong <djwong@kernel.org>
 */
#ifndef __MYXFS_SCRUB_REAP_H__
#define __MYXFS_SCRUB_REAP_H__

struct xagb_bitmap;
struct myxfsb_bitmap;

int xrep_reap_agblocks(struct myxfs_scrub *sc, struct xagb_bitmap *bitmap,
		const struct myxfs_owner_info *oinfo, enum myxfs_ag_resv_type type);
int xrep_reap_fsblocks(struct myxfs_scrub *sc, struct myxfsb_bitmap *bitmap,
		const struct myxfs_owner_info *oinfo);
int xrep_reap_ifork(struct myxfs_scrub *sc, struct myxfs_inode *ip, int whichfork);

/* Buffer cache scan context. */
struct xrep_bufscan {
	/* Disk address for the buffers we want to scan. */
	myxfs_daddr_t		daddr;

	/* Maximum number of sectors to scan. */
	myxfs_daddr_t		max_sectors;

	/* Each round, increment the search length by this number of sectors. */
	myxfs_daddr_t		daddr_step;

	/* Internal scan state; initialize to zero. */
	myxfs_daddr_t		__sector_count;
};

myxfs_daddr_t xrep_bufscan_max_sectors(struct myxfs_mount *mp,
		myxfs_extlen_t fsblocks);
struct myxfs_buf *xrep_bufscan_advance(struct myxfs_mount *mp,
		struct xrep_bufscan *scan);

#endif /* __MYXFS_SCRUB_REAP_H__ */
