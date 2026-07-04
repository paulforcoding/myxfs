// SPDX-License-Identifier: GPL-2.0
/*
 * Copyright (c) 2014 Red Hat, Inc.
 * All Rights Reserved.
 */

#include "xfs.h"
#include "xfs_shared.h"
#include "xfs_format.h"
#include "xfs_log_format.h"
#include "xfs_trans_resv.h"
#include "xfs_sysfs.h"
#include "xfs_log.h"
#include "xfs_log_priv.h"
#include "xfs_mount.h"

struct myxfs_sysfs_attr {
	struct attribute attr;
	ssize_t (*show)(struct kobject *kobject, char *buf);
	ssize_t (*store)(struct kobject *kobject, const char *buf,
			 size_t count);
};

static inline struct myxfs_sysfs_attr *
to_attr(struct attribute *attr)
{
	return container_of(attr, struct myxfs_sysfs_attr, attr);
}

#define MYXFS_SYSFS_ATTR_RW(name) \
	static struct myxfs_sysfs_attr myxfs_sysfs_attr_##name = __ATTR_RW(name)
#define MYXFS_SYSFS_ATTR_RO(name) \
	static struct myxfs_sysfs_attr myxfs_sysfs_attr_##name = __ATTR_RO(name)
#define MYXFS_SYSFS_ATTR_WO(name) \
	static struct myxfs_sysfs_attr myxfs_sysfs_attr_##name = __ATTR_WO(name)

#define ATTR_LIST(name) &myxfs_sysfs_attr_##name.attr

STATIC ssize_t
myxfs_sysfs_object_show(
	struct kobject		*kobject,
	struct attribute	*attr,
	char			*buf)
{
	struct myxfs_sysfs_attr *myxfs_attr = to_attr(attr);

	return myxfs_attr->show ? myxfs_attr->show(kobject, buf) : 0;
}

STATIC ssize_t
myxfs_sysfs_object_store(
	struct kobject		*kobject,
	struct attribute	*attr,
	const char		*buf,
	size_t			count)
{
	struct myxfs_sysfs_attr *myxfs_attr = to_attr(attr);

	return myxfs_attr->store ? myxfs_attr->store(kobject, buf, count) : 0;
}

static const struct sysfs_ops myxfs_sysfs_ops = {
	.show = myxfs_sysfs_object_show,
	.store = myxfs_sysfs_object_store,
};

static struct attribute *myxfs_mp_attrs[] = {
	NULL,
};
ATTRIBUTE_GROUPS(myxfs_mp);

const struct kobj_type myxfs_mp_ktype = {
	.release = myxfs_sysfs_release,
	.sysfs_ops = &myxfs_sysfs_ops,
	.default_groups = myxfs_mp_groups,
};

#ifdef DEBUG
/* debug */

STATIC ssize_t
bug_on_assert_store(
	struct kobject		*kobject,
	const char		*buf,
	size_t			count)
{
	int			ret;
	int			val;

	ret = kstrtoint(buf, 0, &val);
	if (ret)
		return ret;

	if (val == 1)
		myxfs_globals.bug_on_assert = true;
	else if (val == 0)
		myxfs_globals.bug_on_assert = false;
	else
		return -EINVAL;

	return count;
}

STATIC ssize_t
bug_on_assert_show(
	struct kobject		*kobject,
	char			*buf)
{
	return sysfs_emit(buf, "%d\n", myxfs_globals.bug_on_assert);
}
MYXFS_SYSFS_ATTR_RW(bug_on_assert);

STATIC ssize_t
log_recovery_delay_store(
	struct kobject	*kobject,
	const char	*buf,
	size_t		count)
{
	int		ret;
	int		val;

	ret = kstrtoint(buf, 0, &val);
	if (ret)
		return ret;

	if (val < 0 || val > 60)
		return -EINVAL;

	myxfs_globals.log_recovery_delay = val;

	return count;
}

STATIC ssize_t
log_recovery_delay_show(
	struct kobject	*kobject,
	char		*buf)
{
	return sysfs_emit(buf, "%d\n", myxfs_globals.log_recovery_delay);
}
MYXFS_SYSFS_ATTR_RW(log_recovery_delay);

STATIC ssize_t
mount_delay_store(
	struct kobject	*kobject,
	const char	*buf,
	size_t		count)
{
	int		ret;
	int		val;

	ret = kstrtoint(buf, 0, &val);
	if (ret)
		return ret;

	if (val < 0 || val > 60)
		return -EINVAL;

	myxfs_globals.mount_delay = val;

	return count;
}

