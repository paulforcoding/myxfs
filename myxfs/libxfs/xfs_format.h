/* SPDX-License-Identifier: GPL-2.0 */
/*
 * Copyright (c) 2000-2005 Silicon Graphics, Inc.
 * All Rights Reserved.
 */
#ifndef __MYXFS_FORMAT_H__
#define __MYXFS_FORMAT_H__

/*
 * MYXFS On Disk Format Definitions
 *
 * This header file defines all the on-disk format definitions for
 * general MYXFS objects. Directory and attribute related objects are defined in
 * myxfs_da_format.h, which log and log item formats are defined in
 * myxfs_log_format.h. Everything else goes here.
 */

struct myxfs_mount;
struct myxfs_trans;
struct myxfs_inode;
struct myxfs_buf;
struct myxfs_ifork;

/*
 * Super block
 * Fits into a sector-sized buffer at address 0 of each allocation group.
 * Only the first of these is ever updated except during growfs.
 */
#define	MYXFS_SB_MAGIC		0x58465342	/* 'MYXFSB' */
#define	MYXFS_SB_VERSION_1	1		/* 5.3, 6.0.1, 6.1 */
#define	MYXFS_SB_VERSION_2	2		/* 6.2 - attributes */
#define	MYXFS_SB_VERSION_3	3		/* 6.2 - new inode version */
#define	MYXFS_SB_VERSION_4	4		/* 6.2+ - bitmask version */
#define	MYXFS_SB_VERSION_5	5		/* CRC enabled filesystem */
#define	MYXFS_SB_VERSION_NUMBITS		0x000f
#define	MYXFS_SB_VERSION_ALLFBITS		0xfff0
#define	MYXFS_SB_VERSION_ATTRBIT		0x0010
#define	MYXFS_SB_VERSION_NLINKBIT		0x0020
#define	MYXFS_SB_VERSION_QUOTABIT		0x0040
#define	MYXFS_SB_VERSION_ALIGNBIT		0x0080
#define	MYXFS_SB_VERSION_DALIGNBIT	0x0100
#define	MYXFS_SB_VERSION_SHAREDBIT	0x0200
#define MYXFS_SB_VERSION_LOGV2BIT		0x0400
#define MYXFS_SB_VERSION_SECTORBIT	0x0800
#define	MYXFS_SB_VERSION_EXTFLGBIT	0x1000
#define	MYXFS_SB_VERSION_DIRV2BIT		0x2000
#define	MYXFS_SB_VERSION_BORGBIT		0x4000	/* ASCII only case-insens. */
#define	MYXFS_SB_VERSION_MOREBITSBIT	0x8000

/*
 * The size of a single extended attribute on disk is limited by
 * the size of index values within the attribute entries themselves.
 * These are be16 fields, so we can only support attribute data
 * sizes up to 2^16 bytes in length.
 */
#define MYXFS_XATTR_SIZE_MAX (1 << 16)

/*
 * Supported feature bit list is just all bits in the versionnum field because
 * we've used them all up and understand them all. Except, of course, for the
 * shared superblock bit, which nobody knows what it does and so is unsupported.
 */
#define	MYXFS_SB_VERSION_OKBITS		\
	((MYXFS_SB_VERSION_NUMBITS | MYXFS_SB_VERSION_ALLFBITS) & \
		~MYXFS_SB_VERSION_SHAREDBIT)

/*
 * There are two words to hold MYXFS "feature" bits: the original
 * word, sb_versionnum, and sb_features2.  Whenever a bit is set in
 * sb_features2, the feature bit MYXFS_SB_VERSION_MOREBITSBIT must be set.
 *
 * These defines represent bits in sb_features2.
 */
#define MYXFS_SB_VERSION2_RESERVED1BIT	0x00000001
#define MYXFS_SB_VERSION2_LAZYSBCOUNTBIT	0x00000002	/* Superblk counters */
#define MYXFS_SB_VERSION2_RESERVED4BIT	0x00000004
#define MYXFS_SB_VERSION2_ATTR2BIT	0x00000008	/* Inline attr rework */
#define MYXFS_SB_VERSION2_PARENTBIT	0x00000010	/* parent pointers */
#define MYXFS_SB_VERSION2_PROJID32BIT	0x00000080	/* 32 bit project id */
#define MYXFS_SB_VERSION2_CRCBIT		0x00000100	/* metadata CRCs */
#define MYXFS_SB_VERSION2_FTYPE		0x00000200	/* inode type in dir */

#define	MYXFS_SB_VERSION2_OKBITS		\
	(MYXFS_SB_VERSION2_LAZYSBCOUNTBIT	| \
	 MYXFS_SB_VERSION2_ATTR2BIT	| \
	 MYXFS_SB_VERSION2_PROJID32BIT	| \
	 MYXFS_SB_VERSION2_FTYPE)

/* Maximum size of the myxfs filesystem label, no terminating NULL */
#define MYXFSLABEL_MAX			12

/*
 * Superblock - in core version.  Must be padded to 64 bit alignment.
 */
typedef struct myxfs_sb {
	uint32_t	sb_magicnum;	/* magic number == MYXFS_SB_MAGIC */
	uint32_t	sb_blocksize;	/* logical block size, bytes */
	myxfs_rfsblock_t	sb_dblocks;	/* number of data blocks */
	myxfs_rfsblock_t	sb_rblocks;	/* number of realtime blocks */
	myxfs_rtbxlen_t	sb_rextents;	/* number of realtime extents */
	uuid_t		sb_uuid;	/* user-visible file system unique id */
	myxfs_fsblock_t	sb_logstart;	/* starting block of log if internal */
	myxfs_ino_t	sb_rootino;	/* root inode number */
	myxfs_ino_t	sb_rbmino;	/* bitmap inode for realtime extents */
	myxfs_ino_t	sb_rsumino;	/* summary inode for rt bitmap */
	myxfs_agblock_t	sb_rextsize;	/* realtime extent size, blocks */
	myxfs_agblock_t	sb_agblocks;	/* size of an allocation group */
	myxfs_agnumber_t	sb_agcount;	/* number of allocation groups */
	myxfs_extlen_t	sb_rbmblocks;	/* number of rt bitmap blocks */
	myxfs_extlen_t	sb_logblocks;	/* number of log blocks */
	uint16_t	sb_versionnum;	/* header version == MYXFS_SB_VERSION */
	uint16_t	sb_sectsize;	/* volume sector size, bytes */
	uint16_t	sb_inodesize;	/* inode size, bytes */
	uint16_t	sb_inopblock;	/* inodes per block */
	char		sb_fname[MYXFSLABEL_MAX]; /* file system name */
	uint8_t		sb_blocklog;	/* log2 of sb_blocksize */
	uint8_t		sb_sectlog;	/* log2 of sb_sectsize */
	uint8_t		sb_inodelog;	/* log2 of sb_inodesize */
	uint8_t		sb_inopblog;	/* log2 of sb_inopblock */
	uint8_t		sb_agblklog;	/* log2 of sb_agblocks (rounded up) */
	uint8_t		sb_rextslog;	/* log2 of sb_rextents */
	uint8_t		sb_inprogress;	/* mkfs is in progress, don't mount */
	uint8_t		sb_imax_pct;	/* max % of fs for inode space */
					/* statistics */
	/*
	 * These fields must remain contiguous.  If you really
	 * want to change their layout, make sure you fix the
	 * code in myxfs_trans_apply_sb_deltas().
	 */
	uint64_t	sb_icount;	/* allocated inodes */
	uint64_t	sb_ifree;	/* free inodes */
	uint64_t	sb_fdblocks;	/* free data blocks */
	uint64_t	sb_frextents;	/* free realtime extents */
	/*
	 * End contiguous fields.
	 */
	myxfs_ino_t	sb_uquotino;	/* user quota inode */
	myxfs_ino_t	sb_gquotino;	/* group quota inode */
	uint16_t	sb_qflags;	/* quota flags */
	uint8_t		sb_flags;	/* misc. flags */
	uint8_t		sb_shared_vn;	/* shared version number */
	myxfs_extlen_t	sb_inoalignmt;	/* inode chunk alignment, fsblocks */
	uint32_t	sb_unit;	/* stripe or raid unit */
	uint32_t	sb_width;	/* stripe or raid width */
	uint8_t		sb_dirblklog;	/* log2 of dir block size (fsbs) */
	uint8_t		sb_logsectlog;	/* log2 of the log sector size */
	uint16_t	sb_logsectsize;	/* sector size for the log, bytes */
	uint32_t	sb_logsunit;	/* stripe unit size for the log */
	uint32_t	sb_features2;	/* additional feature bits */

	/*
	 * bad features2 field as a result of failing to pad the sb structure to
	 * 64 bits. Some machines will be using this field for features2 bits.
	 * Easiest just to mark it bad and not use it for anything else.
	 *
	 * This is not kept up to date in memory; it is always overwritten by
	 * the value in sb_features2 when formatting the incore superblock to
	 * the disk buffer.
	 */
	uint32_t	sb_bad_features2;

	/* version 5 superblock fields start here */

	/* feature masks */
	uint32_t	sb_features_compat;
	uint32_t	sb_features_ro_compat;
	uint32_t	sb_features_incompat;
	uint32_t	sb_features_log_incompat;

	uint32_t	sb_crc;		/* superblock crc */
	myxfs_extlen_t	sb_spino_align;	/* sparse inode chunk alignment */

	myxfs_ino_t	sb_pquotino;	/* project quota inode */
	myxfs_lsn_t	sb_lsn;		/* last write sequence */
	uuid_t		sb_meta_uuid;	/* metadata file system unique id */

	myxfs_ino_t	sb_metadirino;	/* metadata directory tree root */

	myxfs_rgnumber_t	sb_rgcount;	/* number of realtime groups */
	myxfs_rtxlen_t	sb_rgextents;	/* size of a realtime group in rtx */

	uint8_t		sb_rgblklog;    /* rt group number shift */
	uint8_t		sb_pad[7];	/* zeroes */

	/* must be padded to 64 bit alignment */
} myxfs_sb_t;

/*
 * Superblock - on disk version.
 * Must be padded to 64 bit alignment.
 */
struct myxfs_dsb {
	__be32		sb_magicnum;	/* magic number == MYXFS_SB_MAGIC */
	__be32		sb_blocksize;	/* logical block size, bytes */
	__be64		sb_dblocks;	/* number of data blocks */
	__be64		sb_rblocks;	/* number of realtime blocks */
	__be64		sb_rextents;	/* number of realtime extents */
	uuid_t		sb_uuid;	/* user-visible file system unique id */
	__be64		sb_logstart;	/* starting block of log if internal */
	__be64		sb_rootino;	/* root inode number */
	__be64		sb_rbmino;	/* bitmap inode for realtime extents */
	__be64		sb_rsumino;	/* summary inode for rt bitmap */
	__be32		sb_rextsize;	/* realtime extent size, blocks */
	__be32		sb_agblocks;	/* size of an allocation group */
	__be32		sb_agcount;	/* number of allocation groups */
	__be32		sb_rbmblocks;	/* number of rt bitmap blocks */
	__be32		sb_logblocks;	/* number of log blocks */
	__be16		sb_versionnum;	/* header version == MYXFS_SB_VERSION */
	__be16		sb_sectsize;	/* volume sector size, bytes */
	__be16		sb_inodesize;	/* inode size, bytes */
	__be16		sb_inopblock;	/* inodes per block */
	char		sb_fname[MYXFSLABEL_MAX]; /* file system name */
	__u8		sb_blocklog;	/* log2 of sb_blocksize */
	__u8		sb_sectlog;	/* log2 of sb_sectsize */
	__u8		sb_inodelog;	/* log2 of sb_inodesize */
	__u8		sb_inopblog;	/* log2 of sb_inopblock */
	__u8		sb_agblklog;	/* log2 of sb_agblocks (rounded up) */
	__u8		sb_rextslog;	/* log2 of sb_rextents */
	__u8		sb_inprogress;	/* mkfs is in progress, don't mount */
	__u8		sb_imax_pct;	/* max % of fs for inode space */
					/* statistics */
	/*
	 * These fields must remain contiguous.  If you really
	 * want to change their layout, make sure you fix the
	 * code in myxfs_trans_apply_sb_deltas().
	 */
	__be64		sb_icount;	/* allocated inodes */
	__be64		sb_ifree;	/* free inodes */
	__be64		sb_fdblocks;	/* free data blocks */
	__be64		sb_frextents;	/* free realtime extents */
	/*
	 * End contiguous fields.
	 */
	__be64		sb_uquotino;	/* user quota inode */
	__be64		sb_gquotino;	/* group quota inode */
	__be16		sb_qflags;	/* quota flags */
	__u8		sb_flags;	/* misc. flags */
	__u8		sb_shared_vn;	/* shared version number */
	__be32		sb_inoalignmt;	/* inode chunk alignment, fsblocks */
	__be32		sb_unit;	/* stripe or raid unit */
	__be32		sb_width;	/* stripe or raid width */
	__u8		sb_dirblklog;	/* log2 of dir block size (fsbs) */
	__u8		sb_logsectlog;	/* log2 of the log sector size */
	__be16		sb_logsectsize;	/* sector size for the log, bytes */
	__be32		sb_logsunit;	/* stripe unit size for the log */
	__be32		sb_features2;	/* additional feature bits */
	/*
	 * bad features2 field as a result of failing to pad the sb
	 * structure to 64 bits. Some machines will be using this field
	 * for features2 bits. Easiest just to mark it bad and not use
	 * it for anything else.
	 */
	__be32		sb_bad_features2;

