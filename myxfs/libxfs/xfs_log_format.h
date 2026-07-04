// SPDX-License-Identifier: GPL-2.0
/*
 * Copyright (c) 2000-2003,2005 Silicon Graphics, Inc.
 * All Rights Reserved.
 */
#ifndef	__MYXFS_LOG_FORMAT_H__
#define __MYXFS_LOG_FORMAT_H__

struct myxfs_mount;
struct myxfs_trans_res;

/*
 * On-disk Log Format definitions.
 *
 * This file contains all the on-disk format definitions used within the log. It
 * includes the physical log structure itself, as well as all the log item
 * format structures that are written into the log and intepreted by log
 * recovery. We start with the physical log format definitions, and then work
 * through all the log items definitions and everything they encode into the
 * log.
 */
typedef uint32_t xlog_tid_t;

#define XLOG_MIN_ICLOGS		2
#define XLOG_MAX_ICLOGS		8
#define XLOG_HEADER_MAGIC_NUM	0xFEEDbabe	/* Invalid cycle number */
#define XLOG_VERSION_1		1
#define XLOG_VERSION_2		2		/* Large IClogs, Log sunit */
#define XLOG_VERSION_OKBITS	(XLOG_VERSION_1 | XLOG_VERSION_2)
#define XLOG_MIN_RECORD_BSIZE	(16*1024)	/* eventually 32k */
#define XLOG_BIG_RECORD_BSIZE	(32*1024)	/* 32k buffers */
#define XLOG_MAX_RECORD_BSIZE	(256*1024)
#define XLOG_HEADER_CYCLE_SIZE	(32*1024)	/* cycle data in header */
#define XLOG_MIN_RECORD_BSHIFT	14		/* 16384 == 1 << 14 */
#define XLOG_BIG_RECORD_BSHIFT	15		/* 32k == 1 << 15 */
#define XLOG_MAX_RECORD_BSHIFT	18		/* 256k == 1 << 18 */

#define XLOG_HEADER_SIZE	512

/* Minimum number of transactions that must fit in the log (defined by mkfs) */
#define MYXFS_MIN_LOG_FACTOR	3

#define XLOG_REC_SHIFT(log) \
	BTOBB(1 << (myxfs_has_logv2(log->l_mp) ? \
	 XLOG_MAX_RECORD_BSHIFT : XLOG_BIG_RECORD_BSHIFT))
#define XLOG_TOTAL_REC_SHIFT(log) \
	BTOBB(XLOG_MAX_ICLOGS << (myxfs_has_logv2(log->l_mp) ? \
	 XLOG_MAX_RECORD_BSHIFT : XLOG_BIG_RECORD_BSHIFT))

/* get lsn fields */
#define CYCLE_LSN(lsn) ((uint)((lsn)>>32))
#define BLOCK_LSN(lsn) ((uint)(lsn))

/* this is used in a spot where we might otherwise double-endian-flip */
#define CYCLE_LSN_DISK(lsn) (((__be32 *)&(lsn))[0])

static inline myxfs_lsn_t xlog_assign_lsn(uint cycle, uint block)
{
	return ((myxfs_lsn_t)cycle << 32) | block;
}

static inline uint xlog_get_cycle(char *ptr)
{
	if (be32_to_cpu(*(__be32 *)ptr) == XLOG_HEADER_MAGIC_NUM)
		return be32_to_cpu(*((__be32 *)ptr + 1));
	else
		return be32_to_cpu(*(__be32 *)ptr);
}

/* Log Clients */
#define MYXFS_TRANSACTION		0x69
#define MYXFS_LOG			0xaa

#define XLOG_UNMOUNT_TYPE	0x556e	/* Un for Unmount */

/*
 * Log item for unmount records.
 *
 * The unmount record used to have a string "Unmount filesystem--" in the
 * data section where the "Un" was really a magic number (XLOG_UNMOUNT_TYPE).
 * We just write the magic number now; see myxfs_log_unmount_write.
 */
struct myxfs_unmount_log_format {
	uint16_t	magic;	/* XLOG_UNMOUNT_TYPE */
	uint16_t	pad1;
	uint32_t	pad2;	/* may as well make it 64 bits */
};

/* Region types for iovec's i_type */
#define XLOG_REG_TYPE_BFORMAT		1
#define XLOG_REG_TYPE_BCHUNK		2
#define XLOG_REG_TYPE_EFI_FORMAT	3
#define XLOG_REG_TYPE_EFD_FORMAT	4
#define XLOG_REG_TYPE_IFORMAT		5
#define XLOG_REG_TYPE_ICORE		6
#define XLOG_REG_TYPE_IEXT		7
#define XLOG_REG_TYPE_IBROOT		8
#define XLOG_REG_TYPE_ILOCAL		9
#define XLOG_REG_TYPE_IATTR_EXT		10
#define XLOG_REG_TYPE_IATTR_BROOT	11
#define XLOG_REG_TYPE_IATTR_LOCAL	12
#define XLOG_REG_TYPE_QFORMAT		13
#define XLOG_REG_TYPE_DQUOT		14
#define XLOG_REG_TYPE_QUOTAOFF		15
#define XLOG_REG_TYPE_LRHEADER		16
#define XLOG_REG_TYPE_UNMOUNT		17
#define XLOG_REG_TYPE_COMMIT		18
#define XLOG_REG_TYPE_TRANSHDR		19
#define XLOG_REG_TYPE_ICREATE		20
#define XLOG_REG_TYPE_RUI_FORMAT	21
#define XLOG_REG_TYPE_RUD_FORMAT	22
#define XLOG_REG_TYPE_CUI_FORMAT	23
#define XLOG_REG_TYPE_CUD_FORMAT	24
#define XLOG_REG_TYPE_BUI_FORMAT	25
#define XLOG_REG_TYPE_BUD_FORMAT	26
#define XLOG_REG_TYPE_ATTRI_FORMAT	27
#define XLOG_REG_TYPE_ATTRD_FORMAT	28
#define XLOG_REG_TYPE_ATTR_NAME		29
#define XLOG_REG_TYPE_ATTR_VALUE	30
#define XLOG_REG_TYPE_XMI_FORMAT	31
#define XLOG_REG_TYPE_XMD_FORMAT	32
#define XLOG_REG_TYPE_ATTR_NEWNAME	33
#define XLOG_REG_TYPE_ATTR_NEWVALUE	34
#define XLOG_REG_TYPE_MAX		34

