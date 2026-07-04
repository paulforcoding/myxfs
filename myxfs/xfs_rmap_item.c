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
#include "xfs_trans.h"
#include "xfs_trans_priv.h"
#include "xfs_rmap_item.h"
#include "xfs_log.h"
#include "xfs_rmap.h"
#include "xfs_error.h"
#include "xfs_log_priv.h"
#include "xfs_log_recover.h"
#include "xfs_ag.h"
#include "xfs_btree.h"
#include "xfs_trace.h"

struct kmem_cache	*myxfs_rui_cache;
struct kmem_cache	*myxfs_rud_cache;

static const struct myxfs_item_ops myxfs_rui_item_ops;

static inline struct myxfs_rui_log_item *RUI_ITEM(struct myxfs_log_item *lip)
{
	return container_of(lip, struct myxfs_rui_log_item, rui_item);
}

STATIC void
myxfs_rui_item_free(
	struct myxfs_rui_log_item	*ruip)
{
	kvfree(ruip->rui_item.li_lv_shadow);
	if (ruip->rui_format.rui_nextents > MYXFS_RUI_MAX_FAST_EXTENTS)
		kfree(ruip);
	else
		kmem_cache_free(myxfs_rui_cache, ruip);
}

/*
 * Freeing the RUI requires that we remove it from the AIL if it has already
 * been placed there. However, the RUI may not yet have been placed in the AIL
 * when called by myxfs_rui_release() from RUD processing due to the ordering of
 * committed vs unpin operations in bulk insert operations. Hence the reference
 * count to ensure only the last caller frees the RUI.
 */
STATIC void
myxfs_rui_release(
	struct myxfs_rui_log_item	*ruip)
{
	ASSERT(atomic_read(&ruip->rui_refcount) > 0);
	if (!atomic_dec_and_test(&ruip->rui_refcount))
		return;

	myxfs_trans_ail_delete(&ruip->rui_item, 0);
	myxfs_rui_item_free(ruip);
}

STATIC void
myxfs_rui_item_size(
	struct myxfs_log_item	*lip,
	int			*nvecs,
	int			*nbytes)
{
	struct myxfs_rui_log_item	*ruip = RUI_ITEM(lip);

	*nvecs += 1;
	*nbytes += myxfs_rui_log_format_sizeof(ruip->rui_format.rui_nextents);
}

/*
 * This is called to fill in the vector of log iovecs for the
 * given rui log item. We use only 1 iovec, and we point that
 * at the rui_log_format structure embedded in the rui item.
 * It is at this point that we assert that all of the extent
 * slots in the rui item have been filled.
 */
STATIC void
myxfs_rui_item_format(
	struct myxfs_log_item	*lip,
	struct myxfs_log_vec	*lv)
{
	struct myxfs_rui_log_item	*ruip = RUI_ITEM(lip);
	struct myxfs_log_iovec	*vecp = NULL;

	ASSERT(atomic_read(&ruip->rui_next_extent) ==
			ruip->rui_format.rui_nextents);

	ruip->rui_format.rui_type = MYXFS_LI_RUI;
	ruip->rui_format.rui_size = 1;

	xlog_copy_iovec(lv, &vecp, XLOG_REG_TYPE_RUI_FORMAT, &ruip->rui_format,
			myxfs_rui_log_format_sizeof(ruip->rui_format.rui_nextents));
}

/*
 * The unpin operation is the last place an RUI is manipulated in the log. It is
 * either inserted in the AIL or aborted in the event of a log I/O error. In
 * either case, the RUI transaction has been successfully committed to make it
 * this far. Therefore, we expect whoever committed the RUI to either construct
 * and commit the RUD or drop the RUD's reference in the event of error. Simply
 * drop the log's RUI reference now that the log is done with it.
 */
STATIC void
myxfs_rui_item_unpin(
	struct myxfs_log_item	*lip,
	int			remove)
{
	struct myxfs_rui_log_item	*ruip = RUI_ITEM(lip);

	myxfs_rui_release(ruip);
}

/*
 * The RUI has been either committed or aborted if the transaction has been
 * cancelled. If the transaction was cancelled, an RUD isn't going to be
 * constructed and thus we free the RUI here directly.
 */
STATIC void
myxfs_rui_item_release(
	struct myxfs_log_item	*lip)
{
	myxfs_rui_release(RUI_ITEM(lip));
}

/*
 * Allocate and initialize an rui item with the given number of extents.
 */