	/* version 5 superblock fields start here */

	/* feature masks */
	__be32		sb_features_compat;
	__be32		sb_features_ro_compat;
	__be32		sb_features_incompat;
	__be32		sb_features_log_incompat;

	__le32		sb_crc;		/* superblock crc */
	__be32		sb_spino_align;	/* sparse inode chunk alignment */

	__be64		sb_pquotino;	/* project quota inode */
	__be64		sb_lsn;		/* last write sequence */
	uuid_t		sb_meta_uuid;	/* metadata file system unique id */

	__be64		sb_metadirino;	/* metadata directory tree root */
	__be32		sb_rgcount;	/* # of realtime groups */
	__be32		sb_rgextents;	/* size of rtgroup in rtx */

	__u8		sb_rgblklog;    /* rt group number shift */
	__u8		sb_pad[7];	/* zeroes */

	/*
	 * The size of this structure must be padded to 64 bit alignment.
	 *
	 * NOTE: Don't forget to update secondary_sb_whack in myxfs_repair when
	 * adding new fields here.
	 */
};

#define MYXFS_SB_CRC_OFF		offsetof(struct myxfs_dsb, sb_crc)

/*
 * Misc. Flags - warning - these will be cleared by myxfs_repair unless
 * a feature bit is set when the flag is used.
 */
#define MYXFS_SBF_NOFLAGS		0x00	/* no flags set */
#define MYXFS_SBF_READONLY	0x01	/* only read-only mounts allowed */

/*
 * define max. shared version we can interoperate with
 */
#define MYXFS_SB_MAX_SHARED_VN	0

#define	MYXFS_SB_VERSION_NUM(sbp)	((sbp)->sb_versionnum & MYXFS_SB_VERSION_NUMBITS)

static inline bool myxfs_sb_is_v5(const struct myxfs_sb *sbp)
{
	return MYXFS_SB_VERSION_NUM(sbp) == MYXFS_SB_VERSION_5;
}

/*
 * Detect a mismatched features2 field.  Older kernels read/wrote
 * this into the wrong slot, so to be safe we keep them in sync.
 */
static inline bool myxfs_sb_has_mismatched_features2(const struct myxfs_sb *sbp)
{
	return sbp->sb_bad_features2 != sbp->sb_features2;
}

static inline bool myxfs_sb_version_hasmorebits(const struct myxfs_sb *sbp)
{
	return myxfs_sb_is_v5(sbp) ||
	       (sbp->sb_versionnum & MYXFS_SB_VERSION_MOREBITSBIT);
}

static inline void myxfs_sb_version_addattr(struct myxfs_sb *sbp)
{
	sbp->sb_versionnum |= MYXFS_SB_VERSION_ATTRBIT;
}

static inline void myxfs_sb_version_addquota(struct myxfs_sb *sbp)
{
	sbp->sb_versionnum |= MYXFS_SB_VERSION_QUOTABIT;
}

static inline void myxfs_sb_version_addattr2(struct myxfs_sb *sbp)
{
	sbp->sb_versionnum |= MYXFS_SB_VERSION_MOREBITSBIT;
	sbp->sb_features2 |= MYXFS_SB_VERSION2_ATTR2BIT;
}

static inline void myxfs_sb_version_addprojid32(struct myxfs_sb *sbp)
{
	sbp->sb_versionnum |= MYXFS_SB_VERSION_MOREBITSBIT;
	sbp->sb_features2 |= MYXFS_SB_VERSION2_PROJID32BIT;
}

/*
 * Extended v5 superblock feature masks. These are to be used for new v5
 * superblock features only.
 *
 * Compat features are new features that old kernels will not notice or affect
 * and so can mount read-write without issues.
 *
 * RO-Compat (read only) are features that old kernels can read but will break
 * if they write. Hence only read-only mounts of such filesystems are allowed on
 * kernels that don't support the feature bit.
 *
 * InCompat features are features which old kernels will not understand and so
 * must not mount.
 *
 * Log-InCompat features are for changes to log formats or new transactions that
 * can't be replayed on older kernels. The fields are set when the filesystem is
 * mounted, and a clean unmount clears the fields.
 */
#define MYXFS_SB_FEAT_COMPAT_ALL 0
#define MYXFS_SB_FEAT_COMPAT_UNKNOWN	~MYXFS_SB_FEAT_COMPAT_ALL
static inline bool
myxfs_sb_has_compat_feature(
	const struct myxfs_sb	*sbp,
	uint32_t		feature)
{
	return (sbp->sb_features_compat & feature) != 0;
}

#define MYXFS_SB_FEAT_RO_COMPAT_FINOBT   (1 << 0)		/* free inode btree */
#define MYXFS_SB_FEAT_RO_COMPAT_RMAPBT   (1 << 1)		/* reverse map btree */
#define MYXFS_SB_FEAT_RO_COMPAT_REFLINK  (1 << 2)		/* reflinked files */
#define MYXFS_SB_FEAT_RO_COMPAT_INOBTCNT (1 << 3)		/* inobt block counts */
#define MYXFS_SB_FEAT_RO_COMPAT_ALL \
		(MYXFS_SB_FEAT_RO_COMPAT_FINOBT | \
		 MYXFS_SB_FEAT_RO_COMPAT_RMAPBT | \
		 MYXFS_SB_FEAT_RO_COMPAT_REFLINK| \
		 MYXFS_SB_FEAT_RO_COMPAT_INOBTCNT)
#define MYXFS_SB_FEAT_RO_COMPAT_UNKNOWN	~MYXFS_SB_FEAT_RO_COMPAT_ALL
static inline bool
myxfs_sb_has_ro_compat_feature(
	const struct myxfs_sb	*sbp,
	uint32_t		feature)
{
	return (sbp->sb_features_ro_compat & feature) != 0;
}

#define MYXFS_SB_FEAT_INCOMPAT_FTYPE	(1 << 0)  /* filetype in dirent */
#define MYXFS_SB_FEAT_INCOMPAT_SPINODES	(1 << 1)  /* sparse inode chunks */
#define MYXFS_SB_FEAT_INCOMPAT_META_UUID	(1 << 2)  /* metadata UUID */
#define MYXFS_SB_FEAT_INCOMPAT_BIGTIME	(1 << 3)  /* large timestamps */
#define MYXFS_SB_FEAT_INCOMPAT_NEEDSREPAIR (1 << 4) /* needs myxfs_repair */
#define MYXFS_SB_FEAT_INCOMPAT_NREXT64	(1 << 5)  /* large extent counters */
#define MYXFS_SB_FEAT_INCOMPAT_EXCHRANGE	(1 << 6)  /* exchangerange supported */
#define MYXFS_SB_FEAT_INCOMPAT_PARENT	(1 << 7)  /* parent pointers */
#define MYXFS_SB_FEAT_INCOMPAT_METADIR	(1 << 8)  /* metadata dir tree */
#define MYXFS_SB_FEAT_INCOMPAT_ALL \
		(MYXFS_SB_FEAT_INCOMPAT_FTYPE | \
		 MYXFS_SB_FEAT_INCOMPAT_SPINODES | \
		 MYXFS_SB_FEAT_INCOMPAT_META_UUID | \
		 MYXFS_SB_FEAT_INCOMPAT_BIGTIME | \
		 MYXFS_SB_FEAT_INCOMPAT_NEEDSREPAIR | \
		 MYXFS_SB_FEAT_INCOMPAT_NREXT64 | \
		 MYXFS_SB_FEAT_INCOMPAT_EXCHRANGE)

#define MYXFS_SB_FEAT_INCOMPAT_UNKNOWN	~MYXFS_SB_FEAT_INCOMPAT_ALL
static inline bool
myxfs_sb_has_incompat_feature(
	const struct myxfs_sb	*sbp,
	uint32_t		feature)
{
	return (sbp->sb_features_incompat & feature) != 0;
}

#define MYXFS_SB_FEAT_INCOMPAT_LOG_XATTRS   (1 << 0)	/* Delayed Attributes */
#define MYXFS_SB_FEAT_INCOMPAT_LOG_ALL \
	(MYXFS_SB_FEAT_INCOMPAT_LOG_XATTRS)
#define MYXFS_SB_FEAT_INCOMPAT_LOG_UNKNOWN	~MYXFS_SB_FEAT_INCOMPAT_LOG_ALL
static inline bool
myxfs_sb_has_incompat_log_feature(
	const struct myxfs_sb	*sbp,
	uint32_t		feature)
{
	return (sbp->sb_features_log_incompat & feature) != 0;
}

static inline void
myxfs_sb_remove_incompat_log_features(
	struct myxfs_sb	*sbp)
{
	sbp->sb_features_log_incompat &= ~MYXFS_SB_FEAT_INCOMPAT_LOG_ALL;
}

static inline void
myxfs_sb_add_incompat_log_features(
	struct myxfs_sb	*sbp,
	unsigned int	features)
{
	sbp->sb_features_log_incompat |= features;
}

static inline bool myxfs_sb_version_haslogxattrs(const struct myxfs_sb *sbp)
{
	return myxfs_sb_is_v5(sbp) && (sbp->sb_features_log_incompat &
		 MYXFS_SB_FEAT_INCOMPAT_LOG_XATTRS);
}

static inline bool
myxfs_is_quota_inode(struct myxfs_sb *sbp, myxfs_ino_t ino)
{
	return (ino == sbp->sb_uquotino ||
		ino == sbp->sb_gquotino ||
		ino == sbp->sb_pquotino);
}

#define MYXFS_SB_DADDR		((myxfs_daddr_t)0) /* daddr in filesystem/ag */
#define	MYXFS_SB_BLOCK(mp)	MYXFS_HDR_BLOCK(mp, MYXFS_SB_DADDR)

#define	MYXFS_HDR_BLOCK(mp,d)	((myxfs_agblock_t)MYXFS_BB_TO_FSBT(mp,d))
#define	MYXFS_DADDR_TO_FSB(mp,d)	MYXFS_AGB_TO_FSB(mp, \
			myxfs_daddr_to_agno(mp,d), myxfs_daddr_to_agbno(mp,d))
#define	MYXFS_FSB_TO_DADDR(mp,fsbno)	MYXFS_AGB_TO_DADDR(mp, \
			MYXFS_FSB_TO_AGNO(mp,fsbno), MYXFS_FSB_TO_AGBNO(mp,fsbno))

/*
 * File system sector to basic block conversions.
 */
#define MYXFS_FSS_TO_BB(mp,sec)	((sec) << (mp)->m_sectbb_log)

/*
 * File system block to basic block conversions.
 */
#define	MYXFS_FSB_TO_BB(mp,fsbno)	((fsbno) << (mp)->m_blkbb_log)
#define	MYXFS_BB_TO_FSB(mp,bb)	\
	(((bb) + (MYXFS_FSB_TO_BB(mp,1) - 1)) >> (mp)->m_blkbb_log)
