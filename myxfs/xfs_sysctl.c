// SPDX-License-Identifier: GPL-2.0
/*
 * Copyright (c) 2001-2005 Silicon Graphics, Inc.
 * All Rights Reserved.
 */
#include "xfs.h"
#include "xfs_error.h"

static struct ctl_table_header *myxfs_table_header;

#ifdef CONFIG_PROC_FS
STATIC int
myxfs_stats_clear_proc_handler(
	struct ctl_table	*ctl,
	int			write,
	void			*buffer,
	size_t			*lenp,
	loff_t			*ppos)
{
	int		ret, *valp = ctl->data;

	ret = proc_dointvec_minmax(ctl, write, buffer, lenp, ppos);

	if (!ret && write && *valp) {
		myxfs_stats_clearall(myxfsstats.xs_stats);
		myxfs_stats_clear = 0;
	}

	return ret;
}

STATIC int
myxfs_panic_mask_proc_handler(
	struct ctl_table	*ctl,
	int			write,
	void			*buffer,
	size_t			*lenp,
	loff_t			*ppos)
{
	int		ret, *valp = ctl->data;

	ret = proc_dointvec_minmax(ctl, write, buffer, lenp, ppos);
	if (!ret && write) {
		myxfs_panic_mask = *valp;
#ifdef DEBUG
		myxfs_panic_mask |= (MYXFS_PTAG_SHUTDOWN_CORRUPT | MYXFS_PTAG_LOGRES);
#endif
	}
	return ret;
}
#endif /* CONFIG_PROC_FS */

STATIC int
myxfs_deprecated_dointvec_minmax(
	struct ctl_table	*ctl,
	int			write,
	void			*buffer,
	size_t			*lenp,
	loff_t			*ppos)
{
	if (write) {
		printk_ratelimited(KERN_WARNING
				"MYXFS: %s sysctl option is deprecated.\n",
				ctl->procname);
	}
	return proc_dointvec_minmax(ctl, write, buffer, lenp, ppos);
}

static struct ctl_table myxfs_table[] = {
	{
		.procname	= "irix_sgid_inherit",
		.data		= &myxfs_params.sgid_inherit.val,
		.maxlen		= sizeof(int),
		.mode		= 0644,
		.proc_handler	= myxfs_deprecated_dointvec_minmax,
		.extra1		= &myxfs_params.sgid_inherit.min,
		.extra2		= &myxfs_params.sgid_inherit.max
	},
	{
		.procname	= "irix_symlink_mode",
		.data		= &myxfs_params.symlink_mode.val,
		.maxlen		= sizeof(int),
		.mode		= 0644,
		.proc_handler	= myxfs_deprecated_dointvec_minmax,
		.extra1		= &myxfs_params.symlink_mode.min,
		.extra2		= &myxfs_params.symlink_mode.max
	},
	{
		.procname	= "panic_mask",
		.data		= &myxfs_params.panic_mask.val,
		.maxlen		= sizeof(int),
		.mode		= 0644,
		.proc_handler	= myxfs_panic_mask_proc_handler,
		.extra1		= &myxfs_params.panic_mask.min,
		.extra2		= &myxfs_params.panic_mask.max
	},

