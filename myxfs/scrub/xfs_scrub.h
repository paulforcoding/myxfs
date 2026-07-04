// SPDX-License-Identifier: GPL-2.0-or-later
/*
 * Copyright (C) 2017-2023 Oracle.  All Rights Reserved.
 * Author: Darrick J. Wong <djwong@kernel.org>
 */
#ifndef __MYXFS_SCRUB_H__
#define __MYXFS_SCRUB_H__

#ifndef CONFIG_XFS_ONLINE_SCRUB
# define myxfs_ioc_scrub_metadata(f, a)	(-ENOTTY)
# define myxfs_ioc_scrubv_metadata(f, a)	(-ENOTTY)
#else
int myxfs_ioc_scrub_metadata(struct file *file, void __user *arg);
int myxfs_ioc_scrubv_metadata(struct file *file, void __user *arg);
#endif /* CONFIG_XFS_ONLINE_SCRUB */

#endif	/* __MYXFS_SCRUB_H__ */
