// SPDX-License-Identifier: GPL-2.0
/*
 * Copyright (c) 2020-2022, Red Hat, Inc.
 * All Rights Reserved.
 */
#include "xfs.h"
#include "xfs_fs.h"
#include "xfs_shared.h"
#include "xfs_format.h"
#include "xfs_log_format.h"
#include "xfs_trans_resv.h"
#include "xfs_mount.h"
#include "xfs_inode.h"
#include "xfs_trans.h"
#include "xfs_trans_priv.h"
#include "xfs_ag.h"
#include "xfs_iunlink_item.h"
#include "xfs_trace.h"
#include "xfs_error.h"

struct kmem_cache	*myxfs_iunlink_cache;

static inline struct myxfs_iunlink_item *IUL_ITEM(struct myxfs_log_item *lip)
{
	return container_of(lip, struct myxfs_iunlink_item, item);
}

static void
myxfs_iunlink_item_release(
	struct myxfs_log_item	*lip)
{
	struct myxfs_iunlink_item	*iup = IUL_ITEM(lip);

	myxfs_perag_put(iup->pag);
	kmem_cache_free(myxfs_iunlink_cache, IUL_ITEM(lip));
}


static uint64_t
myxfs_iunlink_item_sort(
	struct myxfs_log_item	*lip)
{
	return IUL_ITEM(lip)->ip->i_ino;
}

/*
 * Look up the inode cluster buffer and log the on-disk unlinked inode change
 * we need to make.
 */
static int
myxfs_iunlink_log_dinode(
	struct myxfs_trans	*tp,
	struct myxfs_iunlink_item	*iup)
{
	struct myxfs_inode	*ip = iup->ip;
	struct myxfs_dinode	*dip;
	struct myxfs_buf		*ibp;
	myxfs_agino_t		old_ptr;
	int			offset;
	int			error;

	error = myxfs_imap_to_bp(tp->t_mountp, tp, &ip->i_imap, &ibp);
	if (error)
		return error;
	/*
	 * Don't log the unlinked field on stale buffers as this may be the
	 * transaction that frees the inode cluster and relogging the buffer
	 * here will incorrectly remove the stale state.
	 */
	if (ibp->b_flags & XBF_STALE)
		goto out;

	dip = myxfs_buf_offset(ibp, ip->i_imap.im_boffset);

	/* Make sure the old pointer isn't garbage. */
	old_ptr = be32_to_cpu(dip->di_next_unlinked);
	if (old_ptr != iup->old_agino) {
		myxfs_inode_verifier_error(ip, -EFSCORRUPTED, __func__, dip,
				sizeof(*dip), __this_address);
		error = -EFSCORRUPTED;
		goto out;
	}

	trace_myxfs_iunlink_update_dinode(iup, old_ptr);

	dip->di_next_unlinked = cpu_to_be32(iup->next_agino);
	offset = ip->i_imap.im_boffset +
			offsetof(struct myxfs_dinode, di_next_unlinked);

	myxfs_dinode_calc_crc(tp->t_mountp, dip);
	myxfs_trans_inode_buf(tp, ibp);
	myxfs_trans_log_buf(tp, ibp, offset, offset + sizeof(myxfs_agino_t) - 1);
	return 0;
out:
	myxfs_trans_brelse(tp, ibp);
	return error;
}

/*
 * On precommit, we grab the inode cluster buffer for the inode number we were
 * passed, then update the next unlinked field for that inode in the buffer and
 * log the buffer. This ensures that the inode cluster buffer was logged in the
 * correct order w.r.t. other inode cluster buffers. We can then remove the
 * iunlink item from the transaction and release it as it is has now served it's
 * purpose.
 */
static int
myxfs_iunlink_item_precommit(
	struct myxfs_trans	*tp,
	struct myxfs_log_item	*lip)
{
	struct myxfs_iunlink_item	*iup = IUL_ITEM(lip);
	int			error;

	error = myxfs_iunlink_log_dinode(tp, iup);
	list_del(&lip->li_trans);
	myxfs_iunlink_item_release(lip);
	return error;
}

static const struct myxfs_item_ops myxfs_iunlink_item_ops = {
	.iop_release	= myxfs_iunlink_item_release,
	.iop_sort	= myxfs_iunlink_item_sort,
	.iop_precommit	= myxfs_iunlink_item_precommit,
};


/*
 * Initialize the inode log item for a newly allocated (in-core) inode.
 *
 * Inode extents can only reside within an AG. Hence specify the starting
 * block for the inode chunk by offset within an AG as well as the
 * length of the allocated extent.
 *
 * This joins the item to the transaction and marks it dirty so
 * that we don't need a separate call to do this, nor does the
 * caller need to know anything about the iunlink item.
 */
int
myxfs_iunlink_log_inode(
	struct myxfs_trans	*tp,
	struct myxfs_inode	*ip,
	struct myxfs_perag	*pag,
	myxfs_agino_t		next_agino)
{
	struct myxfs_mount	*mp = tp->t_mountp;
	struct myxfs_iunlink_item	*iup;

	ASSERT(myxfs_verify_agino_or_null(pag, next_agino));
	ASSERT(myxfs_verify_agino_or_null(pag, ip->i_next_unlinked));

	/*
	 * Since we're updating a linked list, we should never find that the
	 * current pointer is the same as the new value, unless we're
	 * terminating the list.
	 */
	if (ip->i_next_unlinked == next_agino) {
		if (next_agino != NULLAGINO)
			return -EFSCORRUPTED;
		return 0;
	}

	iup = kmem_cache_zalloc(myxfs_iunlink_cache, GFP_KERNEL | __GFP_NOFAIL);
	myxfs_log_item_init(mp, &iup->item, MYXFS_LI_IUNLINK,
			  &myxfs_iunlink_item_ops);

	iup->ip = ip;
	iup->next_agino = next_agino;
	iup->old_agino = ip->i_next_unlinked;
	iup->pag = myxfs_perag_hold(pag);

	myxfs_trans_add_item(tp, &iup->item);
	tp->t_flags |= MYXFS_TRANS_DIRTY;
	set_bit(MYXFS_LI_DIRTY, &iup->item.li_flags);
	return 0;
}

