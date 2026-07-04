// SPDX-License-Identifier: GPL-2.0
/*
 * Copyright (c) 2000-2003,2005 Silicon Graphics, Inc.
 * All Rights Reserved.
 */
#include "xfs.h"

struct xstats myxfsstats;

static int counter_val(struct myxfsstats __percpu *stats, int idx)
{
	int val = 0, cpu;

	for_each_possible_cpu(cpu)
		val += *(((__u32 *)per_cpu_ptr(stats, cpu) + idx));
	return val;
}

int myxfs_stats_format(struct myxfsstats __percpu *stats, char *buf)
{
	int		i, j;
	int		len = 0;
	uint64_t	xs_xstrat_bytes = 0;
	uint64_t	xs_write_bytes = 0;
	uint64_t	xs_read_bytes = 0;
	uint64_t	defer_relog = 0;

	static const struct xstats_entry {
		char	*desc;
		int	endpoint;
	} xstats[] = {
		{ "extent_alloc",	myxfsstats_offset(xs_abt_lookup)	},
		{ "abt",		myxfsstats_offset(xs_blk_mapr)	},
		{ "blk_map",		myxfsstats_offset(xs_bmbt_lookup)	},
		{ "bmbt",		myxfsstats_offset(xs_dir_lookup)	},
		{ "dir",		myxfsstats_offset(xs_trans_sync)	},
		{ "trans",		myxfsstats_offset(xs_ig_attempts)	},
		{ "ig",			myxfsstats_offset(xs_log_writes)	},
		{ "log",		myxfsstats_offset(xs_try_logspace)},
		{ "push_ail",		myxfsstats_offset(xs_xstrat_quick)},
		{ "xstrat",		myxfsstats_offset(xs_write_calls)	},
		{ "rw",			myxfsstats_offset(xs_attr_get)	},
		{ "attr",		myxfsstats_offset(xs_iflush_count)},
		{ "icluster",		myxfsstats_offset(vn_active)	},
		{ "vnodes",		myxfsstats_offset(xb_get)		},
		{ "buf",		myxfsstats_offset(xs_abtb_2)	},
		{ "abtb2",		myxfsstats_offset(xs_abtc_2)	},
		{ "abtc2",		myxfsstats_offset(xs_bmbt_2)	},
		{ "bmbt2",		myxfsstats_offset(xs_ibt_2)	},
		{ "ibt2",		myxfsstats_offset(xs_fibt_2)	},
		{ "fibt2",		myxfsstats_offset(xs_rmap_2)	},
		{ "rmapbt",		myxfsstats_offset(xs_refcbt_2)	},
		{ "refcntbt",		myxfsstats_offset(xs_rmap_mem_2)	},
		{ "rmapbt_mem",		myxfsstats_offset(xs_rcbag_2)	},
		{ "rcbagbt",		myxfsstats_offset(xs_qm_dqreclaims)},
		/* we print both series of quota information together */
		{ "qm",			myxfsstats_offset(xs_xstrat_bytes)},
	};

	/* Loop over all stats groups */

	for (i = j = 0; i < ARRAY_SIZE(xstats); i++) {
		len += scnprintf(buf + len, PATH_MAX - len, "%s",
				xstats[i].desc);
		/* inner loop does each group */
		for (; j < xstats[i].endpoint; j++)
			len += scnprintf(buf + len, PATH_MAX - len, " %u",
					counter_val(stats, j));
		len += scnprintf(buf + len, PATH_MAX - len, "\n");
	}
	/* extra precision counters */
	for_each_possible_cpu(i) {
		xs_xstrat_bytes += per_cpu_ptr(stats, i)->s.xs_xstrat_bytes;
		xs_write_bytes += per_cpu_ptr(stats, i)->s.xs_write_bytes;
		xs_read_bytes += per_cpu_ptr(stats, i)->s.xs_read_bytes;
		defer_relog += per_cpu_ptr(stats, i)->s.defer_relog;
	}

	len += scnprintf(buf + len, PATH_MAX-len, "xpc %llu %llu %llu\n",
			xs_xstrat_bytes, xs_write_bytes, xs_read_bytes);
	len += scnprintf(buf + len, PATH_MAX-len, "defer_relog %llu\n",
			defer_relog);
	len += scnprintf(buf + len, PATH_MAX-len, "debug %u\n",
#if defined(DEBUG)
		1);
#else
		0);
#endif

	return len;
}

void myxfs_stats_clearall(struct myxfsstats __percpu *stats)
{
	int		c;
	uint32_t	vn_active;

	myxfs_notice(NULL, "Clearing myxfsstats");
	for_each_possible_cpu(c) {
		preempt_disable();
		/* save vn_active, it's a universal truth! */
		vn_active = per_cpu_ptr(stats, c)->s.vn_active;
		memset(per_cpu_ptr(stats, c), 0, sizeof(*stats));
		per_cpu_ptr(stats, c)->s.vn_active = vn_active;
		preempt_enable();
	}
}

#ifdef CONFIG_PROC_FS
/* legacy quota interfaces */
#ifdef CONFIG_XFS_QUOTA

#define MYXFSSTAT_START_XQMSTAT myxfsstats_offset(xs_qm_dqreclaims)
#define MYXFSSTAT_END_XQMSTAT myxfsstats_offset(xs_qm_dquot)

static int xqm_proc_show(struct seq_file *m, void *v)
{
	/* maximum; incore; ratio free to inuse; freelist; rtquota */
	seq_printf(m, "%d\t%d\t%d\t%u\t%s\n",
		   0, counter_val(myxfsstats.xs_stats, MYXFSSTAT_END_XQMSTAT),
		   0, counter_val(myxfsstats.xs_stats, MYXFSSTAT_END_XQMSTAT + 1),
		   IS_ENABLED(CONFIG_XFS_RT) ? "rtquota" : "quota");
	return 0;
}

/* legacy quota stats interface no 2 */
static int xqmstat_proc_show(struct seq_file *m, void *v)
{
	int j;

	seq_puts(m, "qm");
	for (j = MYXFSSTAT_START_XQMSTAT; j < MYXFSSTAT_END_XQMSTAT; j++)
		seq_printf(m, " %u", counter_val(myxfsstats.xs_stats, j));
	seq_putc(m, '\n');
	return 0;
}
#endif /* CONFIG_XFS_QUOTA */

int
myxfs_init_procfs(void)
{
	if (!proc_mkdir("fs/myxfs", NULL))
		return -ENOMEM;

	if (!proc_symlink("fs/myxfs/stat", NULL,
			  "/sys/fs/myxfs/stats/stats"))
		goto out;

#ifdef CONFIG_XFS_QUOTA
	if (!proc_create_single("fs/myxfs/xqmstat", 0, NULL, xqmstat_proc_show))
		goto out;
	if (!proc_create_single("fs/myxfs/xqm", 0, NULL, xqm_proc_show))
		goto out;
#endif
	return 0;

out:
	remove_proc_subtree("fs/myxfs", NULL);
	return -ENOMEM;
}

void
myxfs_cleanup_procfs(void)
{
	remove_proc_subtree("fs/myxfs", NULL);
}
#endif /* CONFIG_PROC_FS */