/*
 * Flags to log operation header
 *
 * The first write of a new transaction will be preceded with a start
 * record, XLOG_START_TRANS.  Once a transaction is committed, a commit
 * record is written, XLOG_COMMIT_TRANS.  If a single region can not fit into
 * the remainder of the current active in-core log, it is split up into
 * multiple regions.  Each partial region will be marked with a
 * XLOG_CONTINUE_TRANS until the last one, which gets marked with XLOG_END_TRANS.
 *
 */
#define XLOG_START_TRANS	0x01	/* Start a new transaction */
#define XLOG_COMMIT_TRANS	0x02	/* Commit this transaction */
#define XLOG_CONTINUE_TRANS	0x04	/* Cont this trans into new region */
#define XLOG_WAS_CONT_TRANS	0x08	/* Cont this trans into new region */
#define XLOG_END_TRANS		0x10	/* End a continued transaction */
#define XLOG_UNMOUNT_TRANS	0x20	/* Unmount a filesystem transaction */


typedef struct xlog_op_header {
	__be32	   oh_tid;	/* transaction id of operation	:  4 b */
	__be32	   oh_len;	/* bytes in data region		:  4 b */
	__u8	   oh_clientid;	/* who sent me this		:  1 b */
	__u8	   oh_flags;	/*				:  1 b */
	__u16	   oh_res2;	/* 32 bit align			:  2 b */
} xlog_op_header_t;

/* valid values for h_fmt */
#define XLOG_FMT_UNKNOWN  0
#define XLOG_FMT_LINUX_LE 1
#define XLOG_FMT_LINUX_BE 2
#define XLOG_FMT_IRIX_BE  3

/* our fmt */
#ifdef MYXFS_NATIVE_HOST
#define XLOG_FMT XLOG_FMT_LINUX_BE
#else
#define XLOG_FMT XLOG_FMT_LINUX_LE
#endif

typedef struct xlog_rec_header {
	__be32	  h_magicno;	/* log record (LR) identifier		:  4 */
	__be32	  h_cycle;	/* write cycle of log			:  4 */
	__be32	  h_version;	/* LR version				:  4 */
	__be32	  h_len;	/* len in bytes; should be 64-bit aligned: 4 */
	__be64	  h_lsn;	/* lsn of this LR			:  8 */
	__be64	  h_tail_lsn;	/* lsn of 1st LR w/ buffers not committed: 8 */
	__le32	  h_crc;	/* crc of log record                    :  4 */
	__be32	  h_prev_block; /* block number to previous LR		:  4 */
	__be32	  h_num_logops;	/* number of log operations in this LR	:  4 */
	__be32	  h_cycle_data[XLOG_HEADER_CYCLE_SIZE / BBSIZE];
	/* new fields */
	__be32    h_fmt;        /* format of log record                 :  4 */
	uuid_t	  h_fs_uuid;    /* uuid of FS                           : 16 */
	__be32	  h_size;	/* iclog size				:  4 */
} xlog_rec_header_t;

typedef struct xlog_rec_ext_header {
	__be32	  xh_cycle;	/* write cycle of log			: 4 */
	__be32	  xh_cycle_data[XLOG_HEADER_CYCLE_SIZE / BBSIZE]; /*	: 256 */
} xlog_rec_ext_header_t;

/*
 * Quite misnamed, because this union lays out the actual on-disk log buffer.
 */
typedef union xlog_in_core2 {
	xlog_rec_header_t	hic_header;
	xlog_rec_ext_header_t	hic_xheader;
	char			hic_sector[XLOG_HEADER_SIZE];
} xlog_in_core_2_t;

/* not an on-disk structure, but needed by log recovery in userspace */
typedef struct myxfs_log_iovec {
	void		*i_addr;	/* beginning address of region */
	int		i_len;		/* length in bytes of region */
	uint		i_type;		/* type of region */
} myxfs_log_iovec_t;


/*
 * Transaction Header definitions.
 *
 * This is the structure written in the log at the head of every transaction. It
 * identifies the type and id of the transaction, and contains the number of
 * items logged by the transaction so we know how many to expect during
 * recovery.
 *
 * Do not change the below structure without redoing the code in
 * xlog_recover_add_to_trans() and xlog_recover_add_to_cont_trans().
 */
typedef struct myxfs_trans_header {
	uint		th_magic;		/* magic number */
	uint		th_type;		/* transaction type */
	int32_t		th_tid;			/* transaction id (unused) */
	uint		th_num_items;		/* num items logged by trans */
} myxfs_trans_header_t;

#define	MYXFS_TRANS_HEADER_MAGIC	0x5452414e	/* TRAN */

/*
 * The only type valid for th_type in CIL-enabled file system logs:
 */
#define MYXFS_TRANS_CHECKPOINT	40

/*
 * Log item types.
 */
#define	MYXFS_LI_EFI		0x1236
#define	MYXFS_LI_EFD		0x1237
#define	MYXFS_LI_IUNLINK		0x1238
#define	MYXFS_LI_INODE		0x123b	/* aligned ino chunks, var-size ibufs */
#define	MYXFS_LI_BUF		0x123c	/* v2 bufs, variable sized inode bufs */
#define	MYXFS_LI_DQUOT		0x123d
#define	MYXFS_LI_QUOTAOFF		0x123e
#define	MYXFS_LI_ICREATE		0x123f
#define	MYXFS_LI_RUI		0x1240	/* rmap update intent */
#define	MYXFS_LI_RUD		0x1241
#define	MYXFS_LI_CUI		0x1242	/* refcount update intent */
#define	MYXFS_LI_CUD		0x1243
#define	MYXFS_LI_BUI		0x1244	/* bmbt update intent */
#define	MYXFS_LI_BUD		0x1245
#define	MYXFS_LI_ATTRI		0x1246  /* attr set/remove intent*/
#define	MYXFS_LI_ATTRD		0x1247  /* attr set/remove done */
#define	MYXFS_LI_XMI		0x1248  /* mapping exchange intent */
#define	MYXFS_LI_XMD		0x1249  /* mapping exchange done */
#define	MYXFS_LI_EFI_RT		0x124a	/* realtime extent free intent */
#define	MYXFS_LI_EFD_RT		0x124b	/* realtime extent free done */