STATIC struct myxfs_rui_log_item *
myxfs_rui_init(
	struct myxfs_mount		*mp,
	uint				nextents)

{
	struct myxfs_rui_log_item		*ruip;

	ASSERT(nextents > 0);
	if (nextents > MYXFS_RUI_MAX_FAST_EXTENTS)
		ruip = kzalloc(myxfs_rui_log_item_sizeof(nextents),
				GFP_KERNEL | __GFP_NOFAIL);
	else
		ruip = kmem_cache_zalloc(myxfs_rui_cache,
					 GFP_KERNEL | __GFP_NOFAIL);

	myxfs_log_item_init(mp, &ruip->rui_item, MYXFS_LI_RUI, &myxfs_rui_item_ops);
	ruip->rui_format.rui_nextents = nextents;
	ruip->rui_format.rui_id = (uintptr_t)(void *)ruip;
	atomic_set(&ruip->rui_next_extent, 0);
	atomic_set(&ruip->rui_refcount, 2);

	return ruip;
}

static inline struct myxfs_rud_log_item *RUD_ITEM(struct myxfs_log_item *lip)
{
	return container_of(lip, struct myxfs_rud_log_item, rud_item);
}

STATIC void
myxfs_rud_item_size(
	struct myxfs_log_item	*lip,
	int			*nvecs,
	int			*nbytes)
{
	*nvecs += 1;
	*nbytes += sizeof(struct myxfs_rud_log_format);
}

/*
 * This is called to fill in the vector of log iovecs for the
 * given rud log item. We use only 1 iovec, and we point that
 * at the rud_log_format structure embedded in the rud item.
 * It is at this point that we assert that all of the extent
 * slots in the rud item have been filled.
 */
STATIC void
myxfs_rud_item_format(
	struct myxfs_log_item	*lip,
	struct myxfs_log_vec	*lv)
{
	struct myxfs_rud_log_item	*rudp = RUD_ITEM(lip);
	struct myxfs_log_iovec	*vecp = NULL;

	rudp->rud_format.rud_type = MYXFS_LI_RUD;
	rudp->rud_format.rud_size = 1;

	xlog_copy_iovec(lv, &vecp, XLOG_REG_TYPE_RUD_FORMAT, &rudp->rud_format,
			sizeof(struct myxfs_rud_log_format));
}

/*
 * The RUD is either committed or aborted if the transaction is cancelled. If
 * the transaction is cancelled, drop our reference to the RUI and free the
 * RUD.
 */
STATIC void
myxfs_rud_item_release(
	struct myxfs_log_item	*lip)
{
	struct myxfs_rud_log_item	*rudp = RUD_ITEM(lip);

	myxfs_rui_release(rudp->rud_ruip);
	kvfree(rudp->rud_item.li_lv_shadow);
	kmem_cache_free(myxfs_rud_cache, rudp);
}

static struct myxfs_log_item *
myxfs_rud_item_intent(
	struct myxfs_log_item	*lip)
{
	return &RUD_ITEM(lip)->rud_ruip->rui_item;
}

static const struct myxfs_item_ops myxfs_rud_item_ops = {
	.flags		= MYXFS_ITEM_RELEASE_WHEN_COMMITTED |
			  MYXFS_ITEM_INTENT_DONE,
	.iop_size	= myxfs_rud_item_size,
	.iop_format	= myxfs_rud_item_format,
	.iop_release	= myxfs_rud_item_release,
	.iop_intent	= myxfs_rud_item_intent,
};

static inline struct myxfs_rmap_intent *ri_entry(const struct list_head *e)
{
	return list_entry(e, struct myxfs_rmap_intent, ri_list);
}

/* Sort rmap intents by AG. */
static int
myxfs_rmap_update_diff_items(
	void				*priv,
	const struct list_head		*a,
	const struct list_head		*b)
{
	struct myxfs_rmap_intent		*ra = ri_entry(a);
	struct myxfs_rmap_intent		*rb = ri_entry(b);

	return ra->ri_group->xg_gno - rb->ri_group->xg_gno;
}

/* Log rmap updates in the intent item. */
STATIC void
myxfs_rmap_update_log_item(
	struct myxfs_trans		*tp,
	struct myxfs_rui_log_item		*ruip,
	struct myxfs_rmap_intent		*ri)
{
	uint				next_extent;
	struct myxfs_map_extent		*map;

