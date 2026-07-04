/* SPDX-License-Identifier: GPL-2.0 */
/*
 * Copyright (c) 2000-2001,2005 Silicon Graphics, Inc.
 * All Rights Reserved.
 */
#ifndef __MYXFS_BTREE_H__
#define	__MYXFS_BTREE_H__

struct myxfs_buf;
struct myxfs_inode;
struct myxfs_mount;
struct myxfs_trans;
struct myxfs_ifork;
struct myxfs_perag;

/*
 * Generic key, ptr and record wrapper structures.
 *
 * These are disk format structures, and are converted where necessary
 * by the btree specific code that needs to interpret them.
 */
union myxfs_btree_ptr {
	__be32			s;	/* short form ptr */
	__be64			l;	/* long form ptr */
};

/*
 * The in-core btree key.  Overlapping btrees actually store two keys
 * per pointer, so we reserve enough memory to hold both.  The __*bigkey
 * items should never be accessed directly.
 */
union myxfs_btree_key {
	struct myxfs_bmbt_key		bmbt;
	myxfs_bmdr_key_t			bmbr;	/* bmbt root block */
	myxfs_alloc_key_t			alloc;
	struct myxfs_inobt_key		inobt;
	struct myxfs_rmap_key		rmap;
	struct myxfs_rmap_key		__rmap_bigkey[2];
	struct myxfs_refcount_key		refc;
};

union myxfs_btree_rec {
	struct myxfs_bmbt_rec		bmbt;
	myxfs_bmdr_rec_t			bmbr;	/* bmbt root block */
	struct myxfs_alloc_rec		alloc;
	struct myxfs_inobt_rec		inobt;
	struct myxfs_rmap_rec		rmap;
	struct myxfs_refcount_rec		refc;
};

/*
 * This nonsense is to make -wlint happy.
 */
#define	MYXFS_LOOKUP_EQ	((myxfs_lookup_t)MYXFS_LOOKUP_EQi)
#define	MYXFS_LOOKUP_LE	((myxfs_lookup_t)MYXFS_LOOKUP_LEi)
#define	MYXFS_LOOKUP_GE	((myxfs_lookup_t)MYXFS_LOOKUP_GEi)

struct myxfs_btree_ops;
uint32_t myxfs_btree_magic(struct myxfs_mount *mp, const struct myxfs_btree_ops *ops);

/*
 * For logging record fields.
 */
#define	MYXFS_BB_MAGIC		(1u << 0)
#define	MYXFS_BB_LEVEL		(1u << 1)
#define	MYXFS_BB_NUMRECS		(1u << 2)
#define	MYXFS_BB_LEFTSIB		(1u << 3)
#define	MYXFS_BB_RIGHTSIB		(1u << 4)
#define	MYXFS_BB_BLKNO		(1u << 5)
#define	MYXFS_BB_LSN		(1u << 6)
#define	MYXFS_BB_UUID		(1u << 7)
#define	MYXFS_BB_OWNER		(1u << 8)
#define	MYXFS_BB_NUM_BITS		5
#define	MYXFS_BB_ALL_BITS		((1u << MYXFS_BB_NUM_BITS) - 1)
#define	MYXFS_BB_NUM_BITS_CRC	9
#define	MYXFS_BB_ALL_BITS_CRC	((1u << MYXFS_BB_NUM_BITS_CRC) - 1)

/*
 * Generic stats interface
 */
