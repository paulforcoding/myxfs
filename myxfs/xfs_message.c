// SPDX-License-Identifier: GPL-2.0
/*
 * Copyright (c) 2011 Red Hat, Inc.  All Rights Reserved.
 */

#include "xfs.h"
#include "xfs_fs.h"
#include "xfs_error.h"
#include "xfs_shared.h"
#include "xfs_format.h"
#include "xfs_trans_resv.h"
#include "xfs_mount.h"

/*
 * MYXFS logging functions
 */
static void
__myxfs_printk(
	const char		*level,
	const struct myxfs_mount	*mp,
	struct va_format	*vaf)
{
	if (mp && mp->m_super) {
		printk("%sMYXFS (%s): %pV\n", level, mp->m_super->s_id, vaf);
		return;
	}
	printk("%sMYXFS: %pV\n", level, vaf);
}

void
myxfs_printk_level(
	const char *kern_level,
	const struct myxfs_mount *mp,
	const char *fmt, ...)
{
	struct va_format	vaf;
	va_list			args;
	int			level;

	va_start(args, fmt);
	vaf.fmt = fmt;
	vaf.va = &args;

	__myxfs_printk(kern_level, mp, &vaf);

	va_end(args);

	if (!kstrtoint(kern_level, 0, &level) &&
	    level <= LOGLEVEL_ERR &&
	    myxfs_error_level >= MYXFS_ERRLEVEL_HIGH)
		myxfs_stack_trace();
}

void
_myxfs_alert_tag(
	const struct myxfs_mount	*mp,
	uint32_t		panic_tag,
	const char		*fmt, ...)
{
	struct va_format	vaf;
	va_list			args;
	int			do_panic = 0;

	if (myxfs_panic_mask && (myxfs_panic_mask & panic_tag)) {
		myxfs_alert(mp, "Transforming an alert into a BUG.");
		do_panic = 1;
	}

	va_start(args, fmt);

	vaf.fmt = fmt;
	vaf.va = &args;

	__myxfs_printk(KERN_ALERT, mp, &vaf);
	va_end(args);

	BUG_ON(do_panic);
}

void
asswarn(
	struct myxfs_mount	*mp,
	char			*expr,
	char			*file,
	int			line)
{
	myxfs_warn(mp, "Assertion failed: %s, file: %s, line: %d",
		expr, file, line);
	WARN_ON(1);
}

void
assfail(
	struct myxfs_mount	*mp,
	char			*expr,
	char			*file,
	int			line)
{
	myxfs_emerg(mp, "Assertion failed: %s, file: %s, line: %d",
		expr, file, line);
	if (myxfs_globals.bug_on_assert)
		BUG();
	else
		WARN_ON(1);
}

void
myxfs_hex_dump(const void *p, int length)
{
	print_hex_dump(KERN_ALERT, "", DUMP_PREFIX_OFFSET, 16, 1, p, length, 1);
}

void
myxfs_buf_alert_ratelimited(
	struct myxfs_buf		*bp,
	const char		*rlmsg,
	const char		*fmt,
	...)
{
	struct myxfs_mount	*mp = bp->b_mount;
	struct va_format	vaf;
	va_list			args;

	/* use the more aggressive per-target rate limit for buffers */
	if (!___ratelimit(&bp->b_target->bt_ioerror_rl, rlmsg))
		return;

	va_start(args, fmt);
	vaf.fmt = fmt;
	vaf.va = &args;
	__myxfs_printk(KERN_ALERT, mp, &vaf);
	va_end(args);
}

void
myxfs_warn_experimental(
	struct myxfs_mount		*mp,
	enum myxfs_experimental_feat	feat)
{
	static const struct {
		const char		*name;
		long			opstate;
	} features[] = {
		[MYXFS_EXPERIMENTAL_PNFS] = {
			.opstate	= MYXFS_OPSTATE_WARNED_PNFS,
			.name		= "pNFS",
		},
		[MYXFS_EXPERIMENTAL_SCRUB] = {
			.opstate	= MYXFS_OPSTATE_WARNED_SCRUB,
			.name		= "online scrub",
		},
		[MYXFS_EXPERIMENTAL_SHRINK] = {
			.opstate	= MYXFS_OPSTATE_WARNED_SHRINK,
			.name		= "online shrink",
		},
		[MYXFS_EXPERIMENTAL_LARP] = {
			.opstate	= MYXFS_OPSTATE_WARNED_LARP,
			.name		= "logged extended attributes",
		},
		[MYXFS_EXPERIMENTAL_EXCHRANGE] = {
			.opstate	= MYXFS_OPSTATE_WARNED_EXCHRANGE,
			.name		= "exchange range",
		},
		[MYXFS_EXPERIMENTAL_PPTR] = {
			.opstate	= MYXFS_OPSTATE_WARNED_PPTR,
			.name		= "parent pointer",
		},
		[MYXFS_EXPERIMENTAL_METADIR] = {
			.opstate	= MYXFS_OPSTATE_WARNED_METADIR,
			.name		= "metadata directory tree",
		},
	};
	ASSERT(feat >= 0 && feat < MYXFS_EXPERIMENTAL_MAX);
	BUILD_BUG_ON(ARRAY_SIZE(features) != MYXFS_EXPERIMENTAL_MAX);

	if (myxfs_should_warn(mp, features[feat].opstate))
		myxfs_warn(mp,
 "EXPERIMENTAL %s feature enabled.  Use at your own risk!",
				features[feat].name);
}
