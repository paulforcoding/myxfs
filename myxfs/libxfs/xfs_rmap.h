// SPDX-License-Identifier: GPL-2.0+
/*
 * Copyright (C) 2016 Oracle.  All Rights Reserved.
 * Author: Darrick J. Wong <darrick.wong@oracle.com>
 */
#ifndef __MYXFS_RMAP_H__
#define __MYXFS_RMAP_H__

struct myxfs_perag;

static inline void
myxfs_rmap_ino_bmbt_owner(
	struct myxfs_owner_info	*oi,
	myxfs_ino_t		ino,
	int			whichfork)
{
	oi->oi_owner = ino;
	oi->oi_offset = 0;
	oi->oi_flags = MYXFS_OWNER_INFO_BMBT_BLOCK;
	if (whichfork == MYXFS_ATTR_FORK)
		oi->oi_flags |= MYXFS_OWNER_INFO_ATTR_FORK;
}

static inline void
myxfs_rmap_ino_owner(
	struct myxfs_owner_info	*oi,
	myxfs_ino_t		ino,
	int			whichfork,
	myxfs_fileoff_t		offset)
{
	oi->oi_owner = ino;
	oi->oi_offset = offset;
	oi->oi_flags = 0;
	if (whichfork == MYXFS_ATTR_FORK)
		oi->oi_flags |= MYXFS_OWNER_INFO_ATTR_FORK;
}

static inline bool
myxfs_rmap_should_skip_owner_update(
	const struct myxfs_owner_info	*oi)
{
	return oi->oi_owner == MYXFS_RMAP_OWN_NULL;
}

/* Reverse mapping functions. */

struct myxfs_buf;

static inline __u64
myxfs_rmap_irec_offset_pack(
	const struct myxfs_rmap_irec	*irec)
{
	__u64			x;

	x = MYXFS_RMAP_OFF(irec->rm_offset);
	if (irec->rm_flags & MYXFS_RMAP_ATTR_FORK)
		x |= MYXFS_RMAP_OFF_ATTR_FORK;
	if (irec->rm_flags & MYXFS_RMAP_BMBT_BLOCK)
		x |= MYXFS_RMAP_OFF_BMBT_BLOCK;
	if (irec->rm_flags & MYXFS_RMAP_UNWRITTEN)
		x |= MYXFS_RMAP_OFF_UNWRITTEN;
	return x;
}

static inline myxfs_failaddr_t
myxfs_rmap_irec_offset_unpack(
	__u64			offset,
	struct myxfs_rmap_irec	*irec)
{
	if (offset & ~(MYXFS_RMAP_OFF_MASK | MYXFS_RMAP_OFF_FLAGS))
		return __this_address;

	irec->rm_offset = MYXFS_RMAP_OFF(offset);
	irec->rm_flags = 0;
	if (offset & MYXFS_RMAP_OFF_ATTR_FORK)
		irec->rm_flags |= MYXFS_RMAP_ATTR_FORK;
	if (offset & MYXFS_RMAP_OFF_BMBT_BLOCK)
		irec->rm_flags |= MYXFS_RMAP_BMBT_BLOCK;
	if (offset & MYXFS_RMAP_OFF_UNWRITTEN)
		irec->rm_flags |= MYXFS_RMAP_UNWRITTEN;
	return NULL;
}

static inline void
myxfs_owner_info_unpack(
	const struct myxfs_owner_info	*oinfo,
	uint64_t			*owner,
	uint64_t			*offset,
	unsigned int			*flags)
{
	unsigned int			r = 0;

	*owner = oinfo->oi_owner;
	*offset = oinfo->oi_offset;
	if (oinfo->oi_flags & MYXFS_OWNER_INFO_ATTR_FORK)
		r |= MYXFS_RMAP_ATTR_FORK;
	if (oinfo->oi_flags & MYXFS_OWNER_INFO_BMBT_BLOCK)
		r |= MYXFS_RMAP_BMBT_BLOCK;
	*flags = r;
}

static inline void
myxfs_owner_info_pack(
	struct myxfs_owner_info	*oinfo,
	uint64_t		owner,
	uint64_t		offset,
	unsigned int		flags)
{
	oinfo->oi_owner = owner;
	oinfo->oi_offset = MYXFS_RMAP_OFF(offset);
	oinfo->oi_flags = 0;
	if (flags & MYXFS_RMAP_ATTR_FORK)
		oinfo->oi_flags |= MYXFS_OWNER_INFO_ATTR_FORK;
	if (flags & MYXFS_RMAP_BMBT_BLOCK)
		oinfo->oi_flags |= MYXFS_OWNER_INFO_BMBT_BLOCK;
}

