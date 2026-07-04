/* SPDX-License-Identifier: GPL-2.0-or-later
 *
 * Copyright (C) 2022 Oracle.  All Rights Reserved.
 * Author: Allison Henderson <allison.henderson@oracle.com>
 */
#ifndef	__MYXFS_ATTR_ITEM_H__
#define	__MYXFS_ATTR_ITEM_H__

/* kernel only ATTRI/ATTRD definitions */

struct myxfs_mount;
struct kmem_zone;

struct myxfs_attri_log_nameval {
	struct myxfs_log_iovec	name;
	struct myxfs_log_iovec	new_name;	/* PPTR_REPLACE only */
	struct myxfs_log_iovec	value;
	struct myxfs_log_iovec	new_value;	/* PPTR_REPLACE only */
	refcount_t		refcount;

	/* name and value follow the end of this struct */
};

/*
 * This is the "attr intention" log item.  It is used to log the fact that some
 * extended attribute operations need to be processed.  An operation is
 * currently either a set or remove.  Set or remove operations are described by
 * the myxfs_attr_intent which may be logged to this intent.
 *
 * During a normal attr operation, name and value point to the name and value
 * fields of the caller's myxfs_da_args structure.  During a recovery, the name
 * and value buffers are copied from the log, and stored in a trailing buffer
 * attached to the myxfs_attr_intent until they are committed.  They are freed
 * when the myxfs_attr_intent itself is freed when the work is done.
 */
struct myxfs_attri_log_item {
	struct myxfs_log_item		attri_item;
	atomic_t			attri_refcount;
	struct myxfs_attri_log_nameval	*attri_nameval;
	struct myxfs_attri_log_format	attri_format;
};

/*
 * This is the "attr done" log item.  It is used to log the fact that some attrs
 * earlier mentioned in an attri item have been freed.
 */
struct myxfs_attrd_log_item {
	struct myxfs_log_item		attrd_item;
	struct myxfs_attri_log_item	*attrd_attrip;
	struct myxfs_attrd_log_format	attrd_format;
};

extern struct kmem_cache	*myxfs_attri_cache;
extern struct kmem_cache	*myxfs_attrd_cache;

enum myxfs_attr_defer_op {
	MYXFS_ATTR_DEFER_SET,
	MYXFS_ATTR_DEFER_REMOVE,
	MYXFS_ATTR_DEFER_REPLACE,
};

void myxfs_attr_defer_add(struct myxfs_da_args *args, enum myxfs_attr_defer_op op);

#endif	/* __MYXFS_ATTR_ITEM_H__ */
