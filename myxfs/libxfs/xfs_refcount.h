// SPDX-License-Identifier: GPL-2.0+
/*
 * Copyright (C) 2016 Oracle.  All Rights Reserved.
 * Author: Darrick J. Wong <darrick.wong@oracle.com>
 */
#ifndef __MYXFS_REFCOUNT_H__
#define __MYXFS_REFCOUNT_H__

struct myxfs_trans;
struct myxfs_mount;
struct myxfs_perag;
struct myxfs_btree_cur;
struct myxfs_bmbt_irec;
struct myxfs_refcount_irec;

extern int myxfs_refcount_lookup_le(struct myxfs_btree_cur *cur,
		enum myxfs_refc_domain domain, myxfs_agblock_t bno, int *stat);
extern int myxfs_refcount_lookup_ge(struct myxfs_btree_cur *cur,
		enum myxfs_refc_domain domain, myxfs_agblock_t bno, int *stat);
extern int myxfs_refcount_lookup_eq(struct myxfs_btree_cur *cur,
		enum myxfs_refc_domain domain, myxfs_agblock_t bno, int *stat);
extern int myxfs_refcount_get_rec(struct myxfs_btree_cur *cur,
		struct myxfs_refcount_irec *irec, int *stat);

static inline uint32_t
myxfs_refcount_encode_startblock(
	myxfs_agblock_t		startblock,
	enum myxfs_refc_domain	domain)
{
	uint32_t		start;

	/*
	 * low level btree operations need to handle the generic btree range
	 * query functions (which set rc_domain == -1U), so we check that the
	 * domain is /not/ shared.
	 */
	start = startblock & ~MYXFS_REFC_COWFLAG;
	if (domain != MYXFS_REFC_DOMAIN_SHARED)
		start |= MYXFS_REFC_COWFLAG;

	return start;
}

enum myxfs_refcount_intent_type {
	MYXFS_REFCOUNT_INCREASE = 1,
	MYXFS_REFCOUNT_DECREASE,
	MYXFS_REFCOUNT_ALLOC_COW,
	MYXFS_REFCOUNT_FREE_COW,
};

#define MYXFS_REFCOUNT_INTENT_STRINGS \
	{ MYXFS_REFCOUNT_INCREASE,	"incr" }, \
	{ MYXFS_REFCOUNT_DECREASE,	"decr" }, \
	{ MYXFS_REFCOUNT_ALLOC_COW,	"alloc_cow" }, \
	{ MYXFS_REFCOUNT_FREE_COW,	"free_cow" }

struct myxfs_refcount_intent {
	struct list_head			ri_list;
	struct myxfs_group			*ri_group;
	enum myxfs_refcount_intent_type		ri_type;
	myxfs_extlen_t				ri_blockcount;
	myxfs_fsblock_t				ri_startblock;
};

/* Check that the refcount is appropriate for the record domain. */
static inline bool
myxfs_refcount_check_domain(
	const struct myxfs_refcount_irec	*irec)
{
	if (irec->rc_domain == MYXFS_REFC_DOMAIN_COW && irec->rc_refcount != 1)
		return false;
	if (irec->rc_domain == MYXFS_REFC_DOMAIN_SHARED && irec->rc_refcount < 2)
		return false;
	return true;
}

void myxfs_refcount_increase_extent(struct myxfs_trans *tp,
		struct myxfs_bmbt_irec *irec);
void myxfs_refcount_decrease_extent(struct myxfs_trans *tp,
		struct myxfs_bmbt_irec *irec);

extern int myxfs_refcount_finish_one(struct myxfs_trans *tp,
		struct myxfs_refcount_intent *ri, struct myxfs_btree_cur **pcur);

extern int myxfs_refcount_find_shared(struct myxfs_btree_cur *cur,
		myxfs_agblock_t agbno, myxfs_extlen_t aglen, myxfs_agblock_t *fbno,
		myxfs_extlen_t *flen, bool find_end_of_shared);

void myxfs_refcount_alloc_cow_extent(struct myxfs_trans *tp, myxfs_fsblock_t fsb,
		myxfs_extlen_t len);
void myxfs_refcount_free_cow_extent(struct myxfs_trans *tp, myxfs_fsblock_t fsb,
		myxfs_extlen_t len);
extern int myxfs_refcount_recover_cow_leftovers(struct myxfs_mount *mp,
		struct myxfs_perag *pag);

/*
 * While we're adjusting the refcounts records of an extent, we have
 * to keep an eye on the number of extents we're dirtying -- run too
 * many in a single transaction and we'll exceed the transaction's
 * reservation and crash the fs.  Each record adds 12 bytes to the
 * log (plus any key updates) so we'll conservatively assume 32 bytes
 * per record.  We must also leave space for btree splits on both ends
 * of the range and space for the CUD and a new CUI.
 *
 * Each EFI that we attach to the transaction is assumed to consume ~32 bytes.
 * This is a low estimate for an EFI tracking a single extent (16 bytes for the
 * EFI header, 16 for the extent, and 12 for the xlog op header), but the
 * estimate is acceptable if there's more than one extent being freed.
 * In the worst case of freeing every other block during a refcount decrease
 * operation, we amortize the space used for one EFI log item across 16
 * extents.
 */
#define MYXFS_REFCOUNT_ITEM_OVERHEAD	32

extern int myxfs_refcount_has_records(struct myxfs_btree_cur *cur,
		enum myxfs_refc_domain domain, myxfs_agblock_t bno,
		myxfs_extlen_t len, enum xbtree_recpacking *outcome);
union myxfs_btree_rec;
extern void myxfs_refcount_btrec_to_irec(const union myxfs_btree_rec *rec,
		struct myxfs_refcount_irec *irec);
myxfs_failaddr_t myxfs_refcount_check_irec(struct myxfs_perag *pag,
		const struct myxfs_refcount_irec *irec);
extern int myxfs_refcount_insert(struct myxfs_btree_cur *cur,
		struct myxfs_refcount_irec *irec, int *stat);

extern struct kmem_cache	*myxfs_refcount_intent_cache;

int __init myxfs_refcount_intent_init_cache(void);
void myxfs_refcount_intent_destroy_cache(void);

typedef int (*myxfs_refcount_query_range_fn)(
	struct myxfs_btree_cur		*cur,
	const struct myxfs_refcount_irec	*rec,
	void				*priv);

int myxfs_refcount_query_range(struct myxfs_btree_cur *cur,
		const struct myxfs_refcount_irec *low_rec,
		const struct myxfs_refcount_irec *high_rec,
		myxfs_refcount_query_range_fn fn, void *priv);

#endif	/* __MYXFS_REFCOUNT_H__ */
