/* SPDX-License-Identifier: GPL-2.0 */
/*
 * Copyright (c) 2000-2001,2005 Silicon Graphics, Inc.
 * All Rights Reserved.
 */
#ifndef __MYXFS_DIR2_PRIV_H__
#define __MYXFS_DIR2_PRIV_H__

struct dir_context;

/*
 * In-core version of the leaf and free block headers to abstract the
 * differences in the v2 and v3 disk format of the headers.
 */
struct myxfs_dir3_icleaf_hdr {
	uint32_t		forw;
	uint32_t		back;
	uint16_t		magic;
	uint16_t		count;
	uint16_t		stale;

	/*
	 * Pointer to the on-disk format entries, which are behind the
	 * variable size (v4 vs v5) header in the on-disk block.
	 */
	struct myxfs_dir2_leaf_entry *ents;
};

struct myxfs_dir3_icfree_hdr {
	uint32_t		magic;
	uint32_t		firstdb;
	uint32_t		nvalid;
	uint32_t		nused;

	/*
	 * Pointer to the on-disk format entries, which are behind the
	 * variable size (v4 vs v5) header in the on-disk block.
	 */
	__be16			*bests;
};

/* myxfs_dir2.c */
myxfs_dahash_t myxfs_ascii_ci_hashname(const struct myxfs_name *name);
enum myxfs_dacmp myxfs_ascii_ci_compname(struct myxfs_da_args *args,
		const unsigned char *name, int len);
extern int myxfs_dir2_grow_inode(struct myxfs_da_args *args, int space,
				myxfs_dir2_db_t *dbp);
extern int myxfs_dir_cilookup_result(struct myxfs_da_args *args,
				const unsigned char *name, int len);


/* myxfs_dir2_block.c */
int myxfs_dir3_block_read(struct myxfs_trans *tp, struct myxfs_inode *dp,
		myxfs_ino_t owner, struct myxfs_buf **bpp);
extern int myxfs_dir2_block_addname(struct myxfs_da_args *args);
extern int myxfs_dir2_block_lookup(struct myxfs_da_args *args);
extern int myxfs_dir2_block_removename(struct myxfs_da_args *args);
extern int myxfs_dir2_block_replace(struct myxfs_da_args *args);
extern int myxfs_dir2_leaf_to_block(struct myxfs_da_args *args,
		struct myxfs_buf *lbp, struct myxfs_buf *dbp);

/* myxfs_dir2_data.c */
struct myxfs_dir2_data_free *myxfs_dir2_data_bestfree_p(struct myxfs_mount *mp,
		struct myxfs_dir2_data_hdr *hdr);
__be16 *myxfs_dir2_data_entry_tag_p(struct myxfs_mount *mp,
		struct myxfs_dir2_data_entry *dep);
uint8_t myxfs_dir2_data_get_ftype(struct myxfs_mount *mp,
		struct myxfs_dir2_data_entry *dep);
void myxfs_dir2_data_put_ftype(struct myxfs_mount *mp,
		struct myxfs_dir2_data_entry *dep, uint8_t ftype);

#ifdef DEBUG
extern void myxfs_dir3_data_check(struct myxfs_inode *dp, struct myxfs_buf *bp);
#else
#define	myxfs_dir3_data_check(dp,bp)
#endif

extern myxfs_failaddr_t __myxfs_dir3_data_check(struct myxfs_inode *dp,
		struct myxfs_buf *bp);
int myxfs_dir3_data_read(struct myxfs_trans *tp, struct myxfs_inode *dp,
		myxfs_ino_t owner, myxfs_dablk_t bno, unsigned int flags,
		struct myxfs_buf **bpp);
int myxfs_dir3_data_readahead(struct myxfs_inode *dp, myxfs_dablk_t bno,
		unsigned int flags);

extern struct myxfs_dir2_data_free *
myxfs_dir2_data_freeinsert(struct myxfs_dir2_data_hdr *hdr,
		struct myxfs_dir2_data_free *bf, struct myxfs_dir2_data_unused *dup,
		int *loghead);
extern int myxfs_dir3_data_init(struct myxfs_da_args *args, myxfs_dir2_db_t blkno,
		struct myxfs_buf **bpp);

/* myxfs_dir2_leaf.c */
void myxfs_dir2_leaf_hdr_from_disk(struct myxfs_mount *mp,
		struct myxfs_dir3_icleaf_hdr *to, struct myxfs_dir2_leaf *from);
