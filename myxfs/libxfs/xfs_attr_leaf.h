/* SPDX-License-Identifier: GPL-2.0 */
/*
 * Copyright (c) 2000,2002-2003,2005 Silicon Graphics, Inc.
 * Copyright (c) 2013 Red Hat, Inc.
 * All Rights Reserved.
 */
#ifndef __MYXFS_ATTR_LEAF_H__
#define	__MYXFS_ATTR_LEAF_H__

struct attrlist;
struct myxfs_attr_list_context;
struct myxfs_da_args;
struct myxfs_da_state;
struct myxfs_da_state_blk;
struct myxfs_inode;
struct myxfs_trans;

/*
 * Incore version of the attribute leaf header.
 */
struct myxfs_attr3_icleaf_hdr {
	uint32_t	forw;
	uint32_t	back;
	uint16_t	magic;
	uint16_t	count;
	uint16_t	usedbytes;
	/*
	 * Firstused is 32-bit here instead of 16-bit like the on-disk variant
	 * to support maximum fsb size of 64k without overflow issues throughout
	 * the attr code. Instead, the overflow condition is handled on
	 * conversion to/from disk.
	 */
	uint32_t	firstused;
	__u8		holes;
	struct {
		uint16_t	base;
		uint16_t	size;
	} freemap[MYXFS_ATTR_LEAF_MAPSIZE];
};

/*========================================================================
 * Function prototypes for the kernel.
 *========================================================================*/

/*
 * Internal routines when attribute fork size < MYXFS_LITINO(mp).
 */
void	myxfs_attr_shortform_create(struct myxfs_da_args *args);
void	myxfs_attr_shortform_add(struct myxfs_da_args *args, int forkoff);
int	myxfs_attr_shortform_getvalue(struct myxfs_da_args *args);
int	myxfs_attr_shortform_to_leaf(struct myxfs_da_args *args);
int	myxfs_attr_sf_removename(struct myxfs_da_args *args);
struct myxfs_attr_sf_entry *myxfs_attr_sf_findname(struct myxfs_da_args *args);
int	myxfs_attr_shortform_allfit(struct myxfs_buf *bp, struct myxfs_inode *dp);
int	myxfs_attr_shortform_bytesfit(struct myxfs_inode *dp, int bytes);
myxfs_failaddr_t myxfs_attr_shortform_verify(struct myxfs_attr_sf_hdr *sfp,
		size_t size);
void	myxfs_attr_fork_remove(struct myxfs_inode *ip, struct myxfs_trans *tp);

/*
 * Internal routines when attribute fork size == MYXFS_LBSIZE(mp).
 */
int	myxfs_attr3_leaf_to_node(struct myxfs_da_args *args);
int	myxfs_attr3_leaf_to_shortform(struct myxfs_buf *bp,
				   struct myxfs_da_args *args, int forkoff);
int	myxfs_attr3_leaf_clearflag(struct myxfs_da_args *args);
int	myxfs_attr3_leaf_setflag(struct myxfs_da_args *args);
int	myxfs_attr3_leaf_flipflags(struct myxfs_da_args *args);

/*
 * Routines used for growing the Btree.
 */
int	myxfs_attr3_leaf_split(struct myxfs_da_state *state,
				   struct myxfs_da_state_blk *oldblk,
				   struct myxfs_da_state_blk *newblk);
int	myxfs_attr3_leaf_lookup_int(struct myxfs_buf *leaf,
					struct myxfs_da_args *args);
int	myxfs_attr3_leaf_getvalue(struct myxfs_buf *bp, struct myxfs_da_args *args);
bool	myxfs_attr3_leaf_add(struct myxfs_buf *leaf_buffer,
				 struct myxfs_da_args *args);
int	myxfs_attr3_leaf_remove(struct myxfs_buf *leaf_buffer,
				    struct myxfs_da_args *args);
int	myxfs_attr3_leaf_list_int(struct myxfs_buf *bp,
				struct myxfs_attr_list_context *context);

/*
 * Routines used for shrinking the Btree.
 */
int	myxfs_attr3_leaf_toosmall(struct myxfs_da_state *state, int *retval);
void	myxfs_attr3_leaf_unbalance(struct myxfs_da_state *state,
				       struct myxfs_da_state_blk *drop_blk,
				       struct myxfs_da_state_blk *save_blk);
/*
 * Utility routines.
 */
myxfs_dahash_t	myxfs_attr_leaf_lasthash(struct myxfs_buf *bp, int *count);
int	myxfs_attr_leaf_order(struct myxfs_buf *leaf1_bp,
				   struct myxfs_buf *leaf2_bp);
int	myxfs_attr_leaf_newentsize(struct myxfs_da_args *args, int *local);
int	myxfs_attr3_leaf_read(struct myxfs_trans *tp, struct myxfs_inode *dp,
			myxfs_ino_t owner, myxfs_dablk_t bno, struct myxfs_buf **bpp);
void	myxfs_attr3_leaf_hdr_from_disk(struct myxfs_da_geometry *geo,
				     struct myxfs_attr3_icleaf_hdr *to,
				     struct myxfs_attr_leafblock *from);
void	myxfs_attr3_leaf_hdr_to_disk(struct myxfs_da_geometry *geo,
				   struct myxfs_attr_leafblock *to,
				   struct myxfs_attr3_icleaf_hdr *from);
myxfs_failaddr_t myxfs_attr3_leaf_header_check(struct myxfs_buf *bp,
		myxfs_ino_t owner);

#endif	/* __MYXFS_ATTR_LEAF_H__ */
