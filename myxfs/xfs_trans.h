// SPDX-License-Identifier: GPL-2.0
/*
 * Copyright (c) 2000-2002,2005 Silicon Graphics, Inc.
 * All Rights Reserved.
 */
#ifndef	__MYXFS_TRANS_H__
#define	__MYXFS_TRANS_H__

/* kernel only transaction subsystem defines */

struct xlog;
struct myxfs_buf;
struct myxfs_buftarg;
struct myxfs_efd_log_item;
struct myxfs_efi_log_item;
struct myxfs_inode;
struct myxfs_item_ops;
struct myxfs_log_iovec;
struct myxfs_mount;
struct myxfs_trans;
struct myxfs_trans_res;
struct myxfs_dquot_acct;
struct myxfs_rud_log_item;
struct myxfs_rui_log_item;
struct myxfs_btree_cur;
struct myxfs_cui_log_item;
struct myxfs_cud_log_item;
struct myxfs_bui_log_item;
struct myxfs_bud_log_item;

struct myxfs_log_item {
	struct list_head		li_ail;		/* AIL pointers */
	struct list_head		li_trans;	/* transaction list */
	myxfs_lsn_t			li_lsn;		/* last on-disk lsn */
	struct xlog			*li_log;
	struct myxfs_ail			*li_ailp;	/* ptr to AIL */
	uint				li_type;	/* item type */
	unsigned long			li_flags;	/* misc flags */
	struct myxfs_buf			*li_buf;	/* real buffer pointer */
	struct list_head		li_bio_list;	/* buffer item list */
	const struct myxfs_item_ops	*li_ops;	/* function list */

	/* delayed logging */
	struct list_head		li_cil;		/* CIL pointers */
	struct myxfs_log_vec		*li_lv;		/* active log vector */
	struct myxfs_log_vec		*li_lv_shadow;	/* standby vector */
	myxfs_csn_t			li_seq;		/* CIL commit seq */
	uint32_t			li_order_id;	/* CIL commit order */
};

/*
 * li_flags use the (set/test/clear)_bit atomic interfaces because updates can
 * race with each other and we don't want to have to use the AIL lock to
 * serialise all updates.
 */
#define	MYXFS_LI_IN_AIL	0
#define	MYXFS_LI_ABORTED	1
#define	MYXFS_LI_FAILED	2
#define	MYXFS_LI_DIRTY	3
#define	MYXFS_LI_WHITEOUT	4
#define	MYXFS_LI_FLUSHING	5

#define MYXFS_LI_FLAGS \
	{ (1u << MYXFS_LI_IN_AIL),	"IN_AIL" }, \
	{ (1u << MYXFS_LI_ABORTED),	"ABORTED" }, \
	{ (1u << MYXFS_LI_FAILED),	"FAILED" }, \
	{ (1u << MYXFS_LI_DIRTY),		"DIRTY" }, \
	{ (1u << MYXFS_LI_WHITEOUT),	"WHITEOUT" }, \
	{ (1u << MYXFS_LI_FLUSHING),	"FLUSHING" }

struct myxfs_item_ops {
	unsigned flags;
	void (*iop_size)(struct myxfs_log_item *, int *, int *);
	void (*iop_format)(struct myxfs_log_item *, struct myxfs_log_vec *);
	void (*iop_pin)(struct myxfs_log_item *);
	void (*iop_unpin)(struct myxfs_log_item *, int remove);
	uint64_t (*iop_sort)(struct myxfs_log_item *lip);
	int (*iop_precommit)(struct myxfs_trans *tp, struct myxfs_log_item *lip);
	void (*iop_committing)(struct myxfs_log_item *lip, myxfs_csn_t seq);
	myxfs_lsn_t (*iop_committed)(struct myxfs_log_item *, myxfs_lsn_t);
	uint (*iop_push)(struct myxfs_log_item *, struct list_head *);
	void (*iop_release)(struct myxfs_log_item *);
	bool (*iop_match)(struct myxfs_log_item *item, uint64_t id);
	struct myxfs_log_item *(*iop_intent)(struct myxfs_log_item *intent_done);
};

/*
 * Log item ops flags
 */
/*
 * Release the log item when the journal commits instead of inserting into the
 * AIL for writeback tracking and/or log tail pinning.
 */
#define MYXFS_ITEM_RELEASE_WHEN_COMMITTED	(1 << 0)
#define MYXFS_ITEM_INTENT			(1 << 1)
#define MYXFS_ITEM_INTENT_DONE		(1 << 2)

static inline bool
xlog_item_is_intent(struct myxfs_log_item *lip)
{
	return lip->li_ops->flags & MYXFS_ITEM_INTENT;
}

static inline bool
xlog_item_is_intent_done(struct myxfs_log_item *lip)
{
	return lip->li_ops->flags & MYXFS_ITEM_INTENT_DONE;
}

