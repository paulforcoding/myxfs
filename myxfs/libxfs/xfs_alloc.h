/* SPDX-License-Identifier: GPL-2.0 */
/*
 * Copyright (c) 2000-2002,2005 Silicon Graphics, Inc.
 * All Rights Reserved.
 */
#ifndef __MYXFS_ALLOC_H__
#define	__MYXFS_ALLOC_H__

struct myxfs_buf;
struct myxfs_btree_cur;
struct myxfs_mount;
struct myxfs_perag;
struct myxfs_trans;

extern struct workqueue_struct *myxfs_alloc_wq;

unsigned int myxfs_agfl_size(struct myxfs_mount *mp);

/*
 * Flags for myxfs_alloc_fix_freelist.
 */
#define	MYXFS_ALLOC_FLAG_TRYLOCK	(1U << 0)  /* use trylock for buffer locking */
#define	MYXFS_ALLOC_FLAG_FREEING	(1U << 1)  /* indicate caller is freeing extents*/
#define	MYXFS_ALLOC_FLAG_NORMAP	(1U << 2)  /* don't modify the rmapbt */
#define	MYXFS_ALLOC_FLAG_NOSHRINK	(1U << 3)  /* don't shrink the freelist */
#define	MYXFS_ALLOC_FLAG_CHECK	(1U << 4)  /* test only, don't modify args */
#define	MYXFS_ALLOC_FLAG_TRYFLUSH	(1U << 5)  /* don't wait in busy extent flush */

/*
 * Argument structure for myxfs_alloc routines.
 * This is turned into a structure to avoid having 20 arguments passed
 * down several levels of the stack.
 */
typedef struct myxfs_alloc_arg {
	struct myxfs_trans *tp;		/* transaction pointer */
	struct myxfs_mount *mp;		/* file system mount point */
	struct myxfs_buf	*agbp;		/* buffer for a.g. freelist header */
	struct myxfs_perag *pag;		/* per-ag struct for this agno */
	myxfs_fsblock_t	fsbno;		/* file system block number */
	myxfs_agnumber_t	agno;		/* allocation group number */
	myxfs_agblock_t	agbno;		/* allocation group-relative block # */
	myxfs_extlen_t	minlen;		/* minimum size of extent */
	myxfs_extlen_t	maxlen;		/* maximum size of extent */
	myxfs_extlen_t	mod;		/* mod value for extent size */
	myxfs_extlen_t	prod;		/* prod value for extent size */
	myxfs_extlen_t	minleft;	/* min blocks must be left after us */
	myxfs_extlen_t	total;		/* total blocks needed in xaction */
	myxfs_extlen_t	alignment;	/* align answer to multiple of this */
	myxfs_extlen_t	minalignslop;	/* slop for minlen+alignment calcs */
	myxfs_agblock_t	min_agbno;	/* set an agbno range for NEAR allocs */
	myxfs_agblock_t	max_agbno;	/* ... */
	myxfs_extlen_t	len;		/* output: actual size of extent */
	int		datatype;	/* mask defining data type treatment */
	char		wasdel;		/* set if allocation was prev delayed */
	char		wasfromfl;	/* set if allocation is from freelist */
	bool		alloc_minlen_only; /* allocate exact minlen extent */
	struct myxfs_owner_info	oinfo;	/* owner of blocks being allocated */
	enum myxfs_ag_resv_type	resv;	/* block reservation to use */
} myxfs_alloc_arg_t;

/*
 * Defines for datatype
 */
#define MYXFS_ALLOC_USERDATA		(1 << 0)/* allocation is for user data*/
#define MYXFS_ALLOC_INITIAL_USER_DATA	(1 << 1)/* special case start of file */
#define MYXFS_ALLOC_NOBUSY		(1 << 2)/* Busy extents not allowed */

/* freespace limit calculations */
unsigned int myxfs_alloc_set_aside(struct myxfs_mount *mp);
unsigned int myxfs_alloc_ag_max_usable(struct myxfs_mount *mp);

myxfs_extlen_t myxfs_alloc_longest_free_extent(struct myxfs_perag *pag,
		myxfs_extlen_t need, myxfs_extlen_t reserved);
unsigned int myxfs_alloc_min_freelist(struct myxfs_mount *mp,
		struct myxfs_perag *pag);
int myxfs_alloc_get_freelist(struct myxfs_perag *pag, struct myxfs_trans *tp,
		struct myxfs_buf *agfbp, myxfs_agblock_t *bnop, int	 btreeblk);
int myxfs_alloc_put_freelist(struct myxfs_perag *pag, struct myxfs_trans *tp,
		struct myxfs_buf *agfbp, struct myxfs_buf *agflbp,
		myxfs_agblock_t bno, int btreeblk);