	/*
	 * atomic_inc_return gives us the value after the increment;
	 * we want to use it as an array index so we need to subtract 1 from
	 * it.
	 */
	next_extent = atomic_inc_return(&ruip->rui_next_extent) - 1;
	ASSERT(next_extent < ruip->rui_format.rui_nextents);
	map = &ruip->rui_format.rui_extents[next_extent];
	map->me_owner = ri->ri_owner;
	map->me_startblock = ri->ri_bmap.br_startblock;
	map->me_startoff = ri->ri_bmap.br_startoff;
	map->me_len = ri->ri_bmap.br_blockcount;

	map->me_flags = 0;
	if (ri->ri_bmap.br_state == MYXFS_EXT_UNWRITTEN)
		map->me_flags |= MYXFS_RMAP_EXTENT_UNWRITTEN;
	if (ri->ri_whichfork == MYXFS_ATTR_FORK)
		map->me_flags |= MYXFS_RMAP_EXTENT_ATTR_FORK;
	switch (ri->ri_type) {
	case MYXFS_RMAP_MAP:
		map->me_flags |= MYXFS_RMAP_EXTENT_MAP;
		break;
	case MYXFS_RMAP_MAP_SHARED:
		map->me_flags |= MYXFS_RMAP_EXTENT_MAP_SHARED;
		break;
	case MYXFS_RMAP_UNMAP:
		map->me_flags |= MYXFS_RMAP_EXTENT_UNMAP;
		break;
	case MYXFS_RMAP_UNMAP_SHARED:
		map->me_flags |= MYXFS_RMAP_EXTENT_UNMAP_SHARED;
		break;
	case MYXFS_RMAP_CONVERT:
		map->me_flags |= MYXFS_RMAP_EXTENT_CONVERT;
		break;
	case MYXFS_RMAP_CONVERT_SHARED:
		map->me_flags |= MYXFS_RMAP_EXTENT_CONVERT_SHARED;
		break;
	case MYXFS_RMAP_ALLOC:
		map->me_flags |= MYXFS_RMAP_EXTENT_ALLOC;
		break;
	case MYXFS_RMAP_FREE:
		map->me_flags |= MYXFS_RMAP_EXTENT_FREE;
		break;
	default:
		ASSERT(0);
	}
}

static struct myxfs_log_item *
myxfs_rmap_update_create_intent(
	struct myxfs_trans		*tp,
	struct list_head		*items,
	unsigned int			count,
	bool				sort)
{
	struct myxfs_mount		*mp = tp->t_mountp;
	struct myxfs_rui_log_item		*ruip = myxfs_rui_init(mp, count);
	struct myxfs_rmap_intent		*ri;

	ASSERT(count > 0);

	if (sort)
		list_sort(mp, items, myxfs_rmap_update_diff_items);
	list_for_each_entry(ri, items, ri_list)
		myxfs_rmap_update_log_item(tp, ruip, ri);
	return &ruip->rui_item;
}

/* Get an RUD so we can process all the deferred rmap updates. */
static struct myxfs_log_item *
myxfs_rmap_update_create_done(
	struct myxfs_trans		*tp,
	struct myxfs_log_item		*intent,
	unsigned int			count)
{
	struct myxfs_rui_log_item		*ruip = RUI_ITEM(intent);
	struct myxfs_rud_log_item		*rudp;

	rudp = kmem_cache_zalloc(myxfs_rud_cache, GFP_KERNEL | __GFP_NOFAIL);
	myxfs_log_item_init(tp->t_mountp, &rudp->rud_item, MYXFS_LI_RUD,
			  &myxfs_rud_item_ops);
	rudp->rud_ruip = ruip;
	rudp->rud_format.rud_rui_id = ruip->rui_format.rui_id;

	return &rudp->rud_item;
}

/* Add this deferred RUI to the transaction. */
void
myxfs_rmap_defer_add(
	struct myxfs_trans	*tp,
	struct myxfs_rmap_intent	*ri)
{
	struct myxfs_mount	*mp = tp->t_mountp;

	trace_myxfs_rmap_defer(mp, ri);

	ri->ri_group = myxfs_group_intent_get(mp, ri->ri_bmap.br_startblock,
			XG_TYPE_AG);
	myxfs_defer_add(tp, &ri->ri_list, &myxfs_rmap_update_defer_type);
}

/* Cancel a deferred rmap update. */
STATIC void
myxfs_rmap_update_cancel_item(
	struct list_head		*item)
{
	struct myxfs_rmap_intent		*ri = ri_entry(item);

