/* SPDX-License-Identifier: GPL-2.0 */
/*
 * Copyright (c) 2000-2006 Silicon Graphics, Inc.
 * All Rights Reserved.
 */
#ifndef __MYXFS_BMAP_H__
#define	__MYXFS_BMAP_H__

struct getbmap;
struct myxfs_bmbt_irec;
struct myxfs_ifork;
struct myxfs_inode;
struct myxfs_mount;
struct myxfs_trans;
struct myxfs_alloc_arg;

/*
 * Argument structure for myxfs_bmap_alloc.
 */
struct myxfs_bmalloca {
	struct myxfs_trans	*tp;	/* transaction pointer */
	struct myxfs_inode	*ip;	/* incore inode pointer */
	struct myxfs_bmbt_irec	prev;	/* extent before the new one */
	struct myxfs_bmbt_irec	got;	/* extent after, or delayed */

	myxfs_fileoff_t		offset;	/* offset in file filling in */
	myxfs_extlen_t		length;	/* i/o length asked/allocated */
	myxfs_fsblock_t		blkno;	/* starting block of new extent */

	struct myxfs_btree_cur	*cur;	/* btree cursor */
	struct myxfs_iext_cursor	icur;	/* incore extent cursor */
	int			nallocs;/* number of extents alloc'd */
	int			logflags;/* flags for transaction logging */

	myxfs_extlen_t		total;	/* total blocks needed for xaction */
	myxfs_extlen_t		minlen;	/* minimum allocation size (blocks) */
	myxfs_extlen_t		minleft; /* amount must be left after alloc */
	bool			eof;	/* set if allocating past last extent */
	bool			wasdel;	/* replacing a delayed allocation */
	bool			aeof;	/* allocated space at eof */
	bool			conv;	/* overwriting unwritten extents */
	int			datatype;/* data type being allocated */
	uint32_t		flags;
};

#define	MYXFS_BMAP_MAX_NMAP	4

/*
 * Flags for myxfs_bmapi_*
 */
#define MYXFS_BMAPI_ENTIRE	(1u << 0) /* return entire extent untrimmed */
#define MYXFS_BMAPI_METADATA	(1u << 1) /* mapping metadata not user data */
#define MYXFS_BMAPI_ATTRFORK	(1u << 2) /* use attribute fork not data */
#define MYXFS_BMAPI_PREALLOC	(1u << 3) /* preallocating unwritten space */
#define MYXFS_BMAPI_CONTIG	(1u << 4) /* must allocate only one extent */
/*
 * unwritten extent conversion - this needs write cache flushing and no additional
 * allocation alignments. When specified with MYXFS_BMAPI_PREALLOC it converts
 * from written to unwritten, otherwise convert from unwritten to written.
 */
#define MYXFS_BMAPI_CONVERT	(1u << 5)

/*
 * allocate zeroed extents - this requires all newly allocated user data extents
 * to be initialised to zero. It will be ignored if MYXFS_BMAPI_METADATA is set.
 * Use in conjunction with MYXFS_BMAPI_CONVERT to convert unwritten extents found
 * during the allocation range to zeroed written extents.
 */
#define MYXFS_BMAPI_ZERO		(1u << 6)

/*
 * Map the inode offset to the block given in ap->firstblock.  Primarily
 * used for reflink.  The range must be in a hole, and this flag cannot be
 * turned on with PREALLOC or CONVERT, and cannot be used on the attr fork.
 *
 * For bunmapi, this flag unmaps the range without adjusting quota, reducing
 * refcount, or freeing the blocks.
 */
#define MYXFS_BMAPI_REMAP		(1u << 7)

/* Map something in the CoW fork. */
#define MYXFS_BMAPI_COWFORK	(1u << 8)

/* Skip online discard of freed extents */
#define MYXFS_BMAPI_NODISCARD	(1u << 9)

/* Do not update the rmap btree.  Used for reconstructing bmbt from rmapbt. */
#define MYXFS_BMAPI_NORMAP	(1u << 10)