#define	MYXFS_BB_TO_FSBT(mp,bb)	((bb) >> (mp)->m_blkbb_log)

/*
 * File system block to byte conversions.
 */
#define MYXFS_FSB_TO_B(mp,fsbno)	((myxfs_fsize_t)(fsbno) << (mp)->m_sb.sb_blocklog)
#define MYXFS_B_TO_FSB(mp,b)	\
	((((uint64_t)(b)) + (mp)->m_blockmask) >> (mp)->m_sb.sb_blocklog)
#define MYXFS_B_TO_FSBT(mp,b)	(((uint64_t)(b)) >> (mp)->m_sb.sb_blocklog)

/*
 * Allocation group header
 *
 * This is divided into three structures, placed in sequential 512-byte
 * buffers after a copy of the superblock (also in a 512-byte buffer).
 */
#define	MYXFS_AGF_MAGIC	0x58414746	/* 'XAGF' */
#define	MYXFS_AGI_MAGIC	0x58414749	/* 'XAGI' */
#define	MYXFS_AGFL_MAGIC	0x5841464c	/* 'XAFL' */
#define	MYXFS_AGF_VERSION	1
#define	MYXFS_AGI_VERSION	1

#define	MYXFS_AGF_GOOD_VERSION(v)	((v) == MYXFS_AGF_VERSION)
#define	MYXFS_AGI_GOOD_VERSION(v)	((v) == MYXFS_AGI_VERSION)

/*
 * agf_cnt_level in the first AGF overlaps the EFS superblock's magic number.
 * Since the magic numbers valid for EFS are > 64k, our value cannot be confused
 * for an EFS superblock.
 */

typedef struct myxfs_agf {
	/*
	 * Common allocation group header information
	 */
	__be32		agf_magicnum;	/* magic number == MYXFS_AGF_MAGIC */
	__be32		agf_versionnum;	/* header version == MYXFS_AGF_VERSION */
	__be32		agf_seqno;	/* sequence # starting from 0 */
	__be32		agf_length;	/* size in blocks of a.g. */
	/*
	 * Freespace and rmap information
	 */
	__be32		agf_bno_root;	/* bnobt root block */
	__be32		agf_cnt_root;	/* cntbt root block */
	__be32		agf_rmap_root;	/* rmapbt root block */

	__be32		agf_bno_level;	/* bnobt btree levels */
	__be32		agf_cnt_level;	/* cntbt btree levels */
	__be32		agf_rmap_level;	/* rmapbt btree levels */

	__be32		agf_flfirst;	/* first freelist block's index */
	__be32		agf_fllast;	/* last freelist block's index */
	__be32		agf_flcount;	/* count of blocks in freelist */
	__be32		agf_freeblks;	/* total free blocks */

	__be32		agf_longest;	/* longest free space */
	__be32		agf_btreeblks;	/* # of blocks held in AGF btrees */
	uuid_t		agf_uuid;	/* uuid of filesystem */

	__be32		agf_rmap_blocks;	/* rmapbt blocks used */
	__be32		agf_refcount_blocks;	/* refcountbt blocks used */

	__be32		agf_refcount_root;	/* refcount tree root block */
	__be32		agf_refcount_level;	/* refcount btree levels */

	/*
	 * reserve some contiguous space for future logged fields before we add
	 * the unlogged fields. This makes the range logging via flags and
	 * structure offsets much simpler.
	 */
	__be64		agf_spare64[14];

	/* unlogged fields, written during buffer writeback. */
	__be64		agf_lsn;	/* last write sequence */
	__be32		agf_crc;	/* crc of agf sector */
	__be32		agf_spare2;

	/* structure must be padded to 64 bit alignment */
} myxfs_agf_t;

#define MYXFS_AGF_CRC_OFF		offsetof(struct myxfs_agf, agf_crc)

#define	MYXFS_AGF_MAGICNUM	(1u << 0)
#define	MYXFS_AGF_VERSIONNUM	(1u << 1)
#define	MYXFS_AGF_SEQNO		(1u << 2)
#define	MYXFS_AGF_LENGTH		(1u << 3)
#define	MYXFS_AGF_ROOTS		(1u << 4)
#define	MYXFS_AGF_LEVELS		(1u << 5)
#define	MYXFS_AGF_FLFIRST		(1u << 6)
#define	MYXFS_AGF_FLLAST		(1u << 7)
#define	MYXFS_AGF_FLCOUNT		(1u << 8)
#define	MYXFS_AGF_FREEBLKS	(1u << 9)
#define	MYXFS_AGF_LONGEST		(1u << 10)
#define	MYXFS_AGF_BTREEBLKS	(1u << 11)
#define	MYXFS_AGF_UUID		(1u << 12)
#define	MYXFS_AGF_RMAP_BLOCKS	(1u << 13)
#define	MYXFS_AGF_REFCOUNT_BLOCKS	(1u << 14)
#define	MYXFS_AGF_REFCOUNT_ROOT	(1u << 15)
#define	MYXFS_AGF_REFCOUNT_LEVEL	(1u << 16)
#define	MYXFS_AGF_SPARE64		(1u << 17)
#define	MYXFS_AGF_NUM_BITS	18
#define	MYXFS_AGF_ALL_BITS	((1u << MYXFS_AGF_NUM_BITS) - 1)

#define MYXFS_AGF_FLAGS \
	{ MYXFS_AGF_MAGICNUM,	"MAGICNUM" }, \
	{ MYXFS_AGF_VERSIONNUM,	"VERSIONNUM" }, \
	{ MYXFS_AGF_SEQNO,	"SEQNO" }, \
	{ MYXFS_AGF_LENGTH,	"LENGTH" }, \
	{ MYXFS_AGF_ROOTS,	"ROOTS" }, \
	{ MYXFS_AGF_LEVELS,	"LEVELS" }, \
	{ MYXFS_AGF_FLFIRST,	"FLFIRST" }, \
	{ MYXFS_AGF_FLLAST,	"FLLAST" }, \
	{ MYXFS_AGF_FLCOUNT,	"FLCOUNT" }, \
	{ MYXFS_AGF_FREEBLKS,	"FREEBLKS" }, \
	{ MYXFS_AGF_LONGEST,	"LONGEST" }, \
	{ MYXFS_AGF_BTREEBLKS,	"BTREEBLKS" }, \
	{ MYXFS_AGF_UUID,		"UUID" }, \
	{ MYXFS_AGF_RMAP_BLOCKS,	"RMAP_BLOCKS" }, \
	{ MYXFS_AGF_REFCOUNT_BLOCKS,	"REFCOUNT_BLOCKS" }, \
	{ MYXFS_AGF_REFCOUNT_ROOT,	"REFCOUNT_ROOT" }, \
	{ MYXFS_AGF_REFCOUNT_LEVEL,	"REFCOUNT_LEVEL" }, \
	{ MYXFS_AGF_SPARE64,	"SPARE64" }

/* disk block (myxfs_daddr_t) in the AG */
#define MYXFS_AGF_DADDR(mp)	((myxfs_daddr_t)(1 << (mp)->m_sectbb_log))
#define	MYXFS_AGF_BLOCK(mp)	MYXFS_HDR_BLOCK(mp, MYXFS_AGF_DADDR(mp))

/*
 * Size of the unlinked inode hash table in the agi.
 */
#define	MYXFS_AGI_UNLINKED_BUCKETS	64

typedef struct myxfs_agi {
	/*
	 * Common allocation group header information
	 */
	__be32		agi_magicnum;	/* magic number == MYXFS_AGI_MAGIC */
	__be32		agi_versionnum;	/* header version == MYXFS_AGI_VERSION */
	__be32		agi_seqno;	/* sequence # starting from 0 */
	__be32		agi_length;	/* size in blocks of a.g. */
	/*
	 * Inode information
	 * Inodes are mapped by interpreting the inode number, so no
	 * mapping data is needed here.
	 */
	__be32		agi_count;	/* count of allocated inodes */
	__be32		agi_root;	/* root of inode btree */
	__be32		agi_level;	/* levels in inode btree */
	__be32		agi_freecount;	/* number of free inodes */

	__be32		agi_newino;	/* new inode just allocated */
	__be32		agi_dirino;	/* last directory inode chunk */
	/*
	 * Hash table of inodes which have been unlinked but are
	 * still being referenced.
	 */
	__be32		agi_unlinked[MYXFS_AGI_UNLINKED_BUCKETS];
	/*
	 * This marks the end of logging region 1 and start of logging region 2.
	 */
	uuid_t		agi_uuid;	/* uuid of filesystem */
	__be32		agi_crc;	/* crc of agi sector */
	__be32		agi_pad32;
	__be64		agi_lsn;	/* last write sequence */

	__be32		agi_free_root; /* root of the free inode btree */
	__be32		agi_free_level;/* levels in free inode btree */

	__be32		agi_iblocks;	/* inobt blocks used */
	__be32		agi_fblocks;	/* finobt blocks used */

	/* structure must be padded to 64 bit alignment */
} myxfs_agi_t;

#define MYXFS_AGI_CRC_OFF		offsetof(struct myxfs_agi, agi_crc)

#define	MYXFS_AGI_MAGICNUM	(1u << 0)
#define	MYXFS_AGI_VERSIONNUM	(1u << 1)
#define	MYXFS_AGI_SEQNO		(1u << 2)
#define	MYXFS_AGI_LENGTH		(1u << 3)
#define	MYXFS_AGI_COUNT		(1u << 4)
#define	MYXFS_AGI_ROOT		(1u << 5)
#define	MYXFS_AGI_LEVEL		(1u << 6)
#define	MYXFS_AGI_FREECOUNT	(1u << 7)
#define	MYXFS_AGI_NEWINO		(1u << 8)
#define	MYXFS_AGI_DIRINO		(1u << 9)
#define	MYXFS_AGI_UNLINKED	(1u << 10)
#define	MYXFS_AGI_NUM_BITS_R1	11	/* end of the 1st agi logging region */
#define	MYXFS_AGI_ALL_BITS_R1	((1u << MYXFS_AGI_NUM_BITS_R1) - 1)
#define	MYXFS_AGI_FREE_ROOT	(1u << 11)
#define	MYXFS_AGI_FREE_LEVEL	(1u << 12)
#define	MYXFS_AGI_IBLOCKS		(1u << 13) /* both inobt/finobt block counters */
#define	MYXFS_AGI_NUM_BITS_R2	14

/* disk block (myxfs_daddr_t) in the AG */
#define MYXFS_AGI_DADDR(mp)	((myxfs_daddr_t)(2 << (mp)->m_sectbb_log))
#define	MYXFS_AGI_BLOCK(mp)	MYXFS_HDR_BLOCK(mp, MYXFS_AGI_DADDR(mp))

/*
 * The third a.g. block contains the a.g. freelist, an array
 * of block pointers to blocks owned by the allocation btree code.
 */
#define MYXFS_AGFL_DADDR(mp)	((myxfs_daddr_t)(3 << (mp)->m_sectbb_log))
#define	MYXFS_AGFL_BLOCK(mp)	MYXFS_HDR_BLOCK(mp, MYXFS_AGFL_DADDR(mp))
#define	MYXFS_BUF_TO_AGFL(bp)	((struct myxfs_agfl *)((bp)->b_addr))

struct myxfs_agfl {
	__be32		agfl_magicnum;
	__be32		agfl_seqno;
	uuid_t		agfl_uuid;
	__be64		agfl_lsn;
	__be32		agfl_crc;
} __attribute__((packed));

#define MYXFS_AGFL_CRC_OFF	offsetof(struct myxfs_agfl, agfl_crc)

#define MYXFS_AGB_TO_FSB(mp,agno,agbno)	\
	(((myxfs_fsblock_t)(agno) << (mp)->m_sb.sb_agblklog) | (agbno))
#define	MYXFS_FSB_TO_AGNO(mp,fsbno)	\
	((myxfs_agnumber_t)((fsbno) >> (mp)->m_sb.sb_agblklog))
#define	MYXFS_FSB_TO_AGBNO(mp,fsbno)	\
	((myxfs_agblock_t)((fsbno) & myxfs_mask32lo((mp)->m_sb.sb_agblklog)))
