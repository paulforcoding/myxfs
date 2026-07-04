// SPDX-License-Identifier: GPL-2.0+
/*
 * Copyright (C) 2016 Oracle.  All Rights Reserved.
 * Author: Darrick J. Wong <darrick.wong@oracle.com>
 */
#include "xfs.h"
#include "xfs_fs.h"
#include "xfs_format.h"
#include "xfs_log_format.h"
#include "xfs_trans_resv.h"
#include "xfs_bit.h"
#include "xfs_shared.h"
#include "xfs_mount.h"
#include "xfs_defer.h"
#include "xfs_inode.h"
#include "xfs_trans.h"
#include "xfs_trans_priv.h"
#include "xfs_bmap_item.h"
#include "xfs_log.h"
#include "xfs_bmap.h"
#include "xfs_icache.h"
#include "xfs_bmap_btree.h"
#include "xfs_trans_space.h"
#include "xfs_error.h"
#include "xfs_log_priv.h"
#include "xfs_log_recover.h"
#include "xfs_ag.h"
#include "xfs_trace.h"

struct kmem_cache	*myxfs_bui_cache;
struct kmem_cache	*myxfs_bud_cache;

static const struct myxfs_item_ops myxfs_bui_item_ops;

static inline struct myxfs_bui_log_item *BUI_ITEM(struct myxfs_log_item *lip)
{
	return container_of(lip, struct myxfs_bui_log_item, bui_item);
}

STATIC void
myxfs_bui_item_free(
	struct myxfs_bui_log_item	*buip)
{
	kvfree(buip->bui_item.li_lv_shadow);
	kmem_cache_free(myxfs_bui_cache, buip);
}

/*
 * Freeing the BUI requires that we remove it from the AIL if it has already
 * been placed there. However, the BUI may not yet have been placed in the AIL
 * when called by myxfs_bui_release() from BUD processing due to the ordering of
 * committed vs unpin operations in bulk insert operations. Hence the reference
 * count to ensure only the last caller frees the BUI.
 */
STATIC void
myxfs_bui_release(
	struct myxfs_bui_log_item	*buip)
{
	ASSERT(atomic_read(&buip->bui_refcount) > 0);
	if (!atomic_dec_and_test(&buip->bui_refcount))
		return;

	myxfs_trans_ail_delete(&buip->bui_item, 0);
	myxfs_bui_item_free(buip);
}


STATIC void
myxfs_bui_item_size(
	struct myxfs_log_item	*lip,
	int			*nvecs,
	int			*nbytes)
{
	struct myxfs_bui_log_item	*buip = BUI_ITEM(lip);

	*nvecs += 1;
	*nbytes += myxfs_bui_log_format_sizeof(buip->bui_format.bui_nextents);
}

/*
 * This is called to fill in the vector of log iovecs for the
 * given bui log item. We use only 1 iovec, and we point that
 * at the bui_log_format structure embedded in the bui item.
 * It is at this point that we assert that all of the extent
 * slots in the bui item have been filled.
 */
STATIC void
myxfs_bui_item_format(
	struct myxfs_log_item	*lip,
	struct myxfs_log_vec	*lv)
{
	struct myxfs_bui_log_item	*buip = BUI_ITEM(lip);
	struct myxfs_log_iovec	*vecp = NULL;

	ASSERT(atomic_read(&buip->bui_next_extent) ==
			buip->bui_format.bui_nextents);

	buip->bui_format.bui_type = MYXFS_LI_BUI;
	buip->bui_format.bui_size = 1;

	xlog_copy_iovec(lv, &vecp, XLOG_REG_TYPE_BUI_FORMAT, &buip->bui_format,
			myxfs_bui_log_format_sizeof(buip->bui_format.bui_nextents));
}

