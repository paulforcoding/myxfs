// SPDX-License-Identifier: GPL-2.0
/*
 * Copyright (c) 2000-2005 Silicon Graphics, Inc.
 * All Rights Reserved.
 */
#ifndef __MYXFS_SUPER_H__
#define __MYXFS_SUPER_H__

#include <linux/exportfs.h>

#ifdef CONFIG_XFS_QUOTA
extern int myxfs_qm_init(void);
extern void myxfs_qm_exit(void);
# define MYXFS_QUOTA_STRING	"quota, "
#else
# define myxfs_qm_init()	(0)
# define myxfs_qm_exit()	do { } while (0)
# define MYXFS_QUOTA_STRING
#endif

#ifdef CONFIG_XFS_POSIX_ACL
# define MYXFS_ACL_STRING		"ACLs, "
# define set_posix_acl_flag(sb)	((sb)->s_flags |= SB_POSIXACL)
#else
# define MYXFS_ACL_STRING
# define set_posix_acl_flag(sb)	do { } while (0)
#endif

#define MYXFS_SECURITY_STRING	"security attributes, "

#ifdef CONFIG_XFS_RT
# define MYXFS_REALTIME_STRING	"realtime, "
#else
# define MYXFS_REALTIME_STRING
#endif

#ifdef CONFIG_XFS_ONLINE_SCRUB
# define MYXFS_SCRUB_STRING	"scrub, "
#else
# define MYXFS_SCRUB_STRING
#endif

#ifdef CONFIG_XFS_ONLINE_REPAIR
# define MYXFS_REPAIR_STRING	"repair, "
#else
# define MYXFS_REPAIR_STRING
#endif

#ifdef CONFIG_XFS_WARN
# define MYXFS_WARN_STRING	"verbose warnings, "
#else
# define MYXFS_WARN_STRING
#endif

#ifdef CONFIG_XFS_ASSERT_FATAL
# define MYXFS_ASSERT_FATAL_STRING	"fatal assert, "
#else
# define MYXFS_ASSERT_FATAL_STRING
#endif

#ifdef DEBUG
# define MYXFS_DBG_STRING		"debug"
#else
# define MYXFS_DBG_STRING		"no debug"
#endif

#define MYXFS_VERSION_STRING	"SGI MYXFS"
#define MYXFS_BUILD_OPTIONS	MYXFS_ACL_STRING \
				MYXFS_SECURITY_STRING \
				MYXFS_REALTIME_STRING \
				MYXFS_SCRUB_STRING \
				MYXFS_REPAIR_STRING \
				MYXFS_WARN_STRING \
				MYXFS_QUOTA_STRING \
				MYXFS_ASSERT_FATAL_STRING \
				MYXFS_DBG_STRING /* DBG must be last */

#ifdef DEBUG
# define MYXFS_WQFLAGS(wqflags)	(WQ_SYSFS | (wqflags))
#else
# define MYXFS_WQFLAGS(wqflags)	(wqflags)
#endif

struct myxfs_inode;
struct myxfs_mount;
struct myxfs_buftarg;
struct block_device;

extern void myxfs_flush_inodes(struct myxfs_mount *mp);
extern myxfs_agnumber_t myxfs_set_inode_alloc(struct myxfs_mount *,
					   myxfs_agnumber_t agcount);

extern const struct export_operations myxfs_export_operations;
extern const struct quotactl_ops myxfs_quotactl_operations;
extern const struct dax_holder_operations myxfs_dax_holder_operations;

extern void myxfs_reinit_percpu_counters(struct myxfs_mount *mp);

extern struct workqueue_struct *myxfs_discard_wq;

#define MYXFS_M(sb)		((struct myxfs_mount *)((sb)->s_fs_info))

struct dentry *myxfs_debugfs_mkdir(const char *name, struct dentry *parent);

#endif	/* __MYXFS_SUPER_H__ */