int myxfs_free_ag_extent(struct myxfs_trans *tp, struct myxfs_buf *agbp,
		myxfs_agblock_t bno, myxfs_extlen_t len,
		const struct myxfs_owner_info *oinfo, enum myxfs_ag_resv_type type);

/*
 * Compute and fill in value of m_alloc_maxlevels.
 */
void
myxfs_alloc_compute_maxlevels(
	struct myxfs_mount	*mp);	/* file system mount structure */

/*
 * Log the given fields from the agf structure.
 */
void
myxfs_alloc_log_agf(
	struct myxfs_trans *tp,	/* transaction pointer */
	struct myxfs_buf	*bp,	/* buffer for a.g. freelist header */
	uint32_t	fields);/* mask of fields to be logged (MYXFS_AGF_...) */

/*
 * Allocate an extent anywhere in the specific AG given. If there is no
 * space matching the requirements in that AG, then the allocation will fail.
 */
int myxfs_alloc_vextent_this_ag(struct myxfs_alloc_arg *args, myxfs_agnumber_t agno);

/*
 * Allocate an extent as close to the target as possible. If there are not
 * viable candidates in the AG, then fail the allocation.
 */
int myxfs_alloc_vextent_near_bno(struct myxfs_alloc_arg *args,
		myxfs_fsblock_t target);

/*
 * Allocate an extent exactly at the target given. If this is not possible
 * then the allocation fails.
 */
int myxfs_alloc_vextent_exact_bno(struct myxfs_alloc_arg *args,
		myxfs_fsblock_t target);

/*
 * Best effort full filesystem allocation scan.
 *
 * Locality aware allocation will be attempted in the initial AG, but on failure
 * non-localised attempts will be made. The AGs are constrained by previous
 * allocations in the current transaction. Two passes will be made - the first
 * non-blocking, the second blocking.
 */
int myxfs_alloc_vextent_start_ag(struct myxfs_alloc_arg *args,
		myxfs_fsblock_t target);

/*
 * Iterate from the AG indicated from args->fsbno through to the end of the
 * filesystem attempting blocking allocation. This is for use in last
 * resort allocation attempts when everything else has failed.
 */
int myxfs_alloc_vextent_first_ag(struct myxfs_alloc_arg *args,
		myxfs_fsblock_t target);

/*
 * Free an extent.
 */
int				/* error */
__myxfs_free_extent(
	struct myxfs_trans	*tp,	/* transaction pointer */
	struct myxfs_perag	*pag,
	myxfs_agblock_t		agbno,
	myxfs_extlen_t		len,	/* length of extent */
	const struct myxfs_owner_info	*oinfo,	/* extent owner */
	enum myxfs_ag_resv_type	type,	/* block reservation type */
	bool			skip_discard);

static inline int
myxfs_free_extent(
	struct myxfs_trans	*tp,
	struct myxfs_perag	*pag,
	myxfs_agblock_t		agbno,
	myxfs_extlen_t		len,
	const struct myxfs_owner_info	*oinfo,
	enum myxfs_ag_resv_type	type)
{
	return __myxfs_free_extent(tp, pag, agbno, len, oinfo, type, false);
}

int				/* error */
myxfs_alloc_lookup_le(
	struct myxfs_btree_cur	*cur,	/* btree cursor */
	myxfs_agblock_t		bno,	/* starting block of extent */
	myxfs_extlen_t		len,	/* length of extent */
	int			*stat);	/* success/failure */

int				/* error */
myxfs_alloc_lookup_ge(
	struct myxfs_btree_cur	*cur,	/* btree cursor */
	myxfs_agblock_t		bno,	/* starting block of extent */
	myxfs_extlen_t		len,	/* length of extent */
	int			*stat);	/* success/failure */

int					/* error */
myxfs_alloc_get_rec(
	struct myxfs_btree_cur	*cur,	/* btree cursor */
	myxfs_agblock_t		*bno,	/* output: starting block of extent */
	myxfs_extlen_t		*len,	/* output: length of extent */
	int			*stat);	/* output: success/failure */

union myxfs_btree_rec;
void myxfs_alloc_btrec_to_irec(const union myxfs_btree_rec *rec,
		struct myxfs_alloc_rec_incore *irec);
myxfs_failaddr_t myxfs_alloc_check_irec(struct myxfs_perag *pag,
		const struct myxfs_alloc_rec_incore *irec);

int myxfs_read_agf(struct myxfs_perag *pag, struct myxfs_trans *tp, int flags,
		struct myxfs_buf **agfbpp);
int myxfs_alloc_read_agf(struct myxfs_perag *pag, struct myxfs_trans *tp, int flags,
		struct myxfs_buf **agfbpp);