	myxfs_group_intent_put(ri->ri_group);
	kmem_cache_free(myxfs_rmap_intent_cache, ri);
}

/* Process a deferred rmap update. */
STATIC int
myxfs_rmap_update_finish_item(
	struct myxfs_trans		*tp,
	struct myxfs_log_item		*done,
	struct list_head		*item,
	struct myxfs_btree_cur		**state)
{
	struct myxfs_rmap_intent		*ri = ri_entry(item);
	int				error;

	error = myxfs_rmap_finish_one(tp, ri, state);

	myxfs_rmap_update_cancel_item(item);
	return error;
}

/* Clean up after calling myxfs_rmap_finish_one. */
STATIC void
myxfs_rmap_finish_one_cleanup(
	struct myxfs_trans	*tp,
	struct myxfs_btree_cur	*rcur,
	int			error)
{
	struct myxfs_buf		*agbp = NULL;

	if (rcur == NULL)
		return;
	agbp = rcur->bc_ag.agbp;
	myxfs_btree_del_cursor(rcur, error);
	if (error && agbp)
		myxfs_trans_brelse(tp, agbp);
}

/* Abort all pending RUIs. */
STATIC void
myxfs_rmap_update_abort_intent(
	struct myxfs_log_item	*intent)
{
	myxfs_rui_release(RUI_ITEM(intent));
}

/* Is this recovered RUI ok? */
static inline bool
myxfs_rui_validate_map(
	struct myxfs_mount		*mp,
	struct myxfs_map_extent		*map)
{
	if (!myxfs_has_rmapbt(mp))
		return false;

	if (map->me_flags & ~MYXFS_RMAP_EXTENT_FLAGS)
		return false;

	switch (map->me_flags & MYXFS_RMAP_EXTENT_TYPE_MASK) {
	case MYXFS_RMAP_EXTENT_MAP:
	case MYXFS_RMAP_EXTENT_MAP_SHARED:
	case MYXFS_RMAP_EXTENT_UNMAP:
	case MYXFS_RMAP_EXTENT_UNMAP_SHARED:
	case MYXFS_RMAP_EXTENT_CONVERT:
	case MYXFS_RMAP_EXTENT_CONVERT_SHARED:
	case MYXFS_RMAP_EXTENT_ALLOC:
	case MYXFS_RMAP_EXTENT_FREE:
		break;
	default:
		return false;
	}

	if (!MYXFS_RMAP_NON_INODE_OWNER(map->me_owner) &&
	    !myxfs_verify_ino(mp, map->me_owner))
		return false;

	if (!myxfs_verify_fileext(mp, map->me_startoff, map->me_len))
		return false;

	return myxfs_verify_fsbext(mp, map->me_startblock, map->me_len);
}

static inline void
myxfs_rui_recover_work(
	struct myxfs_mount		*mp,
	struct myxfs_defer_pending	*dfp,
	const struct myxfs_map_extent	*map)
{
	struct myxfs_rmap_intent		*ri;

	ri = kmem_cache_alloc(myxfs_rmap_intent_cache, GFP_KERNEL | __GFP_NOFAIL);

	switch (map->me_flags & MYXFS_RMAP_EXTENT_TYPE_MASK) {
	case MYXFS_RMAP_EXTENT_MAP:
		ri->ri_type = MYXFS_RMAP_MAP;
		break;
	case MYXFS_RMAP_EXTENT_MAP_SHARED:
		ri->ri_type = MYXFS_RMAP_MAP_SHARED;
		break;
	case MYXFS_RMAP_EXTENT_UNMAP:
		ri->ri_type = MYXFS_RMAP_UNMAP;
		break;
	case MYXFS_RMAP_EXTENT_UNMAP_SHARED:
		ri->ri_type = MYXFS_RMAP_UNMAP_SHARED;
		break;
	case MYXFS_RMAP_EXTENT_CONVERT:
		ri->ri_type = MYXFS_RMAP_CONVERT;
		break;
	case MYXFS_RMAP_EXTENT_CONVERT_SHARED:
		ri->ri_type = MYXFS_RMAP_CONVERT_SHARED;
		break;
	case MYXFS_RMAP_EXTENT_ALLOC:
		ri->ri_type = MYXFS_RMAP_ALLOC;
		break;
	case MYXFS_RMAP_EXTENT_FREE:
		ri->ri_type = MYXFS_RMAP_FREE;
		break;
	default:
		ASSERT(0);
		return;
	}

	ri->ri_owner = map->me_owner;
	ri->ri_whichfork = (map->me_flags & MYXFS_RMAP_EXTENT_ATTR_FORK) ?
			MYXFS_ATTR_FORK : MYXFS_DATA_FORK;
	ri->ri_bmap.br_startblock = map->me_startblock;
	ri->ri_bmap.br_startoff = map->me_startoff;
	ri->ri_bmap.br_blockcount = map->me_len;
	ri->ri_bmap.br_state = (map->me_flags & MYXFS_RMAP_EXTENT_UNWRITTEN) ?
			MYXFS_EXT_UNWRITTEN : MYXFS_EXT_NORM;
	ri->ri_group = myxfs_group_intent_get(mp, map->me_startblock, XG_TYPE_AG);

	myxfs_defer_add_item(dfp, &ri->ri_list);
}