#define	MYXFS_AGB_TO_DADDR(mp,agno,agbno)	\
	((myxfs_daddr_t)MYXFS_FSB_TO_BB(mp, \
		(myxfs_fsblock_t)(agno) * (mp)->m_sb.sb_agblocks + (agbno)))
#define	MYXFS_AG_DADDR(mp,agno,d)		(MYXFS_AGB_TO_DADDR(mp, agno, 0) + (d))

/*
 * For checking for bad ranges of myxfs_daddr_t's, covering multiple
 * allocation groups or a single myxfs_daddr_t that's a superblock copy.
 */
#define	MYXFS_AG_CHECK_DADDR(mp,d,len)	\
	((len) == 1 ? \
	    ASSERT((d) == MYXFS_SB_DADDR || \
		   myxfs_daddr_to_agbno(mp, d) != MYXFS_SB_DADDR) : \
	    ASSERT(myxfs_daddr_to_agno(mp, d) == \
		   myxfs_daddr_to_agno(mp, (d) + (len) - 1)))

/*
 * Realtime bitmap information is accessed by the word, which is currently
 * stored in host-endian format.  Starting with the realtime groups feature,
 * the words are stored in be32 ondisk.
 */
union myxfs_rtword_raw {
	__u32		old;
	__be32		rtg;
};

/*
 * Realtime summary counts are accessed by the word, which is currently
 * stored in host-endian format.  Starting with the realtime groups feature,
 * the words are stored in be32 ondisk.
 */
union myxfs_suminfo_raw {
	__u32		old;
	__be32		rtg;
};

/*
 * Realtime allocation groups break the rt section into multiple pieces that
 * could be locked independently.  Realtime block group numbers are 32-bit
 * quantities.  Block numbers within a group are also 32-bit quantities, but
 * the upper bit must never be set.  rtgroup 0 might have a superblock in it,
 * so the minimum size of an rtgroup is 2 rtx.
 */
#define MYXFS_MAX_RGBLOCKS	((myxfs_rgblock_t)(1U << 31) - 1)
#define MYXFS_MIN_RGEXTENTS	((myxfs_rtxlen_t)2)
#define MYXFS_MAX_RGNUMBER	((myxfs_rgnumber_t)(-1U))

#define MYXFS_RTSB_MAGIC	0x46726F67	/* 'Frog' */

/*
 * Realtime superblock - on disk version.  Must be padded to 64 bit alignment.
 * The first block of the realtime volume contains this superblock.
 */
struct myxfs_rtsb {
	__be32		rsb_magicnum;	/* magic number == MYXFS_RTSB_MAGIC */
	__le32		rsb_crc;	/* superblock crc */

	__be32		rsb_pad;	/* zero */
	unsigned char	rsb_fname[MYXFSLABEL_MAX]; /* file system name */

	uuid_t		rsb_uuid;	/* user-visible file system unique id */
	uuid_t		rsb_meta_uuid;	/* metadata file system unique id */

	/* must be padded to 64 bit alignment */
};

#define MYXFS_RTSB_CRC_OFF	offsetof(struct myxfs_rtsb, rsb_crc)
#define MYXFS_RTSB_DADDR		((myxfs_daddr_t)0) /* daddr in rt section */

/*
 * MYXFS Timestamps
 * ==============
 *
 * Traditional ondisk inode timestamps consist of signed 32-bit counters for
 * seconds and nanoseconds; time zero is the Unix epoch, Jan  1 00:00:00 UTC
 * 1970, which means that the timestamp epoch is the same as the Unix epoch.
 * Therefore, the ondisk min and max defined here can be used directly to
 * constrain the incore timestamps on a Unix system.  Note that we actually
 * encode a __be64 value on disk.
 *
 * When the bigtime feature is enabled, ondisk inode timestamps become an
 * unsigned 64-bit nanoseconds counter.  This means that the bigtime inode
 * timestamp epoch is the start of the classic timestamp range, which is
 * Dec 13 20:45:52 UTC 1901.  Because the epochs are not the same, callers
 * /must/ use the bigtime conversion functions when encoding and decoding raw
 * timestamps.
 */
typedef __be64 myxfs_timestamp_t;

/* Legacy timestamp encoding format. */
struct myxfs_legacy_timestamp {
	__be32		t_sec;		/* timestamp seconds */
	__be32		t_nsec;		/* timestamp nanoseconds */
};

/*
 * Smallest possible ondisk seconds value with traditional timestamps.  This
 * corresponds exactly with the incore timestamp Dec 13 20:45:52 UTC 1901.
 */
#define MYXFS_LEGACY_TIME_MIN	((int64_t)S32_MIN)

/*
 * Largest possible ondisk seconds value with traditional timestamps.  This
 * corresponds exactly with the incore timestamp Jan 19 03:14:07 UTC 2038.
 */
#define MYXFS_LEGACY_TIME_MAX	((int64_t)S32_MAX)

/*
 * Smallest possible ondisk seconds value with bigtime timestamps.  This
 * corresponds (after conversion to a Unix timestamp) with the traditional
 * minimum timestamp of Dec 13 20:45:52 UTC 1901.
 */
#define MYXFS_BIGTIME_TIME_MIN	((int64_t)0)

/*
 * Largest supported ondisk seconds value with bigtime timestamps.  This
 * corresponds (after conversion to a Unix timestamp) with an incore timestamp
 * of Jul  2 20:20:24 UTC 2486.
 *
 * We round down the ondisk limit so that the bigtime quota and inode max
 * timestamps will be the same.
 */
#define MYXFS_BIGTIME_TIME_MAX	((int64_t)((-1ULL / NSEC_PER_SEC) & ~0x3ULL))

/*
 * Bigtime epoch is set exactly to the minimum time value that a traditional
 * 32-bit timestamp can represent when using the Unix epoch as a reference.
 * Hence the Unix epoch is at a fixed offset into the supported bigtime
 * timestamp range.
 *
 * The bigtime epoch also matches the minimum value an on-disk 32-bit MYXFS
 * timestamp can represent so we will not lose any fidelity in converting
 * to/from unix and bigtime timestamps.
 *
 * The following conversion factor converts a seconds counter from the Unix
 * epoch to the bigtime epoch.
 */
#define MYXFS_BIGTIME_EPOCH_OFFSET	(-(int64_t)S32_MIN)

/* Convert a timestamp from the Unix epoch to the bigtime epoch. */
static inline uint64_t myxfs_unix_to_bigtime(time64_t unix_seconds)
{
	return (uint64_t)unix_seconds + MYXFS_BIGTIME_EPOCH_OFFSET;
}

/* Convert a timestamp from the bigtime epoch to the Unix epoch. */
static inline time64_t myxfs_bigtime_to_unix(uint64_t ondisk_seconds)
{
	return (time64_t)ondisk_seconds - MYXFS_BIGTIME_EPOCH_OFFSET;
}

enum myxfs_metafile_type {
	MYXFS_METAFILE_UNKNOWN,		/* unknown */
	MYXFS_METAFILE_DIR,		/* metadir directory */
	MYXFS_METAFILE_USRQUOTA,		/* user quota */
	MYXFS_METAFILE_GRPQUOTA,		/* group quota */
	MYXFS_METAFILE_PRJQUOTA,		/* project quota */
	MYXFS_METAFILE_RTBITMAP,		/* rt bitmap */
	MYXFS_METAFILE_RTSUMMARY,		/* rt summary */

	MYXFS_METAFILE_MAX
} __packed;

#define MYXFS_METAFILE_TYPE_STR \
	{ MYXFS_METAFILE_UNKNOWN,		"unknown" }, \
	{ MYXFS_METAFILE_DIR,		"dir" }, \
	{ MYXFS_METAFILE_USRQUOTA,	"usrquota" }, \
	{ MYXFS_METAFILE_GRPQUOTA,	"grpquota" }, \
	{ MYXFS_METAFILE_PRJQUOTA,	"prjquota" }, \
	{ MYXFS_METAFILE_RTBITMAP,	"rtbitmap" }, \
	{ MYXFS_METAFILE_RTSUMMARY,	"rtsummary" }

/*
 * On-disk inode structure.
 *
 * This is just the header or "dinode core", the inode is expanded to fill a
 * variable size the leftover area split into a data and an attribute fork.
 * The format of the data and attribute fork depends on the format of the
 * inode as indicated by di_format and di_aformat.  To access the data and
 * attribute use the MYXFS_DFORK_DPTR, MYXFS_DFORK_APTR, and MYXFS_DFORK_PTR macros
 * below.
 *
 * There is a very similar struct myxfs_log_dinode which matches the layout of
 * this structure, but is kept in native format instead of big endian.
 *
 * Note: di_flushiter is only used by v1/2 inodes - it's effectively a zeroed
 * padding field for v3 inodes.
 */
#define	MYXFS_DINODE_MAGIC		0x494e	/* 'IN' */
struct myxfs_dinode {
	__be16		di_magic;	/* inode magic # = MYXFS_DINODE_MAGIC */
	__be16		di_mode;	/* mode and type of file */
	__u8		di_version;	/* inode version */
	__u8		di_format;	/* format of di_c data */
	__be16		di_metatype;	/* MYXFS_METAFILE_*; was di_onlink */
	__be32		di_uid;		/* owner's user id */
	__be32		di_gid;		/* owner's group id */
	__be32		di_nlink;	/* number of links to file */
	__be16		di_projid_lo;	/* lower part of owner's project id */
	__be16		di_projid_hi;	/* higher part owner's project id */
	union {
		/* Number of data fork extents if NREXT64 is set */
		__be64	di_big_nextents;

		/* Padding for V3 inodes without NREXT64 set. */
		__be64	di_v3_pad;

		/* Padding and inode flush counter for V2 inodes. */
		struct {
			__u8	di_v2_pad[6];
			__be16	di_flushiter;
		};
	};
	myxfs_timestamp_t	di_atime;	/* time last accessed */
	myxfs_timestamp_t	di_mtime;	/* time last modified */
	myxfs_timestamp_t	di_ctime;	/* time created/inode modified */
	__be64		di_size;	/* number of bytes in file */
	__be64		di_nblocks;	/* # of direct & btree blocks used */
	__be32		di_extsize;	/* basic/minimum extent size for file */
	union {
		/*
		 * For V2 inodes and V3 inodes without NREXT64 set, this
		 * is the number of data and attr fork extents.
		 */
		struct {
			__be32	di_nextents;
			__be16	di_anextents;
		} __packed;

		/* Number of attr fork extents if NREXT64 is set. */
		struct {
			__be32	di_big_anextents;
			__be16	di_nrext64_pad;
		} __packed;
	} __packed;
	__u8		di_forkoff;	/* attr fork offs, <<3 for 64b align */
	__s8		di_aformat;	/* format of attr fork's data */
	__be32		di_dmevmask;	/* DMIG event mask */
	__be16		di_dmstate;	/* DMIG state info */
	__be16		di_flags;	/* random flags, MYXFS_DIFLAG_... */
	__be32		di_gen;		/* generation number */

	/* di_next_unlinked is the only non-core field in the old dinode */
	__be32		di_next_unlinked;/* agi unlinked list ptr */

	/* start of the extended dinode, writable fields */
	__le32		di_crc;		/* CRC of the inode */
	__be64		di_changecount;	/* number of attribute changes */
	__be64		di_lsn;		/* flush sequence */
	__be64		di_flags2;	/* more random flags */
	__be32		di_cowextsize;	/* basic cow extent size for file */
	__u8		di_pad2[12];	/* more padding for future expansion */

	/* fields only written to during inode creation */
	myxfs_timestamp_t	di_crtime;	/* time created */
	__be64		di_ino;		/* inode number */
	uuid_t		di_uuid;	/* UUID of the filesystem */

	/* structure must be padded to 64 bit alignment */
};

#define MYXFS_DINODE_CRC_OFF	offsetof(struct myxfs_dinode, di_crc)

#define DI_MAX_FLUSH 0xffff

/*
 * Size of the core inode on disk.  Version 1 and 2 inodes have
 * the same size, but version 3 has grown a few additional fields.
 */
static inline uint myxfs_dinode_size(int version)
{
	if (version == 3)
		return sizeof(struct myxfs_dinode);
	return offsetof(struct myxfs_dinode, di_crc);
}