/*
 * The unpin operation is the last place an BUI is manipulated in the log. It is
 * either inserted in the AIL or aborted in the event of a log I/O error. In
 * either case, the BUI transaction has been successfully committed to make it
 * this far. Therefore, we expect whoever committed the BUI to either construct
 * and commit the BUD or drop the BUD's reference in the event of error. Simply
 * drop the log's BUI reference now that the log is done with it.
 */
STATIC void
myxfs_bui_item_unpin(
	struct myxfs_log_item	*lip,
	int			remove)
{
	struct myxfs_bui_log_item	*buip = BUI_ITEM(lip);

	myxfs_bui_release(buip);
}

/*
 * The BUI has been either committed or aborted if the transaction has been
 * cancelled. If the transaction was cancelled, an BUD isn't going to be
 * constructed and thus we free the BUI here directly.
 */
STATIC void
myxfs_bui_item_release(
	struct myxfs_log_item	*lip)
{
	myxfs_bui_release(BUI_ITEM(lip));
}

/*
 * Allocate and initialize an bui item with the given number of extents.
 */
STATIC struct myxfs_bui_log_item *
myxfs_bui_init(
	struct myxfs_mount		*mp)

{
	struct myxfs_bui_log_item		*buip;

	buip = kmem_cache_zalloc(myxfs_bui_cache, GFP_KERNEL | __GFP_NOFAIL);

	myxfs_log_item_init(mp, &buip->bui_item, MYXFS_LI_BUI, &myxfs_bui_item_ops);
	buip->bui_format.bui_nextents = MYXFS_BUI_MAX_FAST_EXTENTS;
	buip->bui_format.bui_id = (uintptr_t)(void *)buip;
	atomic_set(&buip->bui_next_extent, 0);
	atomic_set(&buip->bui_refcount, 2);

	return buip;
}

static inline struct myxfs_bud_log_item *BUD_ITEM(struct myxfs_log_item *lip)
{
	return container_of(lip, struct myxfs_bud_log_item, bud_item);
}

STATIC void
myxfs_bud_item_size(
	struct myxfs_log_item	*lip,
	int			*nvecs,
	int			*nbytes)
{
	*nvecs += 1;
	*nbytes += sizeof(struct myxfs_bud_log_format);
}

/*
 * This is called to fill in the vector of log iovecs for the
 * given bud log item. We use only 1 iovec, and we point that
 * at the bud_log_format structure embedded in the bud item.
 * It is at this point that we assert that all of the extent
 * slots in the bud item have been filled.
 */
STATIC void
myxfs_bud_item_format(
	struct myxfs_log_item	*lip,
	struct myxfs_log_vec	*lv)
{
	struct myxfs_bud_log_item	*budp = BUD_ITEM(lip);
	struct myxfs_log_iovec	*vecp = NULL;

	budp->bud_format.bud_type = MYXFS_LI_BUD;
	budp->bud_format.bud_size = 1;

	xlog_copy_iovec(lv, &vecp, XLOG_REG_TYPE_BUD_FORMAT, &budp->bud_format,
			sizeof(struct myxfs_bud_log_format));
}

/*
 * The BUD is either committed or aborted if the transaction is cancelled. If
 * the transaction is cancelled, drop our reference to the BUI and free the
 * BUD.
 */
STATIC void
myxfs_bud_item_release(
	struct myxfs_log_item	*lip)
{
	struct myxfs_bud_log_item	*budp = BUD_ITEM(lip);

	myxfs_bui_release(budp->bud_buip);
	kvfree(budp->bud_item.li_lv_shadow);
	kmem_cache_free(myxfs_bud_cache, budp);
}

static struct myxfs_log_item *
myxfs_bud_item_intent(
	struct myxfs_log_item	*lip)
{
	return &BUD_ITEM(lip)->bud_buip->bui_item;
}

static const struct myxfs_item_ops myxfs_bud_item_ops = {
	.flags		= MYXFS_ITEM_RELEASE_WHEN_COMMITTED |
			  MYXFS_ITEM_INTENT_DONE,
	.iop_size	= myxfs_bud_item_size,
	.iop_format	= myxfs_bud_item_format,
	.iop_release	= myxfs_bud_item_release,
	.iop_intent	= myxfs_bud_item_intent,
};

