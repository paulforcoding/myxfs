// SPDX-License-Identifier: GPL-2.0
/*
 * Copyright (c) 2000-2005 Silicon Graphics, Inc.
 * All Rights Reserved.
 */
#ifndef __MYXFS_SB_H__
#define	__MYXFS_SB_H__

struct myxfs_mount;
struct myxfs_sb;
struct myxfs_dsb;
struct myxfs_trans;
struct myxfs_fsop_geom;
struct myxfs_perag;

extern void	myxfs_log_sb(struct myxfs_trans *tp);
extern int	myxfs_sync_sb(struct myxfs_mount *mp, bool wait);
extern int	myxfs_sync_sb_buf(struct myxfs_mount *mp, bool update_rtsb);
extern void	myxfs_sb_mount_common(struct myxfs_mount *mp, struct myxfs_sb *sbp);
void		myxfs_sb_mount_rextsize(struct myxfs_mount *mp, struct myxfs_sb *sbp);
void		myxfs_mount_sb_set_rextsize(struct myxfs_mount *mp,
			struct myxfs_sb *sbp, myxfs_agblock_t rextsize);
extern void	myxfs_sb_from_disk(struct myxfs_sb *to, struct myxfs_dsb *from);
extern void	myxfs_sb_to_disk(struct myxfs_dsb *to, struct myxfs_sb *from);
extern void	myxfs_sb_quota_from_disk(struct myxfs_sb *sbp);
extern bool	myxfs_sb_good_version(struct myxfs_sb *sbp);
extern uint64_t	myxfs_sb_version_to_features(struct myxfs_sb *sbp);

extern int	myxfs_update_secondary_sbs(struct myxfs_mount *mp);

#define MYXFS_FS_GEOM_MAX_STRUCT_VER	(5)
extern void	myxfs_fs_geometry(struct myxfs_mount *mp, struct myxfs_fsop_geom *geo,
				int struct_version);
extern int	myxfs_sb_read_secondary(struct myxfs_mount *mp,
				struct myxfs_trans *tp, myxfs_agnumber_t agno,
				struct myxfs_buf **bpp);
extern int	myxfs_sb_get_secondary(struct myxfs_mount *mp,
				struct myxfs_trans *tp, myxfs_agnumber_t agno,
				struct myxfs_buf **bpp);

bool	myxfs_validate_stripe_geometry(struct myxfs_mount *mp,
		__s64 sunit, __s64 swidth, int sectorsize, bool may_repair,
		bool silent);
bool	myxfs_validate_rt_geometry(struct myxfs_sb *sbp);

uint8_t myxfs_compute_rextslog(myxfs_rtbxlen_t rtextents);
int myxfs_compute_rgblklog(myxfs_rtxlen_t rgextents, myxfs_rgblock_t rextsize);

#endif	/* __MYXFS_SB_H__ */
