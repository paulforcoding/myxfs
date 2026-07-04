// SPDX-License-Identifier: GPL-2.0
/*
 * Copyright (c) 2016 Oracle.
 * All Rights Reserved.
 */
#ifndef __MYXFS_ONDISK_H
#define __MYXFS_ONDISK_H

#define MYXFS_CHECK_STRUCT_SIZE(structname, size) \
	static_assert(sizeof(structname) == (size), \
		"MYXFS: sizeof(" #structname ") is wrong, expected " #size)

#define MYXFS_CHECK_OFFSET(structname, member, off) \
	static_assert(offsetof(structname, member) == (off), \
		"MYXFS: offsetof(" #structname ", " #member ") is wrong, " \
		"expected " #off)

#define MYXFS_CHECK_VALUE(value, expected) \
	static_assert((value) == (expected), \
		"MYXFS: value of " #value " is wrong, expected " #expected)

#define MYXFS_CHECK_SB_OFFSET(field, offset) \
	MYXFS_CHECK_OFFSET(struct myxfs_dsb, field, offset); \
	MYXFS_CHECK_OFFSET(struct myxfs_sb, field, offset);

static inline void __init
myxfs_check_ondisk_structs(void)
{
	/* file structures */
	MYXFS_CHECK_STRUCT_SIZE(struct myxfs_acl,			4);
	MYXFS_CHECK_STRUCT_SIZE(struct myxfs_acl_entry,		12);
	MYXFS_CHECK_STRUCT_SIZE(struct myxfs_bmbt_key,		8);
	MYXFS_CHECK_STRUCT_SIZE(struct myxfs_bmbt_rec,		16);
	MYXFS_CHECK_STRUCT_SIZE(struct myxfs_bmdr_block,		4);
	MYXFS_CHECK_STRUCT_SIZE(struct myxfs_dinode,		176);
	MYXFS_CHECK_STRUCT_SIZE(struct myxfs_disk_dquot,		104);
	MYXFS_CHECK_STRUCT_SIZE(struct myxfs_dqblk,			136);
	MYXFS_CHECK_STRUCT_SIZE(struct myxfs_dsymlink_hdr,		56);
	MYXFS_CHECK_STRUCT_SIZE(myxfs_timestamp_t,			8);
	MYXFS_CHECK_STRUCT_SIZE(struct myxfs_legacy_timestamp,	8);

	/* space btrees */
	MYXFS_CHECK_STRUCT_SIZE(struct myxfs_agf,			224);
	MYXFS_CHECK_STRUCT_SIZE(struct myxfs_agfl,			36);
	MYXFS_CHECK_STRUCT_SIZE(struct myxfs_agi,			344);
	MYXFS_CHECK_STRUCT_SIZE(struct myxfs_alloc_rec,		8);
	MYXFS_CHECK_STRUCT_SIZE(struct myxfs_btree_block,		72);
	MYXFS_CHECK_STRUCT_SIZE(struct myxfs_btree_block_lhdr,	64);
	MYXFS_CHECK_STRUCT_SIZE(struct myxfs_btree_block_shdr,	48);
	MYXFS_CHECK_STRUCT_SIZE(struct myxfs_inobt_key,		4);
	MYXFS_CHECK_STRUCT_SIZE(struct myxfs_inobt_rec,		16);
	MYXFS_CHECK_STRUCT_SIZE(struct myxfs_refcount_key,		4);
	MYXFS_CHECK_STRUCT_SIZE(struct myxfs_refcount_rec,		12);
	MYXFS_CHECK_STRUCT_SIZE(struct myxfs_rmap_key,		20);
	MYXFS_CHECK_STRUCT_SIZE(struct myxfs_rmap_rec,		24);
	MYXFS_CHECK_STRUCT_SIZE(myxfs_alloc_key_t,			8);
	MYXFS_CHECK_STRUCT_SIZE(myxfs_alloc_ptr_t,			4);
	MYXFS_CHECK_STRUCT_SIZE(myxfs_inobt_ptr_t,			4);
	MYXFS_CHECK_STRUCT_SIZE(myxfs_refcount_ptr_t,		4);
	MYXFS_CHECK_STRUCT_SIZE(myxfs_rmap_ptr_t,			4);
	MYXFS_CHECK_STRUCT_SIZE(myxfs_bmdr_key_t,			8);

	/* dir/attr trees */
	MYXFS_CHECK_STRUCT_SIZE(struct myxfs_attr3_leaf_hdr,	80);
	MYXFS_CHECK_STRUCT_SIZE(struct myxfs_attr3_leafblock,	80);
	MYXFS_CHECK_STRUCT_SIZE(struct myxfs_attr3_rmt_hdr,		56);
	MYXFS_CHECK_STRUCT_SIZE(struct myxfs_da3_blkinfo,		56);
	MYXFS_CHECK_STRUCT_SIZE(struct myxfs_da3_intnode,		64);
	MYXFS_CHECK_STRUCT_SIZE(struct myxfs_da3_node_hdr,		64);
	MYXFS_CHECK_STRUCT_SIZE(struct myxfs_dir3_blk_hdr,		48);
	MYXFS_CHECK_STRUCT_SIZE(struct myxfs_dir3_data_hdr,		64);
	MYXFS_CHECK_STRUCT_SIZE(struct myxfs_dir3_free,		64);
	MYXFS_CHECK_STRUCT_SIZE(struct myxfs_dir3_free_hdr,		64);
	MYXFS_CHECK_STRUCT_SIZE(struct myxfs_dir3_leaf,		64);
	MYXFS_CHECK_STRUCT_SIZE(struct myxfs_dir3_leaf_hdr,		64);
	MYXFS_CHECK_STRUCT_SIZE(struct myxfs_attr_leaf_entry,		8);
	MYXFS_CHECK_STRUCT_SIZE(struct myxfs_attr_leaf_hdr,		32);
	MYXFS_CHECK_STRUCT_SIZE(struct myxfs_attr_leaf_map,		4);
	MYXFS_CHECK_STRUCT_SIZE(struct myxfs_attr_leaf_name_local,	4);

	/* realtime structures */
	MYXFS_CHECK_STRUCT_SIZE(struct myxfs_rtsb,			56);
	MYXFS_CHECK_STRUCT_SIZE(union myxfs_rtword_raw,		4);
	MYXFS_CHECK_STRUCT_SIZE(union myxfs_suminfo_raw,		4);
	MYXFS_CHECK_STRUCT_SIZE(struct myxfs_rtbuf_blkinfo,		48);

	/*
	 * m68k has problems with struct myxfs_attr_leaf_name_remote, but we pad
	 * it to 4 bytes anyway so it's not obviously a problem.  Hence for the
	 * moment we don't check this structure. This can be re-instated when
	 * the attr definitions are updated to use c99 VLA definitions.
	 *
	MYXFS_CHECK_STRUCT_SIZE(struct myxfs_attr_leaf_name_remote,	12);
	 */

	MYXFS_CHECK_OFFSET(struct myxfs_attr_leaf_name_local, valuelen,	0);
	MYXFS_CHECK_OFFSET(struct myxfs_attr_leaf_name_local, namelen,	2);
	MYXFS_CHECK_OFFSET(struct myxfs_attr_leaf_name_local, nameval,	3);
	MYXFS_CHECK_OFFSET(struct myxfs_attr_leaf_name_remote, valueblk,	0);
	MYXFS_CHECK_OFFSET(struct myxfs_attr_leaf_name_remote, valuelen,	4);
	MYXFS_CHECK_OFFSET(struct myxfs_attr_leaf_name_remote, namelen,	8);
	MYXFS_CHECK_OFFSET(struct myxfs_attr_leaf_name_remote, name,	9);
	MYXFS_CHECK_STRUCT_SIZE(struct myxfs_attr_leafblock,		32);
	MYXFS_CHECK_STRUCT_SIZE(struct myxfs_attr_sf_hdr,		4);
	MYXFS_CHECK_OFFSET(struct myxfs_attr_sf_hdr, totsize,	0);
	MYXFS_CHECK_OFFSET(struct myxfs_attr_sf_hdr, count,		2);
	MYXFS_CHECK_OFFSET(struct myxfs_attr_sf_entry, namelen,	0);
	MYXFS_CHECK_OFFSET(struct myxfs_attr_sf_entry, valuelen,	1);
	MYXFS_CHECK_OFFSET(struct myxfs_attr_sf_entry, flags,	2);
	MYXFS_CHECK_OFFSET(struct myxfs_attr_sf_entry, nameval,	3);
	MYXFS_CHECK_STRUCT_SIZE(struct myxfs_da_blkinfo,		12);
	MYXFS_CHECK_STRUCT_SIZE(struct myxfs_da_intnode,		16);
	MYXFS_CHECK_STRUCT_SIZE(struct myxfs_da_node_entry,		8);
	MYXFS_CHECK_STRUCT_SIZE(struct myxfs_da_node_hdr,		16);
	MYXFS_CHECK_STRUCT_SIZE(struct myxfs_dir2_data_free,		4);
	MYXFS_CHECK_STRUCT_SIZE(struct myxfs_dir2_data_hdr,		16);
	MYXFS_CHECK_OFFSET(struct myxfs_dir2_data_unused, freetag,	0);
	MYXFS_CHECK_OFFSET(struct myxfs_dir2_data_unused, length,	2);
	MYXFS_CHECK_STRUCT_SIZE(struct myxfs_dir2_free_hdr,		16);
	MYXFS_CHECK_STRUCT_SIZE(struct myxfs_dir2_free,		16);
	MYXFS_CHECK_STRUCT_SIZE(struct myxfs_dir2_leaf_entry,	8);
	MYXFS_CHECK_STRUCT_SIZE(struct myxfs_dir2_leaf_hdr,		16);
	MYXFS_CHECK_STRUCT_SIZE(struct myxfs_dir2_leaf,		16);
	MYXFS_CHECK_STRUCT_SIZE(struct myxfs_dir2_leaf_tail,	4);
	MYXFS_CHECK_STRUCT_SIZE(struct myxfs_dir2_sf_entry,		3);
	MYXFS_CHECK_OFFSET(struct myxfs_dir2_sf_entry, namelen,	0);
	MYXFS_CHECK_OFFSET(struct myxfs_dir2_sf_entry, offset,	1);
	MYXFS_CHECK_OFFSET(struct myxfs_dir2_sf_entry, name,	3);
	MYXFS_CHECK_STRUCT_SIZE(struct myxfs_dir2_sf_hdr,		10);
	MYXFS_CHECK_STRUCT_SIZE(struct myxfs_parent_rec,		12);

	/* ondisk dir/attr structures from myxfs/122 */
	MYXFS_CHECK_STRUCT_SIZE(struct myxfs_attr_sf_entry,		3);
	MYXFS_CHECK_STRUCT_SIZE(struct myxfs_dir2_data_free,	4);
	MYXFS_CHECK_STRUCT_SIZE(struct myxfs_dir2_data_hdr,		16);
	MYXFS_CHECK_STRUCT_SIZE(struct myxfs_dir2_data_unused,	6);
	MYXFS_CHECK_STRUCT_SIZE(struct myxfs_dir2_free,		16);
	MYXFS_CHECK_STRUCT_SIZE(struct myxfs_dir2_free_hdr,		16);
	MYXFS_CHECK_STRUCT_SIZE(struct myxfs_dir2_leaf,		16);
	MYXFS_CHECK_STRUCT_SIZE(struct myxfs_dir2_leaf_entry,	8);
	MYXFS_CHECK_STRUCT_SIZE(struct myxfs_dir2_leaf_hdr,		16);
	MYXFS_CHECK_STRUCT_SIZE(struct myxfs_dir2_leaf_tail,	4);
	MYXFS_CHECK_STRUCT_SIZE(struct myxfs_dir2_sf_entry,		3);
	MYXFS_CHECK_STRUCT_SIZE(struct myxfs_dir2_sf_hdr,		10);

	/* log structures */
	MYXFS_CHECK_STRUCT_SIZE(struct myxfs_buf_log_format,	88);
	MYXFS_CHECK_STRUCT_SIZE(struct myxfs_dq_logformat,		24);
	MYXFS_CHECK_STRUCT_SIZE(struct myxfs_efd_log_format_32,	16);
	MYXFS_CHECK_STRUCT_SIZE(struct myxfs_efd_log_format_64,	16);
	MYXFS_CHECK_STRUCT_SIZE(struct myxfs_efi_log_format_32,	16);
	MYXFS_CHECK_STRUCT_SIZE(struct myxfs_efi_log_format_64,	16);
	MYXFS_CHECK_STRUCT_SIZE(struct myxfs_extent_32,		12);
	MYXFS_CHECK_STRUCT_SIZE(struct myxfs_extent_64,		16);
	MYXFS_CHECK_STRUCT_SIZE(struct myxfs_log_dinode,		176);
	MYXFS_CHECK_STRUCT_SIZE(struct myxfs_icreate_log,		28);
	MYXFS_CHECK_STRUCT_SIZE(myxfs_log_timestamp_t,		8);
	MYXFS_CHECK_STRUCT_SIZE(struct myxfs_log_legacy_timestamp,	8);
	MYXFS_CHECK_STRUCT_SIZE(struct myxfs_inode_log_format_32,	52);
	MYXFS_CHECK_STRUCT_SIZE(struct myxfs_inode_log_format,	56);
	MYXFS_CHECK_STRUCT_SIZE(struct myxfs_qoff_logformat,	20);
	MYXFS_CHECK_STRUCT_SIZE(struct myxfs_trans_header,		16);
	MYXFS_CHECK_STRUCT_SIZE(struct myxfs_attri_log_format,	40);
	MYXFS_CHECK_STRUCT_SIZE(struct myxfs_attrd_log_format,	16);
	MYXFS_CHECK_STRUCT_SIZE(struct myxfs_bui_log_format,	16);
	MYXFS_CHECK_STRUCT_SIZE(struct myxfs_bud_log_format,	16);
	MYXFS_CHECK_STRUCT_SIZE(struct myxfs_cui_log_format,	16);
	MYXFS_CHECK_STRUCT_SIZE(struct myxfs_cud_log_format,	16);
	MYXFS_CHECK_STRUCT_SIZE(struct myxfs_rui_log_format,	16);
	MYXFS_CHECK_STRUCT_SIZE(struct myxfs_rud_log_format,	16);
	MYXFS_CHECK_STRUCT_SIZE(struct myxfs_map_extent,		32);
	MYXFS_CHECK_STRUCT_SIZE(struct myxfs_phys_extent,		16);

	MYXFS_CHECK_OFFSET(struct myxfs_bui_log_format, bui_extents,	16);
	MYXFS_CHECK_OFFSET(struct myxfs_cui_log_format, cui_extents,	16);
	MYXFS_CHECK_OFFSET(struct myxfs_rui_log_format, rui_extents,	16);
	MYXFS_CHECK_OFFSET(struct myxfs_efi_log_format, efi_extents,	16);
	MYXFS_CHECK_OFFSET(struct myxfs_efi_log_format_32, efi_extents,	16);
	MYXFS_CHECK_OFFSET(struct myxfs_efi_log_format_64, efi_extents,	16);

	/* ondisk log structures from myxfs/122 */
	MYXFS_CHECK_STRUCT_SIZE(struct myxfs_unmount_log_format,		8);
	MYXFS_CHECK_STRUCT_SIZE(struct myxfs_xmd_log_format,		16);
	MYXFS_CHECK_STRUCT_SIZE(struct myxfs_xmi_log_format,		88);

	/* parent pointer ioctls */
	MYXFS_CHECK_STRUCT_SIZE(struct myxfs_getparents_rec,	32);
	MYXFS_CHECK_STRUCT_SIZE(struct myxfs_getparents,		40);
	MYXFS_CHECK_STRUCT_SIZE(struct myxfs_getparents_by_handle,	64);

	/*
	 * The v5 superblock format extended several v4 header structures with
	 * additional data. While new fields are only accessible on v5
	 * superblocks, it's important that the v5 structures place original v4
	 * fields/headers in the correct location on-disk. For example, we must
	 * be able to find magic values at the same location in certain blocks
	 * regardless of superblock version.
	 *
	 * The following checks ensure that various v5 data structures place the
	 * subset of v4 metadata associated with the same type of block at the
	 * start of the on-disk block. If there is no data structure definition
	 * for certain types of v4 blocks, traverse down to the first field of
	 * common metadata (e.g., magic value) and make sure it is at offset
	 * zero.
	 */
	MYXFS_CHECK_OFFSET(struct myxfs_dir3_leaf, hdr.info.hdr,	0);
	MYXFS_CHECK_OFFSET(struct myxfs_da3_intnode, hdr.info.hdr,	0);
	MYXFS_CHECK_OFFSET(struct myxfs_dir3_data_hdr, hdr.magic,	0);
	MYXFS_CHECK_OFFSET(struct myxfs_dir3_free, hdr.hdr.magic,	0);
	MYXFS_CHECK_OFFSET(struct myxfs_attr3_leafblock, hdr.info.hdr, 0);

	MYXFS_CHECK_STRUCT_SIZE(struct myxfs_bulkstat,		192);
	MYXFS_CHECK_STRUCT_SIZE(struct myxfs_inumbers,		24);
	MYXFS_CHECK_STRUCT_SIZE(struct myxfs_bulkstat_req,		64);
	MYXFS_CHECK_STRUCT_SIZE(struct myxfs_inumbers_req,		64);

	/*
	 * Make sure the incore inode timestamp range corresponds to hand
	 * converted values based on the ondisk format specification.
	 */
	MYXFS_CHECK_VALUE(MYXFS_BIGTIME_TIME_MIN - MYXFS_BIGTIME_EPOCH_OFFSET,
			MYXFS_LEGACY_TIME_MIN);
	MYXFS_CHECK_VALUE(MYXFS_BIGTIME_TIME_MAX - MYXFS_BIGTIME_EPOCH_OFFSET,
			16299260424LL);

	/* Do the same with the incore quota expiration range. */
	MYXFS_CHECK_VALUE(MYXFS_DQ_BIGTIME_EXPIRY_MIN << MYXFS_DQ_BIGTIME_SHIFT, 4);
	MYXFS_CHECK_VALUE(MYXFS_DQ_BIGTIME_EXPIRY_MAX << MYXFS_DQ_BIGTIME_SHIFT,
			16299260424LL);

	/* superblock field checks we got from myxfs/122 */
	MYXFS_CHECK_STRUCT_SIZE(struct myxfs_dsb,		288);
	MYXFS_CHECK_STRUCT_SIZE(struct myxfs_sb,		288);
	MYXFS_CHECK_SB_OFFSET(sb_magicnum,		0);
	MYXFS_CHECK_SB_OFFSET(sb_blocksize,		4);
	MYXFS_CHECK_SB_OFFSET(sb_dblocks,			8);
	MYXFS_CHECK_SB_OFFSET(sb_rblocks,			16);
	MYXFS_CHECK_SB_OFFSET(sb_rextents,		24);
	MYXFS_CHECK_SB_OFFSET(sb_uuid,			32);
	MYXFS_CHECK_SB_OFFSET(sb_logstart,		48);
	MYXFS_CHECK_SB_OFFSET(sb_rootino,			56);
	MYXFS_CHECK_SB_OFFSET(sb_rbmino,			64);
	MYXFS_CHECK_SB_OFFSET(sb_rsumino,			72);
	MYXFS_CHECK_SB_OFFSET(sb_rextsize,		80);
	MYXFS_CHECK_SB_OFFSET(sb_agblocks,		84);
	MYXFS_CHECK_SB_OFFSET(sb_agcount,			88);
	MYXFS_CHECK_SB_OFFSET(sb_rbmblocks,		92);
	MYXFS_CHECK_SB_OFFSET(sb_logblocks,		96);
	MYXFS_CHECK_SB_OFFSET(sb_versionnum,		100);
	MYXFS_CHECK_SB_OFFSET(sb_sectsize,		102);
	MYXFS_CHECK_SB_OFFSET(sb_inodesize,		104);
	MYXFS_CHECK_SB_OFFSET(sb_inopblock,		106);
	MYXFS_CHECK_SB_OFFSET(sb_blocklog,		120);
	MYXFS_CHECK_SB_OFFSET(sb_fname[12],		120);
	MYXFS_CHECK_SB_OFFSET(sb_sectlog,			121);
	MYXFS_CHECK_SB_OFFSET(sb_inodelog,		122);
	MYXFS_CHECK_SB_OFFSET(sb_inopblog,		123);
	MYXFS_CHECK_SB_OFFSET(sb_agblklog,		124);
	MYXFS_CHECK_SB_OFFSET(sb_rextslog,		125);
	MYXFS_CHECK_SB_OFFSET(sb_inprogress,		126);
	MYXFS_CHECK_SB_OFFSET(sb_imax_pct,		127);
	MYXFS_CHECK_SB_OFFSET(sb_icount,			128);
	MYXFS_CHECK_SB_OFFSET(sb_ifree,			136);
	MYXFS_CHECK_SB_OFFSET(sb_fdblocks,		144);
	MYXFS_CHECK_SB_OFFSET(sb_frextents,		152);
	MYXFS_CHECK_SB_OFFSET(sb_uquotino,		160);
	MYXFS_CHECK_SB_OFFSET(sb_gquotino,		168);
	MYXFS_CHECK_SB_OFFSET(sb_qflags,			176);
	MYXFS_CHECK_SB_OFFSET(sb_flags,			178);
	MYXFS_CHECK_SB_OFFSET(sb_shared_vn,		179);
	MYXFS_CHECK_SB_OFFSET(sb_inoalignmt,		180);
	MYXFS_CHECK_SB_OFFSET(sb_unit,			184);
	MYXFS_CHECK_SB_OFFSET(sb_width,			188);
	MYXFS_CHECK_SB_OFFSET(sb_dirblklog,		192);
	MYXFS_CHECK_SB_OFFSET(sb_logsectlog,		193);
	MYXFS_CHECK_SB_OFFSET(sb_logsectsize,		194);
	MYXFS_CHECK_SB_OFFSET(sb_logsunit,		196);
	MYXFS_CHECK_SB_OFFSET(sb_features2,		200);
	MYXFS_CHECK_SB_OFFSET(sb_bad_features2,		204);
	MYXFS_CHECK_SB_OFFSET(sb_features_compat,		208);
	MYXFS_CHECK_SB_OFFSET(sb_features_ro_compat,	212);
	MYXFS_CHECK_SB_OFFSET(sb_features_incompat,	216);
	MYXFS_CHECK_SB_OFFSET(sb_features_log_incompat,	220);
	MYXFS_CHECK_SB_OFFSET(sb_crc,			224);
	MYXFS_CHECK_SB_OFFSET(sb_spino_align,		228);
	MYXFS_CHECK_SB_OFFSET(sb_pquotino,		232);
	MYXFS_CHECK_SB_OFFSET(sb_lsn,			240);
	MYXFS_CHECK_SB_OFFSET(sb_meta_uuid,		248);
	MYXFS_CHECK_SB_OFFSET(sb_metadirino,		264);
	MYXFS_CHECK_SB_OFFSET(sb_rgcount,			272);
	MYXFS_CHECK_SB_OFFSET(sb_rgextents,		276);
	MYXFS_CHECK_SB_OFFSET(sb_rgblklog,		280);
	MYXFS_CHECK_SB_OFFSET(sb_pad,			281);
}

#endif /* __MYXFS_ONDISK_H */