void	myxfs_log_item_init(struct myxfs_mount *mp, struct myxfs_log_item *item,
			  int type, const struct myxfs_item_ops *ops);

/*
 * Return values for the iop_push() routines.
 */
#define MYXFS_ITEM_SUCCESS	0
#define MYXFS_ITEM_PINNED		1
#define MYXFS_ITEM_LOCKED		2
#define MYXFS_ITEM_FLUSHING	3

/*
 * This is the structure maintained for every active transaction.
 */
typedef struct myxfs_trans {
	unsigned int		t_magic;	/* magic number */
	unsigned int		t_log_res;	/* amt of log space resvd */
	unsigned int		t_log_count;	/* count for perm log res */
	unsigned int		t_blk_res;	/* # of blocks resvd */
	unsigned int		t_blk_res_used;	/* # of resvd blocks used */
	unsigned int		t_rtx_res;	/* # of rt extents resvd */
	unsigned int		t_rtx_res_used;	/* # of resvd rt extents used */
	unsigned int		t_flags;	/* misc flags */
	myxfs_agnumber_t		t_highest_agno;	/* highest AGF locked */
	struct xlog_ticket	*t_ticket;	/* log mgr ticket */
	struct myxfs_mount	*t_mountp;	/* ptr to fs mount struct */
	struct myxfs_dquot_acct   *t_dqinfo;	/* acctg info for dquots */
	int64_t			t_icount_delta;	/* superblock icount change */
	int64_t			t_ifree_delta;	/* superblock ifree change */
	int64_t			t_fdblocks_delta; /* superblock fdblocks chg */
	int64_t			t_res_fdblocks_delta; /* on-disk only chg */
	int64_t			t_frextents_delta;/* superblock freextents chg*/
	int64_t			t_res_frextents_delta; /* on-disk only chg */
	int64_t			t_dblocks_delta;/* superblock dblocks change */
	int64_t			t_agcount_delta;/* superblock agcount change */
	int64_t			t_imaxpct_delta;/* superblock imaxpct change */
	int64_t			t_rextsize_delta;/* superblock rextsize chg */
	int64_t			t_rbmblocks_delta;/* superblock rbmblocks chg */
	int64_t			t_rblocks_delta;/* superblock rblocks change */
	int64_t			t_rextents_delta;/* superblocks rextents chg */
	int64_t			t_rextslog_delta;/* superblocks rextslog chg */
	int64_t			t_rgcount_delta; /* realtime group count */
	struct list_head	t_items;	/* log item descriptors */
	struct list_head	t_busy;		/* list of busy extents */
	struct list_head	t_dfops;	/* deferred operations */
	unsigned long		t_pflags;	/* saved process flags state */
} myxfs_trans_t;

/*
 * MYXFS transaction mechanism exported interfaces that are
 * actually macros.
 */
#define	myxfs_trans_set_sync(tp)		((tp)->t_flags |= MYXFS_TRANS_SYNC)

/*
 * MYXFS transaction mechanism exported interfaces.
 */
int		myxfs_trans_alloc(struct myxfs_mount *mp, struct myxfs_trans_res *resp,
			uint blocks, uint rtextents, uint flags,
			struct myxfs_trans **tpp);
int		myxfs_trans_reserve_more(struct myxfs_trans *tp,
			unsigned int blocks, unsigned int rtextents);
int		myxfs_trans_alloc_empty(struct myxfs_mount *mp,
			struct myxfs_trans **tpp);
void		myxfs_trans_mod_sb(myxfs_trans_t *, uint, int64_t);

int myxfs_trans_get_buf_map(struct myxfs_trans *tp, struct myxfs_buftarg *target,
		struct myxfs_buf_map *map, int nmaps, myxfs_buf_flags_t flags,
		struct myxfs_buf **bpp);

static inline int
myxfs_trans_get_buf(
	struct myxfs_trans	*tp,
	struct myxfs_buftarg	*target,
	myxfs_daddr_t		blkno,
	int			numblks,
	myxfs_buf_flags_t		flags,
	struct myxfs_buf		**bpp)
{
	DEFINE_SINGLE_BUF_MAP(map, blkno, numblks);
	return myxfs_trans_get_buf_map(tp, target, &map, 1, flags, bpp);
}

int		myxfs_trans_read_buf_map(struct myxfs_mount *mp,
				       struct myxfs_trans *tp,
				       struct myxfs_buftarg *target,
				       struct myxfs_buf_map *map, int nmaps,
				       myxfs_buf_flags_t flags,
				       struct myxfs_buf **bpp,
				       const struct myxfs_buf_ops *ops);