#define MYXFS_LI_TYPE_DESC \
	{ MYXFS_LI_EFI,		"MYXFS_LI_EFI" }, \
	{ MYXFS_LI_EFD,		"MYXFS_LI_EFD" }, \
	{ MYXFS_LI_IUNLINK,	"MYXFS_LI_IUNLINK" }, \
	{ MYXFS_LI_INODE,		"MYXFS_LI_INODE" }, \
	{ MYXFS_LI_BUF,		"MYXFS_LI_BUF" }, \
	{ MYXFS_LI_DQUOT,		"MYXFS_LI_DQUOT" }, \
	{ MYXFS_LI_QUOTAOFF,	"MYXFS_LI_QUOTAOFF" }, \
	{ MYXFS_LI_ICREATE,	"MYXFS_LI_ICREATE" }, \
	{ MYXFS_LI_RUI,		"MYXFS_LI_RUI" }, \
	{ MYXFS_LI_RUD,		"MYXFS_LI_RUD" }, \
	{ MYXFS_LI_CUI,		"MYXFS_LI_CUI" }, \
	{ MYXFS_LI_CUD,		"MYXFS_LI_CUD" }, \
	{ MYXFS_LI_BUI,		"MYXFS_LI_BUI" }, \
	{ MYXFS_LI_BUD,		"MYXFS_LI_BUD" }, \
	{ MYXFS_LI_ATTRI,		"MYXFS_LI_ATTRI" }, \
	{ MYXFS_LI_ATTRD,		"MYXFS_LI_ATTRD" }, \
	{ MYXFS_LI_XMI,		"MYXFS_LI_XMI" }, \
	{ MYXFS_LI_XMD,		"MYXFS_LI_XMD" }, \
	{ MYXFS_LI_EFI_RT,	"MYXFS_LI_EFI_RT" }, \
	{ MYXFS_LI_EFD_RT,	"MYXFS_LI_EFD_RT" }

/*
 * Inode Log Item Format definitions.
 *
 * This is the structure used to lay out an inode log item in the
 * log.  The size of the inline data/extents/b-tree root to be logged
 * (if any) is indicated in the ilf_dsize field.  Changes to this structure
 * must be added on to the end.
 */
struct myxfs_inode_log_format {
	uint16_t		ilf_type;	/* inode log item type */
	uint16_t		ilf_size;	/* size of this item */
	uint32_t		ilf_fields;	/* flags for fields logged */
	uint16_t		ilf_asize;	/* size of attr d/ext/root */
	uint16_t		ilf_dsize;	/* size of data/ext/root */
	uint32_t		ilf_pad;	/* pad for 64 bit boundary */
	uint64_t		ilf_ino;	/* inode number */
	union {
		uint32_t	ilfu_rdev;	/* rdev value for dev inode*/
		uint8_t		__pad[16];	/* unused */
	} ilf_u;
	int64_t			ilf_blkno;	/* blkno of inode buffer */
	int32_t			ilf_len;	/* len of inode buffer */
	int32_t			ilf_boffset;	/* off of inode in buffer */
};

/*
 * Old 32 bit systems will log in this format without the 64 bit
 * alignment padding. Recovery will detect this and convert it to the
 * correct format.
 */
struct myxfs_inode_log_format_32 {
	uint16_t		ilf_type;	/* inode log item type */
	uint16_t		ilf_size;	/* size of this item */
	uint32_t		ilf_fields;	/* flags for fields logged */
	uint16_t		ilf_asize;	/* size of attr d/ext/root */
	uint16_t		ilf_dsize;	/* size of data/ext/root */
	uint64_t		ilf_ino;	/* inode number */
	union {
		uint32_t	ilfu_rdev;	/* rdev value for dev inode*/
		uint8_t		__pad[16];	/* unused */
	} ilf_u;
	int64_t			ilf_blkno;	/* blkno of inode buffer */
	int32_t			ilf_len;	/* len of inode buffer */
	int32_t			ilf_boffset;	/* off of inode in buffer */
} __attribute__((packed));


/*
 * Flags for myxfs_trans_log_inode flags field.
 */
#define	MYXFS_ILOG_CORE	0x001	/* log standard inode fields */
#define	MYXFS_ILOG_DDATA	0x002	/* log i_df.if_data */
#define	MYXFS_ILOG_DEXT	0x004	/* log i_df.if_extents */
#define	MYXFS_ILOG_DBROOT	0x008	/* log i_df.i_broot */
#define	MYXFS_ILOG_DEV	0x010	/* log the dev field */
#define	MYXFS_ILOG_UUID	0x020	/* added long ago, but never used */
#define	MYXFS_ILOG_ADATA	0x040	/* log i_af.if_data */
#define	MYXFS_ILOG_AEXT	0x080	/* log i_af.if_extents */
#define	MYXFS_ILOG_ABROOT	0x100	/* log i_af.i_broot */
#define MYXFS_ILOG_DOWNER	0x200	/* change the data fork owner on replay */
#define MYXFS_ILOG_AOWNER	0x400	/* change the attr fork owner on replay */

/*
 * The timestamps are dirty, but not necessarily anything else in the inode
 * core.  Unlike the other fields above this one must never make it to disk
 * in the ilf_fields of the inode_log_format, but is purely store in-memory in
 * ili_fields in the inode_log_item.
 */
#define MYXFS_ILOG_TIMESTAMP	0x4000

/*
 * The version field has been changed, but not necessarily anything else of
 * interest. This must never make it to disk - it is used purely to ensure that
 * the inode item ->precommit operation can update the fsync flag triggers
 * in the inode item correctly.
 */
#define MYXFS_ILOG_IVERSION	0x8000

#define	MYXFS_ILOG_NONCORE	(MYXFS_ILOG_DDATA | MYXFS_ILOG_DEXT | \
				 MYXFS_ILOG_DBROOT | MYXFS_ILOG_DEV | \
				 MYXFS_ILOG_ADATA | MYXFS_ILOG_AEXT | \
				 MYXFS_ILOG_ABROOT | MYXFS_ILOG_DOWNER | \
				 MYXFS_ILOG_AOWNER)

#define	MYXFS_ILOG_DFORK		(MYXFS_ILOG_DDATA | MYXFS_ILOG_DEXT | \
				 MYXFS_ILOG_DBROOT)

#define	MYXFS_ILOG_AFORK		(MYXFS_ILOG_ADATA | MYXFS_ILOG_AEXT | \
				 MYXFS_ILOG_ABROOT)