/*
 * Process an rmap update intent item that was recovered from the log.
 * We need to update the rmapbt.
 */
STATIC int
myxfs_rmap_recover_work(
	struct myxfs_defer_pending	*dfp,
	struct list_head		*capture_list)
{
	struct myxfs_trans_res		resv;
	struct myxfs_log_item		*lip = dfp->dfp_intent;
	struct myxfs_rui_log_item		*ruip = RUI_ITEM(lip);
	struct myxfs_trans		*tp;
	struct myxfs_mount		*mp = lip->li_log->l_mp;
	int				i;
	int				error = 0;

	/*
	 * First check the validity of the extents described by the
	 * RUI.  If any are bad, then assume that all are bad and
	 * just toss the RUI.
	 */
	for (i = 0; i < ruip->rui_format.rui_nextents; i++) {
		if (!myxfs_rui_validate_map(mp,
					&ruip->rui_format.rui_extents[i])) {
			MYXFS_CORRUPTION_ERROR(__func__, MYXFS_ERRLEVEL_LOW, mp,
					&ruip->rui_format,
					sizeof(ruip->rui_format));
			return -EFSCORRUPTED;
		}

		myxfs_rui_recover_work(mp, dfp, &ruip->rui_format.rui_extents[i]);
	}

	resv = xlog_recover_resv(&M_RES(mp)->tr_itruncate);
	error = myxfs_trans_alloc(mp, &resv, mp->m_rmap_maxlevels, 0,
			MYXFS_TRANS_RESERVE, &tp);
	if (error)
		return error;

	error = xlog_recover_finish_intent(tp, dfp);
	if (error == -EFSCORRUPTED)
		MYXFS_CORRUPTION_ERROR(__func__, MYXFS_ERRLEVEL_LOW, mp,
				&ruip->rui_format,
				sizeof(ruip->rui_format));
	if (error)
		goto abort_error;

	return myxfs_defer_ops_capture_and_commit(tp, capture_list);

abort_error:
	myxfs_trans_cancel(tp);
	return error;
}

/* Relog an intent item to push the log tail forward. */
static struct myxfs_log_item *
myxfs_rmap_relog_intent(
	struct myxfs_trans		*tp,
	struct myxfs_log_item		*intent,
	struct myxfs_log_item		*done_item)
{
	struct myxfs_rui_log_item		*ruip;
	struct myxfs_map_extent		*map;
	unsigned int			count;

	count = RUI_ITEM(intent)->rui_format.rui_nextents;
	map = RUI_ITEM(intent)->rui_format.rui_extents;

	ruip = myxfs_rui_init(tp->t_mountp, count);
	memcpy(ruip->rui_format.rui_extents, map, count * sizeof(*map));
	atomic_set(&ruip->rui_next_extent, count);

	return &ruip->rui_item;
}

const struct myxfs_defer_op_type myxfs_rmap_update_defer_type = {
	.name		= "rmap",
	.max_items	= MYXFS_RUI_MAX_FAST_EXTENTS,
	.create_intent	= myxfs_rmap_update_create_intent,
	.abort_intent	= myxfs_rmap_update_abort_intent,
	.create_done	= myxfs_rmap_update_create_done,
	.finish_item	= myxfs_rmap_update_finish_item,
	.finish_cleanup = myxfs_rmap_finish_one_cleanup,
	.cancel_item	= myxfs_rmap_update_cancel_item,
	.recover_work	= myxfs_rmap_recover_work,
	.relog_intent	= myxfs_rmap_relog_intent,
};