static inline struct myxfs_bmap_intent *bi_entry(const struct list_head *e)
{
	return list_entry(e, struct myxfs_bmap_intent, bi_list);
}

/* Sort bmap intents by inode. */
static int
myxfs_bmap_update_diff_items(
	void				*priv,
	const struct list_head		*a,
	const struct list_head		*b)
{
	struct myxfs_bmap_intent		*ba = bi_entry(a);
	struct myxfs_bmap_intent		*bb = bi_entry(b);

	return ba->bi_owner->i_ino - bb->bi_owner->i_ino;
}

/* Log bmap updates in the intent item. */
STATIC void
myxfs_bmap_update_log_item(
	struct myxfs_trans		*tp,
	struct myxfs_bui_log_item		*buip,
	struct myxfs_bmap_intent		*bi)
{
	uint				next_extent;
	struct myxfs_map_extent		*map;

	/*
	 * atomic_inc_return gives us the value after the increment;
	 * we want to use it as an array index so we need to subtract 1 from
	 * it.
	 */
	next_extent = atomic_inc_return(&buip->bui_next_extent) - 1;
	ASSERT(next_extent < buip->bui_format.bui_nextents);
	map = &buip->bui_format.bui_extents[next_extent];
	map->me_owner = bi->bi_owner->i_ino;
	map->me_startblock = bi->bi_bmap.br_startblock;
	map->me_startoff = bi->bi_bmap.br_startoff;
	map->me_len = bi->bi_bmap.br_blockcount;

	switch (bi->bi_type) {
	case MYXFS_BMAP_MAP:
	case MYXFS_BMAP_UNMAP:
		map->me_flags = bi->bi_type;
		break;
	default:
		ASSERT(0);
	}
	if (bi->bi_bmap.br_state == MYXFS_EXT_UNWRITTEN)
		map->me_flags |= MYXFS_BMAP_EXTENT_UNWRITTEN;
	if (bi->bi_whichfork == MYXFS_ATTR_FORK)
		map->me_flags |= MYXFS_BMAP_EXTENT_ATTR_FORK;
	if (myxfs_ifork_is_realtime(bi->bi_owner, bi->bi_whichfork))
		map->me_flags |= MYXFS_BMAP_EXTENT_REALTIME;
}

static struct myxfs_log_item *
myxfs_bmap_update_create_intent(
	struct myxfs_trans		*tp,
	struct list_head		*items,
	unsigned int			count,
	bool				sort)
{
	struct myxfs_mount		*mp = tp->t_mountp;
	struct myxfs_bui_log_item		*buip = myxfs_bui_init(mp);
	struct myxfs_bmap_intent		*bi;

	ASSERT(count == MYXFS_BUI_MAX_FAST_EXTENTS);

	if (sort)
		list_sort(mp, items, myxfs_bmap_update_diff_items);
	list_for_each_entry(bi, items, bi_list)
		myxfs_bmap_update_log_item(tp, buip, bi);
	return &buip->bui_item;
}

/* Get an BUD so we can process all the deferred bmap updates. */
static struct myxfs_log_item *
myxfs_bmap_update_create_done(
	struct myxfs_trans		*tp,
	struct myxfs_log_item		*intent,
	unsigned int			count)
{
	struct myxfs_bui_log_item		*buip = BUI_ITEM(intent);
	struct myxfs_bud_log_item		*budp;

	budp = kmem_cache_zalloc(myxfs_bud_cache, GFP_KERNEL | __GFP_NOFAIL);
	myxfs_log_item_init(tp->t_mountp, &budp->bud_item, MYXFS_LI_BUD,
			  &myxfs_bud_item_ops);
	budp->bud_buip = buip;
	budp->bud_format.bud_bui_id = buip->bui_format.bui_id;

	return &budp->bud_item;
}

