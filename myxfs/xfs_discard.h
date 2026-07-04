/* SPDX-License-Identifier: GPL-2.0 */
#ifndef MYXFS_DISCARD_H
#define MYXFS_DISCARD_H 1

struct fstrim_range;
struct myxfs_mount;
struct myxfs_busy_extents;

int myxfs_discard_extents(struct myxfs_mount *mp, struct myxfs_busy_extents *busy);
int myxfs_ioc_trim(struct myxfs_mount *mp, struct fstrim_range __user *fstrim);

#endif /* MYXFS_DISCARD_H */
