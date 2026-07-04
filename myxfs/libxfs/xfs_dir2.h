/* SPDX-License-Identifier: GPL-2.0 */
/*
 * Copyright (c) 2000-2001,2005 Silicon Graphics, Inc.
 * All Rights Reserved.
 */
#ifndef __MYXFS_DIR2_H__
#define __MYXFS_DIR2_H__

#include "xfs_da_format.h"
#include "xfs_da_btree.h"

struct myxfs_da_args;
struct myxfs_inode;
struct myxfs_mount;
struct myxfs_trans;
struct myxfs_dir2_sf_hdr;
struct myxfs_dir2_sf_entry;
struct myxfs_dir2_data_hdr;
struct myxfs_dir2_data_entry;
struct myxfs_dir2_data_unused;
struct myxfs_dir3_icfree_hdr;
struct myxfs_dir3_icleaf_hdr;

extern const struct myxfs_name	myxfs_name_dotdot;
extern const struct myxfs_name	myxfs_name_dot;

static inline bool
myxfs_dir2_samename(
	const struct myxfs_name	*n1,
	const struct myxfs_name	*n2)
{
	if (n1 == n2)
		return true;
	if (n1->len != n2->len)
		return false;
	return !memcmp(n1->name, n2->name, n1->len);
}

enum myxfs_dir2_fmt {
	MYXFS_DIR2_FMT_SF,
	MYXFS_DIR2_FMT_BLOCK,
	MYXFS_DIR2_FMT_LEAF,
	MYXFS_DIR2_FMT_NODE,
	MYXFS_DIR2_FMT_ERROR,
};

enum myxfs_dir2_fmt myxfs_dir2_format(struct myxfs_da_args *args, int *error);

/*
 * Convert inode mode to directory entry filetype
 */
extern unsigned char myxfs_mode_to_ftype(int mode);

/*
 * Generic directory interface routines
 */
extern void myxfs_dir_startup(void);
extern int myxfs_da_mount(struct myxfs_mount *mp);
extern void myxfs_da_unmount(struct myxfs_mount *mp);

extern int myxfs_dir_isempty(struct myxfs_inode *dp);
extern int myxfs_dir_init(struct myxfs_trans *tp, struct myxfs_inode *dp,
				struct myxfs_inode *pdp);
extern int myxfs_dir_createname(struct myxfs_trans *tp, struct myxfs_inode *dp,
				const struct myxfs_name *name, myxfs_ino_t inum,
				myxfs_extlen_t tot);
extern int myxfs_dir_lookup(struct myxfs_trans *tp, struct myxfs_inode *dp,
				const struct myxfs_name *name, myxfs_ino_t *inum,
				struct myxfs_name *ci_name);
extern int myxfs_dir_removename(struct myxfs_trans *tp, struct myxfs_inode *dp,
				const struct myxfs_name *name, myxfs_ino_t ino,
				myxfs_extlen_t tot);
extern int myxfs_dir_replace(struct myxfs_trans *tp, struct myxfs_inode *dp,
				const struct myxfs_name *name, myxfs_ino_t inum,
				myxfs_extlen_t tot);
extern int myxfs_dir_canenter(struct myxfs_trans *tp, struct myxfs_inode *dp,
				const struct myxfs_name *name);

int myxfs_dir_lookup_args(struct myxfs_da_args *args);
int myxfs_dir_createname_args(struct myxfs_da_args *args);
int myxfs_dir_removename_args(struct myxfs_da_args *args);
int myxfs_dir_replace_args(struct myxfs_da_args *args);

/*
 * Direct call from the bmap code, bypassing the generic directory layer.
 */
extern int myxfs_dir2_sf_to_block(struct myxfs_da_args *args);

/*
 * Interface routines used by userspace utilities
 */
extern int myxfs_dir2_shrink_inode(struct myxfs_da_args *args, myxfs_dir2_db_t db,
				struct myxfs_buf *bp);