#define	MYXFS_ILOG_ALL		(MYXFS_ILOG_CORE | MYXFS_ILOG_DDATA | \
				 MYXFS_ILOG_DEXT | MYXFS_ILOG_DBROOT | \
				 MYXFS_ILOG_DEV | MYXFS_ILOG_ADATA | \
				 MYXFS_ILOG_AEXT | MYXFS_ILOG_ABROOT | \
				 MYXFS_ILOG_TIMESTAMP | MYXFS_ILOG_DOWNER | \
				 MYXFS_ILOG_AOWNER)

static inline int myxfs_ilog_fbroot(int w)
{
	return (w == MYXFS_DATA_FORK ? MYXFS_ILOG_DBROOT : MYXFS_ILOG_ABROOT);
}

static inline int myxfs_ilog_fext(int w)
{
	return (w == MYXFS_DATA_FORK ? MYXFS_ILOG_DEXT : MYXFS_ILOG_AEXT);
}

static inline int myxfs_ilog_fdata(int w)
{
	return (w == MYXFS_DATA_FORK ? MYXFS_ILOG_DDATA : MYXFS_ILOG_ADATA);
}

/*
 * Incore version of the on-disk inode core structures. We log this directly
 * into the journal in host CPU format (for better or worse) and as such
 * directly mirrors the myxfs_dinode structure as it must contain all the same
 * information.
 */
typedef uint64_t myxfs_log_timestamp_t;

/* Legacy timestamp encoding format. */
struct myxfs_log_legacy_timestamp {
	int32_t		t_sec;		/* timestamp seconds */
	int32_t		t_nsec;		/* timestamp nanoseconds */
};

/*
 * Define the format of the inode core that is logged. This structure must be
 * kept identical to struct myxfs_dinode except for the endianness annotations.
 */
struct myxfs_log_dinode {
	uint16_t	di_magic;	/* inode magic # = MYXFS_DINODE_MAGIC */
	uint16_t	di_mode;	/* mode and type of file */
	int8_t		di_version;	/* inode version */
	int8_t		di_format;	/* format of di_c data */
	uint16_t	di_metatype;	/* metadata type, if DIFLAG2_METADATA */
	uint32_t	di_uid;		/* owner's user id */
	uint32_t	di_gid;		/* owner's group id */
	uint32_t	di_nlink;	/* number of links to file */
	uint16_t	di_projid_lo;	/* lower part of owner's project id */
	uint16_t	di_projid_hi;	/* higher part of owner's project id */
	union {
		/* Number of data fork extents if NREXT64 is set */
		uint64_t	di_big_nextents;

		/* Padding for V3 inodes without NREXT64 set. */
		uint64_t	di_v3_pad;

		/* Padding and inode flush counter for V2 inodes. */
		struct {
			uint8_t	di_v2_pad[6];	/* V2 inode zeroed space */
			uint16_t di_flushiter;	/* V2 inode incremented on flush */
		};
	};
	myxfs_log_timestamp_t di_atime;	/* time last accessed */
	myxfs_log_timestamp_t di_mtime;	/* time last modified */
	myxfs_log_timestamp_t di_ctime;	/* time created/inode modified */
	myxfs_fsize_t	di_size;	/* number of bytes in file */
	myxfs_rfsblock_t	di_nblocks;	/* # of direct & btree blocks used */
	myxfs_extlen_t	di_extsize;	/* basic/minimum extent size for file */
	union {
		/*
		 * For V2 inodes and V3 inodes without NREXT64 set, this
		 * is the number of data and attr fork extents.
		 */
		struct {
			uint32_t  di_nextents;
			uint16_t  di_anextents;
		} __packed;

		/* Number of attr fork extents if NREXT64 is set. */
		struct {
			uint32_t  di_big_anextents;
			uint16_t  di_nrext64_pad;
		} __packed;
	} __packed;
	uint8_t		di_forkoff;	/* attr fork offs, <<3 for 64b align */
	int8_t		di_aformat;	/* format of attr fork's data */
	uint32_t	di_dmevmask;	/* DMIG event mask */
	uint16_t	di_dmstate;	/* DMIG state info */
	uint16_t	di_flags;	/* random flags, MYXFS_DIFLAG_... */
	uint32_t	di_gen;		/* generation number */

	/* di_next_unlinked is the only non-core field in the old dinode */
	myxfs_agino_t	di_next_unlinked;/* agi unlinked list ptr */

	/* start of the extended dinode, writable fields */
	uint32_t	di_crc;		/* CRC of the inode */
	uint64_t	di_changecount;	/* number of attribute changes */

	/*
	 * The LSN we write to this field during formatting is not a reflection
	 * of the current on-disk LSN. It should never be used for recovery
	 * sequencing, nor should it be recovered into the on-disk inode at all.
	 * See xlog_recover_inode_commit_pass2() and myxfs_log_dinode_to_disk()
	 * for details.
	 */
	myxfs_lsn_t	di_lsn;

	uint64_t	di_flags2;	/* more random flags */
	uint32_t	di_cowextsize;	/* basic cow extent size for file */
	uint8_t		di_pad2[12];	/* more padding for future expansion */

	/* fields only written to during inode creation */
	myxfs_log_timestamp_t di_crtime;	/* time created */
	myxfs_ino_t	di_ino;		/* inode number */
	uuid_t		di_uuid;	/* UUID of the filesystem */

	/* structure must be padded to 64 bit alignment */
};

#define myxfs_log_dinode_size(mp)						\
	(myxfs_has_v3inodes((mp)) ?					\
		sizeof(struct myxfs_log_dinode) :				\
		offsetof(struct myxfs_log_dinode, di_next_unlinked))

/*
 * Buffer Log Format definitions
 *
 * These are the physical dirty bitmap definitions for the log format structure.
 */
#define	MYXFS_BLF_CHUNK		128
#define	MYXFS_BLF_SHIFT		7
#define	BIT_TO_WORD_SHIFT	5
#define	NBWORD			(NBBY * sizeof(unsigned int))

/*
 * This flag indicates that the buffer contains on disk inodes
 * and requires special recovery handling.
 */
#define	MYXFS_BLF_INODE_BUF	(1<<0)

/*
 * This flag indicates that the buffer should not be replayed
 * during recovery because its blocks are being freed.
 */
#define	MYXFS_BLF_CANCEL		(1<<1)

/*
 * This flag indicates that the buffer contains on disk
 * user or group dquots and may require special recovery handling.
 */