/* Take a passive ref to the group containing the space we're mapping. */
static inline void
myxfs_bmap_update_get_group(
	struct myxfs_mount	*mp,
	struct myxfs_bmap_intent	*bi)
{
	enum myxfs_group_type	type = XG_TYPE_AG;

	if (myxfs_ifork_is_realtime(bi->bi_owner, bi->bi_whichfork))
		type = XG_TYPE_RTG;

	/*
	 * Bump the intent count on behalf of the deferred rmap and refcount
	 * intent items that that we can queue when we finish this bmap work.
	 * This new intent item will bump the intent count before the bmap
	 * intent drops the intent count, ensuring that the intent count
	 * remains nonzero across the transaction roll.
	 */
	bi->bi_group = myxfs_group_intent_get(mp, bi->bi_bmap.br_startblock,
				type);
}

/* Add this deferred BUI to the transaction. */
void
myxfs_bmap_defer_add(
	struct myxfs_trans	*tp,
	struct myxfs_bmap_intent	*bi)
{
	myxfs_bmap_update_get_group(tp->t_mountp, bi);

	/*
	 * Ensure the deferred mapping is pre-recorded in i_delayed_blks.
	 *
	 * Otherwise stat can report zero blocks for an inode that actually has
	 * data when the entire mapping is in the process of being overwritten
	 * using the out of place write path. This is undone in myxfs_bmapi_remap
	 * after it has incremented di_nblocks for a successful operation.
	 */
	if (bi->bi_type == MYXFS_BMAP_MAP)
		bi->bi_owner->i_delayed_blks += bi->bi_bmap.br_blockcount;

	trace_myxfs_bmap_defer(bi);
	myxfs_defer_add(tp, &bi->bi_list, &myxfs_bmap_update_defer_type);
}

/* Cancel a deferred bmap update. */
STATIC void
myxfs_bmap_update_cancel_item(
	struct list_head		*item)
{
	struct myxfs_bmap_intent		*bi = bi_entry(item);

	if (bi->bi_type == MYXFS_BMAP_MAP)
		bi->bi_owner->i_delayed_blks -= bi->bi_bmap.br_blockcount;

	myxfs_group_intent_put(bi->bi_group);
	kmem_cache_free(myxfs_bmap_intent_cache, bi);
}

/* Process a deferred bmap update. */
STATIC int
myxfs_bmap_update_finish_item(
	struct myxfs_trans		*tp,
	struct myxfs_log_item		*done,
	struct list_head		*item,
	struct myxfs_btree_cur		**state)
{
	struct myxfs_bmap_intent		*bi = bi_entry(item);
	int				error;

	error = myxfs_bmap_finish_one(tp, bi);
	if (!error && bi->bi_bmap.br_blockcount > 0) {
		ASSERT(bi->bi_type == MYXFS_BMAP_UNMAP);
		return -EAGAIN;
	}

	myxfs_bmap_update_cancel_item(item);
	return error;
}

/* Abort all pending BUIs. */
STATIC void
myxfs_bmap_update_abort_intent(
	struct myxfs_log_item		*intent)
{
	myxfs_bui_release(BUI_ITEM(intent));
}

/* Is this recovered BUI ok? */
static inline bool
myxfs_bui_validate(
	struct myxfs_mount		*mp,
	struct myxfs_bui_log_item		*buip)
{
	struct myxfs_map_extent		*map;

	/* Only one mapping operation per BUI... */
	if (buip->bui_format.bui_nextents != MYXFS_BUI_MAX_FAST_EXTENTS)
		return false;

	map = &buip->bui_format.bui_extents[0];

	if (map->me_flags & ~MYXFS_BMAP_EXTENT_FLAGS)
		return false;

