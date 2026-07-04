// SPDX-License-Identifier: GPL-2.0
/*
 * Copyright (C) 2008 Christoph Hellwig.
 * Portions Copyright (C) 2000-2008 Silicon Graphics, Inc.
 */

#include "xfs.h"
#include "xfs_shared.h"
#include "xfs_format.h"
#include "xfs_log_format.h"
#include "xfs_da_format.h"
#include "xfs_trans_resv.h"
#include "xfs_mount.h"
#include "xfs_inode.h"
#include "xfs_da_btree.h"
#include "xfs_attr.h"
#include "xfs_acl.h"
#include "xfs_log.h"
#include "xfs_xattr.h"
#include "xfs_quota.h"

#include <linux/posix_acl_xattr.h>

/*
 * Get permission to use log-assisted atomic exchange of file extents.
 * Callers must not be running any transactions or hold any ILOCKs.
 */
static inline int
myxfs_attr_grab_log_assist(
	struct myxfs_mount	*mp)
{
	int			error = 0;
	static bool		printed = false;

	/* xattr update log intent items are already enabled */
	if (myxfs_is_using_logged_xattrs(mp))
		return 0;

	/*
	 * Check if the filesystem featureset is new enough to set this log
	 * incompat feature bit.  Strictly speaking, the minimum requirement is
	 * a V5 filesystem for the superblock field, but we'll require rmap
	 * or reflink to avoid having to deal with really old kernels.
	 */
	if (!myxfs_has_reflink(mp) && !myxfs_has_rmapbt(mp))
		return -EOPNOTSUPP;

	/* Enable log-assisted xattrs. */
	error = myxfs_add_incompat_log_feature(mp,
			MYXFS_SB_FEAT_INCOMPAT_LOG_XATTRS);
	if (error)
		return error;
	myxfs_set_using_logged_xattrs(mp);

	myxfs_warn_experimental(mp, MYXFS_EXPERIMENTAL_LARP);
	if (!printed) {
		mark_tech_preview("Logged extended attributes feature",
				  THIS_MODULE);
		printed = true;
	}

	return 0;
}

static inline bool
myxfs_attr_want_log_assist(
	struct myxfs_mount	*mp)
{
#ifdef DEBUG
	/* Logged xattrs require a V5 super for log_incompat */
	return myxfs_has_crc(mp) && myxfs_globals.larp;
#else
	return false;
#endif
}

/*
 * Set or remove an xattr, having grabbed the appropriate logging resources
 * prior to calling libmyxfs.  Callers of this function are only required to
 * initialize the inode, attr_filter, name, namelen, value, and valuelen fields
 * of @args.
 */
int
myxfs_attr_change(
	struct myxfs_da_args	*args,
	enum myxfs_attr_update	op)
{
	struct myxfs_mount	*mp = args->dp->i_mount;
	int			error;

	if (myxfs_is_shutdown(mp))
		return -EIO;

	error = myxfs_qm_dqattach(args->dp);
	if (error)
		return error;

	/*
	 * We have no control over the attribute names that userspace passes us
	 * to remove, so we have to allow the name lookup prior to attribute
	 * removal to fail as well.
	 */
	args->op_flags = MYXFS_DA_OP_OKNOENT;

	if (myxfs_attr_want_log_assist(mp)) {
		error = myxfs_attr_grab_log_assist(mp);
		if (error)
			return error;

		args->op_flags |= MYXFS_DA_OP_LOGGED;
	}

	args->owner = args->dp->i_ino;
	args->geo = mp->m_attr_geo;
	args->whichfork = MYXFS_ATTR_FORK;
	myxfs_attr_sethash(args);