#define	MYXFS_BLF_UDQUOT_BUF	(1<<2)
#define MYXFS_BLF_PDQUOT_BUF	(1<<3)
#define	MYXFS_BLF_GDQUOT_BUF	(1<<4)

/*
 * This is the structure used to lay out a buf log item in the log.  The data
 * map describes which 128 byte chunks of the buffer have been logged.
 *
 * The placement of blf_map_size causes blf_data_map to start at an odd
 * multiple of sizeof(unsigned int) offset within the struct.  Because the data
 * bitmap size will always be an even number, the end of the data_map (and
 * therefore the structure) will also be at an odd multiple of sizeof(unsigned
 * int).  Some 64-bit compilers will insert padding at the end of the struct to
 * ensure 64-bit alignment of blf_blkno, but 32-bit ones will not.  Therefore,
 * MYXFS_BLF_DATAMAP_SIZE must be an odd number to make the padding explicit and
 * keep the structure size consistent between 32-bit and 64-bit platforms.
 */
#define __MYXFS_BLF_DATAMAP_SIZE	((MYXFS_MAX_BLOCKSIZE / MYXFS_BLF_CHUNK) / NBWORD)
#define MYXFS_BLF_DATAMAP_SIZE	(__MYXFS_BLF_DATAMAP_SIZE + 1)

typedef struct myxfs_buf_log_format {
	unsigned short	blf_type;	/* buf log item type indicator */
	unsigned short	blf_size;	/* size of this item */
	unsigned short	blf_flags;	/* misc state */
	unsigned short	blf_len;	/* number of blocks in this buf */
	int64_t		blf_blkno;	/* starting blkno of this buf */
	unsigned int	blf_map_size;	/* used size of data bitmap in words */
	unsigned int	blf_data_map[MYXFS_BLF_DATAMAP_SIZE]; /* dirty bitmap */
} myxfs_buf_log_format_t;

/*
 * All buffers now need to tell recovery where the magic number
 * is so that it can verify and calculate the CRCs on the buffer correctly
 * once the changes have been replayed into the buffer.
 *
 * The type value is held in the upper 5 bits of the blf_flags field, which is
 * an unsigned 16 bit field. Hence we need to shift it 11 bits up and down.
 */
#define MYXFS_BLFT_BITS	5
#define MYXFS_BLFT_SHIFT	11
#define MYXFS_BLFT_MASK	(((1 << MYXFS_BLFT_BITS) - 1) << MYXFS_BLFT_SHIFT)

enum myxfs_blft {
	MYXFS_BLFT_UNKNOWN_BUF = 0,
	MYXFS_BLFT_UDQUOT_BUF,
	MYXFS_BLFT_PDQUOT_BUF,
	MYXFS_BLFT_GDQUOT_BUF,
	MYXFS_BLFT_BTREE_BUF,
	MYXFS_BLFT_AGF_BUF,
	MYXFS_BLFT_AGFL_BUF,
	MYXFS_BLFT_AGI_BUF,
	MYXFS_BLFT_DINO_BUF,
	MYXFS_BLFT_SYMLINK_BUF,
	MYXFS_BLFT_DIR_BLOCK_BUF,
	MYXFS_BLFT_DIR_DATA_BUF,
	MYXFS_BLFT_DIR_FREE_BUF,
	MYXFS_BLFT_DIR_LEAF1_BUF,
	MYXFS_BLFT_DIR_LEAFN_BUF,
	MYXFS_BLFT_DA_NODE_BUF,
	MYXFS_BLFT_ATTR_LEAF_BUF,
	MYXFS_BLFT_ATTR_RMT_BUF,
	MYXFS_BLFT_SB_BUF,
	MYXFS_BLFT_RTBITMAP_BUF,
	MYXFS_BLFT_RTSUMMARY_BUF,
	MYXFS_BLFT_MAX_BUF = (1 << MYXFS_BLFT_BITS),
};

static inline void
myxfs_blft_to_flags(struct myxfs_buf_log_format *blf, enum myxfs_blft type)
{
	ASSERT(type > MYXFS_BLFT_UNKNOWN_BUF && type < MYXFS_BLFT_MAX_BUF);
	blf->blf_flags &= ~MYXFS_BLFT_MASK;
	blf->blf_flags |= ((type << MYXFS_BLFT_SHIFT) & MYXFS_BLFT_MASK);
}

static inline uint16_t
myxfs_blft_from_flags(struct myxfs_buf_log_format *blf)
{
	return (blf->blf_flags & MYXFS_BLFT_MASK) >> MYXFS_BLFT_SHIFT;
}

/*
 * EFI/EFD log format definitions
 */
typedef struct myxfs_extent {
	myxfs_fsblock_t	ext_start;
	myxfs_extlen_t	ext_len;
} myxfs_extent_t;

/*
 * Since an myxfs_extent_t has types (start:64, len: 32)
 * there are different alignments on 32 bit and 64 bit kernels.
 * So we provide the different variants for use by a
 * conversion routine.
 */
typedef struct myxfs_extent_32 {
	uint64_t	ext_start;
	uint32_t	ext_len;
} __attribute__((packed)) myxfs_extent_32_t;

typedef struct myxfs_extent_64 {
	uint64_t	ext_start;
	uint32_t	ext_len;
	uint32_t	ext_pad;
} myxfs_extent_64_t;

/*
 * This is the structure used to lay out an efi log item in the
 * log.  The efi_extents field is a variable size array whose
 * size is given by efi_nextents.
 */
typedef struct myxfs_efi_log_format {
	uint16_t		efi_type;	/* efi log item type */
	uint16_t		efi_size;	/* size of this item */
	uint32_t		efi_nextents;	/* # extents to free */
	uint64_t		efi_id;		/* efi identifier */
	myxfs_extent_t		efi_extents[];	/* array of extents to free */
} myxfs_efi_log_format_t;

static inline size_t
myxfs_efi_log_format_sizeof(
	unsigned int		nr)
{
	return sizeof(struct myxfs_efi_log_format) +
			nr * sizeof(struct myxfs_extent);
}

typedef struct myxfs_efi_log_format_32 {
	uint16_t		efi_type;	/* efi log item type */
	uint16_t		efi_size;	/* size of this item */
	uint32_t		efi_nextents;	/* # extents to free */
	uint64_t		efi_id;		/* efi identifier */
	myxfs_extent_32_t		efi_extents[];	/* array of extents to free */
} __attribute__((packed)) myxfs_efi_log_format_32_t;