	{
		.procname	= "error_level",
		.data		= &myxfs_params.error_level.val,
		.maxlen		= sizeof(int),
		.mode		= 0644,
		.proc_handler	= proc_dointvec_minmax,
		.extra1		= &myxfs_params.error_level.min,
		.extra2		= &myxfs_params.error_level.max
	},
	{
		.procname	= "myxfssyncd_centisecs",
		.data		= &myxfs_params.syncd_timer.val,
		.maxlen		= sizeof(int),
		.mode		= 0644,
		.proc_handler	= proc_dointvec_minmax,
		.extra1		= &myxfs_params.syncd_timer.min,
		.extra2		= &myxfs_params.syncd_timer.max
	},
	{
		.procname	= "inherit_sync",
		.data		= &myxfs_params.inherit_sync.val,
		.maxlen		= sizeof(int),
		.mode		= 0644,
		.proc_handler	= proc_dointvec_minmax,
		.extra1		= &myxfs_params.inherit_sync.min,
		.extra2		= &myxfs_params.inherit_sync.max
	},
	{
		.procname	= "inherit_nodump",
		.data		= &myxfs_params.inherit_nodump.val,
		.maxlen		= sizeof(int),
		.mode		= 0644,
		.proc_handler	= proc_dointvec_minmax,
		.extra1		= &myxfs_params.inherit_nodump.min,
		.extra2		= &myxfs_params.inherit_nodump.max
	},
	{
		.procname	= "inherit_noatime",
		.data		= &myxfs_params.inherit_noatim.val,
		.maxlen		= sizeof(int),
		.mode		= 0644,
		.proc_handler	= proc_dointvec_minmax,
		.extra1		= &myxfs_params.inherit_noatim.min,
		.extra2		= &myxfs_params.inherit_noatim.max
	},
	{
		.procname	= "inherit_nosymlinks",
		.data		= &myxfs_params.inherit_nosym.val,
		.maxlen		= sizeof(int),
		.mode		= 0644,
		.proc_handler	= proc_dointvec_minmax,
		.extra1		= &myxfs_params.inherit_nosym.min,
		.extra2		= &myxfs_params.inherit_nosym.max
	},
	{
		.procname	= "rotorstep",
		.data		= &myxfs_params.rotorstep.val,
		.maxlen		= sizeof(int),
		.mode		= 0644,
		.proc_handler	= proc_dointvec_minmax,
		.extra1		= &myxfs_params.rotorstep.min,
		.extra2		= &myxfs_params.rotorstep.max
	},
	{
		.procname	= "inherit_nodefrag",
		.data		= &myxfs_params.inherit_nodfrg.val,
		.maxlen		= sizeof(int),
		.mode		= 0644,
		.proc_handler	= proc_dointvec_minmax,
		.extra1		= &myxfs_params.inherit_nodfrg.min,
		.extra2		= &myxfs_params.inherit_nodfrg.max
	},
	{
		.procname	= "filestream_centisecs",
		.data		= &myxfs_params.fstrm_timer.val,
		.maxlen		= sizeof(int),
		.mode		= 0644,
		.proc_handler	= proc_dointvec_minmax,
		.extra1		= &myxfs_params.fstrm_timer.min,
		.extra2		= &myxfs_params.fstrm_timer.max,
	},
	{
		.procname	= "speculative_prealloc_lifetime",
		.data		= &myxfs_params.blockgc_timer.val,
		.maxlen		= sizeof(int),
		.mode		= 0644,
		.proc_handler	= proc_dointvec_minmax,
		.extra1		= &myxfs_params.blockgc_timer.min,
		.extra2		= &myxfs_params.blockgc_timer.max,
	},
	{
		.procname	= "speculative_cow_prealloc_lifetime",
		.data		= &myxfs_params.blockgc_timer.val,
		.maxlen		= sizeof(int),
		.mode		= 0644,
		.proc_handler	= myxfs_deprecated_dointvec_minmax,
		.extra1		= &myxfs_params.blockgc_timer.min,
		.extra2		= &myxfs_params.blockgc_timer.max,
	},
	/* please keep this the last entry */
#ifdef CONFIG_PROC_FS
	{
		.procname	= "stats_clear",
		.data		= &myxfs_params.stats_clear.val,
		.maxlen		= sizeof(int),
		.mode		= 0644,
		.proc_handler	= myxfs_stats_clear_proc_handler,
		.extra1		= &myxfs_params.stats_clear.min,
		.extra2		= &myxfs_params.stats_clear.max
	},
#endif /* CONFIG_PROC_FS */

	{}
};

int
myxfs_sysctl_register(void)
{
	myxfs_table_header = register_sysctl("fs/myxfs", myxfs_table);
	if (!myxfs_table_header)
		return -ENOMEM;
	return 0;
}

void
myxfs_sysctl_unregister(void)
{
	unregister_sysctl_table(myxfs_table_header);
}