extern void myxfs_dir2_data_freescan(struct myxfs_mount *mp,
		struct myxfs_dir2_data_hdr *hdr, int *loghead);
extern void myxfs_dir2_data_log_entry(struct myxfs_da_args *args,
		struct myxfs_buf *bp, struct myxfs_dir2_data_entry *dep);
extern void myxfs_dir2_data_log_header(struct myxfs_da_args *args,
		struct myxfs_buf *bp);
extern void myxfs_dir2_data_log_unused(struct myxfs_da_args *args,
		struct myxfs_buf *bp, struct myxfs_dir2_data_unused *dup);
extern void myxfs_dir2_data_make_free(struct myxfs_da_args *args,
		struct myxfs_buf *bp, myxfs_dir2_data_aoff_t offset,
		myxfs_dir2_data_aoff_t len, int *needlogp, int *needscanp);
extern int myxfs_dir2_data_use_free(struct myxfs_da_args *args,
		struct myxfs_buf *bp, struct myxfs_dir2_data_unused *dup,
		myxfs_dir2_data_aoff_t offset, myxfs_dir2_data_aoff_t len,
		int *needlogp, int *needscanp);

extern struct myxfs_dir2_data_free *myxfs_dir2_data_freefind(
		struct myxfs_dir2_data_hdr *hdr, struct myxfs_dir2_data_free *bf,
		struct myxfs_dir2_data_unused *dup);

extern int myxfs_dir_ino_validate(struct myxfs_mount *mp, myxfs_ino_t ino);

myxfs_failaddr_t myxfs_dir3_leaf_header_check(struct myxfs_buf *bp, myxfs_ino_t owner);
myxfs_failaddr_t myxfs_dir3_data_header_check(struct myxfs_buf *bp, myxfs_ino_t owner);
myxfs_failaddr_t myxfs_dir3_block_header_check(struct myxfs_buf *bp, myxfs_ino_t owner);

extern const struct myxfs_buf_ops myxfs_dir3_block_buf_ops;
extern const struct myxfs_buf_ops myxfs_dir3_leafn_buf_ops;
extern const struct myxfs_buf_ops myxfs_dir3_leaf1_buf_ops;
extern const struct myxfs_buf_ops myxfs_dir3_free_buf_ops;
extern const struct myxfs_buf_ops myxfs_dir3_data_buf_ops;

/*
 * Directory offset/block conversion functions.
 *
 * DB blocks here are logical directory block numbers, not filesystem blocks.
 */

/*
 * Convert dataptr to byte in file space
 */
static inline myxfs_dir2_off_t
myxfs_dir2_dataptr_to_byte(myxfs_dir2_dataptr_t dp)
{
	return (myxfs_dir2_off_t)dp << MYXFS_DIR2_DATA_ALIGN_LOG;
}

/*
 * Convert byte in file space to dataptr.  It had better be aligned.
 */
static inline myxfs_dir2_dataptr_t
myxfs_dir2_byte_to_dataptr(myxfs_dir2_off_t by)
{
	return (myxfs_dir2_dataptr_t)(by >> MYXFS_DIR2_DATA_ALIGN_LOG);
}

/*
 * Convert byte in space to (DB) block
 */
static inline myxfs_dir2_db_t
myxfs_dir2_byte_to_db(struct myxfs_da_geometry *geo, myxfs_dir2_off_t by)
{
	return (myxfs_dir2_db_t)(by >> geo->blklog);
}

/*
 * Convert dataptr to a block number
 */
static inline myxfs_dir2_db_t
myxfs_dir2_dataptr_to_db(struct myxfs_da_geometry *geo, myxfs_dir2_dataptr_t dp)
{
	return myxfs_dir2_byte_to_db(geo, myxfs_dir2_dataptr_to_byte(dp));
}

/*
 * Convert byte in space to offset in a block
 */