static inline size_t
myxfs_efi_log_format32_sizeof(
	unsigned int		nr)
{
	return sizeof(struct myxfs_efi_log_format_32) +
			nr * sizeof(struct myxfs_extent_32);
}

typedef struct myxfs_efi_log_format_64 {
	uint16_t		efi_type;	/* efi log item type */
	uint16_t		efi_size;	/* size of this item */
	uint32_t		efi_nextents;	/* # extents to free */
	uint64_t		efi_id;		/* efi identifier */
	myxfs_extent_64_t		efi_extents[];	/* array of extents to free */
} myxfs_efi_log_format_64_t;

static inline size_t
myxfs_efi_log_format64_sizeof(
	unsigned int		nr)
{
	return sizeof(struct myxfs_efi_log_format_64) +
			nr * sizeof(struct myxfs_extent_64);
}

/*
 * This is the structure used to lay out an efd log item in the
 * log.  The efd_extents array is a variable size array whose
 * size is given by efd_nextents;
 */
typedef struct myxfs_efd_log_format {
	uint16_t		efd_type;	/* efd log item type */
	uint16_t		efd_size;	/* size of this item */
	uint32_t		efd_nextents;	/* # of extents freed */
	uint64_t		efd_efi_id;	/* id of corresponding efi */
	myxfs_extent_t		efd_extents[];	/* array of extents freed */
} myxfs_efd_log_format_t;

static inline size_t
myxfs_efd_log_format_sizeof(
	unsigned int		nr)
{
	return sizeof(struct myxfs_efd_log_format) +
			nr * sizeof(struct myxfs_extent);
}

typedef struct myxfs_efd_log_format_32 {
	uint16_t		efd_type;	/* efd log item type */
	uint16_t		efd_size;	/* size of this item */
	uint32_t		efd_nextents;	/* # of extents freed */
	uint64_t		efd_efi_id;	/* id of corresponding efi */
	myxfs_extent_32_t		efd_extents[];	/* array of extents freed */
} __attribute__((packed)) myxfs_efd_log_format_32_t;

static inline size_t
myxfs_efd_log_format32_sizeof(
	unsigned int		nr)
{
	return sizeof(struct myxfs_efd_log_format_32) +
			nr * sizeof(struct myxfs_extent_32);
}

typedef struct myxfs_efd_log_format_64 {
	uint16_t		efd_type;	/* efd log item type */
	uint16_t		efd_size;	/* size of this item */
	uint32_t		efd_nextents;	/* # of extents freed */
	uint64_t		efd_efi_id;	/* id of corresponding efi */
	myxfs_extent_64_t		efd_extents[];	/* array of extents freed */
} myxfs_efd_log_format_64_t;

static inline size_t
myxfs_efd_log_format64_sizeof(
	unsigned int		nr)
{
	return sizeof(struct myxfs_efd_log_format_64) +
			nr * sizeof(struct myxfs_extent_64);
}

/*
 * RUI/RUD (reverse mapping) log format definitions
 */
struct myxfs_map_extent {
	uint64_t		me_owner;
	uint64_t		me_startblock;
	uint64_t		me_startoff;
	uint32_t		me_len;
	uint32_t		me_flags;
};

/* rmap me_flags: upper bits are flags, lower byte is type code */
#define MYXFS_RMAP_EXTENT_MAP		1
#define MYXFS_RMAP_EXTENT_MAP_SHARED	2
#define MYXFS_RMAP_EXTENT_UNMAP		3
#define MYXFS_RMAP_EXTENT_UNMAP_SHARED	4
#define MYXFS_RMAP_EXTENT_CONVERT		5
#define MYXFS_RMAP_EXTENT_CONVERT_SHARED	6
#define MYXFS_RMAP_EXTENT_ALLOC		7
#define MYXFS_RMAP_EXTENT_FREE		8
#define MYXFS_RMAP_EXTENT_TYPE_MASK	0xFF

#define MYXFS_RMAP_EXTENT_ATTR_FORK	(1U << 31)
#define MYXFS_RMAP_EXTENT_BMBT_BLOCK	(1U << 30)
#define MYXFS_RMAP_EXTENT_UNWRITTEN	(1U << 29)

#define MYXFS_RMAP_EXTENT_FLAGS		(MYXFS_RMAP_EXTENT_TYPE_MASK | \
					 MYXFS_RMAP_EXTENT_ATTR_FORK | \
					 MYXFS_RMAP_EXTENT_BMBT_BLOCK | \
					 MYXFS_RMAP_EXTENT_UNWRITTEN)

/*
 * This is the structure used to lay out an rui log item in the
 * log.  The rui_extents field is a variable size array whose
 * size is given by rui_nextents.
 */
struct myxfs_rui_log_format {
	uint16_t		rui_type;	/* rui log item type */
	uint16_t		rui_size;	/* size of this item */
	uint32_t		rui_nextents;	/* # extents to free */
	uint64_t		rui_id;		/* rui identifier */
	struct myxfs_map_extent	rui_extents[];	/* array of extents to rmap */
};

static inline size_t
myxfs_rui_log_format_sizeof(
	unsigned int		nr)
{
	return sizeof(struct myxfs_rui_log_format) +
			nr * sizeof(struct myxfs_map_extent);
}

/*
 * This is the structure used to lay out an rud log item in the
 * log.  The rud_extents array is a variable size array whose
 * size is given by rud_nextents;
 */
struct myxfs_rud_log_format {
	uint16_t		rud_type;	/* rud log item type */
	uint16_t		rud_size;	/* size of this item */
	uint32_t		__pad;
	uint64_t		rud_rui_id;	/* id of corresponding rui */
};

/*
 * CUI/CUD (refcount update) log format definitions
 */
struct myxfs_phys_extent {
	uint64_t		pe_startblock;
	uint32_t		pe_len;
	uint32_t		pe_flags;
};

/* refcount pe_flags: upper bits are flags, lower byte is type code */
/* Type codes are taken directly from enum myxfs_refcount_intent_type. */
#define MYXFS_REFCOUNT_EXTENT_TYPE_MASK	0xFF

#define MYXFS_REFCOUNT_EXTENT_FLAGS	(MYXFS_REFCOUNT_EXTENT_TYPE_MASK)

/*
 * This is the structure used to lay out a cui log item in the
 * log.  The cui_extents field is a variable size array whose
 * size is given by cui_nextents.
 */