	switch (map->me_flags & MYXFS_BMAP_EXTENT_TYPE_MASK) {
	case MYXFS_BMAP_MAP:
	case MYXFS_BMAP_UNMAP:
		break;
	default:
		return false;
	}

	if (!myxfs_verify_ino(mp, map->me_owner))
		return false;

	if (!myxfs_verify_fileext(mp, map->me_startoff, map->me_len))
		return false;

	if (map->me_flags & MYXFS_BMAP_EXTENT_REALTIME)
		return myxfs_verify_rtbext(mp, map->me_startblock, map->me_len);

	return myxfs_verify_fsbext(mp, map->me_startblock, map->me_len);
}

static inline struct myxfs_bmap_intent *
myxfs_bui_recover_work(
	struct myxfs_mount		*mp,
	struct myxfs_defer_pending	*dfp,
	struct myxfs_inode		**ipp,
	struct myxfs_map_extent		*map)
{
	struct myxfs_bmap_intent		*bi;
	int				error;

	error = xlog_recover_iget(mp, map->me_owner, ipp);
	if (error)
		return ERR_PTR(error);

	bi = kmem_cache_zalloc(myxfs_bmap_intent_cache,
			GFP_KERNEL | __GFP_NOFAIL);
	bi->bi_whichfork = (map->me_flags & MYXFS_BMAP_EXTENT_ATTR_FORK) ?
			MYXFS_ATTR_FORK : MYXFS_DATA_FORK;
	bi->bi_type = map->me_flags & MYXFS_BMAP_EXTENT_TYPE_MASK;
	bi->bi_bmap.br_startblock = map->me_startblock;
	bi->bi_bmap.br_startoff = map->me_startoff;
	bi->bi_bmap.br_blockcount = map->me_len;
	bi->bi_bmap.br_state = (map->me_flags & MYXFS_BMAP_EXTENT_UNWRITTEN) ?
			MYXFS_EXT_UNWRITTEN : MYXFS_EXT_NORM;
	bi->bi_owner = *ipp;
	myxfs_bmap_update_get_group(mp, bi);

	/* see myxfs_bmap_defer_add for details */
	if (bi->bi_type == MYXFS_BMAP_MAP)
		bi->bi_owner->i_delayed_blks += bi->bi_bmap.br_blockcount;
	myxfs_defer_add_item(dfp, &bi->bi_list);
	return bi;
}

/*
 * Process a bmap update intent item that was recovered from the log.
 * We need to update some inode's bmbt.
 */
STATIC int
myxfs_bmap_recover_work(
	struct myxfs_defer_pending	*dfp,
	struct list_head		*capture_list)
{
	struct myxfs_trans_res		resv;
	struct myxfs_log_item		*lip = dfp->dfp_intent;
	struct myxfs_bui_log_item		*buip = BUI_ITEM(lip);
	struct myxfs_trans		*tp;
	struct myxfs_inode		*ip = NULL;
	struct myxfs_mount		*mp = lip->li_log->l_mp;
	struct myxfs_map_extent		*map;
	struct myxfs_bmap_intent		*work;
	int				iext_delta;
	int				error = 0;

	if (!myxfs_bui_validate(mp, buip)) {
		MYXFS_CORRUPTION_ERROR(__func__, MYXFS_ERRLEVEL_LOW, mp,
				&buip->bui_format, sizeof(buip->bui_format));
		return -EFSCORRUPTED;
	}

	map = &buip->bui_format.bui_extents[0];
	work = myxfs_bui_recover_work(mp, dfp, &ip, map);
	if (IS_ERR(work))
		return PTR_ERR(work);

	/* Allocate transaction and do the work. */
	resv = xlog_recover_resv(&M_RES(mp)->tr_itruncate);
	error = myxfs_trans_alloc(mp, &resv,
			MYXFS_EXTENTADD_SPACE_RES(mp, MYXFS_DATA_FORK), 0, 0, &tp);
	if (error)
		goto err_rele;