	/*
	 * Some xattrs must be resistant to allocation failure at ENOSPC, e.g.
	 * creating an inode with ACLs or security attributes requires the
	 * allocation of the xattr holding that information to succeed. Hence
	 * we allow xattrs in the VFS TRUSTED, SYSTEM, POSIX_ACL and SECURITY
	 * (LSM xattr) namespaces to dip into the reserve block pool to allow
	 * manipulation of these xattrs when at ENOSPC. These VFS xattr
	 * namespaces translate to the MYXFS_ATTR_ROOT and MYXFS_ATTR_SECURE on-disk
	 * namespaces.
	 *
	 * For most of these cases, these special xattrs will fit in the inode
	 * itself and so consume no extra space or only require temporary extra
	 * space while an overwrite is being made. Hence the use of the reserved
	 * pool is largely to avoid the worst case reservation from preventing
	 * the xattr from being created at ENOSPC.
	 */
	return myxfs_attr_set(args, op,
			args->attr_filter & (MYXFS_ATTR_ROOT | MYXFS_ATTR_SECURE));
}


static int
myxfs_xattr_get(const struct xattr_handler *handler, struct dentry *unused,
		struct inode *inode, const char *name, void *value, size_t size)
{
	struct myxfs_da_args	args = {
		.dp		= MYXFS_I(inode),
		.attr_filter	= handler->flags,
		.name		= name,
		.namelen	= strlen(name),
		.value		= value,
		.valuelen	= size,
	};
	int			error;

	if (myxfs_ifork_zapped(MYXFS_I(inode), MYXFS_ATTR_FORK))
		return -EIO;

	error = myxfs_attr_get(&args);
	if (error)
		return error;
	return args.valuelen;
}

static inline enum myxfs_attr_update
myxfs_xattr_flags_to_op(
	int		flags,
	const void	*value)
{
	if (!value)
		return MYXFS_ATTRUPDATE_REMOVE;
	if (flags & XATTR_CREATE)
		return MYXFS_ATTRUPDATE_CREATE;
	if (flags & XATTR_REPLACE)
		return MYXFS_ATTRUPDATE_REPLACE;
	return MYXFS_ATTRUPDATE_UPSERT;
}

static int
myxfs_xattr_set(const struct xattr_handler *handler,
	      struct mnt_idmap *idmap, struct dentry *unused,
	      struct inode *inode, const char *name, const void *value,
	      size_t size, int flags)
{
	struct myxfs_da_args	args = {
		.dp		= MYXFS_I(inode),
		.attr_filter	= handler->flags,
		.name		= name,
		.namelen	= strlen(name),
		.value		= (void *)value,
		.valuelen	= size,
	};
	int			error;

	error = myxfs_attr_change(&args, myxfs_xattr_flags_to_op(flags, value));
	if (!error && (handler->flags & MYXFS_ATTR_ROOT))
		myxfs_forget_acl(inode, name);
	return error;
}

static const struct xattr_handler myxfs_xattr_user_handler = {
	.prefix	= XATTR_USER_PREFIX,
	.flags	= 0, /* no flags implies user namespace */
	.get	= myxfs_xattr_get,
	.set	= myxfs_xattr_set,
};

static const struct xattr_handler myxfs_xattr_trusted_handler = {
	.prefix	= XATTR_TRUSTED_PREFIX,
	.flags	= MYXFS_ATTR_ROOT,
	.get	= myxfs_xattr_get,
	.set	= myxfs_xattr_set,
};

static const struct xattr_handler myxfs_xattr_security_handler = {
	.prefix	= XATTR_SECURITY_PREFIX,
	.flags	= MYXFS_ATTR_SECURE,
	.get	= myxfs_xattr_get,
	.set	= myxfs_xattr_set,
};

const struct xattr_handler * const myxfs_xattr_handlers[] = {
	&myxfs_xattr_user_handler,
	&myxfs_xattr_trusted_handler,
	&myxfs_xattr_security_handler,
#ifdef CONFIG_XFS_POSIX_ACL
	&posix_acl_access_xattr_handler,
	&posix_acl_default_xattr_handler,
#endif
	NULL
};