STATIC ssize_t
mount_delay_show(
	struct kobject	*kobject,
	char		*buf)
{
	return sysfs_emit(buf, "%d\n", myxfs_globals.mount_delay);
}
MYXFS_SYSFS_ATTR_RW(mount_delay);

static ssize_t
always_cow_store(
	struct kobject	*kobject,
	const char	*buf,
	size_t		count)
{
	ssize_t		ret;

	ret = kstrtobool(buf, &myxfs_globals.always_cow);
	if (ret < 0)
		return ret;
	return count;
}

static ssize_t
always_cow_show(
	struct kobject	*kobject,
	char		*buf)
{
	return sysfs_emit(buf, "%d\n", myxfs_globals.always_cow);
}
MYXFS_SYSFS_ATTR_RW(always_cow);

/*
 * Override how many threads the parallel work queue is allowed to create.
 * This has to be a debug-only global (instead of an errortag) because one of
 * the main users of parallel workqueues is mount time quotacheck.
 */
STATIC ssize_t
pwork_threads_store(
	struct kobject	*kobject,
	const char	*buf,
	size_t		count)
{
	int		ret;
	int		val;

	ret = kstrtoint(buf, 0, &val);
	if (ret)
		return ret;

	if (val < -1 || val > num_possible_cpus())
		return -EINVAL;

	myxfs_globals.pwork_threads = val;

	return count;
}

STATIC ssize_t
pwork_threads_show(
	struct kobject	*kobject,
	char		*buf)
{
	return sysfs_emit(buf, "%d\n", myxfs_globals.pwork_threads);
}
MYXFS_SYSFS_ATTR_RW(pwork_threads);

/*
 * The "LARP" (Logged extended Attribute Recovery Persistence) debugging knob
 * sets the MYXFS_DA_OP_LOGGED flag on all myxfs_attr_set operations performed on
 * V5 filesystems.  As a result, the intermediate progress of all setxattr and
 * removexattr operations are tracked via the log and can be restarted during
 * recovery.  This is useful for testing xattr recovery prior to merging of the
 * parent pointer feature which requires it to maintain consistency, and may be
 * enabled for userspace xattrs in the future.
 */
static ssize_t
larp_store(
	struct kobject	*kobject,
	const char	*buf,
	size_t		count)
{
	ssize_t		ret;

	ret = kstrtobool(buf, &myxfs_globals.larp);
	if (ret < 0)
		return ret;
	return count;
}

STATIC ssize_t
larp_show(
	struct kobject	*kobject,
	char		*buf)
{
	return snprintf(buf, PAGE_SIZE, "%d\n", myxfs_globals.larp);
}
MYXFS_SYSFS_ATTR_RW(larp);

STATIC ssize_t
bload_leaf_slack_store(
	struct kobject	*kobject,
	const char	*buf,
	size_t		count)
{
	int		ret;
	int		val;

	ret = kstrtoint(buf, 0, &val);
	if (ret)
		return ret;

	myxfs_globals.bload_leaf_slack = val;
	return count;
}

STATIC ssize_t
bload_leaf_slack_show(
	struct kobject	*kobject,
	char		*buf)
{
	return snprintf(buf, PAGE_SIZE, "%d\n", myxfs_globals.bload_leaf_slack);
}
MYXFS_SYSFS_ATTR_RW(bload_leaf_slack);

STATIC ssize_t
bload_node_slack_store(
	struct kobject	*kobject,
	const char	*buf,
	size_t		count)
{
	int		ret;
	int		val;

	ret = kstrtoint(buf, 0, &val);
	if (ret)
		return ret;

	myxfs_globals.bload_node_slack = val;
	return count;
}

STATIC ssize_t
bload_node_slack_show(
	struct kobject	*kobject,
	char		*buf)
{
	return snprintf(buf, PAGE_SIZE, "%d\n", myxfs_globals.bload_node_slack);
}
MYXFS_SYSFS_ATTR_RW(bload_node_slack);

static struct attribute *myxfs_dbg_attrs[] = {
	ATTR_LIST(bug_on_assert),
	ATTR_LIST(log_recovery_delay),
	ATTR_LIST(mount_delay),
	ATTR_LIST(always_cow),
	ATTR_LIST(pwork_threads),
	ATTR_LIST(larp),
	ATTR_LIST(bload_leaf_slack),
	ATTR_LIST(bload_node_slack),
	NULL,
};
ATTRIBUTE_GROUPS(myxfs_dbg);