/*
 * The 32 bit link count in the inode theoretically maxes out at UINT_MAX.
 * Since the pathconf interface is signed, we use 2^31 - 1 instead.
 */
#define	MYXFS_MAXLINK		((1U << 31) - 1U)

/*
 * Any file that hits the maximum ondisk link count should be pinned to avoid
 * a use-after-free situation.
 */
#define	MYXFS_NLINK_PINNED	(~0U)

/*
 * Values for di_format
 *
 * This enum is used in string mapping in myxfs_trace.h; please keep the
 * TRACE_DEFINE_ENUMs for it up to date.
 */
enum myxfs_dinode_fmt {
	MYXFS_DINODE_FMT_DEV,		/* myxfs_dev_t */
	MYXFS_DINODE_FMT_LOCAL,		/* bulk data */
	MYXFS_DINODE_FMT_EXTENTS,		/* struct myxfs_bmbt_rec */
	MYXFS_DINODE_FMT_BTREE,		/* struct myxfs_bmdr_block */
	MYXFS_DINODE_FMT_UUID		/* added long ago, but never used */
};

#define MYXFS_INODE_FORMAT_STR \
	{ MYXFS_DINODE_FMT_DEV,		"dev" }, \
	{ MYXFS_DINODE_FMT_LOCAL,		"local" }, \
	{ MYXFS_DINODE_FMT_EXTENTS,	"extent" }, \
	{ MYXFS_DINODE_FMT_BTREE,		"btree" }, \
	{ MYXFS_DINODE_FMT_UUID,		"uuid" }

/*
 * Max values for extnum and aextnum.
 *
 * The original on-disk extent counts were held in signed fields, resulting in
 * maximum extent counts of 2^31 and 2^15 for the data and attr forks
 * respectively. Similarly the maximum extent length is limited to 2^21 blocks
 * by the 21-bit wide blockcount field of a BMBT extent record.
 *
 * The newly introduced data fork extent counter can hold a 64-bit value,
 * however the maximum number of extents in a file is also limited to 2^54
 * extents by the 54-bit wide startoff field of a BMBT extent record.
 *
 * It is further limited by the maximum supported file size of 2^63
 * *bytes*. This leads to a maximum extent count for maximally sized filesystem
 * blocks (64kB) of:
 *
 * 2^63 bytes / 2^16 bytes per block = 2^47 blocks
 *
 * Rounding up 47 to the nearest multiple of bits-per-byte results in 48. Hence
 * 2^48 was chosen as the maximum data fork extent count.
 *
 * The maximum file size that can be represented by the data fork extent counter
 * in the worst case occurs when all extents are 1 block in length and each
 * block is 1KB in size.
 *
 * With MYXFS_MAX_EXTCNT_DATA_FORK_SMALL representing maximum extent count and
 * with 1KB sized blocks, a file can reach upto,
 * 1KB * (2^31) = 2TB
 *
 * This is much larger than the theoretical maximum size of a directory
 * i.e. MYXFS_DIR2_SPACE_SIZE * MYXFS_DIR2_MAX_SPACES = ~96GB.
 *
 * Hence, a directory inode can never overflow its data fork extent counter.
 */
#define MYXFS_MAX_EXTCNT_DATA_FORK_LARGE	((myxfs_extnum_t)((1ULL << 48) - 1))
#define MYXFS_MAX_EXTCNT_ATTR_FORK_LARGE	((myxfs_extnum_t)((1ULL << 32) - 1))
#define MYXFS_MAX_EXTCNT_DATA_FORK_SMALL	((myxfs_extnum_t)((1ULL << 31) - 1))
#define MYXFS_MAX_EXTCNT_ATTR_FORK_SMALL	((myxfs_extnum_t)((1ULL << 15) - 1))

/*
 * When we upgrade an inode to the large extent counts, the maximum value by
 * which the extent count can increase is bound by the change in size of the
 * on-disk field. No upgrade operation should ever be adding more than a few
 * tens of extents, so if we get a really large value it is a sign of a code bug
 * or corruption.
 */
#define MYXFS_MAX_EXTCNT_UPGRADE_NR	\
	min(MYXFS_MAX_EXTCNT_ATTR_FORK_LARGE - MYXFS_MAX_EXTCNT_ATTR_FORK_SMALL,	\
	    MYXFS_MAX_EXTCNT_DATA_FORK_LARGE - MYXFS_MAX_EXTCNT_DATA_FORK_SMALL)

/*
 * Inode minimum and maximum sizes.
 */
#define	MYXFS_DINODE_MIN_LOG	8
#define	MYXFS_DINODE_MAX_LOG	11
#define	MYXFS_DINODE_MIN_SIZE	(1 << MYXFS_DINODE_MIN_LOG)
#define	MYXFS_DINODE_MAX_SIZE	(1 << MYXFS_DINODE_MAX_LOG)

/*
 * Inode size for given fs.
 */
#define MYXFS_DINODE_SIZE(mp) \
	(myxfs_has_v3inodes(mp) ? \
		sizeof(struct myxfs_dinode) : \
		offsetof(struct myxfs_dinode, di_crc))
#define MYXFS_LITINO(mp) \
	((mp)->m_sb.sb_inodesize - MYXFS_DINODE_SIZE(mp))

/*
 * Inode data & attribute fork sizes, per inode.
 */
#define MYXFS_DFORK_BOFF(dip)		((int)((dip)->di_forkoff << 3))

#define MYXFS_DFORK_DSIZE(dip,mp) \
	((dip)->di_forkoff ? MYXFS_DFORK_BOFF(dip) : MYXFS_LITINO(mp))
#define MYXFS_DFORK_ASIZE(dip,mp) \
	((dip)->di_forkoff ? MYXFS_LITINO(mp) - MYXFS_DFORK_BOFF(dip) : 0)
#define MYXFS_DFORK_SIZE(dip,mp,w) \
	((w) == MYXFS_DATA_FORK ? \
		MYXFS_DFORK_DSIZE(dip, mp) : \
		MYXFS_DFORK_ASIZE(dip, mp))

#define MYXFS_DFORK_MAXEXT(dip, mp, w) \
	(MYXFS_DFORK_SIZE(dip, mp, w) / sizeof(struct myxfs_bmbt_rec))

/*
 * Return pointers to the data or attribute forks.
 */
#define MYXFS_DFORK_DPTR(dip) \
	((void *)dip + myxfs_dinode_size(dip->di_version))
#define MYXFS_DFORK_APTR(dip)	\
	(MYXFS_DFORK_DPTR(dip) + MYXFS_DFORK_BOFF(dip))
#define MYXFS_DFORK_PTR(dip,w)	\
	((w) == MYXFS_DATA_FORK ? MYXFS_DFORK_DPTR(dip) : MYXFS_DFORK_APTR(dip))

#define MYXFS_DFORK_FORMAT(dip,w) \
	((w) == MYXFS_DATA_FORK ? \
		(dip)->di_format : \
		(dip)->di_aformat)

/*
 * For block and character special files the 32bit dev_t is stored at the
 * beginning of the data fork.
 */
static inline myxfs_dev_t myxfs_dinode_get_rdev(struct myxfs_dinode *dip)
{
	return be32_to_cpu(*(__be32 *)MYXFS_DFORK_DPTR(dip));
}

static inline void myxfs_dinode_put_rdev(struct myxfs_dinode *dip, myxfs_dev_t rdev)
{
	*(__be32 *)MYXFS_DFORK_DPTR(dip) = cpu_to_be32(rdev);
}

/*
 * Values for di_flags
 */
#define MYXFS_DIFLAG_REALTIME_BIT  0	/* file's blocks come from rt area */
#define MYXFS_DIFLAG_PREALLOC_BIT  1	/* file space has been preallocated */
#define MYXFS_DIFLAG_NEWRTBM_BIT   2	/* for rtbitmap inode, new format */
#define MYXFS_DIFLAG_IMMUTABLE_BIT 3	/* inode is immutable */
#define MYXFS_DIFLAG_APPEND_BIT    4	/* inode is append-only */
#define MYXFS_DIFLAG_SYNC_BIT      5	/* inode is written synchronously */
#define MYXFS_DIFLAG_NOATIME_BIT   6	/* do not update atime */
#define MYXFS_DIFLAG_NODUMP_BIT    7	/* do not dump */
#define MYXFS_DIFLAG_RTINHERIT_BIT 8	/* create with realtime bit set */
#define MYXFS_DIFLAG_PROJINHERIT_BIT   9	/* create with parents projid */
#define MYXFS_DIFLAG_NOSYMLINKS_BIT   10	/* disallow symlink creation */
#define MYXFS_DIFLAG_EXTSIZE_BIT      11	/* inode extent size allocator hint */
#define MYXFS_DIFLAG_EXTSZINHERIT_BIT 12	/* inherit inode extent size */
#define MYXFS_DIFLAG_NODEFRAG_BIT     13	/* do not reorganize/defragment */
#define MYXFS_DIFLAG_FILESTREAM_BIT   14  /* use filestream allocator */
/* Do not use bit 15, di_flags is legacy and unchanging now */

#define MYXFS_DIFLAG_REALTIME      (1 << MYXFS_DIFLAG_REALTIME_BIT)
#define MYXFS_DIFLAG_PREALLOC      (1 << MYXFS_DIFLAG_PREALLOC_BIT)
#define MYXFS_DIFLAG_NEWRTBM       (1 << MYXFS_DIFLAG_NEWRTBM_BIT)
#define MYXFS_DIFLAG_IMMUTABLE     (1 << MYXFS_DIFLAG_IMMUTABLE_BIT)
#define MYXFS_DIFLAG_APPEND        (1 << MYXFS_DIFLAG_APPEND_BIT)
#define MYXFS_DIFLAG_SYNC          (1 << MYXFS_DIFLAG_SYNC_BIT)
#define MYXFS_DIFLAG_NOATIME       (1 << MYXFS_DIFLAG_NOATIME_BIT)
#define MYXFS_DIFLAG_NODUMP        (1 << MYXFS_DIFLAG_NODUMP_BIT)
#define MYXFS_DIFLAG_RTINHERIT     (1 << MYXFS_DIFLAG_RTINHERIT_BIT)
#define MYXFS_DIFLAG_PROJINHERIT   (1 << MYXFS_DIFLAG_PROJINHERIT_BIT)
#define MYXFS_DIFLAG_NOSYMLINKS    (1 << MYXFS_DIFLAG_NOSYMLINKS_BIT)
#define MYXFS_DIFLAG_EXTSIZE       (1 << MYXFS_DIFLAG_EXTSIZE_BIT)
#define MYXFS_DIFLAG_EXTSZINHERIT  (1 << MYXFS_DIFLAG_EXTSZINHERIT_BIT)
#define MYXFS_DIFLAG_NODEFRAG      (1 << MYXFS_DIFLAG_NODEFRAG_BIT)
#define MYXFS_DIFLAG_FILESTREAM    (1 << MYXFS_DIFLAG_FILESTREAM_BIT)

#define MYXFS_DIFLAG_ANY \
	(MYXFS_DIFLAG_REALTIME | MYXFS_DIFLAG_PREALLOC | MYXFS_DIFLAG_NEWRTBM | \
	 MYXFS_DIFLAG_IMMUTABLE | MYXFS_DIFLAG_APPEND | MYXFS_DIFLAG_SYNC | \
	 MYXFS_DIFLAG_NOATIME | MYXFS_DIFLAG_NODUMP | MYXFS_DIFLAG_RTINHERIT | \
	 MYXFS_DIFLAG_PROJINHERIT | MYXFS_DIFLAG_NOSYMLINKS | MYXFS_DIFLAG_EXTSIZE | \
	 MYXFS_DIFLAG_EXTSZINHERIT | MYXFS_DIFLAG_NODEFRAG | MYXFS_DIFLAG_FILESTREAM)

/*
 * Values for di_flags2 These start by being exposed to userspace in the upper
 * 16 bits of the MYXFS_XFLAG_s range.
 */
/* use DAX for this inode */
#define MYXFS_DIFLAG2_DAX_BIT		0

/* file's blocks may be shared */
#define MYXFS_DIFLAG2_REFLINK_BIT		1