static inline myxfs_dir2_data_aoff_t
myxfs_dir2_byte_to_off(struct myxfs_da_geometry *geo, myxfs_dir2_off_t by)
{
	return (myxfs_dir2_data_aoff_t)(by & (geo->blksize - 1));
}

/*
 * Convert dataptr to a byte offset in a block
 */
static inline myxfs_dir2_data_aoff_t
myxfs_dir2_dataptr_to_off(struct myxfs_da_geometry *geo, myxfs_dir2_dataptr_t dp)
{
	return myxfs_dir2_byte_to_off(geo, myxfs_dir2_dataptr_to_byte(dp));
}

/*
 * Convert block and offset to byte in space
 */
static inline myxfs_dir2_off_t
myxfs_dir2_db_off_to_byte(struct myxfs_da_geometry *geo, myxfs_dir2_db_t db,
			myxfs_dir2_data_aoff_t o)
{
	return ((myxfs_dir2_off_t)db << geo->blklog) + o;
}

/*
 * Convert block (DB) to block (dablk)
 */
static inline myxfs_dablk_t
myxfs_dir2_db_to_da(struct myxfs_da_geometry *geo, myxfs_dir2_db_t db)
{
	return (myxfs_dablk_t)(db << (geo->blklog - geo->fsblog));
}

/*
 * Convert byte in space to (DA) block
 */
static inline myxfs_dablk_t
myxfs_dir2_byte_to_da(struct myxfs_da_geometry *geo, myxfs_dir2_off_t by)
{
	return myxfs_dir2_db_to_da(geo, myxfs_dir2_byte_to_db(geo, by));
}

/*
 * Convert block and offset to dataptr
 */
static inline myxfs_dir2_dataptr_t
myxfs_dir2_db_off_to_dataptr(struct myxfs_da_geometry *geo, myxfs_dir2_db_t db,
			   myxfs_dir2_data_aoff_t o)
{
	return myxfs_dir2_byte_to_dataptr(myxfs_dir2_db_off_to_byte(geo, db, o));
}

/*
 * Convert block (dablk) to block (DB)
 */
static inline myxfs_dir2_db_t
myxfs_dir2_da_to_db(struct myxfs_da_geometry *geo, myxfs_dablk_t da)
{
	return (myxfs_dir2_db_t)(da >> (geo->blklog - geo->fsblog));
}

/*
 * Convert block (dablk) to byte offset in space
 */
static inline myxfs_dir2_off_t
myxfs_dir2_da_to_byte(struct myxfs_da_geometry *geo, myxfs_dablk_t da)
{
	return myxfs_dir2_db_off_to_byte(geo, myxfs_dir2_da_to_db(geo, da), 0);
}

/*
 * Directory tail pointer accessor functions. Based on block geometry.
 */
static inline struct myxfs_dir2_block_tail *
myxfs_dir2_block_tail_p(struct myxfs_da_geometry *geo, struct myxfs_dir2_data_hdr *hdr)
{
	return ((struct myxfs_dir2_block_tail *)
		((char *)hdr + geo->blksize)) - 1;
}

static inline struct myxfs_dir2_leaf_tail *
myxfs_dir2_leaf_tail_p(struct myxfs_da_geometry *geo, struct myxfs_dir2_leaf *lp)
{
	return (struct myxfs_dir2_leaf_tail *)
		((char *)lp + geo->blksize -
		  sizeof(struct myxfs_dir2_leaf_tail));
}

/*
 * The Linux API doesn't pass down the total size of the buffer
 * we read into down to the filesystem.  With the filldir concept
 * it's not needed for correct information, but the MYXFS dir2 leaf
 * code wants an estimate of the buffer size to calculate it's
 * readahead window and size the buffers used for mapping to
 * physical blocks.
 *
 * Try to give it an estimate that's good enough, maybe at some
 * point we can change the ->readdir prototype to include the
 * buffer size.  For now we use the current glibc buffer size.
 * musl libc hardcodes 2k and dietlibc uses PAGE_SIZE.
 */
