// SPDX-License-Identifier: GPL-2.0
/*
 * Copyright (c) 2001-2005 Silicon Graphics, Inc.
 * All Rights Reserved.
 */
#ifndef __MYXFS_SYSCTL_H__
#define __MYXFS_SYSCTL_H__

#include <linux/sysctl.h>

/*
 * Tunable myxfs parameters
 */

typedef struct myxfs_sysctl_val {
	int min;
	int val;
	int max;
} myxfs_sysctl_val_t;

typedef struct myxfs_param {
	myxfs_sysctl_val_t sgid_inherit;	/* Inherit S_ISGID if process' GID is
					 * not a member of parent dir GID. */
	myxfs_sysctl_val_t symlink_mode;	/* Link creat mode affected by umask */
	myxfs_sysctl_val_t panic_mask;	/* bitmask to cause panic on errors. */
	myxfs_sysctl_val_t error_level;	/* Degree of reporting for problems  */
	myxfs_sysctl_val_t syncd_timer;	/* Interval between myxfssyncd wakeups */
	myxfs_sysctl_val_t stats_clear;	/* Reset all MYXFS statistics to zero. */
	myxfs_sysctl_val_t inherit_sync;	/* Inherit the "sync" inode flag. */
	myxfs_sysctl_val_t inherit_nodump;/* Inherit the "nodump" inode flag. */
	myxfs_sysctl_val_t inherit_noatim;/* Inherit the "noatime" inode flag. */
	myxfs_sysctl_val_t myxfs_buf_timer;	/* Interval between myxfsbufd wakeups. */
	myxfs_sysctl_val_t myxfs_buf_age;	/* Metadata buffer age before flush. */
	myxfs_sysctl_val_t inherit_nosym;	/* Inherit the "nosymlinks" flag. */
	myxfs_sysctl_val_t rotorstep;	/* inode32 AG rotoring control knob */
	myxfs_sysctl_val_t inherit_nodfrg;/* Inherit the "nodefrag" inode flag. */
	myxfs_sysctl_val_t fstrm_timer;	/* Filestream dir-AG assoc'n timeout. */
	myxfs_sysctl_val_t blockgc_timer;	/* Interval between blockgc scans */
} myxfs_param_t;

/*
 * myxfs_error_level:
 *
 * How much error reporting will be done when internal problems are
 * encountered.  These problems normally return an EFSCORRUPTED to their
 * caller, with no other information reported.
 *
 * 0	No error reports
 * 1	Report EFSCORRUPTED errors that will cause a filesystem shutdown
 * 5	Report all EFSCORRUPTED errors (all of the above errors, plus any
 *	additional errors that are known to not cause shutdowns)
 *
 * myxfs_panic_mask bit 0x8 turns the error reports into panics
 */

enum {
	/* MYXFS_REFCACHE_SIZE = 1 */
	/* MYXFS_REFCACHE_PURGE = 2 */
	/* MYXFS_RESTRICT_CHOWN = 3 */
	MYXFS_SGID_INHERIT = 4,
	MYXFS_SYMLINK_MODE = 5,
	MYXFS_PANIC_MASK = 6,
	MYXFS_ERRLEVEL = 7,
	MYXFS_SYNCD_TIMER = 8,
	/* MYXFS_PROBE_DMAPI = 9 */
	/* MYXFS_PROBE_IOOPS = 10 */
	/* MYXFS_PROBE_QUOTA = 11 */
	MYXFS_STATS_CLEAR = 12,
	MYXFS_INHERIT_SYNC = 13,
	MYXFS_INHERIT_NODUMP = 14,
	MYXFS_INHERIT_NOATIME = 15,
	MYXFS_BUF_TIMER = 16,
	MYXFS_BUF_AGE = 17,
	/* MYXFS_IO_BYPASS = 18 */
	MYXFS_INHERIT_NOSYM = 19,
	MYXFS_ROTORSTEP = 20,
	MYXFS_INHERIT_NODFRG = 21,
	MYXFS_FILESTREAM_TIMER = 22,
};

extern myxfs_param_t	myxfs_params;

struct myxfs_globals {
#ifdef DEBUG
	int	pwork_threads;		/* parallel workqueue threads */
	bool	larp;			/* log attribute replay */
#endif
	int	bload_leaf_slack;	/* btree bulk load leaf slack */
	int	bload_node_slack;	/* btree bulk load node slack */
	int	log_recovery_delay;	/* log recovery delay (secs) */
	int	mount_delay;		/* mount setup delay (secs) */
	bool	bug_on_assert;		/* BUG() the kernel on assert failure */
	bool	always_cow;		/* use COW fork for all overwrites */
};
extern struct myxfs_globals	myxfs_globals;

#ifdef CONFIG_SYSCTL
extern int myxfs_sysctl_register(void);
extern void myxfs_sysctl_unregister(void);
#else
# define myxfs_sysctl_register()		(0)
# define myxfs_sysctl_unregister()	do { } while (0)
#endif /* CONFIG_SYSCTL */

#endif /* __MYXFS_SYSCTL_H__ */