/* copy on write extent size hint */
#define MYXFS_DIFLAG2_COWEXTSIZE_BIT	2

/* big timestamps */
#define MYXFS_DIFLAG2_BIGTIME_BIT		3

/* large extent counters */
#define MYXFS_DIFLAG2_NREXT64_BIT		4

/*
 * The inode contains filesystem metadata and can be found through the metadata
 * directory tree.  Metadata inodes must satisfy the following constraints:
 *
 * - V5 filesystem (and ftype) are enabled;
 * - The only valid modes are regular files and directories;
 * - The access bits must be zero;
 * - DMAPI event and state masks are zero;
 * - The user and group IDs must be zero;
 * - The project ID can be used as a u32 annotation;
 * - The immutable, sync, noatime, nodump, nodefrag flags must be set.
 * - The dax flag must not be set.
 * - Directories must have nosymlinks set.
 *
 * These requirements are chosen defensively to minimize the ability of
 * userspace to read or modify the contents, should a metadata file ever
 * escape to userspace.
 *
 * There are further constraints on the directory tree itself:
 *
 * - Metadata inodes must never be resolvable through the root directory;
 * - They must never be accessed by userspace;
 * - Metadata directory entries must have correct ftype.
 *
 * Superblock-rooted metadata files must have the METADATA iflag set even
 * though they do not have a parent directory.
 */
#define MYXFS_DIFLAG2_METADATA_BIT	5

#define MYXFS_DIFLAG2_DAX		(1ULL << MYXFS_DIFLAG2_DAX_BIT)
#define MYXFS_DIFLAG2_REFLINK	(1ULL << MYXFS_DIFLAG2_REFLINK_BIT)
#define MYXFS_DIFLAG2_COWEXTSIZE	(1ULL << MYXFS_DIFLAG2_COWEXTSIZE_BIT)
#define MYXFS_DIFLAG2_BIGTIME	(1ULL << MYXFS_DIFLAG2_BIGTIME_BIT)
#define MYXFS_DIFLAG2_NREXT64	(1ULL << MYXFS_DIFLAG2_NREXT64_BIT)
#define MYXFS_DIFLAG2_METADATA	(1ULL << MYXFS_DIFLAG2_METADATA_BIT)

#define MYXFS_DIFLAG2_ANY \
	(MYXFS_DIFLAG2_DAX | MYXFS_DIFLAG2_REFLINK | MYXFS_DIFLAG2_COWEXTSIZE | \
	 MYXFS_DIFLAG2_BIGTIME | MYXFS_DIFLAG2_NREXT64 | MYXFS_DIFLAG2_METADATA)

static inline bool myxfs_dinode_has_bigtime(const struct myxfs_dinode *dip)
{
	return dip->di_version >= 3 &&
	       (dip->di_flags2 & cpu_to_be64(MYXFS_DIFLAG2_BIGTIME));
}

static inline bool myxfs_dinode_has_large_extent_counts(
	const struct myxfs_dinode *dip)
{
	return dip->di_version >= 3 &&
	       (dip->di_flags2 & cpu_to_be64(MYXFS_DIFLAG2_NREXT64));
}

static inline bool myxfs_dinode_is_metadir(const struct myxfs_dinode *dip)
{
	return dip->di_version >= 3 &&
	       (dip->di_flags2 & cpu_to_be64(MYXFS_DIFLAG2_METADATA));
}

/*
 * Inode number format:
 * low inopblog bits - offset in block
 * next agblklog bits - block number in ag
 * next agno_log bits - ag number
 * high agno_log-agblklog-inopblog bits - 0
 */
#define	MYXFS_INO_MASK(k)			(uint32_t)((1ULL << (k)) - 1)
#define	MYXFS_INO_OFFSET_BITS(mp)		(mp)->m_sb.sb_inopblog
#define	MYXFS_INO_AGBNO_BITS(mp)		(mp)->m_sb.sb_agblklog
#define	MYXFS_INO_AGINO_BITS(mp)		((mp)->m_ino_geo.agino_log)
#define	MYXFS_INO_AGNO_BITS(mp)		(mp)->m_agno_log
#define	MYXFS_INO_BITS(mp)		\
	MYXFS_INO_AGNO_BITS(mp) + MYXFS_INO_AGINO_BITS(mp)
#define	MYXFS_INO_TO_AGNO(mp,i)		\
	((myxfs_agnumber_t)((i) >> MYXFS_INO_AGINO_BITS(mp)))
#define	MYXFS_INO_TO_AGINO(mp,i)		\
	((myxfs_agino_t)(i) & MYXFS_INO_MASK(MYXFS_INO_AGINO_BITS(mp)))
#define	MYXFS_INO_TO_AGBNO(mp,i)		\
	(((myxfs_agblock_t)(i) >> MYXFS_INO_OFFSET_BITS(mp)) & \
		MYXFS_INO_MASK(MYXFS_INO_AGBNO_BITS(mp)))
#define	MYXFS_INO_TO_OFFSET(mp,i)		\
	((int)(i) & MYXFS_INO_MASK(MYXFS_INO_OFFSET_BITS(mp)))
#define	MYXFS_INO_TO_FSB(mp,i)		\
	MYXFS_AGB_TO_FSB(mp, MYXFS_INO_TO_AGNO(mp,i), MYXFS_INO_TO_AGBNO(mp,i))
#define	MYXFS_AGINO_TO_INO(mp,a,i)	\
	(((myxfs_ino_t)(a) << MYXFS_INO_AGINO_BITS(mp)) | (i))
#define	MYXFS_AGINO_TO_AGBNO(mp,i)	((i) >> MYXFS_INO_OFFSET_BITS(mp))
#define	MYXFS_AGINO_TO_OFFSET(mp,i)	\
	((i) & MYXFS_INO_MASK(MYXFS_INO_OFFSET_BITS(mp)))
#define	MYXFS_OFFBNO_TO_AGINO(mp,b,o)	\
	((myxfs_agino_t)(((b) << MYXFS_INO_OFFSET_BITS(mp)) | (o)))
#define	MYXFS_FSB_TO_INO(mp, b)	((myxfs_ino_t)((b) << MYXFS_INO_OFFSET_BITS(mp)))
#define	MYXFS_AGB_TO_AGINO(mp, b)	((myxfs_agino_t)((b) << MYXFS_INO_OFFSET_BITS(mp)))

#define	MYXFS_MAXINUMBER		((myxfs_ino_t)((1ULL << 56) - 1ULL))
#define	MYXFS_MAXINUMBER_32	((myxfs_ino_t)((1ULL << 32) - 1ULL))

/*
 * RealTime Device format definitions
 */

/* Min and max rt extent sizes, specified in bytes */
#define	MYXFS_MAX_RTEXTSIZE	(1024 * 1024 * 1024)	/* 1GB */
#define	MYXFS_DFL_RTEXTSIZE	(64 * 1024)	        /* 64kB */
#define	MYXFS_MIN_RTEXTSIZE	(4 * 1024)		/* 4kB */

/*
 * RT bit manipulation macros.
 */
#define MYXFS_RTBITMAP_MAGIC	0x424D505A	/* BMPZ */
#define MYXFS_RTSUMMARY_MAGIC	0x53554D59	/* SUMY */

struct myxfs_rtbuf_blkinfo {
	__be32		rt_magic;	/* validity check on block */
	__be32		rt_crc;		/* CRC of block */
	__be64		rt_owner;	/* inode that owns the block */
	__be64		rt_blkno;	/* first block of the buffer */
	__be64		rt_lsn;		/* sequence number of last write */
	uuid_t		rt_uuid;	/* filesystem we belong to */
};

#define MYXFS_RTBUF_CRC_OFF \
	offsetof(struct myxfs_rtbuf_blkinfo, rt_crc)

/*
 * Dquot and dquot block format definitions
 */
#define MYXFS_DQUOT_MAGIC		0x4451		/* 'DQ' */
#define MYXFS_DQUOT_VERSION	(uint8_t)0x01	/* latest version number */

#define MYXFS_DQTYPE_USER		(1u << 0)	/* user dquot record */
#define MYXFS_DQTYPE_PROJ		(1u << 1)	/* project dquot record */
#define MYXFS_DQTYPE_GROUP	(1u << 2)	/* group dquot record */
#define MYXFS_DQTYPE_BIGTIME	(1u << 7)	/* large expiry timestamps */

/* bitmask to determine if this is a user/group/project dquot */
#define MYXFS_DQTYPE_REC_MASK	(MYXFS_DQTYPE_USER | \
				 MYXFS_DQTYPE_PROJ | \
				 MYXFS_DQTYPE_GROUP)

#define MYXFS_DQTYPE_ANY		(MYXFS_DQTYPE_REC_MASK | \
				 MYXFS_DQTYPE_BIGTIME)

/*
 * MYXFS Quota Timers
 * ================
 *
 * Traditional quota grace period expiration timers are an unsigned 32-bit
 * seconds counter; time zero is the Unix epoch, Jan  1 00:00:01 UTC 1970.
 * Note that an expiration value of zero means that the quota limit has not
 * been reached, and therefore no expiration has been set.  Therefore, the
 * ondisk min and max defined here can be used directly to constrain the incore
 * quota expiration timestamps on a Unix system.
 *
 * When bigtime is enabled, we trade two bits of precision to expand the
 * expiration timeout range to match that of big inode timestamps.  The min and
 * max recorded here are the on-disk limits, not a Unix timestamp.
 *
 * The grace period for each quota type is stored in the root dquot (id = 0)
 * and is applied to a non-root dquot when it exceeds the soft or hard limits.
 * The length of quota grace periods are unsigned 32-bit quantities measured in
 * units of seconds.  A value of zero means to use the default period.
 */

/*
 * Smallest possible ondisk quota expiration value with traditional timestamps.
 * This corresponds exactly with the incore expiration Jan  1 00:00:01 UTC 1970.
 */
#define MYXFS_DQ_LEGACY_EXPIRY_MIN	((int64_t)1)

/*
 * Largest possible ondisk quota expiration value with traditional timestamps.
 * This corresponds exactly with the incore expiration Feb  7 06:28:15 UTC 2106.
 */
#define MYXFS_DQ_LEGACY_EXPIRY_MAX	((int64_t)U32_MAX)

/*
 * Smallest possible ondisk quota expiration value with bigtime timestamps.
 * This corresponds (after conversion to a Unix timestamp) with the incore
 * expiration of Jan  1 00:00:04 UTC 1970.
 */
#define MYXFS_DQ_BIGTIME_EXPIRY_MIN	(MYXFS_DQ_LEGACY_EXPIRY_MIN)

/*
 * Largest supported ondisk quota expiration value with bigtime timestamps.
 * This corresponds (after conversion to a Unix timestamp) with an incore
 * expiration of Jul  2 20:20:24 UTC 2486.
 *
 * The ondisk field supports values up to -1U, which corresponds to an incore
 * expiration in 2514.  This is beyond the maximum the bigtime inode timestamp,
 * so we cap the maximum bigtime quota expiration to the max inode timestamp.
 */
#define MYXFS_DQ_BIGTIME_EXPIRY_MAX	((int64_t)4074815106U)

/*
 * The following conversion factors assist in converting a quota expiration
 * timestamp between the incore and ondisk formats.
 */
#define MYXFS_DQ_BIGTIME_SHIFT	(2)
#define MYXFS_DQ_BIGTIME_SLACK	((int64_t)(1ULL << MYXFS_DQ_BIGTIME_SHIFT) - 1)

/* Convert an incore quota expiration timestamp to an ondisk bigtime value. */
static inline uint32_t myxfs_dq_unix_to_bigtime(time64_t unix_seconds)
{
	/*
	 * Round the expiration timestamp up to the nearest bigtime timestamp
	 * that we can store, to give users the most time to fix problems.
	 */
	return ((uint64_t)unix_seconds + MYXFS_DQ_BIGTIME_SLACK) >>
			MYXFS_DQ_BIGTIME_SHIFT;
}

/* Convert an ondisk bigtime quota expiration value to an incore timestamp. */
static inline time64_t myxfs_dq_bigtime_to_unix(uint32_t ondisk_seconds)
{
	return (time64_t)ondisk_seconds << MYXFS_DQ_BIGTIME_SHIFT;
}