	myxfs_ilock(ip, MYXFS_ILOCK_EXCL);
	myxfs_trans_ijoin(tp, ip, 0);

	if (!!(map->me_flags & MYXFS_BMAP_EXTENT_REALTIME) !=
	    myxfs_ifork_is_realtime(ip, work->bi_whichfork)) {
		error = -EFSCORRUPTED;
		goto err_cancel;
	}

	if (work->bi_type == MYXFS_BMAP_MAP)
		iext_delta = MYXFS_IEXT_ADD_NOSPLIT_CNT;
	else
		iext_delta = MYXFS_IEXT_PUNCH_HOLE_CNT;

	error = myxfs_iext_count_extend(tp, ip, work->bi_whichfork, iext_delta);
	if (error)
		goto err_cancel;

	error = xlog_recover_finish_intent(tp, dfp);
	if (error == -EFSCORRUPTED)
		MYXFS_CORRUPTION_ERROR(__func__, MYXFS_ERRLEVEL_LOW, mp,
				&buip->bui_format, sizeof(buip->bui_format));
	if (error)
		goto err_cancel;

	/*
	 * Commit transaction, which frees the transaction and saves the inode
	 * for later replay activities.
	 */
	error = myxfs_defer_ops_capture_and_commit(tp, capture_list);
	if (error)
		goto err_unlock;

	myxfs_iunlock(ip, MYXFS_ILOCK_EXCL);
	myxfs_irele(ip);
	return 0;

err_cancel:
	myxfs_trans_cancel(tp);
err_unlock:
	myxfs_iunlock(ip, MYXFS_ILOCK_EXCL);
err_rele:
	myxfs_irele(ip);
	return error;
}

/* Relog an intent item to push the log tail forward. */
static struct myxfs_log_item *
myxfs_bmap_relog_intent(
	struct myxfs_trans		*tp,
	struct myxfs_log_item		*intent,
	struct myxfs_log_item		*done_item)
{
	struct myxfs_bui_log_item		*buip;
	struct myxfs_map_extent		*map;
	unsigned int			count;

	count = BUI_ITEM(intent)->bui_format.bui_nextents;
	map = BUI_ITEM(intent)->bui_format.bui_extents;

	buip = myxfs_bui_init(tp->t_mountp);
	memcpy(buip->bui_format.bui_extents, map, count * sizeof(*map));
	atomic_set(&buip->bui_next_extent, count);

	return &buip->bui_item;
}

const struct myxfs_defer_op_type myxfs_bmap_update_defer_type = {
	.name		= "bmap",
	.max_items	= MYXFS_BUI_MAX_FAST_EXTENTS,
	.create_intent	= myxfs_bmap_update_create_intent,
	.abort_intent	= myxfs_bmap_update_abort_intent,
	.create_done	= myxfs_bmap_update_create_done,
	.finish_item	= myxfs_bmap_update_finish_item,
	.cancel_item	= myxfs_bmap_update_cancel_item,
	.recover_work	= myxfs_bmap_recover_work,
	.relog_intent	= myxfs_bmap_relog_intent,
};

STATIC bool
myxfs_bui_item_match(
	struct myxfs_log_item	*lip,
	uint64_t		intent_id)
{
	return BUI_ITEM(lip)->bui_format.bui_id == intent_id;
}

static const struct myxfs_item_ops myxfs_bui_item_ops = {
	.flags		= MYXFS_ITEM_INTENT,
	.iop_size	= myxfs_bui_item_size,
	.iop_format	= myxfs_bui_item_format,
	.iop_unpin	= myxfs_bui_item_unpin,
	.iop_release	= myxfs_bui_item_release,
	.iop_match	= myxfs_bui_item_match,
};

static inline void
myxfs_bui_copy_format(
	struct myxfs_bui_log_format	*dst,
	const struct myxfs_bui_log_format	*src)
{
	unsigned int			i;

	memcpy(dst, src, offsetof(struct myxfs_bui_log_format, bui_extents));

	for (i = 0; i < src->bui_nextents; i++)
		memcpy(&dst->bui_extents[i], &src->bui_extents[i],
				sizeof(struct myxfs_map_extent));
}