int myxfs_alloc_read_agfl(struct myxfs_perag *pag, struct myxfs_trans *tp,
		struct myxfs_buf **bpp);
int myxfs_alloc_fix_freelist(struct myxfs_alloc_arg *args, uint32_t alloc_flags);
int myxfs_free_extent_fix_freelist(struct myxfs_trans *tp, struct myxfs_perag *pag,
		struct myxfs_buf **agbp);

myxfs_extlen_t myxfs_prealloc_blocks(struct myxfs_mount *mp);

typedef int (*myxfs_alloc_query_range_fn)(
	struct myxfs_btree_cur			*cur,
	const struct myxfs_alloc_rec_incore	*rec,
	void					*priv);

int myxfs_alloc_query_range(struct myxfs_btree_cur *cur,
		const struct myxfs_alloc_rec_incore *low_rec,
		const struct myxfs_alloc_rec_incore *high_rec,
		myxfs_alloc_query_range_fn fn, void *priv);
int myxfs_alloc_query_all(struct myxfs_btree_cur *cur, myxfs_alloc_query_range_fn fn,
		void *priv);

int myxfs_alloc_has_records(struct myxfs_btree_cur *cur, myxfs_agblock_t bno,
		myxfs_extlen_t len, enum xbtree_recpacking *outcome);

typedef int (*myxfs_agfl_walk_fn)(struct myxfs_mount *mp, myxfs_agblock_t bno,
		void *priv);
int myxfs_agfl_walk(struct myxfs_mount *mp, struct myxfs_agf *agf,
		struct myxfs_buf *agflbp, myxfs_agfl_walk_fn walk_fn, void *priv);

static inline __be32 *
myxfs_buf_to_agfl_bno(
	struct myxfs_buf		*bp)
{
	if (myxfs_has_crc(bp->b_mount))
		return bp->b_addr + sizeof(struct myxfs_agfl);
	return bp->b_addr;
}

int myxfs_free_extent_later(struct myxfs_trans *tp, myxfs_fsblock_t bno,
		myxfs_filblks_t len, const struct myxfs_owner_info *oinfo,
		enum myxfs_ag_resv_type type, unsigned int free_flags);

/* Don't issue a discard for the blocks freed. */
#define MYXFS_FREE_EXTENT_SKIP_DISCARD	(1U << 0)

/* Free blocks on the realtime device. */
#define MYXFS_FREE_EXTENT_REALTIME	(1U << 1)

#define MYXFS_FREE_EXTENT_ALL_FLAGS	(MYXFS_FREE_EXTENT_SKIP_DISCARD | \
					 MYXFS_FREE_EXTENT_REALTIME)

/*
 * List of extents to be free "later".
 * The list is kept sorted on xbf_startblock.
 */
struct myxfs_extent_free_item {
	struct list_head	xefi_list;
	uint64_t		xefi_owner;
	myxfs_fsblock_t		xefi_startblock;/* starting fs block number */
	myxfs_extlen_t		xefi_blockcount;/* number of blocks in extent */
	struct myxfs_group	*xefi_group;
	unsigned int		xefi_flags;
	enum myxfs_ag_resv_type	xefi_agresv;
};

#define MYXFS_EFI_SKIP_DISCARD	(1U << 0) /* don't issue discard */
#define MYXFS_EFI_ATTR_FORK	(1U << 1) /* freeing attr fork block */
#define MYXFS_EFI_BMBT_BLOCK	(1U << 2) /* freeing bmap btree block */
#define MYXFS_EFI_CANCELLED	(1U << 3) /* dont actually free the space */
#define MYXFS_EFI_REALTIME	(1U << 4) /* freeing realtime extent */

static inline bool myxfs_efi_is_realtime(const struct myxfs_extent_free_item *xefi)
{
	return xefi->xefi_flags & MYXFS_EFI_REALTIME;
}

struct myxfs_alloc_autoreap {
	struct myxfs_defer_pending	*dfp;
};

int myxfs_alloc_schedule_autoreap(const struct myxfs_alloc_arg *args,
		unsigned int free_flags, struct myxfs_alloc_autoreap *aarp);
void myxfs_alloc_cancel_autoreap(struct myxfs_trans *tp,
		struct myxfs_alloc_autoreap *aarp);
void myxfs_alloc_commit_autoreap(struct myxfs_trans *tp,
		struct myxfs_alloc_autoreap *aarp);

extern struct kmem_cache	*myxfs_extfree_item_cache;

int __init myxfs_extfree_intent_init_cache(void);
void myxfs_extfree_intent_destroy_cache(void);

myxfs_failaddr_t myxfs_validate_ag_length(struct myxfs_buf *bp, uint32_t seqno,
		uint32_t length);

#endif	/* __MYXFS_ALLOC_H__ */