/*
 * Default quota grace periods, ranging from zero (use the compiled defaults)
 * to ~136 years.  These are applied to a non-root dquot that has exceeded
 * either limit.
 */
#define MYXFS_DQ_GRACE_MIN		((int64_t)0)
#define MYXFS_DQ_GRACE_MAX		((int64_t)U32_MAX)

/* Maximum id value for a quota record */
#define MYXFS_DQ_ID_MAX			(U32_MAX)

/*
 * This is the main portion of the on-disk representation of quota information
 * for a user.  We pad this with some more expansion room to construct the on
 * disk structure.
 */
struct myxfs_disk_dquot {
	__be16		d_magic;	/* dquot magic = MYXFS_DQUOT_MAGIC */
	__u8		d_version;	/* dquot version */
	__u8		d_type;		/* MYXFS_DQTYPE_USER/PROJ/GROUP */
	__be32		d_id;		/* user,project,group id */
	__be64		d_blk_hardlimit;/* absolute limit on disk blks */
	__be64		d_blk_softlimit;/* preferred limit on disk blks */
	__be64		d_ino_hardlimit;/* maximum # allocated inodes */
	__be64		d_ino_softlimit;/* preferred inode limit */
	__be64		d_bcount;	/* disk blocks owned by the user */
	__be64		d_icount;	/* inodes owned by the user */
	__be32		d_itimer;	/* zero if within inode limits if not,
					   this is when we refuse service */
	__be32		d_btimer;	/* similar to above; for disk blocks */
	__be16		d_iwarns;	/* warnings issued wrt num inodes */
	__be16		d_bwarns;	/* warnings issued wrt disk blocks */
	__be32		d_pad0;		/* 64 bit align */
	__be64		d_rtb_hardlimit;/* absolute limit on realtime blks */
	__be64		d_rtb_softlimit;/* preferred limit on RT disk blks */
	__be64		d_rtbcount;	/* realtime blocks owned */
	__be32		d_rtbtimer;	/* similar to above; for RT disk blocks */
	__be16		d_rtbwarns;	/* warnings issued wrt RT disk blocks */
	__be16		d_pad;
};

/*
 * This is what goes on disk. This is separated from the myxfs_disk_dquot because
 * carrying the unnecessary padding would be a waste of memory.
 */
struct myxfs_dqblk {
	struct myxfs_disk_dquot	dd_diskdq; /* portion living incore as well */
	char			dd_fill[4];/* filling for posterity */

	/*
	 * These two are only present on filesystems with the CRC bits set.
	 */
	__be32		  dd_crc;	/* checksum */
	__be64		  dd_lsn;	/* last modification in log */
	uuid_t		  dd_uuid;	/* location information */
};

#define MYXFS_DQUOT_CRC_OFF	offsetof(struct myxfs_dqblk, dd_crc)

/*
 * This defines the unit of allocation of dquots.
 *
 * Currently, it is just one file system block, and a 4K blk contains 30
 * (136 * 30 = 4080) dquots. It's probably not worth trying to make
 * this more dynamic.
 *
 * However, if this number is changed, we have to make sure that we don't
 * implicitly assume that we do allocations in chunks of a single filesystem
 * block in the dquot/xqm code.
 *
 * This is part of the ondisk format because the structure size is not a power
 * of two, which leaves slack at the end of the disk block.
 */
#define MYXFS_DQUOT_CLUSTER_SIZE_FSB	(myxfs_filblks_t)1

/*
 * Remote symlink format and access functions.
 */
#define MYXFS_SYMLINK_MAGIC	0x58534c4d	/* XSLM */

struct myxfs_dsymlink_hdr {
	__be32	sl_magic;
	__be32	sl_offset;
	__be32	sl_bytes;
	__be32	sl_crc;
	uuid_t	sl_uuid;
	__be64	sl_owner;
	__be64	sl_blkno;
	__be64	sl_lsn;
};

#define MYXFS_SYMLINK_CRC_OFF	offsetof(struct myxfs_dsymlink_hdr, sl_crc)

#define MYXFS_SYMLINK_MAXLEN	1024
/*
 * The maximum pathlen is 1024 bytes. Since the minimum file system
 * blocksize is 512 bytes, we can get a max of 3 extents back from
 * bmapi when crc headers are taken into account.
 */
#define MYXFS_SYMLINK_MAPS 3

#define MYXFS_SYMLINK_BUF_SPACE(mp, bufsize)	\
	((bufsize) - (myxfs_has_crc((mp)) ? \
			sizeof(struct myxfs_dsymlink_hdr) : 0))


/*
 * Allocation Btree format definitions
 *
 * There are two on-disk btrees, one sorted by blockno and one sorted
 * by blockcount and blockno.  All blocks look the same to make the code
 * simpler; if we have time later, we'll make the optimizations.
 */
#define	MYXFS_ABTB_MAGIC		0x41425442	/* 'ABTB' for bno tree */
#define	MYXFS_ABTB_CRC_MAGIC	0x41423342	/* 'AB3B' */
#define	MYXFS_ABTC_MAGIC		0x41425443	/* 'ABTC' for cnt tree */
#define	MYXFS_ABTC_CRC_MAGIC	0x41423343	/* 'AB3C' */

/*
 * Data record/key structure
 */
typedef struct myxfs_alloc_rec {
	__be32		ar_startblock;	/* starting block number */
	__be32		ar_blockcount;	/* count of free blocks */
} myxfs_alloc_rec_t, myxfs_alloc_key_t;

typedef struct myxfs_alloc_rec_incore {
	myxfs_agblock_t	ar_startblock;	/* starting block number */
	myxfs_extlen_t	ar_blockcount;	/* count of free blocks */
} myxfs_alloc_rec_incore_t;

/* btree pointer type */
typedef __be32 myxfs_alloc_ptr_t;

/*
 * Block numbers in the AG:
 * SB is sector 0, AGF is sector 1, AGI is sector 2, AGFL is sector 3.
 */
#define	MYXFS_BNO_BLOCK(mp)	((myxfs_agblock_t)(MYXFS_AGFL_BLOCK(mp) + 1))
#define	MYXFS_CNT_BLOCK(mp)	((myxfs_agblock_t)(MYXFS_BNO_BLOCK(mp) + 1))


/*
 * Inode Allocation Btree format definitions
 *
 * There is a btree for the inode map per allocation group.
 */
#define	MYXFS_IBT_MAGIC		0x49414254	/* 'IABT' */
#define	MYXFS_IBT_CRC_MAGIC	0x49414233	/* 'IAB3' */
#define	MYXFS_FIBT_MAGIC		0x46494254	/* 'FIBT' */
#define	MYXFS_FIBT_CRC_MAGIC	0x46494233	/* 'FIB3' */

typedef uint64_t	myxfs_inofree_t;
#define	MYXFS_INODES_PER_CHUNK		(NBBY * sizeof(myxfs_inofree_t))
#define	MYXFS_INODES_PER_CHUNK_LOG	(MYXFS_NBBYLOG + 3)
#define	MYXFS_INOBT_ALL_FREE		((myxfs_inofree_t)-1)
#define	MYXFS_INOBT_MASK(i)		((myxfs_inofree_t)1 << (i))

#define MYXFS_INOBT_HOLEMASK_FULL		0	/* holemask for full chunk */
#define MYXFS_INOBT_HOLEMASK_BITS		(NBBY * sizeof(uint16_t))
#define MYXFS_INODES_PER_HOLEMASK_BIT	\
	(MYXFS_INODES_PER_CHUNK / (NBBY * sizeof(uint16_t)))

static inline myxfs_inofree_t myxfs_inobt_maskn(int i, int n)
{
	return ((n >= MYXFS_INODES_PER_CHUNK ? 0 : MYXFS_INOBT_MASK(n)) - 1) << i;
}

/*
 * The on-disk inode record structure has two formats. The original "full"
 * format uses a 4-byte freecount. The "sparse" format uses a 1-byte freecount
 * and replaces the 3 high-order freecount bytes wth the holemask and inode
 * count.
 *
 * The holemask of the sparse record format allows an inode chunk to have holes
 * that refer to blocks not owned by the inode record. This facilitates inode
 * allocation in the event of severe free space fragmentation.
 */
typedef struct myxfs_inobt_rec {
	__be32		ir_startino;	/* starting inode number */
	union {
		struct {
			__be32	ir_freecount;	/* count of free inodes */
		} f;
		struct {
			__be16	ir_holemask;/* hole mask for sparse chunks */
			__u8	ir_count;	/* total inode count */
			__u8	ir_freecount;	/* count of free inodes */
		} sp;
	} ir_u;
	__be64		ir_free;	/* free inode mask */
} myxfs_inobt_rec_t;

typedef struct myxfs_inobt_rec_incore {
	myxfs_agino_t	ir_startino;	/* starting inode number */
	uint16_t	ir_holemask;	/* hole mask for sparse chunks */
	uint8_t		ir_count;	/* total inode count */
	uint8_t		ir_freecount;	/* count of free inodes (set bits) */
	myxfs_inofree_t	ir_free;	/* free inode mask */
} myxfs_inobt_rec_incore_t;

static inline bool myxfs_inobt_issparse(uint16_t holemask)
{
	/* non-zero holemask represents a sparse rec. */
	return holemask;
}

/*
 * Key structure
 */
typedef struct myxfs_inobt_key {
	__be32		ir_startino;	/* starting inode number */
} myxfs_inobt_key_t;

/* btree pointer type */
typedef __be32 myxfs_inobt_ptr_t;

/*
 * block numbers in the AG.
 */
#define	MYXFS_IBT_BLOCK(mp)		((myxfs_agblock_t)(MYXFS_CNT_BLOCK(mp) + 1))
#define	MYXFS_FIBT_BLOCK(mp)		((myxfs_agblock_t)(MYXFS_IBT_BLOCK(mp) + 1))

/*
 * Reverse mapping btree format definitions
 *
 * There is a btree for the reverse map per allocation group
 */
#define	MYXFS_RMAP_CRC_MAGIC	0x524d4233	/* 'RMB3' */

/*
 * Ownership info for an extent.  This is used to create reverse-mapping
 * entries.
 */
#define MYXFS_OWNER_INFO_ATTR_FORK	(1 << 0)
#define MYXFS_OWNER_INFO_BMBT_BLOCK	(1 << 1)
struct myxfs_owner_info {
	uint64_t		oi_owner;
	myxfs_fileoff_t		oi_offset;
	unsigned int		oi_flags;
};

/*
 * Special owner types.
 *
 * Seeing as we only support up to 8EB, we have the upper bit of the owner field
 * to tell us we have a special owner value. We use these for static metadata
 * allocated at mkfs/growfs time, as well as for freespace management metadata.
 */
#define MYXFS_RMAP_OWN_NULL	(-1ULL)	/* No owner, for growfs */
#define MYXFS_RMAP_OWN_UNKNOWN	(-2ULL)	/* Unknown owner, for EFI recovery */
#define MYXFS_RMAP_OWN_FS		(-3ULL)	/* static fs metadata */
#define MYXFS_RMAP_OWN_LOG	(-4ULL)	/* static fs metadata */
#define MYXFS_RMAP_OWN_AG		(-5ULL)	/* AG freespace btree blocks */
#define MYXFS_RMAP_OWN_INOBT	(-6ULL)	/* Inode btree blocks */
#define MYXFS_RMAP_OWN_INODES	(-7ULL)	/* Inode chunk */
#define MYXFS_RMAP_OWN_REFC	(-8ULL) /* refcount tree */
#define MYXFS_RMAP_OWN_COW	(-9ULL) /* cow allocations */
#define MYXFS_RMAP_OWN_MIN	(-10ULL) /* guard */

#define MYXFS_RMAP_NON_INODE_OWNER(owner)	(!!((owner) & (1ULL << 63)))

/*
 * Data record structure
 */
struct myxfs_rmap_rec {
	__be32		rm_startblock;	/* extent start block */
	__be32		rm_blockcount;	/* extent length */
	__be64		rm_owner;	/* extent owner */
	__be64		rm_offset;	/* offset within the owner */
};