/*
 * This routine is called to create an in-core extent bmap update
 * item from the bui format structure which was logged on disk.
 * It allocates an in-core bui, copies the extents from the format
 * structure into it, and adds the bui to the AIL with the given
 * LSN.
 */
STATIC int
xlog_recover_bui_commit_pass2(
	struct xlog			*log,
	struct list_head		*buffer_list,
	struct xlog_recover_item	*item,
	myxfs_lsn_t			lsn)
{
	struct myxfs_mount		*mp = log->l_mp;
	struct myxfs_bui_log_item		*buip;
	struct myxfs_bui_log_format	*bui_formatp;
	size_t				len;

	bui_formatp = item->ri_buf[0].i_addr;

	if (item->ri_buf[0].i_len < myxfs_bui_log_format_sizeof(0)) {
		MYXFS_CORRUPTION_ERROR(__func__, MYXFS_ERRLEVEL_LOW, mp,
				item->ri_buf[0].i_addr, item->ri_buf[0].i_len);
		return -EFSCORRUPTED;
	}

	if (bui_formatp->bui_nextents != MYXFS_BUI_MAX_FAST_EXTENTS) {
		MYXFS_CORRUPTION_ERROR(__func__, MYXFS_ERRLEVEL_LOW, mp,
				item->ri_buf[0].i_addr, item->ri_buf[0].i_len);
		return -EFSCORRUPTED;
	}

	len = myxfs_bui_log_format_sizeof(bui_formatp->bui_nextents);
	if (item->ri_buf[0].i_len != len) {
		MYXFS_CORRUPTION_ERROR(__func__, MYXFS_ERRLEVEL_LOW, mp,
				item->ri_buf[0].i_addr, item->ri_buf[0].i_len);
		return -EFSCORRUPTED;
	}

	buip = myxfs_bui_init(mp);
	myxfs_bui_copy_format(&buip->bui_format, bui_formatp);
	atomic_set(&buip->bui_next_extent, bui_formatp->bui_nextents);

	xlog_recover_intent_item(log, &buip->bui_item, lsn,
			&myxfs_bmap_update_defer_type);
	return 0;
}

const struct xlog_recover_item_ops xlog_bui_item_ops = {
	.item_type		= MYXFS_LI_BUI,
	.commit_pass2		= xlog_recover_bui_commit_pass2,
};

/*
 * This routine is called when an BUD format structure is found in a committed
 * transaction in the log. Its purpose is to cancel the corresponding BUI if it
 * was still in the log. To do this it searches the AIL for the BUI with an id
 * equal to that in the BUD format structure. If we find it we drop the BUD
 * reference, which removes the BUI from the AIL and frees it.
 */
STATIC int
xlog_recover_bud_commit_pass2(
	struct xlog			*log,
	struct list_head		*buffer_list,
	struct xlog_recover_item	*item,
	myxfs_lsn_t			lsn)
{
	struct myxfs_bud_log_format	*bud_formatp;

	bud_formatp = item->ri_buf[0].i_addr;
	if (item->ri_buf[0].i_len != sizeof(struct myxfs_bud_log_format)) {
		MYXFS_CORRUPTION_ERROR(__func__, MYXFS_ERRLEVEL_LOW, log->l_mp,
				item->ri_buf[0].i_addr, item->ri_buf[0].i_len);
		return -EFSCORRUPTED;
	}

	xlog_recover_release_intent(log, MYXFS_LI_BUI, bud_formatp->bud_bui_id);
	return 0;
}

const struct xlog_recover_item_ops xlog_bud_item_ops = {
	.item_type		= MYXFS_LI_BUD,
	.commit_pass2		= xlog_recover_bud_commit_pass2,
};
