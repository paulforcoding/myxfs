// SPDX-License-Identifier: GPL-2.0
/*
 * Copyright (c) 2000-2005 Silicon Graphics, Inc.
 * All Rights Reserved.
 */
#ifndef __MYXFS_TYPES_H__
#define	__MYXFS_TYPES_H__

typedef uint32_t	prid_t;		/* project ID */

typedef uint32_t	myxfs_agblock_t;	/* blockno in alloc. group */
typedef uint32_t	myxfs_rgblock_t;	/* blockno in realtime group */
typedef uint32_t	myxfs_agino_t;	/* inode # within allocation grp */
typedef uint32_t	myxfs_extlen_t;	/* extent length in blocks */
typedef uint32_t	myxfs_rtxlen_t;	/* file extent length in rtextents */
typedef uint32_t	myxfs_agnumber_t;	/* allocation group number */
typedef uint32_t	myxfs_rgnumber_t;	/* realtime group number */
typedef uint64_t	myxfs_extnum_t;	/* # of extents in a file */
typedef uint32_t	myxfs_aextnum_t;	/* # extents in an attribute fork */
typedef int64_t		myxfs_fsize_t;	/* bytes in a file */
typedef uint64_t	myxfs_ufsize_t;	/* unsigned bytes in a file */

typedef int32_t		myxfs_suminfo_t;	/* type of bitmap summary info */
typedef uint32_t	myxfs_rtsumoff_t;	/* offset of an rtsummary info word */
typedef uint32_t	myxfs_rtword_t;	/* word type for bitmap manipulations */

typedef int64_t		myxfs_lsn_t;	/* log sequence number */
typedef int64_t		myxfs_csn_t;	/* CIL sequence number */

typedef uint32_t	myxfs_dablk_t;	/* dir/attr block number (in file) */
typedef uint32_t	myxfs_dahash_t;	/* dir/attr hash value */

typedef uint64_t	myxfs_fsblock_t;	/* blockno in filesystem (agno|agbno) */
typedef uint64_t	myxfs_rfsblock_t;	/* blockno in filesystem (raw) */
typedef uint64_t	myxfs_rtblock_t;	/* extent (block) in realtime area */
typedef uint64_t	myxfs_fileoff_t;	/* block number in a file */
typedef uint64_t	myxfs_filblks_t;	/* number of blocks in a file */
typedef uint64_t	myxfs_rtxnum_t;	/* rtextent number */
typedef uint64_t	myxfs_rtbxlen_t;	/* rtbitmap extent length in rtextents */

typedef int64_t		myxfs_srtblock_t;	/* signed version of myxfs_rtblock_t */

/*
 * New verifiers will return the instruction address of the failing check.
 * NULL means everything is ok.
 */
typedef void *		myxfs_failaddr_t;

/*
 * Null values for the types.
 */
#define	NULLFSBLOCK	((myxfs_fsblock_t)-1)
#define	NULLRFSBLOCK	((myxfs_rfsblock_t)-1)
#define	NULLRTBLOCK	((myxfs_rtblock_t)-1)
#define	NULLFILEOFF	((myxfs_fileoff_t)-1)

#define	NULLAGBLOCK	((myxfs_agblock_t)-1)
#define NULLRGBLOCK	((myxfs_rgblock_t)-1)
#define	NULLAGNUMBER	((myxfs_agnumber_t)-1)
#define	NULLRGNUMBER	((myxfs_rgnumber_t)-1)

#define NULLCOMMITLSN	((myxfs_lsn_t)-1)

#define	NULLFSINO	((myxfs_ino_t)-1)
#define	NULLAGINO	((myxfs_agino_t)-1)

/*
 * Minimum and maximum blocksize and sectorsize.
 * The blocksize upper limit is pretty much arbitrary.
 * The sectorsize upper limit is due to sizeof(sb_sectsize).
 * CRC enable filesystems use 512 byte inodes, meaning 512 byte block sizes
 * cannot be used.
 */
