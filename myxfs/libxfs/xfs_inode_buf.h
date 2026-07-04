// SPDX-License-Identifier: GPL-2.0
/*
 * Copyright (c) 2000-2003,2005 Silicon Graphics, Inc.
 * All Rights Reserved.
 */
#ifndef	__MYXFS_INODE_BUF_H__
#define	__MYXFS_INODE_BUF_H__

struct myxfs_inode;
struct myxfs_dinode;

/*
 * Inode location information.  Stored in the inode and passed to
 * myxfs_imap_to_bp() to get a buffer and dinode for a given inode.
 */
struct myxfs_imap {
	myxfs_daddr_t	im_blkno;	/* starting BB of inode chunk */
	unsigned short	im_len;		/* length in BBs of inode chunk */
	unsigned short	im_boffset;	/* inode offset in block in bytes */
};

int	myxfs_imap_to_bp(struct myxfs_mount *mp, struct myxfs_trans *tp,
		       struct myxfs_imap *imap, struct myxfs_buf **bpp);
void	myxfs_dinode_calc_crc(struct myxfs_mount *mp, struct myxfs_dinode *dip);
void	myxfs_inode_to_disk(struct myxfs_inode *ip, struct myxfs_dinode *to,
			  myxfs_lsn_t lsn);
int	myxfs_inode_from_disk(struct myxfs_inode *ip, struct myxfs_dinode *from);

myxfs_failaddr_t myxfs_dinode_verify(struct myxfs_mount *mp, myxfs_ino_t ino,
			   struct myxfs_dinode *dip);
myxfs_failaddr_t myxfs_dinode_verify_metadir(struct myxfs_mount *mp,
		struct myxfs_dinode *dip, uint16_t mode, uint16_t flags,
		uint64_t flags2);
myxfs_failaddr_t myxfs_inode_validate_extsize(struct myxfs_mount *mp,
		uint32_t extsize, uint16_t mode, uint16_t flags);
myxfs_failaddr_t myxfs_inode_validate_cowextsize(struct myxfs_mount *mp,
		uint32_t cowextsize, uint16_t mode, uint16_t flags,
		uint64_t flags2);

static inline uint64_t myxfs_inode_encode_bigtime(struct timespec64 tv)
{
	return myxfs_unix_to_bigtime(tv.tv_sec) * NSEC_PER_SEC + tv.tv_nsec;
}

struct timespec64 myxfs_inode_from_disk_ts(struct myxfs_dinode *dip,
		const myxfs_timestamp_t ts);

static inline bool
myxfs_dinode_good_version(struct myxfs_mount *mp, uint8_t version)
{
	if (myxfs_has_v3inodes(mp))
		return version == 3;
	return version == 1 || version == 2;
}


#endif	/* __MYXFS_INODE_BUF_H__ */
