// SPDX-License-Identifier: GPL-2.0-or-later
/*
 * Copyright (c) 2022-2024 Oracle.  All Rights Reserved.
 * Author: Darrick J. Wong <djwong@kernel.org>
 */
#ifndef __MYXFS_SCRUB_TEMPEXCH_H__
#define __MYXFS_SCRUB_TEMPEXCH_H__

#ifdef CONFIG_XFS_ONLINE_REPAIR
struct xrep_tempexch {
	struct myxfs_exchmaps_req	req;
};

int xrep_tempexch_trans_reserve(struct myxfs_scrub *sc, int whichfork,
		struct xrep_tempexch *ti);
int xrep_tempexch_trans_alloc(struct myxfs_scrub *sc, int whichfork,
		struct xrep_tempexch *ti);

int xrep_tempexch_contents(struct myxfs_scrub *sc, struct xrep_tempexch *ti);
#endif /* CONFIG_XFS_ONLINE_REPAIR */

#endif /* __MYXFS_SCRUB_TEMPEXCH_H__ */