void myxfs_dir2_leaf_hdr_to_disk(struct myxfs_mount *mp, struct myxfs_dir2_leaf *to,
		struct myxfs_dir3_icleaf_hdr *from);
int myxfs_dir3_leaf_read(struct myxfs_trans *tp, struct myxfs_inode *dp,
		myxfs_ino_t owner, myxfs_dablk_t fbno, struct myxfs_buf **bpp);
int myxfs_dir3_leafn_read(struct myxfs_trans *tp, struct myxfs_inode *dp,
		myxfs_ino_t owner, myxfs_dablk_t fbno, struct myxfs_buf **bpp);
extern int myxfs_dir2_block_to_leaf(struct myxfs_da_args *args,
		struct myxfs_buf *dbp);
extern int myxfs_dir2_leaf_addname(struct myxfs_da_args *args);
extern void myxfs_dir3_leaf_compact(struct myxfs_da_args *args,
		struct myxfs_dir3_icleaf_hdr *leafhdr, struct myxfs_buf *bp);
extern void myxfs_dir3_leaf_compact_x1(struct myxfs_dir3_icleaf_hdr *leafhdr,
		struct myxfs_dir2_leaf_entry *ents, int *indexp,
		int *lowstalep, int *highstalep, int *lowlogp, int *highlogp);
extern int myxfs_dir3_leaf_get_buf(struct myxfs_da_args *args, myxfs_dir2_db_t bno,
		struct myxfs_buf **bpp, uint16_t magic);
extern void myxfs_dir3_leaf_log_ents(struct myxfs_da_args *args,
		struct myxfs_dir3_icleaf_hdr *hdr, struct myxfs_buf *bp, int first,
		int last);
extern void myxfs_dir3_leaf_log_header(struct myxfs_da_args *args,
		struct myxfs_buf *bp);
extern int myxfs_dir2_leaf_lookup(struct myxfs_da_args *args);
extern int myxfs_dir2_leaf_removename(struct myxfs_da_args *args);
extern int myxfs_dir2_leaf_replace(struct myxfs_da_args *args);
extern int myxfs_dir2_leaf_search_hash(struct myxfs_da_args *args,
		struct myxfs_buf *lbp);
extern int myxfs_dir2_leaf_trim_data(struct myxfs_da_args *args,
		struct myxfs_buf *lbp, myxfs_dir2_db_t db);
extern struct myxfs_dir2_leaf_entry *
myxfs_dir3_leaf_find_entry(struct myxfs_dir3_icleaf_hdr *leafhdr,
		struct myxfs_dir2_leaf_entry *ents, int index, int compact,
		int lowstale, int highstale, int *lfloglow, int *lfloghigh);
extern int myxfs_dir2_node_to_leaf(struct myxfs_da_state *state);

extern myxfs_failaddr_t myxfs_dir3_leaf_check_int(struct myxfs_mount *mp,
		struct myxfs_dir3_icleaf_hdr *hdr, struct myxfs_dir2_leaf *leaf,
		bool expensive_checks);

/* myxfs_dir2_node.c */
void myxfs_dir2_free_hdr_from_disk(struct myxfs_mount *mp,
		struct myxfs_dir3_icfree_hdr *to, struct myxfs_dir2_free *from);
extern int myxfs_dir2_leaf_to_node(struct myxfs_da_args *args,
		struct myxfs_buf *lbp);
extern myxfs_dahash_t myxfs_dir2_leaf_lasthash(struct myxfs_inode *dp,
		struct myxfs_buf *bp, int *count);
extern int myxfs_dir2_leafn_lookup_int(struct myxfs_buf *bp,
		struct myxfs_da_args *args, int *indexp,
		struct myxfs_da_state *state);
extern int myxfs_dir2_leafn_order(struct myxfs_inode *dp, struct myxfs_buf *leaf1_bp,
		struct myxfs_buf *leaf2_bp);
extern int myxfs_dir2_leafn_split(struct myxfs_da_state *state,
	struct myxfs_da_state_blk *oldblk, struct myxfs_da_state_blk *newblk);
extern int myxfs_dir2_leafn_toosmall(struct myxfs_da_state *state, int *action);
extern void myxfs_dir2_leafn_unbalance(struct myxfs_da_state *state,
		struct myxfs_da_state_blk *drop_blk,
		struct myxfs_da_state_blk *save_blk);