const struct kobj_type myxfs_dbg_ktype = {
	.release = myxfs_sysfs_release,
	.sysfs_ops = &myxfs_sysfs_ops,
	.default_groups = myxfs_dbg_groups,
};

#endif /* DEBUG */

/* stats */

static inline struct xstats *
to_xstats(struct kobject *kobject)
{
	struct myxfs_kobj *kobj = to_kobj(kobject);

	return container_of(kobj, struct xstats, xs_kobj);
}

STATIC ssize_t
stats_show(
	struct kobject	*kobject,
	char		*buf)
{
	struct xstats	*stats = to_xstats(kobject);

	return myxfs_stats_format(stats->xs_stats, buf);
}
MYXFS_SYSFS_ATTR_RO(stats);

STATIC ssize_t
stats_clear_store(
	struct kobject	*kobject,
	const char	*buf,
	size_t		count)
{
	int		ret;
	int		val;
	struct xstats	*stats = to_xstats(kobject);

	ret = kstrtoint(buf, 0, &val);
	if (ret)
		return ret;

	if (val != 1)
		return -EINVAL;

	myxfs_stats_clearall(stats->xs_stats);
	return count;
}
MYXFS_SYSFS_ATTR_WO(stats_clear);

static struct attribute *myxfs_stats_attrs[] = {
	ATTR_LIST(stats),
	ATTR_LIST(stats_clear),
	NULL,
};
ATTRIBUTE_GROUPS(myxfs_stats);

const struct kobj_type myxfs_stats_ktype = {
	.release = myxfs_sysfs_release,
	.sysfs_ops = &myxfs_sysfs_ops,
	.default_groups = myxfs_stats_groups,
};

/* xlog */

static inline struct xlog *
to_xlog(struct kobject *kobject)
{
	struct myxfs_kobj *kobj = to_kobj(kobject);

	return container_of(kobj, struct xlog, l_kobj);
}

STATIC ssize_t
log_head_lsn_show(
	struct kobject	*kobject,
	char		*buf)
{
	int cycle;
	int block;
	struct xlog *log = to_xlog(kobject);

	spin_lock(&log->l_icloglock);
	cycle = log->l_curr_cycle;
	block = log->l_curr_block;
	spin_unlock(&log->l_icloglock);

	return sysfs_emit(buf, "%d:%d\n", cycle, block);
}
MYXFS_SYSFS_ATTR_RO(log_head_lsn);

STATIC ssize_t
log_tail_lsn_show(
	struct kobject	*kobject,
	char		*buf)
{
	int cycle;
	int block;
	struct xlog *log = to_xlog(kobject);

	xlog_crack_atomic_lsn(&log->l_tail_lsn, &cycle, &block);
	return sysfs_emit(buf, "%d:%d\n", cycle, block);
}
MYXFS_SYSFS_ATTR_RO(log_tail_lsn);

STATIC ssize_t
reserve_grant_head_bytes_show(
	struct kobject	*kobject,
	char		*buf)
{
	return sysfs_emit(buf, "%lld\n",
			atomic64_read(&to_xlog(kobject)->l_reserve_head.grant));
}
MYXFS_SYSFS_ATTR_RO(reserve_grant_head_bytes);

STATIC ssize_t
write_grant_head_bytes_show(
	struct kobject	*kobject,
	char		*buf)
{
	return sysfs_emit(buf, "%lld\n",
			atomic64_read(&to_xlog(kobject)->l_write_head.grant));
}
MYXFS_SYSFS_ATTR_RO(write_grant_head_bytes);

static struct attribute *myxfs_log_attrs[] = {
	ATTR_LIST(log_head_lsn),
	ATTR_LIST(log_tail_lsn),
	ATTR_LIST(reserve_grant_head_bytes),
	ATTR_LIST(write_grant_head_bytes),
	NULL,
};
ATTRIBUTE_GROUPS(myxfs_log);

const struct kobj_type myxfs_log_ktype = {
	.release = myxfs_sysfs_release,
	.sysfs_ops = &myxfs_sysfs_ops,
	.default_groups = myxfs_log_groups,
};

/*
 * Metadata IO error configuration
 *
 * The sysfs structure here is:
 *	...myxfs/<dev>/error/<class>/<errno>/<error_attrs>
 *
 * where <class> allows us to discriminate between data IO and metadata IO,
 * and any other future type of IO (e.g. special inode or directory error
 * handling) we care to support.
 */
static inline struct myxfs_error_cfg *
to_error_cfg(struct kobject *kobject)
{
	struct myxfs_kobj *kobj = to_kobj(kobject);
	return container_of(kobj, struct myxfs_error_cfg, kobj);
}

