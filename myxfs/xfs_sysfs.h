// SPDX-License-Identifier: GPL-2.0
/*
 * Copyright (c) 2014 Red Hat, Inc.
 * All Rights Reserved.
 */

#ifndef __MYXFS_SYSFS_H__
#define __MYXFS_SYSFS_H__

extern const struct kobj_type myxfs_mp_ktype;	/* myxfs_mount */
extern const struct kobj_type myxfs_dbg_ktype;	/* debug */
extern const struct kobj_type myxfs_log_ktype;	/* xlog */
extern const struct kobj_type myxfs_stats_ktype;	/* stats */

static inline struct myxfs_kobj *
to_kobj(struct kobject *kobject)
{
	return container_of(kobject, struct myxfs_kobj, kobject);
}

static inline void
myxfs_sysfs_release(struct kobject *kobject)
{
	struct myxfs_kobj *kobj = to_kobj(kobject);
	complete(&kobj->complete);
}

static inline int
myxfs_sysfs_init(
	struct myxfs_kobj		*kobj,
	const struct kobj_type	*ktype,
	struct myxfs_kobj		*parent_kobj,
	const char		*name)
{
	struct kobject		*parent;
	int err;

	parent = parent_kobj ? &parent_kobj->kobject : NULL;
	init_completion(&kobj->complete);
	err = kobject_init_and_add(&kobj->kobject, ktype, parent, "%s", name);
	if (err)
		kobject_put(&kobj->kobject);

	return err;
}

static inline void
myxfs_sysfs_del(
	struct myxfs_kobj	*kobj)
{
	kobject_del(&kobj->kobject);
	kobject_put(&kobj->kobject);
	wait_for_completion(&kobj->complete);
}

int	myxfs_error_sysfs_init(struct myxfs_mount *mp);
void	myxfs_error_sysfs_del(struct myxfs_mount *mp);

#endif	/* __MYXFS_SYSFS_H__ */