int myxfs_rmap_alloc(struct myxfs_trans *tp, struct myxfs_buf *agbp,
		   struct myxfs_perag *pag, myxfs_agblock_t bno, myxfs_extlen_t len,
		   const struct myxfs_owner_info *oinfo);
int myxfs_rmap_free(struct myxfs_trans *tp, struct myxfs_buf *agbp,
		  struct myxfs_perag *pag, myxfs_agblock_t bno, myxfs_extlen_t len,
		  const struct myxfs_owner_info *oinfo);

int myxfs_rmap_lookup_le(struct myxfs_btree_cur *cur, myxfs_agblock_t bno,
		uint64_t owner, uint64_t offset, unsigned int flags,
		struct myxfs_rmap_irec *irec, int *stat);
int myxfs_rmap_lookup_eq(struct myxfs_btree_cur *cur, myxfs_agblock_t bno,
		myxfs_extlen_t len, uint64_t owner, uint64_t offset,
		unsigned int flags, int *stat);
int myxfs_rmap_insert(struct myxfs_btree_cur *rcur, myxfs_agblock_t agbno,
		myxfs_extlen_t len, uint64_t owner, uint64_t offset,
		unsigned int flags);
int myxfs_rmap_get_rec(struct myxfs_btree_cur *cur, struct myxfs_rmap_irec *irec,
		int *stat);

typedef int (*myxfs_rmap_query_range_fn)(
	struct myxfs_btree_cur		*cur,
	const struct myxfs_rmap_irec	*rec,
	void				*priv);

int myxfs_rmap_query_range(struct myxfs_btree_cur *cur,
		const struct myxfs_rmap_irec *low_rec,
		const struct myxfs_rmap_irec *high_rec,
		myxfs_rmap_query_range_fn fn, void *priv);
int myxfs_rmap_query_all(struct myxfs_btree_cur *cur, myxfs_rmap_query_range_fn fn,
		void *priv);

enum myxfs_rmap_intent_type {
	MYXFS_RMAP_MAP,
	MYXFS_RMAP_MAP_SHARED,
	MYXFS_RMAP_UNMAP,
	MYXFS_RMAP_UNMAP_SHARED,
	MYXFS_RMAP_CONVERT,
	MYXFS_RMAP_CONVERT_SHARED,
	MYXFS_RMAP_ALLOC,
	MYXFS_RMAP_FREE,
};

#define MYXFS_RMAP_INTENT_STRINGS \
	{ MYXFS_RMAP_MAP,			"map" }, \
	{ MYXFS_RMAP_MAP_SHARED,		"map_shared" }, \
	{ MYXFS_RMAP_UNMAP,		"unmap" }, \
	{ MYXFS_RMAP_UNMAP_SHARED,	"unmap_shared" }, \
	{ MYXFS_RMAP_CONVERT,		"cvt" }, \
	{ MYXFS_RMAP_CONVERT_SHARED,	"cvt_shared" }, \
	{ MYXFS_RMAP_ALLOC,		"alloc" }, \
	{ MYXFS_RMAP_FREE,		"free" }

struct myxfs_rmap_intent {
	struct list_head			ri_list;
	enum myxfs_rmap_intent_type		ri_type;
	int					ri_whichfork;
	uint64_t				ri_owner;
	struct myxfs_bmbt_irec			ri_bmap;
	struct myxfs_group			*ri_group;
};

/* functions for updating the rmapbt based on bmbt map/unmap operations */
void myxfs_rmap_map_extent(struct myxfs_trans *tp, struct myxfs_inode *ip,
		int whichfork, struct myxfs_bmbt_irec *imap);
void myxfs_rmap_unmap_extent(struct myxfs_trans *tp, struct myxfs_inode *ip,
		int whichfork, struct myxfs_bmbt_irec *imap);
void myxfs_rmap_convert_extent(struct myxfs_mount *mp, struct myxfs_trans *tp,
		struct myxfs_inode *ip, int whichfork,
		struct myxfs_bmbt_irec *imap);
void myxfs_rmap_alloc_extent(struct myxfs_trans *tp, myxfs_agnumber_t agno,
		myxfs_agblock_t bno, myxfs_extlen_t len, uint64_t owner);