static inline struct myxfs_mount *
err_to_mp(struct kobject *kobject)
{
	struct myxfs_kobj *kobj = to_kobj(kobject);
	return container_of(kobj, struct myxfs_mount, m_error_kobj);
}

static ssize_t
max_retries_show(
	struct kobject	*kobject,
	char		*buf)
{
	int		retries;
	struct myxfs_error_cfg *cfg = to_error_cfg(kobject);

	if (cfg->max_retries == MYXFS_ERR_RETRY_FOREVER)
		retries = -1;
	else
		retries = cfg->max_retries;

	return sysfs_emit(buf, "%d\n", retries);
}

static ssize_t
max_retries_store(
	struct kobject	*kobject,
	const char	*buf,
	size_t		count)
{
	struct myxfs_error_cfg *cfg = to_error_cfg(kobject);
	int		ret;
	int		val;

	ret = kstrtoint(buf, 0, &val);
	if (ret)
		return ret;

	if (val < -1)
		return -EINVAL;

	if (val == -1)
		cfg->max_retries = MYXFS_ERR_RETRY_FOREVER;
	else
		cfg->max_retries = val;
	return count;
}
MYXFS_SYSFS_ATTR_RW(max_retries);

static ssize_t
retry_timeout_seconds_show(
	struct kobject	*kobject,
	char		*buf)
{
	int		timeout;
	struct myxfs_error_cfg *cfg = to_error_cfg(kobject);

	if (cfg->retry_timeout == MYXFS_ERR_RETRY_FOREVER)
		timeout = -1;
	else
		timeout = jiffies_to_msecs(cfg->retry_timeout) / MSEC_PER_SEC;

	return sysfs_emit(buf, "%d\n", timeout);
}

static ssize_t
retry_timeout_seconds_store(
	struct kobject	*kobject,
	const char	*buf,
	size_t		count)
{
	struct myxfs_error_cfg *cfg = to_error_cfg(kobject);
	int		ret;
	int		val;

	ret = kstrtoint(buf, 0, &val);
	if (ret)
		return ret;

	/* 1 day timeout maximum, -1 means infinite */
	if (val < -1 || val > 86400)
		return -EINVAL;

	if (val == -1)
		cfg->retry_timeout = MYXFS_ERR_RETRY_FOREVER;
	else {
		cfg->retry_timeout = msecs_to_jiffies(val * MSEC_PER_SEC);
		ASSERT(msecs_to_jiffies(val * MSEC_PER_SEC) < LONG_MAX);
	}
	return count;
}
MYXFS_SYSFS_ATTR_RW(retry_timeout_seconds);

static ssize_t
fail_at_unmount_show(
	struct kobject	*kobject,
	char		*buf)
{
	struct myxfs_mount	*mp = err_to_mp(kobject);

	return sysfs_emit(buf, "%d\n", mp->m_fail_unmount);
}

static ssize_t
fail_at_unmount_store(
	struct kobject	*kobject,
	const char	*buf,
	size_t		count)
{
	struct myxfs_mount	*mp = err_to_mp(kobject);
	int		ret;
	int		val;

	ret = kstrtoint(buf, 0, &val);
	if (ret)
		return ret;

	if (val < 0 || val > 1)
		return -EINVAL;

	mp->m_fail_unmount = val;
	return count;
}
MYXFS_SYSFS_ATTR_RW(fail_at_unmount);

static struct attribute *myxfs_error_attrs[] = {
	ATTR_LIST(max_retries),
	ATTR_LIST(retry_timeout_seconds),
	NULL,
};
ATTRIBUTE_GROUPS(myxfs_error);

static const struct kobj_type myxfs_error_cfg_ktype = {
	.release = myxfs_sysfs_release,
	.sysfs_ops = &myxfs_sysfs_ops,
	.default_groups = myxfs_error_groups,
};

static const struct kobj_type myxfs_error_ktype = {
	.release = myxfs_sysfs_release,
	.sysfs_ops = &myxfs_sysfs_ops,
};

/*
 * Error initialization tables. These need to be ordered in the same
 * order as the enums used to index the array. All class init tables need to
 * define a "default" behaviour as the first entry, all other entries can be
 * empty.
 */
struct myxfs_error_init {
	char		*name;
	int		max_retries;
	int		retry_timeout;	/* in seconds */
};