STATIC bool
myxfs_rui_item_match(
	struct myxfs_log_item	*lip,
	uint64_t		intent_id)
{
	return RUI_ITEM(lip)->rui_format.rui_id == intent_id;
}

static const struct myxfs_item_ops myxfs_rui_item_ops = {
	.flags		= MYXFS_ITEM_INTENT,
	.iop_size	= myxfs_rui_item_size,
	.iop_format	= myxfs_rui_item_format,
	.iop_unpin	= myxfs_rui_item_unpin,
	.iop_release	= myxfs_rui_item_release,
	.iop_match	= myxfs_rui_item_match,
};

static inline void
myxfs_rui_copy_format(
	struct myxfs_rui_log_format	*dst,
	const struct myxfs_rui_log_format	*src)
{
	unsigned int			i;

	memcpy(dst, src, offsetof(struct myxfs_rui_log_format, rui_extents));

	for (i = 0; i < src->rui_nextents; i++)
		memcpy(&dst->rui_extents[i], &src->rui_extents[i],
				sizeof(struct myxfs_map_extent));
}

/*
 * This routine is called to create an in-core extent rmap update
 * item from the rui format structure which was logged on disk.
 * It allocates an in-core rui, copies the extents from the format
 * structure into it, and adds the rui to the AIL with the given
 * LSN.
 */
STATIC int
xlog_recover_rui_commit_pass2(
	struct xlog			*log,
	struct list_head		*buffer_list,
	struct xlog_recover_item	*item,
	myxfs_lsn_t			lsn)
{
	struct myxfs_mount		*mp = log->l_mp;
	struct myxfs_rui_log_item		*ruip;
	struct myxfs_rui_log_format	*rui_formatp;
	size_t				len;

	rui_formatp = item->ri_buf[0].i_addr;

	if (item->ri_buf[0].i_len < myxfs_rui_log_format_sizeof(0)) {
		MYXFS_CORRUPTION_ERROR(__func__, MYXFS_ERRLEVEL_LOW, mp,
				item->ri_buf[0].i_addr, item->ri_buf[0].i_len);
		return -EFSCORRUPTED;
	}

	len = myxfs_rui_log_format_sizeof(rui_formatp->rui_nextents);
	if (item->ri_buf[0].i_len != len) {
		MYXFS_CORRUPTION_ERROR(__func__, MYXFS_ERRLEVEL_LOW, mp,
				item->ri_buf[0].i_addr, item->ri_buf[0].i_len);
		return -EFSCORRUPTED;
	}

	ruip = myxfs_rui_init(mp, rui_formatp->rui_nextents);
	myxfs_rui_copy_format(&ruip->rui_format, rui_formatp);
	atomic_set(&ruip->rui_next_extent, rui_formatp->rui_nextents);

	xlog_recover_intent_item(log, &ruip->rui_item, lsn,
			&myxfs_rmap_update_defer_type);
	return 0;
}

const struct xlog_recover_item_ops xlog_rui_item_ops = {
	.item_type		= MYXFS_LI_RUI,
	.commit_pass2		= xlog_recover_rui_commit_pass2,
};

/*
 * This routine is called when an RUD format structure is found in a committed
 * transaction in the log. Its purpose is to cancel the corresponding RUI if it
 * was still in the log. To do this it searches the AIL for the RUI with an id
 * equal to that in the RUD format structure. If we find it we drop the RUD
 * reference, which removes the RUI from the AIL and frees it.
 */
STATIC int
xlog_recover_rud_commit_pass2(
	struct xlog			*log,
	struct list_head		*buffer_list,
	struct xlog_recover_item	*item,
	myxfs_lsn_t			lsn)
{
	struct myxfs_rud_log_format	*rud_formatp;

	rud_formatp = item->ri_buf[0].i_addr;
	if (item->ri_buf[0].i_len != sizeof(struct myxfs_rud_log_format)) {
		MYXFS_CORRUPTION_ERROR(__func__, MYXFS_ERRLEVEL_LOW, log->l_mp,
				rud_formatp, item->ri_buf[0].i_len);
		return -EFSCORRUPTED;
	}

	xlog_recover_release_intent(log, MYXFS_LI_RUI, rud_formatp->rud_rui_id);
	return 0;
}

const struct xlog_recover_item_ops xlog_rud_item_ops = {
	.item_type		= MYXFS_LI_RUD,
	.commit_pass2		= xlog_recover_rud_commit_pass2,
};
