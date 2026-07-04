// SPDX-License-Identifier: GPL-2.0-or-later
/*
 * Copyright (C) 2019-2023 Oracle.  All Rights Reserved.
 * Author: Darrick J. Wong <djwong@kernel.org>
 */
#ifndef __MYXFS_SCRUB_HEALTH_H__
#define __MYXFS_SCRUB_HEALTH_H__

unsigned int xchk_health_mask_for_scrub_type(__u32 scrub_type);
void xchk_update_health(struct myxfs_scrub *sc);
void xchk_ag_btree_del_cursor_if_sick(struct myxfs_scrub *sc,
		struct myxfs_btree_cur **curp, unsigned int sm_type);
void xchk_mark_healthy_if_clean(struct myxfs_scrub *sc, unsigned int mask);
bool xchk_file_looks_zapped(struct myxfs_scrub *sc, unsigned int mask);
int xchk_health_record(struct myxfs_scrub *sc);

#endif /* __MYXFS_SCRUB_HEALTH_H__ */