static inline int
myxfs_trans_read_buf(
	struct myxfs_mount	*mp,
	struct myxfs_trans	*tp,
	struct myxfs_buftarg	*target,
	myxfs_daddr_t		blkno,
	int			numblks,
	myxfs_buf_flags_t		flags,
	struct myxfs_buf		**bpp,
	const struct myxfs_buf_ops *ops)
{
	DEFINE_SINGLE_BUF_MAP(map, blkno, numblks);
	return myxfs_trans_read_buf_map(mp, tp, target, &map, 1,
				      flags, bpp, ops);
}

struct myxfs_buf	*myxfs_trans_getsb(struct myxfs_trans *);
struct myxfs_buf	*myxfs_trans_getrtsb(struct myxfs_trans *tp);

void		myxfs_trans_brelse(myxfs_trans_t *, struct myxfs_buf *);
void		myxfs_trans_bjoin(myxfs_trans_t *, struct myxfs_buf *);
void		myxfs_trans_bdetach(struct myxfs_trans *tp, struct myxfs_buf *bp);
void		myxfs_trans_bhold(myxfs_trans_t *, struct myxfs_buf *);
void		myxfs_trans_bhold_release(myxfs_trans_t *, struct myxfs_buf *);
void		myxfs_trans_binval(myxfs_trans_t *, struct myxfs_buf *);
void		myxfs_trans_inode_buf(myxfs_trans_t *, struct myxfs_buf *);
void		myxfs_trans_stale_inode_buf(myxfs_trans_t *, struct myxfs_buf *);
bool		myxfs_trans_ordered_buf(myxfs_trans_t *, struct myxfs_buf *);
void		myxfs_trans_dquot_buf(myxfs_trans_t *, struct myxfs_buf *, uint);
void		myxfs_trans_inode_alloc_buf(myxfs_trans_t *, struct myxfs_buf *);
void		myxfs_trans_ijoin(struct myxfs_trans *, struct myxfs_inode *, uint);
void		myxfs_trans_log_buf(struct myxfs_trans *, struct myxfs_buf *, uint,
				  uint);
void		myxfs_trans_dirty_buf(struct myxfs_trans *, struct myxfs_buf *);
bool		myxfs_trans_buf_is_dirty(struct myxfs_buf *bp);
void		myxfs_trans_log_inode(myxfs_trans_t *, struct myxfs_inode *, uint);

int		myxfs_trans_commit(struct myxfs_trans *);
int		myxfs_trans_roll(struct myxfs_trans **);
int		myxfs_trans_roll_inode(struct myxfs_trans **, struct myxfs_inode *);
void		myxfs_trans_cancel(myxfs_trans_t *);
int		myxfs_trans_ail_init(struct myxfs_mount *);
void		myxfs_trans_ail_destroy(struct myxfs_mount *);

void		myxfs_trans_buf_set_type(struct myxfs_trans *, struct myxfs_buf *,
				       enum myxfs_blft);
void		myxfs_trans_buf_copy_type(struct myxfs_buf *dst_bp,
					struct myxfs_buf *src_bp);

extern struct kmem_cache	*myxfs_trans_cache;

struct myxfs_dquot;

int myxfs_trans_alloc_inode(struct myxfs_inode *ip, struct myxfs_trans_res *resv,
		unsigned int dblocks, unsigned int rblocks, bool force,
		struct myxfs_trans **tpp);
int myxfs_trans_reserve_more_inode(struct myxfs_trans *tp, struct myxfs_inode *ip,
		unsigned int dblocks, unsigned int rblocks, bool force_quota);
int myxfs_trans_alloc_icreate(struct myxfs_mount *mp, struct myxfs_trans_res *resv,
		struct myxfs_dquot *udqp, struct myxfs_dquot *gdqp,
		struct myxfs_dquot *pdqp, unsigned int dblocks,
		struct myxfs_trans **tpp);
int myxfs_trans_alloc_ichange(struct myxfs_inode *ip, struct myxfs_dquot *udqp,
		struct myxfs_dquot *gdqp, struct myxfs_dquot *pdqp, bool force,
		struct myxfs_trans **tpp);
int myxfs_trans_alloc_dir(struct myxfs_inode *dp, struct myxfs_trans_res *resv,
		struct myxfs_inode *ip, unsigned int *dblocks,
		struct myxfs_trans **tpp, int *nospace_error);

static inline void
myxfs_trans_set_context(
	struct myxfs_trans	*tp)
{
	tp->t_pflags = memalloc_nofs_save();
}

static inline void
myxfs_trans_clear_context(
	struct myxfs_trans	*tp)
{
	memalloc_nofs_restore(tp->t_pflags);
}

static inline void
myxfs_trans_switch_context(
	struct myxfs_trans	*old_tp,
	struct myxfs_trans	*new_tp)
{
	new_tp->t_pflags = old_tp->t_pflags;
	old_tp->t_pflags = 0;
}

#endif	/* __MYXFS_TRANS_H__ */