#define MYXFS_MIN_BLOCKSIZE_LOG	9	/* i.e. 512 bytes */
#define MYXFS_MAX_BLOCKSIZE_LOG	16	/* i.e. 65536 bytes */
#define MYXFS_MIN_BLOCKSIZE	(1 << MYXFS_MIN_BLOCKSIZE_LOG)
#define MYXFS_MAX_BLOCKSIZE	(1 << MYXFS_MAX_BLOCKSIZE_LOG)
#define MYXFS_MIN_CRC_BLOCKSIZE	(1 << (MYXFS_MIN_BLOCKSIZE_LOG + 1))
#define MYXFS_MIN_SECTORSIZE_LOG	9	/* i.e. 512 bytes */
#define MYXFS_MAX_SECTORSIZE_LOG	15	/* i.e. 32768 bytes */
#define MYXFS_MIN_SECTORSIZE	(1 << MYXFS_MIN_SECTORSIZE_LOG)
#define MYXFS_MAX_SECTORSIZE	(1 << MYXFS_MAX_SECTORSIZE_LOG)

/*
 * Inode fork identifiers.
 */
#define MYXFS_STAGING_FORK	(-1)	/* fake fork for staging a btree */
#define	MYXFS_DATA_FORK		(0)
#define	MYXFS_ATTR_FORK		(1)
#define	MYXFS_COW_FORK		(2)

#define MYXFS_WHICHFORK_STRINGS \
	{ MYXFS_STAGING_FORK, 	"staging" }, \
	{ MYXFS_DATA_FORK, 	"data" }, \
	{ MYXFS_ATTR_FORK,	"attr" }, \
	{ MYXFS_COW_FORK,		"cow" }

/*
 * Min numbers of data/attr fork btree root pointers.
 */
#define MINDBTPTRS	3
#define MINABTPTRS	2

/*
 * MAXNAMELEN is the length (including the terminating null) of
 * the longest permissible file (component) name.
 */
#define MAXNAMELEN	256

/*
 * This enum is used in string mapping in myxfs_trace.h; please keep the
 * TRACE_DEFINE_ENUMs for it up to date.
 */
typedef enum {
	MYXFS_LOOKUP_EQi, MYXFS_LOOKUP_LEi, MYXFS_LOOKUP_GEi
} myxfs_lookup_t;

#define MYXFS_AG_BTREE_CMP_FORMAT_STR \
	{ MYXFS_LOOKUP_EQi,	"eq" }, \
	{ MYXFS_LOOKUP_LEi,	"le" }, \
	{ MYXFS_LOOKUP_GEi,	"ge" }

struct myxfs_name {
	const unsigned char	*name;
	int			len;
	int			type;
};

/*
 * uid_t and gid_t are hard-coded to 32 bits in the inode.
 * Hence, an 'id' in a dquot is 32 bits..
 */
typedef uint32_t	myxfs_dqid_t;

/*
 * Constants for bit manipulations.
 */
#define	MYXFS_NBBYLOG	3		/* log2(NBBY) */
#define	MYXFS_WORDLOG	2		/* log2(sizeof(myxfs_rtword_t)) */
#define	MYXFS_SUMINFOLOG	2		/* log2(sizeof(myxfs_suminfo_t)) */
#define	MYXFS_NBWORDLOG	(MYXFS_NBBYLOG + MYXFS_WORDLOG)
#define	MYXFS_NBWORD	(1 << MYXFS_NBWORDLOG)
#define	MYXFS_WORDMASK	((1 << MYXFS_WORDLOG) - 1)

struct myxfs_iext_cursor {
	struct myxfs_iext_leaf	*leaf;
	int			pos;
};

typedef enum {
	MYXFS_EXT_NORM, MYXFS_EXT_UNWRITTEN,
} myxfs_exntst_t;

typedef struct myxfs_bmbt_irec
{
	myxfs_fileoff_t	br_startoff;	/* starting file offset */
	myxfs_fsblock_t	br_startblock;	/* starting block number */
	myxfs_filblks_t	br_blockcount;	/* number of blocks */
	myxfs_exntst_t	br_state;	/* extent state */
} myxfs_bmbt_irec_t;

enum myxfs_refc_domain {
	MYXFS_REFC_DOMAIN_SHARED = 0,
	MYXFS_REFC_DOMAIN_COW,
};