#define MYXFS_BMAPI_FLAGS \
	{ MYXFS_BMAPI_ENTIRE,	"ENTIRE" }, \
	{ MYXFS_BMAPI_METADATA,	"METADATA" }, \
	{ MYXFS_BMAPI_ATTRFORK,	"ATTRFORK" }, \
	{ MYXFS_BMAPI_PREALLOC,	"PREALLOC" }, \
	{ MYXFS_BMAPI_CONTIG,	"CONTIG" }, \
	{ MYXFS_BMAPI_CONVERT,	"CONVERT" }, \
	{ MYXFS_BMAPI_ZERO,	"ZERO" }, \
	{ MYXFS_BMAPI_REMAP,	"REMAP" }, \
	{ MYXFS_BMAPI_COWFORK,	"COWFORK" }, \
	{ MYXFS_BMAPI_NODISCARD,	"NODISCARD" }, \
	{ MYXFS_BMAPI_NORMAP,	"NORMAP" }


static inline int myxfs_bmapi_aflag(int w)
{
	return (w == MYXFS_ATTR_FORK ? MYXFS_BMAPI_ATTRFORK :
	       (w == MYXFS_COW_FORK ? MYXFS_BMAPI_COWFORK : 0));
}

static inline int myxfs_bmapi_whichfork(uint32_t bmapi_flags)
{
	if (bmapi_flags & MYXFS_BMAPI_COWFORK)
		return MYXFS_COW_FORK;
	else if (bmapi_flags & MYXFS_BMAPI_ATTRFORK)
		return MYXFS_ATTR_FORK;
	return MYXFS_DATA_FORK;
}

void myxfs_bmap_alloc_account(struct myxfs_bmalloca *ap);

/*
 * Special values for myxfs_bmbt_irec_t br_startblock field.
 */
#define	DELAYSTARTBLOCK		((myxfs_fsblock_t)-1LL)
#define	HOLESTARTBLOCK		((myxfs_fsblock_t)-2LL)

/*
 * Flags for myxfs_bmap_add_extent*.
 */
#define BMAP_LEFT_CONTIG	(1u << 0)
#define BMAP_RIGHT_CONTIG	(1u << 1)
#define BMAP_LEFT_FILLING	(1u << 2)
#define BMAP_RIGHT_FILLING	(1u << 3)
#define BMAP_LEFT_DELAY		(1u << 4)
#define BMAP_RIGHT_DELAY	(1u << 5)
#define BMAP_LEFT_VALID		(1u << 6)
#define BMAP_RIGHT_VALID	(1u << 7)
#define BMAP_ATTRFORK		(1u << 8)
#define BMAP_COWFORK		(1u << 9)

#define MYXFS_BMAP_EXT_FLAGS \
	{ BMAP_LEFT_CONTIG,	"LC" }, \
	{ BMAP_RIGHT_CONTIG,	"RC" }, \
	{ BMAP_LEFT_FILLING,	"LF" }, \
	{ BMAP_RIGHT_FILLING,	"RF" }, \
	{ BMAP_ATTRFORK,	"ATTR" }, \
	{ BMAP_COWFORK,		"COW" }

/* Return true if the extent is an allocated extent, written or not. */
static inline bool myxfs_bmap_is_real_extent(const struct myxfs_bmbt_irec *irec)
{
	return irec->br_startblock != HOLESTARTBLOCK &&
		irec->br_startblock != DELAYSTARTBLOCK &&
		!isnullstartblock(irec->br_startblock);
}

/*
 * Return true if the extent is a real, allocated extent, or false if it is  a
 * delayed allocation, and unwritten extent or a hole.
 */
static inline bool myxfs_bmap_is_written_extent(const struct myxfs_bmbt_irec *irec)
{
	return myxfs_bmap_is_real_extent(irec) &&
	       irec->br_state != MYXFS_EXT_UNWRITTEN;
}

/*
 * Check the mapping for obviously garbage allocations that could trash the
 * filesystem immediately.
 */
#define myxfs_valid_startblock(ip, startblock) \
	((startblock) != 0 || MYXFS_IS_REALTIME_INODE(ip))