extern int myxfs_dir2_node_addname(struct myxfs_da_args *args);
extern int myxfs_dir2_node_lookup(struct myxfs_da_args *args);
extern int myxfs_dir2_node_removename(struct myxfs_da_args *args);
extern int myxfs_dir2_node_replace(struct myxfs_da_args *args);
extern int myxfs_dir2_node_trim_free(struct myxfs_da_args *args, myxfs_fileoff_t fo,
		int *rvalp);
int myxfs_dir2_free_read(struct myxfs_trans *tp, struct myxfs_inode *dp,
		myxfs_ino_t owner, myxfs_dablk_t fbno, struct myxfs_buf **bpp);

/* myxfs_dir2_sf.c */
myxfs_ino_t myxfs_dir2_sf_get_ino(struct myxfs_mount *mp, struct myxfs_dir2_sf_hdr *hdr,
		struct myxfs_dir2_sf_entry *sfep);
myxfs_ino_t myxfs_dir2_sf_get_parent_ino(struct myxfs_dir2_sf_hdr *hdr);
void myxfs_dir2_sf_put_parent_ino(struct myxfs_dir2_sf_hdr *hdr, myxfs_ino_t ino);
uint8_t myxfs_dir2_sf_get_ftype(struct myxfs_mount *mp,
		struct myxfs_dir2_sf_entry *sfep);
struct myxfs_dir2_sf_entry *myxfs_dir2_sf_nextentry(struct myxfs_mount *mp,
		struct myxfs_dir2_sf_hdr *hdr, struct myxfs_dir2_sf_entry *sfep);
extern int myxfs_dir2_block_sfsize(struct myxfs_inode *dp,
		struct myxfs_dir2_data_hdr *block, struct myxfs_dir2_sf_hdr *sfhp);
extern int myxfs_dir2_block_to_sf(struct myxfs_da_args *args, struct myxfs_buf *bp,
		int size, myxfs_dir2_sf_hdr_t *sfhp);
extern int myxfs_dir2_sf_addname(struct myxfs_da_args *args);
extern int myxfs_dir2_sf_create(struct myxfs_da_args *args, myxfs_ino_t pino);
extern int myxfs_dir2_sf_lookup(struct myxfs_da_args *args);
extern int myxfs_dir2_sf_removename(struct myxfs_da_args *args);
extern int myxfs_dir2_sf_replace(struct myxfs_da_args *args);
myxfs_failaddr_t myxfs_dir2_sf_verify(struct myxfs_mount *mp,
		struct myxfs_dir2_sf_hdr *sfp, int64_t size);
int myxfs_dir2_sf_entsize(struct myxfs_mount *mp,
		struct myxfs_dir2_sf_hdr *hdr, int len);
void myxfs_dir2_sf_put_ino(struct myxfs_mount *mp, struct myxfs_dir2_sf_hdr *hdr,
		struct myxfs_dir2_sf_entry *sfep, myxfs_ino_t ino);
void myxfs_dir2_sf_put_ftype(struct myxfs_mount *mp,
		struct myxfs_dir2_sf_entry *sfep, uint8_t ftype);

/* myxfs_dir2_readdir.c */
extern int myxfs_readdir(struct myxfs_trans *tp, struct myxfs_inode *dp,
		       struct dir_context *ctx, size_t bufsize);

static inline unsigned int
myxfs_dir2_data_unusedsize(
	unsigned int	len)
{
	return round_up(len, MYXFS_DIR2_DATA_ALIGN);
}

static inline unsigned int
myxfs_dir2_data_entsize(
	struct myxfs_mount	*mp,
	unsigned int		namelen)
{
	unsigned int		len;

	len = offsetof(struct myxfs_dir2_data_entry, name[0]) + namelen +
			sizeof(myxfs_dir2_data_off_t) /* tag */;
	if (myxfs_has_ftype(mp))
		len += sizeof(uint8_t);
	return round_up(len, MYXFS_DIR2_DATA_ALIGN);
}

myxfs_dahash_t myxfs_dir2_hashname(struct myxfs_mount *mp,
		const struct myxfs_name *name);
enum myxfs_dacmp myxfs_dir2_compname(struct myxfs_da_args *args,
		const unsigned char *name, int len);

#endif /* __MYXFS_DIR2_PRIV_H__ */