#define MYXFS_BTREE_STATS_INC(cur, stat)	\
	MYXFS_STATS_INC_OFF((cur)->bc_mp, \
		(cur)->bc_ops->statoff + __XBTS_ ## stat)
#define MYXFS_BTREE_STATS_ADD(cur, stat, val)	\
	MYXFS_STATS_ADD_OFF((cur)->bc_mp, \
		(cur)->bc_ops->statoff + __XBTS_ ## stat, val)

enum xbtree_key_contig {
	XBTREE_KEY_GAP = 0,
	XBTREE_KEY_CONTIGUOUS,
	XBTREE_KEY_OVERLAP,
};

/*
 * Decide if these two numeric btree key fields are contiguous, overlapping,
 * or if there's a gap between them.  @x should be the field from the high
 * key and @y should be the field from the low key.
 */
static inline enum xbtree_key_contig xbtree_key_contig(uint64_t x, uint64_t y)
{
	x++;
	if (x < y)
		return XBTREE_KEY_GAP;
	if (x == y)
		return XBTREE_KEY_CONTIGUOUS;
	return XBTREE_KEY_OVERLAP;
}

#define MYXFS_BTREE_LONG_PTR_LEN		(sizeof(__be64))
#define MYXFS_BTREE_SHORT_PTR_LEN		(sizeof(__be32))

enum myxfs_btree_type {
	MYXFS_BTREE_TYPE_AG,
	MYXFS_BTREE_TYPE_INODE,
	MYXFS_BTREE_TYPE_MEM,
};

struct myxfs_btree_ops {
	const char		*name;

	/* Type of btree - AG-rooted or inode-rooted */
	enum myxfs_btree_type	type;

	/* MYXFS_BTGEO_* flags that determine the geometry of the btree */
	unsigned int		geom_flags;

	/* size of the key, pointer, and record structures */
	size_t			key_len;
	size_t			ptr_len;
	size_t			rec_len;

	/* LRU refcount to set on each btree buffer created */
	unsigned int		lru_refs;

	/* offset of btree stats array */
	unsigned int		statoff;

	/* sick mask for health reporting (only for MYXFS_BTREE_TYPE_AG) */
	unsigned int		sick_mask;

	/* cursor operations */
	struct myxfs_btree_cur *(*dup_cursor)(struct myxfs_btree_cur *);
	void	(*update_cursor)(struct myxfs_btree_cur *src,
				 struct myxfs_btree_cur *dst);

	/* update btree root pointer */
	void	(*set_root)(struct myxfs_btree_cur *cur,
			    const union myxfs_btree_ptr *nptr, int level_change);

	/* block allocation / freeing */
	int	(*alloc_block)(struct myxfs_btree_cur *cur,
			       const union myxfs_btree_ptr *start_bno,
			       union myxfs_btree_ptr *new_bno,
			       int *stat);
	int	(*free_block)(struct myxfs_btree_cur *cur, struct myxfs_buf *bp);

	/* records in block/level */
	int	(*get_minrecs)(struct myxfs_btree_cur *cur, int level);
	int	(*get_maxrecs)(struct myxfs_btree_cur *cur, int level);

	/* records on disk.  Matter for the root in inode case. */
	int	(*get_dmaxrecs)(struct myxfs_btree_cur *cur, int level);

	/* init values of btree structures */
	void	(*init_key_from_rec)(union myxfs_btree_key *key,
				     const union myxfs_btree_rec *rec);
	void	(*init_rec_from_cur)(struct myxfs_btree_cur *cur,
				     union myxfs_btree_rec *rec);
	void	(*init_ptr_from_cur)(struct myxfs_btree_cur *cur,
				     union myxfs_btree_ptr *ptr);
	void	(*init_high_key_from_rec)(union myxfs_btree_key *key,
					  const union myxfs_btree_rec *rec);

	/* difference between key value and cursor value */
	int64_t (*key_diff)(struct myxfs_btree_cur *cur,
			    const union myxfs_btree_key *key);

	/*
	 * Difference between key2 and key1 -- positive if key1 > key2,
	 * negative if key1 < key2, and zero if equal.  If the @mask parameter
	 * is non NULL, each key field to be used in the comparison must
	 * contain a nonzero value.
	 */
	int64_t (*diff_two_keys)(struct myxfs_btree_cur *cur,
				 const union myxfs_btree_key *key1,
				 const union myxfs_btree_key *key2,
				 const union myxfs_btree_key *mask);

	const struct myxfs_buf_ops	*buf_ops;

	/* check that k1 is lower than k2 */
	int	(*keys_inorder)(struct myxfs_btree_cur *cur,
				const union myxfs_btree_key *k1,
				const union myxfs_btree_key *k2);

	/* check that r1 is lower than r2 */
	int	(*recs_inorder)(struct myxfs_btree_cur *cur,
				const union myxfs_btree_rec *r1,
				const union myxfs_btree_rec *r2);

	/*
	 * Are these two btree keys immediately adjacent?
	 *
	 * Given two btree keys @key1 and @key2, decide if it is impossible for
	 * there to be a third btree key K satisfying the relationship
	 * @key1 < K < @key2.  To determine if two btree records are
	 * immediately adjacent, @key1 should be the high key of the first
	 * record and @key2 should be the low key of the second record.
	 * If the @mask parameter is non NULL, each key field to be used in the
	 * comparison must contain a nonzero value.
	 */
	enum xbtree_key_contig (*keys_contiguous)(struct myxfs_btree_cur *cur,
			       const union myxfs_btree_key *key1,
			       const union myxfs_btree_key *key2,
			       const union myxfs_btree_key *mask);
};

/* btree geometry flags */
#define MYXFS_BTGEO_OVERLAPPING		(1U << 0) /* overlapping intervals */


union myxfs_btree_irec {
	struct myxfs_alloc_rec_incore	a;
	struct myxfs_bmbt_irec		b;
	struct myxfs_inobt_rec_incore	i;
	struct myxfs_rmap_irec		r;
	struct myxfs_refcount_irec	rc;
};

struct myxfs_btree_level {
	/* buffer pointer */
	struct myxfs_buf		*bp;

	/* key/record number */
	uint16_t		ptr;

	/* readahead info */
#define MYXFS_BTCUR_LEFTRA	(1 << 0) /* left sibling has been read-ahead */
#define MYXFS_BTCUR_RIGHTRA	(1 << 1) /* right sibling has been read-ahead */
	uint16_t		ra;
};

/*
 * Btree cursor structure.
 * This collects all information needed by the btree code in one place.
 */
struct myxfs_btree_cur
{
	struct myxfs_trans	*bc_tp;	/* transaction we're in, if any */
	struct myxfs_mount	*bc_mp;	/* file system mount struct */
	const struct myxfs_btree_ops *bc_ops;
	struct kmem_cache	*bc_cache; /* cursor cache */
	unsigned int		bc_flags; /* btree features - below */
	union myxfs_btree_irec	bc_rec;	/* current insert/search record value */
	uint8_t			bc_nlevels; /* number of levels in the tree */
	uint8_t			bc_maxlevels; /* maximum levels for this btree type */
	struct myxfs_group	*bc_group;

	/* per-type information */
	union {
		struct {
			struct myxfs_inode	*ip;
			short			forksize;
			char			whichfork;
			struct xbtree_ifakeroot	*ifake;	/* for staging cursor */
		} bc_ino;
		struct {
			struct myxfs_buf		*agbp;
			struct xbtree_afakeroot	*afake;	/* for staging cursor */
		} bc_ag;
		struct {
			struct xfbtree		*xfbtree;
		} bc_mem;
	};

	/* per-format private data */
	union {
		struct {
			int		allocated;
		} bc_bmap;	/* bmapbt */
		struct {
			unsigned int	nr_ops;		/* # record updates */
			unsigned int	shape_changes;	/* # of extent splits */
		} bc_refc;	/* refcountbt */
	};

	/* Must be at the end of the struct! */
	struct myxfs_btree_level	bc_levels[];
};

/*
 * Compute the size of a btree cursor that can handle a btree of a given
 * height.  The bc_levels array handles node and leaf blocks, so its size
 * is exactly nlevels.
 */
static inline size_t
myxfs_btree_cur_sizeof(unsigned int nlevels)
{
	return struct_size_t(struct myxfs_btree_cur, bc_levels, nlevels);
}

/* cursor state flags */
/*
 * The root of this btree is a fakeroot structure so that we can stage a btree
 * rebuild without leaving it accessible via primary metadata.  The ops struct
 * is dynamically allocated and must be freed when the cursor is deleted.
 */
#define MYXFS_BTREE_STAGING		(1U << 0)

/* We are converting a delalloc reservation (only for bmbt btrees) */
#define	MYXFS_BTREE_BMBT_WASDEL		(1U << 1)

/* For extent swap, ignore owner check in verifier (only for bmbt btrees) */
#define	MYXFS_BTREE_BMBT_INVALID_OWNER	(1U << 2)

/* Cursor is active (only for allocbt btrees) */
#define	MYXFS_BTREE_ALLOCBT_ACTIVE	(1U << 3)

#define	MYXFS_BTREE_NOERROR	0
#define	MYXFS_BTREE_ERROR		1

/*
 * Convert from buffer to btree block header.
 */
#define	MYXFS_BUF_TO_BLOCK(bp)	((struct myxfs_btree_block *)((bp)->b_addr))

myxfs_failaddr_t __myxfs_btree_check_block(struct myxfs_btree_cur *cur,
		struct myxfs_btree_block *block, int level, struct myxfs_buf *bp);
int __myxfs_btree_check_ptr(struct myxfs_btree_cur *cur,
		const union myxfs_btree_ptr *ptr, int index, int level);

/*
 * Check that block header is ok.
 */
int
myxfs_btree_check_block(
	struct myxfs_btree_cur	*cur,	/* btree cursor */
	struct myxfs_btree_block	*block,	/* generic btree block pointer */
	int			level,	/* level of the btree block */
	struct myxfs_buf		*bp);	/* buffer containing block, if any */

/*
 * Delete the btree cursor.
 */
void
myxfs_btree_del_cursor(
	struct myxfs_btree_cur	*cur,	/* btree cursor */
	int			error);	/* del because of error */

/*
 * Duplicate the btree cursor.
 * Allocate a new one, copy the record, re-get the buffers.
 */
int					/* error */
myxfs_btree_dup_cursor(
	struct myxfs_btree_cur		*cur,	/* input cursor */
	struct myxfs_btree_cur		**ncur);/* output cursor */

/*
 * Compute first and last byte offsets for the fields given.
 * Interprets the offsets table, which contains struct field offsets.
 */
void
myxfs_btree_offsets(
	uint32_t		fields,	/* bitmask of fields */
	const short		*offsets,/* table of field offsets */
	int			nbits,	/* number of bits to inspect */
	int			*first,	/* output: first byte offset */
	int			*last);	/* output: last byte offset */

/*
 * Initialise a new btree block header
 */
void myxfs_btree_init_buf(struct myxfs_mount *mp, struct myxfs_buf *bp,
		const struct myxfs_btree_ops *ops, __u16 level, __u16 numrecs,
		__u64 owner);
void myxfs_btree_init_block(struct myxfs_mount *mp,
		struct myxfs_btree_block *buf, const struct myxfs_btree_ops *ops,
		__u16 level, __u16 numrecs, __u64 owner);

/*
 * Common btree core entry points.
 */
int myxfs_btree_increment(struct myxfs_btree_cur *, int, int *);
int myxfs_btree_decrement(struct myxfs_btree_cur *, int, int *);
int myxfs_btree_lookup(struct myxfs_btree_cur *, myxfs_lookup_t, int *);
int myxfs_btree_update(struct myxfs_btree_cur *, union myxfs_btree_rec *);
int myxfs_btree_new_iroot(struct myxfs_btree_cur *, int *, int *);
int myxfs_btree_insert(struct myxfs_btree_cur *, int *);
int myxfs_btree_delete(struct myxfs_btree_cur *, int *);
int myxfs_btree_get_rec(struct myxfs_btree_cur *, union myxfs_btree_rec **, int *);
int myxfs_btree_change_owner(struct myxfs_btree_cur *cur, uint64_t new_owner,
			   struct list_head *buffer_list);

/*
 * btree block CRC helpers
 */
void myxfs_btree_fsblock_calc_crc(struct myxfs_buf *);
bool myxfs_btree_fsblock_verify_crc(struct myxfs_buf *);
void myxfs_btree_agblock_calc_crc(struct myxfs_buf *);
bool myxfs_btree_agblock_verify_crc(struct myxfs_buf *);

/*
 * Internal btree helpers also used by myxfs_bmap.c.
 */
void myxfs_btree_log_block(struct myxfs_btree_cur *, struct myxfs_buf *, uint32_t);
void myxfs_btree_log_recs(struct myxfs_btree_cur *, struct myxfs_buf *, int, int);

/*
 * Helpers.
 */
static inline int myxfs_btree_get_numrecs(const struct myxfs_btree_block *block)
{
	return be16_to_cpu(block->bb_numrecs);
}

static inline void myxfs_btree_set_numrecs(struct myxfs_btree_block *block,
		uint16_t numrecs)
{
	block->bb_numrecs = cpu_to_be16(numrecs);
}

static inline int myxfs_btree_get_level(const struct myxfs_btree_block *block)
{
	return be16_to_cpu(block->bb_level);
}


/*
 * Min and max functions for extlen, agblock, fileoff, and filblks types.
 */
#define	MYXFS_EXTLEN_MIN(a,b)	min_t(myxfs_extlen_t, (a), (b))
#define	MYXFS_EXTLEN_MAX(a,b)	max_t(myxfs_extlen_t, (a), (b))
#define	MYXFS_AGBLOCK_MIN(a,b)	min_t(myxfs_agblock_t, (a), (b))
#define	MYXFS_AGBLOCK_MAX(a,b)	max_t(myxfs_agblock_t, (a), (b))
#define	MYXFS_FILEOFF_MIN(a,b)	min_t(myxfs_fileoff_t, (a), (b))
#define	MYXFS_FILEOFF_MAX(a,b)	max_t(myxfs_fileoff_t, (a), (b))
#define	MYXFS_FILBLKS_MIN(a,b)	min_t(myxfs_filblks_t, (a), (b))
#define	MYXFS_FILBLKS_MAX(a,b)	max_t(myxfs_filblks_t, (a), (b))

myxfs_failaddr_t myxfs_btree_agblock_v5hdr_verify(struct myxfs_buf *bp);
myxfs_failaddr_t myxfs_btree_agblock_verify(struct myxfs_buf *bp,
		unsigned int max_recs);
myxfs_failaddr_t myxfs_btree_fsblock_v5hdr_verify(struct myxfs_buf *bp,
		uint64_t owner);
myxfs_failaddr_t myxfs_btree_fsblock_verify(struct myxfs_buf *bp,
		unsigned int max_recs);
myxfs_failaddr_t myxfs_btree_memblock_verify(struct myxfs_buf *bp,
		unsigned int max_recs);

unsigned int myxfs_btree_compute_maxlevels(const unsigned int *limits,
		unsigned long long records);
unsigned long long myxfs_btree_calc_size(const unsigned int *limits,
		unsigned long long records);
unsigned int myxfs_btree_space_to_height(const unsigned int *limits,
		unsigned long long blocks);

/*
 * Return codes for the query range iterator function are 0 to continue
 * iterating, and non-zero to stop iterating.  Any non-zero value will be
 * passed up to the _query_range caller.  The special value -ECANCELED can be
 * used to stop iteration, because _query_range never generates that error
 * code on its own.
 */
typedef int (*myxfs_btree_query_range_fn)(struct myxfs_btree_cur *cur,
		const union myxfs_btree_rec *rec, void *priv);

int myxfs_btree_query_range(struct myxfs_btree_cur *cur,
		const union myxfs_btree_irec *low_rec,
		const union myxfs_btree_irec *high_rec,
		myxfs_btree_query_range_fn fn, void *priv);
int myxfs_btree_query_all(struct myxfs_btree_cur *cur, myxfs_btree_query_range_fn fn,
		void *priv);

typedef int (*myxfs_btree_visit_blocks_fn)(struct myxfs_btree_cur *cur, int level,
		void *data);
/* Visit record blocks. */
#define MYXFS_BTREE_VISIT_RECORDS		(1 << 0)
/* Visit leaf blocks. */
#define MYXFS_BTREE_VISIT_LEAVES		(1 << 1)
/* Visit all blocks. */
#define MYXFS_BTREE_VISIT_ALL		(MYXFS_BTREE_VISIT_RECORDS | \
					 MYXFS_BTREE_VISIT_LEAVES)
int myxfs_btree_visit_blocks(struct myxfs_btree_cur *cur,
		myxfs_btree_visit_blocks_fn fn, unsigned int flags, void *data);

int myxfs_btree_count_blocks(struct myxfs_btree_cur *cur, myxfs_filblks_t *blocks);

union myxfs_btree_rec *myxfs_btree_rec_addr(struct myxfs_btree_cur *cur, int n,
		struct myxfs_btree_block *block);
union myxfs_btree_key *myxfs_btree_key_addr(struct myxfs_btree_cur *cur, int n,
		struct myxfs_btree_block *block);
union myxfs_btree_key *myxfs_btree_high_key_addr(struct myxfs_btree_cur *cur, int n,
		struct myxfs_btree_block *block);
union myxfs_btree_ptr *myxfs_btree_ptr_addr(struct myxfs_btree_cur *cur, int n,
		struct myxfs_btree_block *block);
int myxfs_btree_lookup_get_block(struct myxfs_btree_cur *cur, int level,
		const union myxfs_btree_ptr *pp, struct myxfs_btree_block **blkp);
struct myxfs_btree_block *myxfs_btree_get_block(struct myxfs_btree_cur *cur,
		int level, struct myxfs_buf **bpp);
bool myxfs_btree_ptr_is_null(struct myxfs_btree_cur *cur,
		const union myxfs_btree_ptr *ptr);
int64_t myxfs_btree_diff_two_ptrs(struct myxfs_btree_cur *cur,
				const union myxfs_btree_ptr *a,
				const union myxfs_btree_ptr *b);
void myxfs_btree_get_sibling(struct myxfs_btree_cur *cur,
			   struct myxfs_btree_block *block,
			   union myxfs_btree_ptr *ptr, int lr);
void myxfs_btree_get_keys(struct myxfs_btree_cur *cur,
		struct myxfs_btree_block *block, union myxfs_btree_key *key);
union myxfs_btree_key *myxfs_btree_high_key_from_key(struct myxfs_btree_cur *cur,
		union myxfs_btree_key *key);
typedef bool (*myxfs_btree_key_gap_fn)(struct myxfs_btree_cur *cur,
		const union myxfs_btree_key *key1,
		const union myxfs_btree_key *key2);

int myxfs_btree_has_records(struct myxfs_btree_cur *cur,
		const union myxfs_btree_irec *low,
		const union myxfs_btree_irec *high,
		const union myxfs_btree_key *mask,
		enum xbtree_recpacking *outcome);

bool myxfs_btree_has_more_records(struct myxfs_btree_cur *cur);
struct myxfs_ifork *myxfs_btree_ifork_ptr(struct myxfs_btree_cur *cur);

/* Key comparison helpers */
static inline bool
myxfs_btree_keycmp_lt(
	struct myxfs_btree_cur		*cur,
	const union myxfs_btree_key	*key1,
	const union myxfs_btree_key	*key2)
{
	return cur->bc_ops->diff_two_keys(cur, key1, key2, NULL) < 0;
}

static inline bool
myxfs_btree_keycmp_gt(
	struct myxfs_btree_cur		*cur,
	const union myxfs_btree_key	*key1,
	const union myxfs_btree_key	*key2)
{
	return cur->bc_ops->diff_two_keys(cur, key1, key2, NULL) > 0;
}

static inline bool
myxfs_btree_keycmp_eq(
	struct myxfs_btree_cur		*cur,
	const union myxfs_btree_key	*key1,
	const union myxfs_btree_key	*key2)
{
	return cur->bc_ops->diff_two_keys(cur, key1, key2, NULL) == 0;
}

static inline bool
myxfs_btree_keycmp_le(
	struct myxfs_btree_cur		*cur,
	const union myxfs_btree_key	*key1,
	const union myxfs_btree_key	*key2)
{
	return !myxfs_btree_keycmp_gt(cur, key1, key2);
}

static inline bool
myxfs_btree_keycmp_ge(
	struct myxfs_btree_cur		*cur,
	const union myxfs_btree_key	*key1,
	const union myxfs_btree_key	*key2)
{
	return !myxfs_btree_keycmp_lt(cur, key1, key2);
}

static inline bool
myxfs_btree_keycmp_ne(
	struct myxfs_btree_cur		*cur,
	const union myxfs_btree_key	*key1,
	const union myxfs_btree_key	*key2)
{
	return !myxfs_btree_keycmp_eq(cur, key1, key2);
}

/* Masked key comparison helpers */
static inline bool
myxfs_btree_masked_keycmp_lt(
	struct myxfs_btree_cur		*cur,
	const union myxfs_btree_key	*key1,
	const union myxfs_btree_key	*key2,
	const union myxfs_btree_key	*mask)
{
	return cur->bc_ops->diff_two_keys(cur, key1, key2, mask) < 0;
}

static inline bool
myxfs_btree_masked_keycmp_gt(
	struct myxfs_btree_cur		*cur,
	const union myxfs_btree_key	*key1,
	const union myxfs_btree_key	*key2,
	const union myxfs_btree_key	*mask)
{
	return cur->bc_ops->diff_two_keys(cur, key1, key2, mask) > 0;
}

static inline bool
myxfs_btree_masked_keycmp_ge(
	struct myxfs_btree_cur		*cur,
	const union myxfs_btree_key	*key1,
	const union myxfs_btree_key	*key2,
	const union myxfs_btree_key	*mask)
{
	return !myxfs_btree_masked_keycmp_lt(cur, key1, key2, mask);
}

/* Does this cursor point to the last block in the given level? */
static inline bool
myxfs_btree_islastblock(
	struct myxfs_btree_cur	*cur,
	int			level)
{
	struct myxfs_btree_block	*block;
	struct myxfs_buf		*bp;

	block = myxfs_btree_get_block(cur, level, &bp);

	if (cur->bc_ops->ptr_len == MYXFS_BTREE_LONG_PTR_LEN)
		return block->bb_u.l.bb_rightsib == cpu_to_be64(NULLFSBLOCK);
	return block->bb_u.s.bb_rightsib == cpu_to_be32(NULLAGBLOCK);
}

void myxfs_btree_set_ptr_null(struct myxfs_btree_cur *cur,
		union myxfs_btree_ptr *ptr);
int myxfs_btree_get_buf_block(struct myxfs_btree_cur *cur,
		const union myxfs_btree_ptr *ptr, struct myxfs_btree_block **block,
		struct myxfs_buf **bpp);
int myxfs_btree_read_buf_block(struct myxfs_btree_cur *cur,
		const union myxfs_btree_ptr *ptr, int flags,
		struct myxfs_btree_block **block, struct myxfs_buf **bpp);
void myxfs_btree_set_sibling(struct myxfs_btree_cur *cur,
		struct myxfs_btree_block *block, const union myxfs_btree_ptr *ptr,
		int lr);
void myxfs_btree_init_block_cur(struct myxfs_btree_cur *cur,
		struct myxfs_buf *bp, int level, int numrecs);
void myxfs_btree_copy_ptrs(struct myxfs_btree_cur *cur,
		union myxfs_btree_ptr *dst_ptr,
		const union myxfs_btree_ptr *src_ptr, int numptrs);
void myxfs_btree_copy_keys(struct myxfs_btree_cur *cur,
		union myxfs_btree_key *dst_key,
		const union myxfs_btree_key *src_key, int numkeys);
void myxfs_btree_init_ptr_from_cur(struct myxfs_btree_cur *cur,
		union myxfs_btree_ptr *ptr);

static inline struct myxfs_btree_cur *
myxfs_btree_alloc_cursor(
	struct myxfs_mount	*mp,
	struct myxfs_trans	*tp,
	const struct myxfs_btree_ops *ops,
	uint8_t			maxlevels,
	struct kmem_cache	*cache)
{
	struct myxfs_btree_cur	*cur;

	ASSERT(ops->ptr_len == MYXFS_BTREE_LONG_PTR_LEN ||
	       ops->ptr_len == MYXFS_BTREE_SHORT_PTR_LEN);

	/* BMBT allocations can come through from non-transactional context. */
	cur = kmem_cache_zalloc(cache,
			GFP_KERNEL | __GFP_NOLOCKDEP | __GFP_NOFAIL);
	cur->bc_ops = ops;
	cur->bc_tp = tp;
	cur->bc_mp = mp;
	cur->bc_maxlevels = maxlevels;
	cur->bc_cache = cache;

	return cur;
}

int __init myxfs_btree_init_cur_caches(void);
void myxfs_btree_destroy_cur_caches(void);

int myxfs_btree_goto_left_edge(struct myxfs_btree_cur *cur);

/* Does this level of the cursor point to the inode root (and not a block)? */
static inline bool
myxfs_btree_at_iroot(
	const struct myxfs_btree_cur	*cur,
	int				level)
{
	return cur->bc_ops->type == MYXFS_BTREE_TYPE_INODE &&
	       level == cur->bc_nlevels - 1;
}

#endif	/* __MYXFS_BTREE_H__ */