int	myxfs_bmap_longest_free_extent(struct myxfs_perag *pag,
		struct myxfs_trans *tp, myxfs_extlen_t *blen);
void	myxfs_trim_extent(struct myxfs_bmbt_irec *irec, myxfs_fileoff_t bno,
		myxfs_filblks_t len);
unsigned int myxfs_bmap_compute_attr_offset(struct myxfs_mount *mp);
int	myxfs_bmap_add_attrfork(struct myxfs_trans *tp, struct myxfs_inode *ip,
		int size, int rsvd);
void	myxfs_bmap_local_to_extents_empty(struct myxfs_trans *tp,
		struct myxfs_inode *ip, int whichfork);
int myxfs_bmap_local_to_extents(struct myxfs_trans *tp, struct myxfs_inode *ip,
		myxfs_extlen_t total, int *logflagsp, int whichfork,
		void (*init_fn)(struct myxfs_trans *tp, struct myxfs_buf *bp,
				struct myxfs_inode *ip, struct myxfs_ifork *ifp,
				void *priv),
		void *priv);
void	myxfs_bmap_compute_maxlevels(struct myxfs_mount *mp, int whichfork);
int	myxfs_bmap_first_unused(struct myxfs_trans *tp, struct myxfs_inode *ip,
		myxfs_extlen_t len, myxfs_fileoff_t *unused, int whichfork);
int	myxfs_bmap_last_before(struct myxfs_trans *tp, struct myxfs_inode *ip,
		myxfs_fileoff_t *last_block, int whichfork);
int	myxfs_bmap_last_offset(struct myxfs_inode *ip, myxfs_fileoff_t *unused,
		int whichfork);
int	myxfs_bmapi_read(struct myxfs_inode *ip, myxfs_fileoff_t bno,
		myxfs_filblks_t len, struct myxfs_bmbt_irec *mval,
		int *nmap, uint32_t flags);
int	myxfs_bmapi_write(struct myxfs_trans *tp, struct myxfs_inode *ip,
		myxfs_fileoff_t bno, myxfs_filblks_t len, uint32_t flags,
		myxfs_extlen_t total, struct myxfs_bmbt_irec *mval, int *nmap);
int	myxfs_bunmapi(struct myxfs_trans *tp, struct myxfs_inode *ip,
		myxfs_fileoff_t bno, myxfs_filblks_t len, uint32_t flags,
		myxfs_extnum_t nexts, int *done);
void	myxfs_bmap_del_extent_delay(struct myxfs_inode *ip, int whichfork,
		struct myxfs_iext_cursor *cur, struct myxfs_bmbt_irec *got,
		struct myxfs_bmbt_irec *del);
void	myxfs_bmap_del_extent_cow(struct myxfs_inode *ip,
		struct myxfs_iext_cursor *cur, struct myxfs_bmbt_irec *got,
		struct myxfs_bmbt_irec *del);
uint	myxfs_default_attroffset(struct myxfs_inode *ip);
int	myxfs_bmap_collapse_extents(struct myxfs_trans *tp, struct myxfs_inode *ip,
		myxfs_fileoff_t *next_fsb, myxfs_fileoff_t offset_shift_fsb,
		bool *done);
int	myxfs_bmap_can_insert_extents(struct myxfs_inode *ip, myxfs_fileoff_t off,
		myxfs_fileoff_t shift);
int	myxfs_bmap_insert_extents(struct myxfs_trans *tp, struct myxfs_inode *ip,
		myxfs_fileoff_t *next_fsb, myxfs_fileoff_t offset_shift_fsb,
		bool *done, myxfs_fileoff_t stop_fsb);
int	myxfs_bmap_split_extent(struct myxfs_trans *tp, struct myxfs_inode *ip,
		myxfs_fileoff_t split_offset);
int	myxfs_bmapi_reserve_delalloc(struct myxfs_inode *ip, int whichfork,
		myxfs_fileoff_t off, myxfs_filblks_t len, myxfs_filblks_t prealloc,
		struct myxfs_bmbt_irec *got, struct myxfs_iext_cursor *cur,
		int eof);