struct myxfs_cui_log_format {
	uint16_t		cui_type;	/* cui log item type */
	uint16_t		cui_size;	/* size of this item */
	uint32_t		cui_nextents;	/* # extents to free */
	uint64_t		cui_id;		/* cui identifier */
	struct myxfs_phys_extent	cui_extents[];	/* array of extents */
};

static inline size_t
myxfs_cui_log_format_sizeof(
	unsigned int		nr)
{
	return sizeof(struct myxfs_cui_log_format) +
			nr * sizeof(struct myxfs_phys_extent);
}

/*
 * This is the structure used to lay out a cud log item in the
 * log.  The cud_extents array is a variable size array whose
 * size is given by cud_nextents;
 */
struct myxfs_cud_log_format {
	uint16_t		cud_type;	/* cud log item type */
	uint16_t		cud_size;	/* size of this item */
	uint32_t		__pad;
	uint64_t		cud_cui_id;	/* id of corresponding cui */
};

/*
 * BUI/BUD (inode block mapping) log format definitions
 */

/* bmbt me_flags: upper bits are flags, lower byte is type code */
/* Type codes are taken directly from enum myxfs_bmap_intent_type. */
#define MYXFS_BMAP_EXTENT_TYPE_MASK	0xFF

#define MYXFS_BMAP_EXTENT_ATTR_FORK	(1U << 31)
#define MYXFS_BMAP_EXTENT_UNWRITTEN	(1U << 30)
#define MYXFS_BMAP_EXTENT_REALTIME	(1U << 29)

#define MYXFS_BMAP_EXTENT_FLAGS		(MYXFS_BMAP_EXTENT_TYPE_MASK | \
					 MYXFS_BMAP_EXTENT_ATTR_FORK | \
					 MYXFS_BMAP_EXTENT_UNWRITTEN | \
					 MYXFS_BMAP_EXTENT_REALTIME)

/*
 * This is the structure used to lay out an bui log item in the
 * log.  The bui_extents field is a variable size array whose
 * size is given by bui_nextents.
 */
struct myxfs_bui_log_format {
	uint16_t		bui_type;	/* bui log item type */
	uint16_t		bui_size;	/* size of this item */
	uint32_t		bui_nextents;	/* # extents to free */
	uint64_t		bui_id;		/* bui identifier */
	struct myxfs_map_extent	bui_extents[];	/* array of extents to bmap */
};

static inline size_t
myxfs_bui_log_format_sizeof(
	unsigned int		nr)
{
	return sizeof(struct myxfs_bui_log_format) +
			nr * sizeof(struct myxfs_map_extent);
}

/*
 * This is the structure used to lay out an bud log item in the
 * log.  The bud_extents array is a variable size array whose
 * size is given by bud_nextents;
 */
struct myxfs_bud_log_format {
	uint16_t		bud_type;	/* bud log item type */
	uint16_t		bud_size;	/* size of this item */
	uint32_t		__pad;
	uint64_t		bud_bui_id;	/* id of corresponding bui */
};

/*
 * XMI/XMD (file mapping exchange) log format definitions
 */

/* This is the structure used to lay out an mapping exchange log item. */
struct myxfs_xmi_log_format {
	uint16_t		xmi_type;	/* xmi log item type */
	uint16_t		xmi_size;	/* size of this item */
	uint32_t		__pad;		/* must be zero */
	uint64_t		xmi_id;		/* xmi identifier */

	uint64_t		xmi_inode1;	/* inumber of first file */
	uint64_t		xmi_inode2;	/* inumber of second file */
	uint32_t		xmi_igen1;	/* generation of first file */
	uint32_t		xmi_igen2;	/* generation of second file */
	uint64_t		xmi_startoff1;	/* block offset into file1 */
	uint64_t		xmi_startoff2;	/* block offset into file2 */
	uint64_t		xmi_blockcount;	/* number of blocks */
	uint64_t		xmi_flags;	/* MYXFS_EXCHMAPS_* */
	uint64_t		xmi_isize1;	/* intended file1 size */
	uint64_t		xmi_isize2;	/* intended file2 size */
};

/* Exchange mappings between extended attribute forks instead of data forks. */
#define MYXFS_EXCHMAPS_ATTR_FORK		(1ULL << 0)

/* Set the file sizes when finished. */
#define MYXFS_EXCHMAPS_SET_SIZES		(1ULL << 1)

/*
 * Exchange the mappings of the two files only if the file allocation units
 * mapped to file1's range have been written.
 */
#define MYXFS_EXCHMAPS_INO1_WRITTEN	(1ULL << 2)

/* Clear the reflink flag from inode1 after the operation. */
#define MYXFS_EXCHMAPS_CLEAR_INO1_REFLINK	(1ULL << 3)

/* Clear the reflink flag from inode2 after the operation. */
#define MYXFS_EXCHMAPS_CLEAR_INO2_REFLINK	(1ULL << 4)

#define MYXFS_EXCHMAPS_LOGGED_FLAGS	(MYXFS_EXCHMAPS_ATTR_FORK | \
					 MYXFS_EXCHMAPS_SET_SIZES | \
					 MYXFS_EXCHMAPS_INO1_WRITTEN | \
					 MYXFS_EXCHMAPS_CLEAR_INO1_REFLINK | \
					 MYXFS_EXCHMAPS_CLEAR_INO2_REFLINK)

/* This is the structure used to lay out an mapping exchange done log item. */
struct myxfs_xmd_log_format {
	uint16_t		xmd_type;	/* xmd log item type */
	uint16_t		xmd_size;	/* size of this item */
	uint32_t		__pad;
	uint64_t		xmd_xmi_id;	/* id of corresponding xmi */
};

/*
 * Dquot Log format definitions.
 *
 * The first two fields must be the type and size fitting into
 * 32 bits : log_recovery code assumes that.
 */
typedef struct myxfs_dq_logformat {
	uint16_t		qlf_type;      /* dquot log item type */
	uint16_t		qlf_size;      /* size of this item */
	myxfs_dqid_t		qlf_id;	       /* usr/grp/proj id : 32 bits */
	int64_t			qlf_blkno;     /* blkno of dquot buffer */
	int32_t			qlf_len;       /* len of dquot buffer */
	uint32_t		qlf_boffset;   /* off of dquot in buffer */
} myxfs_dq_logformat_t;