#define MYXFS_READDIR_BUFSIZE	(32768)

unsigned char myxfs_dir3_get_dtype(struct myxfs_mount *mp, uint8_t filetype);
unsigned int myxfs_dir3_data_end_offset(struct myxfs_da_geometry *geo,
		struct myxfs_dir2_data_hdr *hdr);
bool myxfs_dir2_namecheck(const void *name, size_t length);

/*
 * The "ascii-ci" feature was created to speed up case-insensitive lookups for
 * a Samba product.  Because of the inherent problems with CI and UTF-8
 * encoding, etc, it was decided that Samba would be configured to export
 * latin1/iso 8859-1 encodings as that covered >90% of the target markets for
 * the product.  Hence the "ascii-ci" casefolding code could be encoded into
 * the MYXFS directory operations and remove all the overhead of casefolding from
 * Samba.
 *
 * To provide consistent hashing behavior between the userspace and kernel,
 * these functions prepare names for hashing by transforming specific bytes
 * to other bytes.  Robustness with other encodings is not guaranteed.
 */
static inline bool myxfs_ascii_ci_need_xfrm(unsigned char c)
{
	if (c >= 0x41 && c <= 0x5a)	/* A-Z */
		return true;
	if (c >= 0xc0 && c <= 0xd6)	/* latin A-O with accents */
		return true;
	if (c >= 0xd8 && c <= 0xde)	/* latin O-Y with accents */
		return true;
	return false;
}

static inline unsigned char myxfs_ascii_ci_xfrm(unsigned char c)
{
	if (myxfs_ascii_ci_need_xfrm(c))
		c -= 'A' - 'a';
	return c;
}

struct myxfs_dir_update_params {
	const struct myxfs_inode	*dp;
	const struct myxfs_inode	*ip;
	const struct myxfs_name	*name;
	int			delta;
};

#ifdef CONFIG_XFS_LIVE_HOOKS
void myxfs_dir_update_hook(struct myxfs_inode *dp, struct myxfs_inode *ip,
		int delta, const struct myxfs_name *name);

struct myxfs_dir_hook {
	struct myxfs_hook		dirent_hook;
};

void myxfs_dir_hook_disable(void);
void myxfs_dir_hook_enable(void);

int myxfs_dir_hook_add(struct myxfs_mount *mp, struct myxfs_dir_hook *hook);
void myxfs_dir_hook_del(struct myxfs_mount *mp, struct myxfs_dir_hook *hook);
void myxfs_dir_hook_setup(struct myxfs_dir_hook *hook, notifier_fn_t mod_fn);
#else
# define myxfs_dir_update_hook(dp, ip, delta, name)	((void)0)
#endif /* CONFIG_XFS_LIVE_HOOKS */

struct myxfs_parent_args;

struct myxfs_dir_update {
	struct myxfs_inode	*dp;
	const struct myxfs_name	*name;
	struct myxfs_inode	*ip;
	struct myxfs_parent_args	*ppargs;
};

int myxfs_dir_create_child(struct myxfs_trans *tp, unsigned int resblks,
		struct myxfs_dir_update *du);
int myxfs_dir_add_child(struct myxfs_trans *tp, unsigned int resblks,
		struct myxfs_dir_update *du);
int myxfs_dir_remove_child(struct myxfs_trans *tp, unsigned int resblks,
		struct myxfs_dir_update *du);

int myxfs_dir_exchange_children(struct myxfs_trans *tp, struct myxfs_dir_update *du1,
		struct myxfs_dir_update *du2, unsigned int spaceres);
int myxfs_dir_rename_children(struct myxfs_trans *tp, struct myxfs_dir_update *du_src,
		struct myxfs_dir_update *du_tgt, unsigned int spaceres,
		struct myxfs_dir_update *du_wip);

#endif	/* __MYXFS_DIR2_H__ */