static void
__myxfs_xattr_put_listent(
	struct myxfs_attr_list_context *context,
	char *prefix,
	int prefix_len,
	unsigned char *name,
	int namelen)
{
	char *offset;
	int arraytop;

	if (context->count < 0 || context->seen_enough)
		return;

	if (!context->buffer)
		goto compute_size;

	arraytop = context->count + prefix_len + namelen + 1;
	if (arraytop > context->firstu) {
		context->count = -1;	/* insufficient space */
		context->seen_enough = 1;
		return;
	}
	offset = context->buffer + context->count;
	memcpy(offset, prefix, prefix_len);
	offset += prefix_len;
	strncpy(offset, (char *)name, namelen);			/* real name */
	offset += namelen;
	*offset = '\0';

compute_size:
	context->count += prefix_len + namelen + 1;
	return;
}

static void
myxfs_xattr_put_listent(
	struct myxfs_attr_list_context *context,
	int		flags,
	unsigned char	*name,
	int		namelen,
	void		*value,
	int		valuelen)
{
	char *prefix;
	int prefix_len;

	ASSERT(context->count >= 0);

	/* Don't expose private xattr namespaces. */
	if (flags & MYXFS_ATTR_PRIVATE_NSP_MASK)
		return;

	if (flags & MYXFS_ATTR_ROOT) {
#ifdef CONFIG_XFS_POSIX_ACL
		if (namelen == SGI_ACL_FILE_SIZE &&
		    strncmp(name, SGI_ACL_FILE,
			    SGI_ACL_FILE_SIZE) == 0) {
			__myxfs_xattr_put_listent(
					context, XATTR_SYSTEM_PREFIX,
					XATTR_SYSTEM_PREFIX_LEN,
					XATTR_POSIX_ACL_ACCESS,
					strlen(XATTR_POSIX_ACL_ACCESS));
		} else if (namelen == SGI_ACL_DEFAULT_SIZE &&
			 strncmp(name, SGI_ACL_DEFAULT,
				 SGI_ACL_DEFAULT_SIZE) == 0) {
			__myxfs_xattr_put_listent(
					context, XATTR_SYSTEM_PREFIX,
					XATTR_SYSTEM_PREFIX_LEN,
					XATTR_POSIX_ACL_DEFAULT,
					strlen(XATTR_POSIX_ACL_DEFAULT));
		}
#endif

		/*
		 * Only show root namespace entries if we are actually allowed to
		 * see them.
		 */
		if (!capable(CAP_SYS_ADMIN))
			return;

		prefix = XATTR_TRUSTED_PREFIX;
		prefix_len = XATTR_TRUSTED_PREFIX_LEN;
	} else if (flags & MYXFS_ATTR_SECURE) {
		prefix = XATTR_SECURITY_PREFIX;
		prefix_len = XATTR_SECURITY_PREFIX_LEN;
	} else {
		prefix = XATTR_USER_PREFIX;
		prefix_len = XATTR_USER_PREFIX_LEN;
	}

	__myxfs_xattr_put_listent(context, prefix, prefix_len, name,
				namelen);
	return;
}

ssize_t
myxfs_vn_listxattr(
	struct dentry	*dentry,
	char		*data,
	size_t		size)
{
	struct myxfs_attr_list_context context;
	struct inode	*inode = d_inode(dentry);
	int		error;

	if (myxfs_ifork_zapped(MYXFS_I(inode), MYXFS_ATTR_FORK))
		return -EIO;

	/*
	 * First read the regular on-disk attributes.
	 */
	memset(&context, 0, sizeof(context));
	context.dp = MYXFS_I(inode);
	context.resynch = 1;
	context.buffer = size ? data : NULL;
	context.bufsize = size;
	context.firstu = context.bufsize;
	context.put_listent = myxfs_xattr_put_listent;

	error = myxfs_attr_list(&context);
	if (error)
		return error;
	if (context.count < 0)
		return -ERANGE;

	return context.count;
}