/*
 * log format struct for QUOTAOFF records.
 * The first two fields must be the type and size fitting into
 * 32 bits : log_recovery code assumes that.
 * We write two LI_QUOTAOFF logitems per quotaoff, the last one keeps a pointer
 * to the first and ensures that the first logitem is taken out of the AIL
 * only when the last one is securely committed.
 */
typedef struct myxfs_qoff_logformat {
	unsigned short		qf_type;	/* quotaoff log item type */
	unsigned short		qf_size;	/* size of this item */
	unsigned int		qf_flags;	/* USR and/or GRP */
	char			qf_pad[12];	/* padding for future */
} myxfs_qoff_logformat_t;

/*
 * Disk quotas status in m_qflags, and also sb_qflags. 16 bits.
 */
#define MYXFS_UQUOTA_ACCT	0x0001  /* user quota accounting ON */
#define MYXFS_UQUOTA_ENFD	0x0002  /* user quota limits enforced */
#define MYXFS_UQUOTA_CHKD	0x0004  /* quotacheck run on usr quotas */
#define MYXFS_PQUOTA_ACCT	0x0008  /* project quota accounting ON */
#define MYXFS_OQUOTA_ENFD	0x0010  /* other (grp/prj) quota limits enforced */
#define MYXFS_OQUOTA_CHKD	0x0020  /* quotacheck run on other (grp/prj) quotas */
#define MYXFS_GQUOTA_ACCT	0x0040  /* group quota accounting ON */

/*
 * Conversion to and from the combined OQUOTA flag (if necessary)
 * is done only in myxfs_sb_qflags_to_disk() and myxfs_sb_qflags_from_disk()
 */
#define MYXFS_GQUOTA_ENFD	0x0080  /* group quota limits enforced */
#define MYXFS_GQUOTA_CHKD	0x0100  /* quotacheck run on group quotas */
#define MYXFS_PQUOTA_ENFD	0x0200  /* project quota limits enforced */
#define MYXFS_PQUOTA_CHKD	0x0400  /* quotacheck run on project quotas */

#define MYXFS_ALL_QUOTA_ACCT	\
		(MYXFS_UQUOTA_ACCT | MYXFS_GQUOTA_ACCT | MYXFS_PQUOTA_ACCT)
#define MYXFS_ALL_QUOTA_ENFD	\
		(MYXFS_UQUOTA_ENFD | MYXFS_GQUOTA_ENFD | MYXFS_PQUOTA_ENFD)
#define MYXFS_ALL_QUOTA_CHKD	\
		(MYXFS_UQUOTA_CHKD | MYXFS_GQUOTA_CHKD | MYXFS_PQUOTA_CHKD)

#define MYXFS_MOUNT_QUOTA_ALL	(MYXFS_UQUOTA_ACCT|MYXFS_UQUOTA_ENFD|\
				 MYXFS_UQUOTA_CHKD|MYXFS_GQUOTA_ACCT|\
				 MYXFS_GQUOTA_ENFD|MYXFS_GQUOTA_CHKD|\
				 MYXFS_PQUOTA_ACCT|MYXFS_PQUOTA_ENFD|\
				 MYXFS_PQUOTA_CHKD)

/*
 * Inode create log item structure
 *
 * Log recovery assumes the first two entries are the type and size and they fit
 * in 32 bits. Also in host order (ugh) so they have to be 32 bit aligned so
 * decoding can be done correctly.
 */
struct myxfs_icreate_log {
	uint16_t	icl_type;	/* type of log format structure */
	uint16_t	icl_size;	/* size of log format structure */
	__be32		icl_ag;		/* ag being allocated in */
	__be32		icl_agbno;	/* start block of inode range */
	__be32		icl_count;	/* number of inodes to initialise */
	__be32		icl_isize;	/* size of inodes */
	__be32		icl_length;	/* length of extent to initialise */
	__be32		icl_gen;	/* inode generation number to use */
};

/*
 * Flags for deferred attribute operations.
 * Upper bits are flags, lower byte is type code
 */
#define MYXFS_ATTRI_OP_FLAGS_SET		1	/* Set the attribute */
#define MYXFS_ATTRI_OP_FLAGS_REMOVE	2	/* Remove the attribute */
#define MYXFS_ATTRI_OP_FLAGS_REPLACE	3	/* Replace the attribute */
#define MYXFS_ATTRI_OP_FLAGS_PPTR_SET	4	/* Set parent pointer */
#define MYXFS_ATTRI_OP_FLAGS_PPTR_REMOVE	5	/* Remove parent pointer */
#define MYXFS_ATTRI_OP_FLAGS_PPTR_REPLACE	6	/* Replace parent pointer */
#define MYXFS_ATTRI_OP_FLAGS_TYPE_MASK	0xFF	/* Flags type mask */

/*
 * alfi_attr_filter captures the state of myxfs_da_args.attr_filter, so it should
 * never have any other bits set.
 */
#define MYXFS_ATTRI_FILTER_MASK		(MYXFS_ATTR_ROOT | \
					 MYXFS_ATTR_SECURE | \
					 MYXFS_ATTR_PARENT | \
					 MYXFS_ATTR_INCOMPLETE)

/*
 * This is the structure used to lay out an attr log item in the
 * log.
 */
struct myxfs_attri_log_format {
	uint16_t	alfi_type;	/* attri log item type */
	uint16_t	alfi_size;	/* size of this item */
	uint32_t	alfi_igen;	/* generation of alfi_ino for pptr ops */
	uint64_t	alfi_id;	/* attri identifier */
	uint64_t	alfi_ino;	/* the inode for this attr operation */
	uint32_t	alfi_op_flags;	/* marks the op as a set or remove */
	union {
		uint32_t	alfi_name_len;	/* attr name length */
		struct {
			/*
			 * For PPTR_REPLACE, these are the lengths of the old
			 * and new attr names.  The new and old values must
			 * have the same length.
			 */
			uint16_t	alfi_old_name_len;
			uint16_t	alfi_new_name_len;
		};
	};
	uint32_t	alfi_value_len;	/* attr value length */
	uint32_t	alfi_attr_filter;/* attr filter flags */
};

struct myxfs_attrd_log_format {
	uint16_t	alfd_type;	/* attrd log item type */
	uint16_t	alfd_size;	/* size of this item */
	uint32_t	__pad;		/* pad to 64 bit aligned */
	uint64_t	alfd_alf_id;	/* id of corresponding attri */
};

#endif /* __MYXFS_LOG_FORMAT_H__ */