void myxfs_rmap_free_extent(struct myxfs_trans *tp, myxfs_agnumber_t agno,
		myxfs_agblock_t bno, myxfs_extlen_t len, uint64_t owner);

int myxfs_rmap_finish_one(struct myxfs_trans *tp, struct myxfs_rmap_intent *ri,
		struct myxfs_btree_cur **pcur);
int __myxfs_rmap_finish_intent(struct myxfs_btree_cur *rcur,
		enum myxfs_rmap_intent_type op, myxfs_agblock_t bno,
		myxfs_extlen_t len, const struct myxfs_owner_info *oinfo,
		bool unwritten);

int myxfs_rmap_lookup_le_range(struct myxfs_btree_cur *cur, myxfs_agblock_t bno,
		uint64_t owner, uint64_t offset, unsigned int flags,
		struct myxfs_rmap_irec *irec, int	*stat);
int myxfs_rmap_compare(const struct myxfs_rmap_irec *a,
		const struct myxfs_rmap_irec *b);
union myxfs_btree_rec;
myxfs_failaddr_t myxfs_rmap_btrec_to_irec(const union myxfs_btree_rec *rec,
		struct myxfs_rmap_irec *irec);
myxfs_failaddr_t myxfs_rmap_check_irec(struct myxfs_perag *pag,
		const struct myxfs_rmap_irec *irec);

int myxfs_rmap_has_records(struct myxfs_btree_cur *cur, myxfs_agblock_t bno,
		myxfs_extlen_t len, enum xbtree_recpacking *outcome);

struct myxfs_rmap_matches {
	/* Number of owner matches. */
	unsigned long long	matches;

	/* Number of non-owner matches. */
	unsigned long long	non_owner_matches;

	/* Number of non-owner matches that conflict with the owner matches. */
	unsigned long long	bad_non_owner_matches;
};

int myxfs_rmap_count_owners(struct myxfs_btree_cur *cur, myxfs_agblock_t bno,
		myxfs_extlen_t len, const struct myxfs_owner_info *oinfo,
		struct myxfs_rmap_matches *rmatch);
int myxfs_rmap_has_other_keys(struct myxfs_btree_cur *cur, myxfs_agblock_t bno,
		myxfs_extlen_t len, const struct myxfs_owner_info *oinfo,
		bool *has_other);
int myxfs_rmap_map_raw(struct myxfs_btree_cur *cur, struct myxfs_rmap_irec *rmap);

extern const struct myxfs_owner_info MYXFS_RMAP_OINFO_SKIP_UPDATE;
extern const struct myxfs_owner_info MYXFS_RMAP_OINFO_ANY_OWNER;
extern const struct myxfs_owner_info MYXFS_RMAP_OINFO_FS;
extern const struct myxfs_owner_info MYXFS_RMAP_OINFO_LOG;
extern const struct myxfs_owner_info MYXFS_RMAP_OINFO_AG;
extern const struct myxfs_owner_info MYXFS_RMAP_OINFO_INOBT;
extern const struct myxfs_owner_info MYXFS_RMAP_OINFO_INODES;
extern const struct myxfs_owner_info MYXFS_RMAP_OINFO_REFC;
extern const struct myxfs_owner_info MYXFS_RMAP_OINFO_COW;

extern struct kmem_cache	*myxfs_rmap_intent_cache;

int __init myxfs_rmap_intent_init_cache(void);
void myxfs_rmap_intent_destroy_cache(void);

/*
 * Parameters for tracking reverse mapping changes.  The hook function arg
 * parameter is enum myxfs_rmap_intent_type, and the rest is below.
 */
struct myxfs_rmap_update_params {
	myxfs_agblock_t			startblock;
	myxfs_extlen_t			blockcount;
	struct myxfs_owner_info		oinfo;
	bool				unwritten;
};

#ifdef CONFIG_XFS_LIVE_HOOKS

struct myxfs_rmap_hook {
	struct myxfs_hook			rmap_hook;
};

void myxfs_rmap_hook_disable(void);
void myxfs_rmap_hook_enable(void);

int myxfs_rmap_hook_add(struct myxfs_group *xg, struct myxfs_rmap_hook *hook);
void myxfs_rmap_hook_del(struct myxfs_group *xg, struct myxfs_rmap_hook *hook);
void myxfs_rmap_hook_setup(struct myxfs_rmap_hook *hook, notifier_fn_t mod_fn);
#endif

#endif	/* __MYXFS_RMAP_H__ */
