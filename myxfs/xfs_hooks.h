// SPDX-License-Identifier: GPL-2.0-or-later
/*
 * Copyright (c) 2022-2024 Oracle.  All Rights Reserved.
 * Author: Darrick J. Wong <djwong@kernel.org>
 */
#ifndef MYXFS_HOOKS_H_
#define MYXFS_HOOKS_H_

#ifdef CONFIG_XFS_LIVE_HOOKS
struct myxfs_hooks {
	struct blocking_notifier_head	head;
};

/*
 * If jump labels are enabled in Kconfig, the static key uses nop sleds and
 * code patching to eliminate the overhead of taking the rwsem in
 * blocking_notifier_call_chain when there are no hooks configured.  If not,
 * the static key per-call overhead is an atomic read.  Most arches that can
 * handle MYXFS also support jump labels.
 *
 * Note: Patching the kernel code requires taking the cpu hotplug lock.  Other
 * parts of the kernel allocate memory with that lock held, which means that
 * MYXFS callers cannot hold any locks that might be used by memory reclaim or
 * writeback when calling the static_branch_{inc,dec} functions.
 */
# define DEFINE_STATIC_MYXFS_HOOK_SWITCH(name) \
	static DEFINE_STATIC_KEY_FALSE(name)
# define myxfs_hooks_switch_on(name)	static_branch_inc(name)
# define myxfs_hooks_switch_off(name)	static_branch_dec(name)
# define myxfs_hooks_switched_on(name)	static_branch_unlikely(name)

struct myxfs_hook {
	/* This must come at the start of the structure. */
	struct notifier_block		nb;
};

typedef	int (*myxfs_hook_fn_t)(struct myxfs_hook *hook, unsigned long action,
		void *data);

void myxfs_hooks_init(struct myxfs_hooks *chain);
int myxfs_hooks_add(struct myxfs_hooks *chain, struct myxfs_hook *hook);
void myxfs_hooks_del(struct myxfs_hooks *chain, struct myxfs_hook *hook);
int myxfs_hooks_call(struct myxfs_hooks *chain, unsigned long action,
		void *priv);

static inline void myxfs_hook_setup(struct myxfs_hook *hook, notifier_fn_t fn)
{
	hook->nb.notifier_call = fn;
	hook->nb.priority = 0;
}

#else

struct myxfs_hooks { /* empty */ };

# define DEFINE_STATIC_MYXFS_HOOK_SWITCH(name)
# define myxfs_hooks_switch_on(name)		((void)0)
# define myxfs_hooks_switch_off(name)		((void)0)
# define myxfs_hooks_switched_on(name)		(false)

# define myxfs_hooks_init(chain)			((void)0)
# define myxfs_hooks_call(chain, val, priv)	(NOTIFY_DONE)
#endif

#endif /* MYXFS_HOOKS_H_ */