/*
 * rmap btree record
 *  rm_offset:63 is the attribute fork flag
 *  rm_offset:62 is the bmbt block flag
 *  rm_offset:61 is the unwritten extent flag (same as l0:63 in bmbt)
 *  rm_offset:54-60 aren't used and should be zero
 *  rm_offset:0-53 is the block offset within the inode
 */
#define MYXFS_RMAP_OFF_ATTR_FORK	((uint64_t)1ULL << 63)
#define MYXFS_RMAP_OFF_BMBT_BLOCK	((uint64_t)1ULL << 62)
#define MYXFS_RMAP_OFF_UNWRITTEN	((uint64_t)1ULL << 61)

#define MYXFS_RMAP_LEN_MAX	((uint32_t)~0U)
#define MYXFS_RMAP_OFF_FLAGS	(MYXFS_RMAP_OFF_ATTR_FORK | \
				 MYXFS_RMAP_OFF_BMBT_BLOCK | \
				 MYXFS_RMAP_OFF_UNWRITTEN)
#define MYXFS_RMAP_OFF_MASK	((uint64_t)0x3FFFFFFFFFFFFFULL)

#define MYXFS_RMAP_OFF(off)		((off) & MYXFS_RMAP_OFF_MASK)

#define MYXFS_RMAP_IS_BMBT_BLOCK(off)	(!!((off) & MYXFS_RMAP_OFF_BMBT_BLOCK))
#define MYXFS_RMAP_IS_ATTR_FORK(off)	(!!((off) & MYXFS_RMAP_OFF_ATTR_FORK))
#define MYXFS_RMAP_IS_UNWRITTEN(len)	(!!((off) & MYXFS_RMAP_OFF_UNWRITTEN))

#define RMAPBT_STARTBLOCK_BITLEN	32
#define RMAPBT_BLOCKCOUNT_BITLEN	32
#define RMAPBT_OWNER_BITLEN		64
#define RMAPBT_ATTRFLAG_BITLEN		1
#define RMAPBT_BMBTFLAG_BITLEN		1
#define RMAPBT_EXNTFLAG_BITLEN		1
#define RMAPBT_UNUSED_OFFSET_BITLEN	7
#define RMAPBT_OFFSET_BITLEN		54

/*
 * Key structure
 *
 * We don't use the length for lookups
 */
struct myxfs_rmap_key {
	__be32		rm_startblock;	/* extent start block */
	__be64		rm_owner;	/* extent owner */
	__be64		rm_offset;	/* offset within the owner */
} __attribute__((packed));

/* btree pointer type */
typedef __be32 myxfs_rmap_ptr_t;

#define	MYXFS_RMAP_BLOCK(mp) \
	(myxfs_has_finobt(((mp))) ? \
	 MYXFS_FIBT_BLOCK(mp) + 1 : \
	 MYXFS_IBT_BLOCK(mp) + 1)

/*
 * Reference Count Btree format definitions
 *
 */
#define	MYXFS_REFC_CRC_MAGIC	0x52334643	/* 'R3FC' */

unsigned int myxfs_refc_block(struct myxfs_mount *mp);

/*
 * Data record/key structure
 *
 * Each record associates a range of physical blocks (starting at
 * rc_startblock and ending rc_blockcount blocks later) with a reference
 * count (rc_refcount).  Extents that are being used to stage a copy on
 * write (CoW) operation are recorded in the refcount btree with a
 * refcount of 1.  All other records must have a refcount > 1 and must
 * track an extent mapped only by file data forks.
 *
 * Extents with a single owner (attributes, metadata, non-shared file
 * data) are not tracked here.  Free space is also not tracked here.
 * This is consistent with pre-reflink MYXFS.
 */

/*
 * Extents that are being used to stage a copy on write are stored
 * in the refcount btree with a refcount of 1 and the upper bit set
 * on the startblock.  This speeds up mount time deletion of stale
 * staging extents because they're all at the right side of the tree.
 */
#define MYXFS_REFC_COWFLAG		(1U << 31)
#define REFCNTBT_COWFLAG_BITLEN		1
#define REFCNTBT_AGBLOCK_BITLEN		31

struct myxfs_refcount_rec {
	__be32		rc_startblock;	/* starting block number */
	__be32		rc_blockcount;	/* count of blocks */
	__be32		rc_refcount;	/* number of inodes linked here */
};

struct myxfs_refcount_key {
	__be32		rc_startblock;	/* starting block number */
};

#define MAXREFCOUNT	((myxfs_nlink_t)~0U)
#define MAXREFCEXTLEN	((myxfs_extlen_t)~0U)

/* btree pointer type */
typedef __be32 myxfs_refcount_ptr_t;


/*
 * BMAP Btree format definitions
 *
 * This includes both the root block definition that sits inside an inode fork
 * and the record/pointer formats for the leaf/node in the blocks.
 */
#define MYXFS_BMAP_MAGIC		0x424d4150	/* 'BMAP' */
#define MYXFS_BMAP_CRC_MAGIC	0x424d4133	/* 'BMA3' */

/*
 * Bmap root header, on-disk form only.
 */
typedef struct myxfs_bmdr_block {
	__be16		bb_level;	/* 0 is a leaf */
	__be16		bb_numrecs;	/* current # of data records */
} myxfs_bmdr_block_t;

/*
 * Bmap btree record and extent descriptor.
 *  l0:63 is an extent flag (value 1 indicates non-normal).
 *  l0:9-62 are startoff.
 *  l0:0-8 and l1:21-63 are startblock.
 *  l1:0-20 are blockcount.
 */
#define BMBT_EXNTFLAG_BITLEN	1
#define BMBT_STARTOFF_BITLEN	54
#define BMBT_STARTBLOCK_BITLEN	52
#define BMBT_BLOCKCOUNT_BITLEN	21

#define BMBT_STARTOFF_MASK	((1ULL << BMBT_STARTOFF_BITLEN) - 1)
#define BMBT_BLOCKCOUNT_MASK	((1ULL << BMBT_BLOCKCOUNT_BITLEN) - 1)

#define MYXFS_MAX_BMBT_EXTLEN	((myxfs_extlen_t)(BMBT_BLOCKCOUNT_MASK))

/*
 * bmbt records have a file offset (block) field that is 54 bits wide, so this
 * is the largest myxfs_fileoff_t that we ever expect to see.
 */
#define MYXFS_MAX_FILEOFF		(BMBT_STARTOFF_MASK + BMBT_BLOCKCOUNT_MASK)

typedef struct myxfs_bmbt_rec {
	__be64			l0, l1;
} myxfs_bmbt_rec_t;

typedef uint64_t	myxfs_bmbt_rec_base_t;	/* use this for casts */
typedef myxfs_bmbt_rec_t myxfs_bmdr_rec_t;

/*
 * Values and macros for delayed-allocation startblock fields.
 */
#define STARTBLOCKVALBITS	17
#define STARTBLOCKMASKBITS	(15 + 20)
#define STARTBLOCKMASK		\
	(((((myxfs_fsblock_t)1) << STARTBLOCKMASKBITS) - 1) << STARTBLOCKVALBITS)

static inline int isnullstartblock(myxfs_fsblock_t x)
{
	return ((x) & STARTBLOCKMASK) == STARTBLOCKMASK;
}

static inline myxfs_fsblock_t nullstartblock(int k)
{
	ASSERT(k < (1 << STARTBLOCKVALBITS));
	return STARTBLOCKMASK | (k);
}

static inline myxfs_filblks_t startblockval(myxfs_fsblock_t x)
{
	return (myxfs_filblks_t)((x) & ~STARTBLOCKMASK);
}

/*
 * Key structure for non-leaf levels of the tree.
 */
typedef struct myxfs_bmbt_key {
	__be64		br_startoff;	/* starting file offset */
} myxfs_bmbt_key_t, myxfs_bmdr_key_t;

/* btree pointer type */
typedef __be64 myxfs_bmbt_ptr_t, myxfs_bmdr_ptr_t;


/*
 * Generic Btree block format definitions
 *
 * This is a combination of the actual format used on disk for short and long
 * format btrees.  The first three fields are shared by both format, but the
 * pointers are different and should be used with care.
 *
 * To get the size of the actual short or long form headers please use the size
 * macros below.  Never use sizeof(myxfs_btree_block).
 *
 * The blkno, crc, lsn, owner and uuid fields are only available in filesystems
 * with the crc feature bit, and all accesses to them must be conditional on
 * that flag.
 */
/* short form block header */
struct myxfs_btree_block_shdr {
	__be32		bb_leftsib;
	__be32		bb_rightsib;

	__be64		bb_blkno;
	__be64		bb_lsn;
	uuid_t		bb_uuid;
	__be32		bb_owner;
	__le32		bb_crc;
};

/* long form block header */
struct myxfs_btree_block_lhdr {
	__be64		bb_leftsib;
	__be64		bb_rightsib;

	__be64		bb_blkno;
	__be64		bb_lsn;
	uuid_t		bb_uuid;
	__be64		bb_owner;
	__le32		bb_crc;
	__be32		bb_pad; /* padding for alignment */
};

struct myxfs_btree_block {
	__be32		bb_magic;	/* magic number for block type */
	__be16		bb_level;	/* 0 is a leaf */
	__be16		bb_numrecs;	/* current # of data records */
	union {
		struct myxfs_btree_block_shdr s;
		struct myxfs_btree_block_lhdr l;
	} bb_u;				/* rest */
};

/* size of a short form block */
#define MYXFS_BTREE_SBLOCK_LEN \
	(offsetof(struct myxfs_btree_block, bb_u) + \
	 offsetof(struct myxfs_btree_block_shdr, bb_blkno))
/* size of a long form block */
#define MYXFS_BTREE_LBLOCK_LEN \
	(offsetof(struct myxfs_btree_block, bb_u) + \
	 offsetof(struct myxfs_btree_block_lhdr, bb_blkno))

/* sizes of CRC enabled btree blocks */
#define MYXFS_BTREE_SBLOCK_CRC_LEN \
	(offsetof(struct myxfs_btree_block, bb_u) + \
	 sizeof(struct myxfs_btree_block_shdr))
#define MYXFS_BTREE_LBLOCK_CRC_LEN \
	(offsetof(struct myxfs_btree_block, bb_u) + \
	 sizeof(struct myxfs_btree_block_lhdr))

#define MYXFS_BTREE_SBLOCK_CRC_OFF \
	offsetof(struct myxfs_btree_block, bb_u.s.bb_crc)
#define MYXFS_BTREE_LBLOCK_CRC_OFF \
	offsetof(struct myxfs_btree_block, bb_u.l.bb_crc)

/*
 * On-disk MYXFS access control list structure.
 */
struct myxfs_acl_entry {
	__be32	ae_tag;
	__be32	ae_id;
	__be16	ae_perm;
	__be16	ae_pad;		/* fill the implicit hole in the structure */
};

struct myxfs_acl {
	__be32			acl_cnt;
	struct myxfs_acl_entry	acl_entry[];
};

/*
 * The number of ACL entries allowed is defined by the on-disk format.
 * For v4 superblocks, that is limited to 25 entries. For v5 superblocks, it is
 * limited only by the maximum size of the xattr that stores the information.
 */
#define MYXFS_ACL_MAX_ENTRIES(mp)	\
	(myxfs_has_crc(mp) \
		?  (MYXFS_XATTR_SIZE_MAX - sizeof(struct myxfs_acl)) / \
						sizeof(struct myxfs_acl_entry) \
		: 25)

#define MYXFS_ACL_SIZE(cnt) \
	(sizeof(struct myxfs_acl) + \
		sizeof(struct myxfs_acl_entry) * cnt)

#define MYXFS_ACL_MAX_SIZE(mp) \
	MYXFS_ACL_SIZE(MYXFS_ACL_MAX_ENTRIES((mp)))


/* On-disk MYXFS extended attribute names */
#define SGI_ACL_FILE		"SGI_ACL_FILE"
#define SGI_ACL_DEFAULT		"SGI_ACL_DEFAULT"
#define SGI_ACL_FILE_SIZE	(sizeof(SGI_ACL_FILE)-1)
#define SGI_ACL_DEFAULT_SIZE	(sizeof(SGI_ACL_DEFAULT)-1)

#endif /* __MYXFS_FORMAT_H__ */