static const struct myxfs_error_init myxfs_error_meta_init[MYXFS_ERR_ERRNO_MAX] = {
	{ .name = "default",
	  .max_retries = MYXFS_ERR_RETRY_FOREVER,
	  .retry_timeout = MYXFS_ERR_RETRY_FOREVER,
	},
	{ .name = "EIO",
	  .max_retries = MYXFS_ERR_RETRY_FOREVER,
	  .retry_timeout = MYXFS_ERR_RETRY_FOREVER,
	},
	{ .name = "ENOSPC",
	  .max_retries = MYXFS_ERR_RETRY_FOREVER,
	  .retry_timeout = MYXFS_ERR_RETRY_FOREVER,
	},
	{ .name = "ENODEV",
	  .max_retries = 0,	/* We can't recover from devices disappearing */
	  .retry_timeout = 0,
	},
};

static int
myxfs_error_sysfs_init_class(
	struct myxfs_mount	*mp,
	int			class,
	const char		*parent_name,
	struct myxfs_kobj		*parent_kobj,
	const struct myxfs_error_init init[])
{
	struct myxfs_error_cfg	*cfg;
	int			error;
	int			i;

	ASSERT(class < MYXFS_ERR_CLASS_MAX);

	error = myxfs_sysfs_init(parent_kobj, &myxfs_error_ktype,
				&mp->m_error_kobj, parent_name);
	if (error)
		return error;

	for (i = 0; i < MYXFS_ERR_ERRNO_MAX; i++) {
		cfg = &mp->m_error_cfg[class][i];
		error = myxfs_sysfs_init(&cfg->kobj, &myxfs_error_cfg_ktype,
					parent_kobj, init[i].name);
		if (error)
			goto out_error;

		cfg->max_retries = init[i].max_retries;
		if (init[i].retry_timeout == MYXFS_ERR_RETRY_FOREVER)
			cfg->retry_timeout = MYXFS_ERR_RETRY_FOREVER;
		else
			cfg->retry_timeout = msecs_to_jiffies(
					init[i].retry_timeout * MSEC_PER_SEC);
	}
	return 0;

out_error:
	/* unwind the entries that succeeded */
	for (i--; i >= 0; i--) {
		cfg = &mp->m_error_cfg[class][i];
		myxfs_sysfs_del(&cfg->kobj);
	}
	myxfs_sysfs_del(parent_kobj);
	return error;
}

int
myxfs_error_sysfs_init(
	struct myxfs_mount	*mp)
{
	int			error;

	/* .../myxfs/<dev>/error/ */
	error = myxfs_sysfs_init(&mp->m_error_kobj, &myxfs_error_ktype,
				&mp->m_kobj, "error");
	if (error)
		return error;

	error = sysfs_create_file(&mp->m_error_kobj.kobject,
				  ATTR_LIST(fail_at_unmount));

	if (error)
		goto out_error;

	/* .../myxfs/<dev>/error/metadata/ */
	error = myxfs_error_sysfs_init_class(mp, MYXFS_ERR_METADATA,
				"metadata", &mp->m_error_meta_kobj,
				myxfs_error_meta_init);
	if (error)
		goto out_error;

	return 0;

out_error:
	myxfs_sysfs_del(&mp->m_error_kobj);
	return error;
}

void
myxfs_error_sysfs_del(
	struct myxfs_mount	*mp)
{
	struct myxfs_error_cfg	*cfg;
	int			i, j;

	for (i = 0; i < MYXFS_ERR_CLASS_MAX; i++) {
		for (j = 0; j < MYXFS_ERR_ERRNO_MAX; j++) {
			cfg = &mp->m_error_cfg[i][j];

			myxfs_sysfs_del(&cfg->kobj);
		}
	}
	myxfs_sysfs_del(&mp->m_error_meta_kobj);
	myxfs_sysfs_del(&mp->m_error_kobj);
}

struct myxfs_error_cfg *
myxfs_error_get_cfg(
	struct myxfs_mount	*mp,
	int			error_class,
	int			error)
{
	struct myxfs_error_cfg	*cfg;

	if (error < 0)
		error = -error;

	switch (error) {
	case EIO:
		cfg = &mp->m_error_cfg[error_class][MYXFS_ERR_EIO];
		break;
	case ENOSPC:
		cfg = &mp->m_error_cfg[error_class][MYXFS_ERR_ENOSPC];
		break;
	case ENODEV:
		cfg = &mp->m_error_cfg[error_class][MYXFS_ERR_ENODEV];
		break;
	default:
		cfg = &mp->m_error_cfg[error_class][MYXFS_ERR_DEFAULT];
		break;
	}

	return cfg;
}