int	myxfs_bmapi_convert_delalloc(struct myxfs_inode *ip, int whichfork,
		myxfs_off_t offset, struct iomap *iomap, unsigned int *seq);
int	myxfs_bmap_add_extent_unwritten_real(struct myxfs_trans *tp,
		struct myxfs_inode *ip, int whichfork,
		struct myxfs_iext_cursor *icur, struct myxfs_btree_cur **curp,
		struct myxfs_bmbt_irec *new, int *logflagsp);
myxfs_extlen_t myxfs_bmapi_minleft(struct myxfs_trans *tp, struct myxfs_inode *ip,
		int fork);
int	myxfs_bmap_btalloc_low_space(struct myxfs_bmalloca *ap,
		struct myxfs_alloc_arg *args);

enum myxfs_bmap_intent_type {
	MYXFS_BMAP_MAP = 1,
	MYXFS_BMAP_UNMAP,
};

#define MYXFS_BMAP_INTENT_STRINGS \
	{ MYXFS_BMAP_MAP,		"map" }, \
	{ MYXFS_BMAP_UNMAP,	"unmap" }

struct myxfs_bmap_intent {
	struct list_head			bi_list;
	enum myxfs_bmap_intent_type		bi_type;
	int					bi_whichfork;
	struct myxfs_inode			*bi_owner;
	struct myxfs_group			*bi_group;
	struct myxfs_bmbt_irec			bi_bmap;
};

int	myxfs_bmap_finish_one(struct myxfs_trans *tp, struct myxfs_bmap_intent *bi);
void	myxfs_bmap_map_extent(struct myxfs_trans *tp, struct myxfs_inode *ip,
		int whichfork, struct myxfs_bmbt_irec *imap);
void	myxfs_bmap_unmap_extent(struct myxfs_trans *tp, struct myxfs_inode *ip,
		int whichfork, struct myxfs_bmbt_irec *imap);

static inline uint32_t myxfs_bmap_fork_to_state(int whichfork)
{
	switch (whichfork) {
	case MYXFS_ATTR_FORK:
		return BMAP_ATTRFORK;
	case MYXFS_COW_FORK:
		return BMAP_COWFORK;
	default:
		return 0;
	}
}

myxfs_failaddr_t myxfs_bmap_validate_extent_raw(struct myxfs_mount *mp, bool rtfile,
		int whichfork, struct myxfs_bmbt_irec *irec);
myxfs_failaddr_t myxfs_bmap_validate_extent(struct myxfs_inode *ip, int whichfork,
		struct myxfs_bmbt_irec *irec);
int myxfs_bmap_complain_bad_rec(struct myxfs_inode *ip, int whichfork,
		myxfs_failaddr_t fa, const struct myxfs_bmbt_irec *irec);

int	myxfs_bmapi_remap(struct myxfs_trans *tp, struct myxfs_inode *ip,
		myxfs_fileoff_t bno, myxfs_filblks_t len, myxfs_fsblock_t startblock,
		uint32_t flags);
int	myxfs_bunmapi_range(struct myxfs_trans **tpp, struct myxfs_inode *ip,
		uint32_t flags, myxfs_fileoff_t startoff, myxfs_fileoff_t endoff);

extern struct kmem_cache	*myxfs_bmap_intent_cache;

int __init myxfs_bmap_intent_init_cache(void);
void myxfs_bmap_intent_destroy_cache(void);

typedef int (*myxfs_bmap_query_range_fn)(
	struct myxfs_btree_cur	*cur,
	struct myxfs_bmbt_irec	*rec,
	void			*priv);

int myxfs_bmap_query_all(struct myxfs_btree_cur *cur, myxfs_bmap_query_range_fn fn,
		void *priv);

myxfs_extlen_t	myxfs_get_extsz_hint(struct myxfs_inode *ip);
myxfs_extlen_t	myxfs_get_cowextsz_hint(struct myxfs_inode *ip);

#endif	/* __MYXFS_BMAP_H__ */