#define MYXFS_REFC_DOMAIN_STRINGS \
	{ MYXFS_REFC_DOMAIN_SHARED,	"shared" }, \
	{ MYXFS_REFC_DOMAIN_COW,		"cow" }

struct myxfs_refcount_irec {
	myxfs_agblock_t	rc_startblock;	/* starting block number */
	myxfs_extlen_t	rc_blockcount;	/* count of free blocks */
	myxfs_nlink_t	rc_refcount;	/* number of inodes linked here */
	enum myxfs_refc_domain	rc_domain; /* shared or cow staging extent? */
};

#define MYXFS_RMAP_ATTR_FORK		(1 << 0)
#define MYXFS_RMAP_BMBT_BLOCK		(1 << 1)
#define MYXFS_RMAP_UNWRITTEN		(1 << 2)
#define MYXFS_RMAP_KEY_FLAGS		(MYXFS_RMAP_ATTR_FORK | \
					 MYXFS_RMAP_BMBT_BLOCK)
#define MYXFS_RMAP_REC_FLAGS		(MYXFS_RMAP_UNWRITTEN)
struct myxfs_rmap_irec {
	myxfs_agblock_t	rm_startblock;	/* extent start block */
	myxfs_extlen_t	rm_blockcount;	/* extent length */
	uint64_t	rm_owner;	/* extent owner */
	uint64_t	rm_offset;	/* offset within the owner */
	unsigned int	rm_flags;	/* state flags */
};

/* per-AG block reservation types */
enum myxfs_ag_resv_type {
	MYXFS_AG_RESV_NONE = 0,
	MYXFS_AG_RESV_AGFL,
	MYXFS_AG_RESV_METADATA,
	MYXFS_AG_RESV_RMAPBT,

	/*
	 * Don't increase fdblocks when freeing extent.  This is a pony for
	 * the bnobt repair functions to re-free the free space without
	 * altering fdblocks.  If you think you need this you're wrong.
	 */
	MYXFS_AG_RESV_IGNORE,
};

/* Results of scanning a btree keyspace to check occupancy. */
enum xbtree_recpacking {
	/* None of the keyspace maps to records. */
	XBTREE_RECPACKING_EMPTY = 0,

	/* Some, but not all, of the keyspace maps to records. */
	XBTREE_RECPACKING_SPARSE,

	/* The entire keyspace maps to records. */
	XBTREE_RECPACKING_FULL,
};

enum myxfs_group_type {
	XG_TYPE_AG,
	XG_TYPE_RTG,
	XG_TYPE_MAX,
} __packed;

#define XG_TYPE_STRINGS \
	{ XG_TYPE_AG,	"ag" }, \
	{ XG_TYPE_RTG,	"rtg" }

/*
 * Type verifier functions
 */
struct myxfs_mount;

bool myxfs_verify_fsbno(struct myxfs_mount *mp, myxfs_fsblock_t fsbno);
bool myxfs_verify_fsbext(struct myxfs_mount *mp, myxfs_fsblock_t fsbno,
		myxfs_fsblock_t len);

bool myxfs_verify_ino(struct myxfs_mount *mp, myxfs_ino_t ino);
bool myxfs_is_sb_inum(struct myxfs_mount *mp, myxfs_ino_t ino);
bool myxfs_verify_dir_ino(struct myxfs_mount *mp, myxfs_ino_t ino);
bool myxfs_verify_rtbno(struct myxfs_mount *mp, myxfs_rtblock_t rtbno);
bool myxfs_verify_rtbext(struct myxfs_mount *mp, myxfs_rtblock_t rtbno,
		myxfs_filblks_t len);
bool myxfs_verify_icount(struct myxfs_mount *mp, unsigned long long icount);
bool myxfs_verify_dablk(struct myxfs_mount *mp, myxfs_fileoff_t off);
void myxfs_icount_range(struct myxfs_mount *mp, unsigned long long *min,
		unsigned long long *max);
bool myxfs_verify_fileoff(struct myxfs_mount *mp, myxfs_fileoff_t off);
bool myxfs_verify_fileext(struct myxfs_mount *mp, myxfs_fileoff_t off,
		myxfs_fileoff_t len);

#endif	/* __MYXFS_TYPES_H__ */
