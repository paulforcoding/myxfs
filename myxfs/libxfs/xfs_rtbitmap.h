// SPDX-License-Identifier: GPL-2.0
/*
 * Copyright (c) 2000-2003,2005 Silicon Graphics, Inc.
 * All Rights Reserved.
 */
#ifndef __MYXFS_RTBITMAP_H__
#define	__MYXFS_RTBITMAP_H__

#include "xfs_rtgroup.h"

struct myxfs_rtalloc_args {
	struct myxfs_rtgroup	*rtg;
	struct myxfs_mount	*mp;
	struct myxfs_trans	*tp;

	struct myxfs_buf		*rbmbp;	/* bitmap block buffer */
	struct myxfs_buf		*sumbp;	/* summary block buffer */

	myxfs_fileoff_t		rbmoff;	/* bitmap block number */
	myxfs_fileoff_t		sumoff;	/* summary block number */
};

static inline myxfs_rtblock_t
myxfs_rtx_to_rtb(
	struct myxfs_rtgroup	*rtg,
	myxfs_rtxnum_t		rtx)
{
	struct myxfs_mount	*mp = rtg_mount(rtg);
	myxfs_rtblock_t		start = myxfs_group_start_fsb(rtg_group(rtg));

	if (mp->m_rtxblklog >= 0)
		return start + (rtx << mp->m_rtxblklog);
	return start + (rtx * mp->m_sb.sb_rextsize);
}

/* Convert an rgbno into an rt extent number. */
static inline myxfs_rtxnum_t
myxfs_rgbno_to_rtx(
	struct myxfs_mount	*mp,
	myxfs_rgblock_t		rgbno)
{
	if (likely(mp->m_rtxblklog >= 0))
		return rgbno >> mp->m_rtxblklog;
	return rgbno / mp->m_sb.sb_rextsize;
}

static inline uint64_t
myxfs_rtbxlen_to_blen(
	struct myxfs_mount	*mp,
	myxfs_rtbxlen_t		rtbxlen)
{
	if (mp->m_rtxblklog >= 0)
		return rtbxlen << mp->m_rtxblklog;

	return rtbxlen * mp->m_sb.sb_rextsize;
}

static inline myxfs_extlen_t
myxfs_rtxlen_to_extlen(
	struct myxfs_mount	*mp,
	myxfs_rtxlen_t		rtxlen)
{
	if (mp->m_rtxblklog >= 0)
		return rtxlen << mp->m_rtxblklog;

	return rtxlen * mp->m_sb.sb_rextsize;
}

/* Compute the misalignment between an extent length and a realtime extent .*/
static inline unsigned int
myxfs_extlen_to_rtxmod(
	struct myxfs_mount	*mp,
	myxfs_extlen_t		len)
{
	if (mp->m_rtxblklog >= 0)
		return len & mp->m_rtxblkmask;

	return len % mp->m_sb.sb_rextsize;
}

static inline myxfs_rtxlen_t
myxfs_extlen_to_rtxlen(
	struct myxfs_mount	*mp,
	myxfs_extlen_t		len)
{
	if (mp->m_rtxblklog >= 0)
		return len >> mp->m_rtxblklog;

	return len / mp->m_sb.sb_rextsize;
}

/* Convert an rt block count into an rt extent count. */
static inline myxfs_rtbxlen_t
myxfs_blen_to_rtbxlen(
	struct myxfs_mount	*mp,
	uint64_t		blen)
{
	if (likely(mp->m_rtxblklog >= 0))
		return blen >> mp->m_rtxblklog;

	return div_u64(blen, mp->m_sb.sb_rextsize);
}

/* Return the offset of a file block length within an rt extent. */
static inline myxfs_extlen_t
myxfs_blen_to_rtxoff(
	struct myxfs_mount	*mp,
	myxfs_filblks_t		blen)
{
	if (likely(mp->m_rtxblklog >= 0))
		return blen & mp->m_rtxblkmask;

	return do_div(blen, mp->m_sb.sb_rextsize);
}

/* Round this block count up to the nearest rt extent size. */
static inline myxfs_filblks_t
myxfs_blen_roundup_rtx(
	struct myxfs_mount	*mp,
	myxfs_filblks_t		blen)
{
	return roundup_64(blen, mp->m_sb.sb_rextsize);
}

/* Convert an rt block number into an rt extent number. */
static inline myxfs_rtxnum_t
myxfs_rtb_to_rtx(
	struct myxfs_mount	*mp,
	myxfs_rtblock_t		rtbno)
{
	/* open-coded 64-bit masking operation */
	rtbno &= mp->m_groups[XG_TYPE_RTG].blkmask;
	if (likely(mp->m_rtxblklog >= 0))
		return rtbno >> mp->m_rtxblklog;
	return div_u64(rtbno, mp->m_sb.sb_rextsize);
}

/* Return the offset of an rt block number within an rt extent. */
static inline myxfs_extlen_t
myxfs_rtb_to_rtxoff(
	struct myxfs_mount	*mp,
	myxfs_rtblock_t		rtbno)
{
	/* open-coded 64-bit masking operation */
	rtbno &= mp->m_groups[XG_TYPE_RTG].blkmask;
	if (likely(mp->m_rtxblklog >= 0))
		return rtbno & mp->m_rtxblkmask;
	return do_div(rtbno, mp->m_sb.sb_rextsize);
}

/* Round this file block offset up to the nearest rt extent size. */
static inline myxfs_rtblock_t
myxfs_fileoff_roundup_rtx(
	struct myxfs_mount	*mp,
	myxfs_fileoff_t		off)
{
	return roundup_64(off, mp->m_sb.sb_rextsize);
}

/* Round this file block offset down to the nearest rt extent size. */
static inline myxfs_rtblock_t
myxfs_fileoff_rounddown_rtx(
	struct myxfs_mount	*mp,
	myxfs_fileoff_t		off)
{
	return rounddown_64(off, mp->m_sb.sb_rextsize);
}

/* Convert an rt extent number to a file block offset in the rt bitmap file. */
static inline myxfs_fileoff_t
myxfs_rtx_to_rbmblock(
	struct myxfs_mount	*mp,
	myxfs_rtxnum_t		rtx)
{
	if (myxfs_has_rtgroups(mp))
		return div_u64(rtx, mp->m_rtx_per_rbmblock);

	return rtx >> mp->m_blkbit_log;
}

/* Convert an rt extent number to a word offset within an rt bitmap block. */
static inline unsigned int
myxfs_rtx_to_rbmword(
	struct myxfs_mount	*mp,
	myxfs_rtxnum_t		rtx)
{
	if (myxfs_has_rtgroups(mp)) {
		unsigned int	mod;

		div_u64_rem(rtx >> MYXFS_NBWORDLOG, mp->m_blockwsize, &mod);
		return mod;
	}

	return (rtx >> MYXFS_NBWORDLOG) & (mp->m_blockwsize - 1);
}

/* Convert a file block offset in the rt bitmap file to an rt extent number. */
static inline myxfs_rtxnum_t
myxfs_rbmblock_to_rtx(
	struct myxfs_mount	*mp,
	myxfs_fileoff_t		rbmoff)
{
	if (myxfs_has_rtgroups(mp))
		return rbmoff * mp->m_rtx_per_rbmblock;

	return rbmoff << mp->m_blkbit_log;
}

/* Return a pointer to a bitmap word within a rt bitmap block. */
static inline union myxfs_rtword_raw *
myxfs_rbmblock_wordptr(
	struct myxfs_rtalloc_args	*args,
	unsigned int		index)
{
	struct myxfs_mount	*mp = args->mp;
	union myxfs_rtword_raw	*words;
	struct myxfs_rtbuf_blkinfo *hdr = args->rbmbp->b_addr;

	if (myxfs_has_rtgroups(mp))
		words = (union myxfs_rtword_raw *)(hdr + 1);
	else
		words = args->rbmbp->b_addr;

	return words + index;
}

/* Convert an ondisk bitmap word to its incore representation. */
static inline myxfs_rtword_t
myxfs_rtbitmap_getword(
	struct myxfs_rtalloc_args	*args,
	unsigned int		index)
{
	union myxfs_rtword_raw	*word = myxfs_rbmblock_wordptr(args, index);

	if (myxfs_has_rtgroups(args->mp))
		return be32_to_cpu(word->rtg);
	return word->old;
}

/* Set an ondisk bitmap word from an incore representation. */
static inline void
myxfs_rtbitmap_setword(
	struct myxfs_rtalloc_args	*args,
	unsigned int		index,
	myxfs_rtword_t		value)
{
	union myxfs_rtword_raw	*word = myxfs_rbmblock_wordptr(args, index);

	if (myxfs_has_rtgroups(args->mp))
		word->rtg = cpu_to_be32(value);
	else
		word->old = value;
}

/*
 * Convert a rt extent length and rt bitmap block number to a myxfs_suminfo_t
 * offset within the rt summary file.
 */
static inline myxfs_rtsumoff_t
myxfs_rtsumoffs(
	struct myxfs_mount	*mp,
	int			log2_len,
	myxfs_fileoff_t		rbmoff)
{
	return log2_len * mp->m_sb.sb_rbmblocks + rbmoff;
}

/*
 * Convert an myxfs_suminfo_t offset to a file block offset within the rt summary
 * file.
 */
static inline myxfs_fileoff_t
myxfs_rtsumoffs_to_block(
	struct myxfs_mount	*mp,
	myxfs_rtsumoff_t		rsumoff)
{
	if (myxfs_has_rtgroups(mp))
		return rsumoff / mp->m_blockwsize;

	return MYXFS_B_TO_FSBT(mp, rsumoff * sizeof(myxfs_suminfo_t));
}

/*
 * Convert an myxfs_suminfo_t offset to an info word offset within an rt summary
 * block.
 */
static inline unsigned int
myxfs_rtsumoffs_to_infoword(
	struct myxfs_mount	*mp,
	myxfs_rtsumoff_t		rsumoff)
{
	unsigned int		mask = mp->m_blockmask >> MYXFS_SUMINFOLOG;

	if (myxfs_has_rtgroups(mp))
		return rsumoff % mp->m_blockwsize;

	return rsumoff & mask;
}

/* Return a pointer to a summary info word within a rt summary block. */
static inline union myxfs_suminfo_raw *
myxfs_rsumblock_infoptr(
	struct myxfs_rtalloc_args	*args,
	unsigned int		index)
{
	union myxfs_suminfo_raw	*info;
	struct myxfs_rtbuf_blkinfo *hdr = args->sumbp->b_addr;

	if (myxfs_has_rtgroups(args->mp))
		info = (union myxfs_suminfo_raw *)(hdr + 1);
	else
		info = args->sumbp->b_addr;

	return info + index;
}

/* Get the current value of a summary counter. */
static inline myxfs_suminfo_t
myxfs_suminfo_get(
	struct myxfs_rtalloc_args	*args,
	unsigned int		index)
{
	union myxfs_suminfo_raw	*info = myxfs_rsumblock_infoptr(args, index);

	if (myxfs_has_rtgroups(args->mp))
		return be32_to_cpu(info->rtg);
	return info->old;
}

/* Add to the current value of a summary counter and return the new value. */
static inline myxfs_suminfo_t
myxfs_suminfo_add(
	struct myxfs_rtalloc_args	*args,
	unsigned int		index,
	int			delta)
{
	union myxfs_suminfo_raw	*info = myxfs_rsumblock_infoptr(args, index);

	if (myxfs_has_rtgroups(args->mp)) {
		be32_add_cpu(&info->rtg, delta);
		return be32_to_cpu(info->rtg);
	}

	info->old += delta;
	return info->old;
}

static inline const struct myxfs_buf_ops *
myxfs_rtblock_ops(
	struct myxfs_mount	*mp,
	enum myxfs_rtg_inodes	type)
{
	if (myxfs_has_rtgroups(mp)) {
		if (type == MYXFS_RTGI_SUMMARY)
			return &myxfs_rtsummary_buf_ops;
		return &myxfs_rtbitmap_buf_ops;
	}
	return &myxfs_rtbuf_ops;
}

/*
 * Functions for walking free space rtextents in the realtime bitmap.
 */
struct myxfs_rtalloc_rec {
	myxfs_rtxnum_t		ar_startext;
	myxfs_rtbxlen_t		ar_extcount;
};

typedef int (*myxfs_rtalloc_query_range_fn)(
	struct myxfs_rtgroup		*rtg,
	struct myxfs_trans		*tp,
	const struct myxfs_rtalloc_rec	*rec,
	void				*priv);

#ifdef CONFIG_XFS_RT
void myxfs_rtbuf_cache_relse(struct myxfs_rtalloc_args *args);
int myxfs_rtbitmap_read_buf(struct myxfs_rtalloc_args *args, myxfs_fileoff_t block);
int myxfs_rtsummary_read_buf(struct myxfs_rtalloc_args *args, myxfs_fileoff_t block);
int myxfs_rtcheck_range(struct myxfs_rtalloc_args *args, myxfs_rtxnum_t start,
		myxfs_rtxlen_t len, int val, myxfs_rtxnum_t *new, int *stat);
int myxfs_rtfind_back(struct myxfs_rtalloc_args *args, myxfs_rtxnum_t start,
		myxfs_rtxnum_t *rtblock);
int myxfs_rtfind_forw(struct myxfs_rtalloc_args *args, myxfs_rtxnum_t start,
		myxfs_rtxnum_t limit, myxfs_rtxnum_t *rtblock);
int myxfs_rtmodify_range(struct myxfs_rtalloc_args *args, myxfs_rtxnum_t start,
		myxfs_rtxlen_t len, int val);
int myxfs_rtget_summary(struct myxfs_rtalloc_args *args, int log,
		myxfs_fileoff_t bbno, myxfs_suminfo_t *sum);
int myxfs_rtmodify_summary(struct myxfs_rtalloc_args *args, int log,
		myxfs_fileoff_t bbno, int delta);
int myxfs_rtfree_range(struct myxfs_rtalloc_args *args, myxfs_rtxnum_t start,
		myxfs_rtxlen_t len);
int myxfs_rtalloc_query_range(struct myxfs_rtgroup *rtg, struct myxfs_trans *tp,
		myxfs_rtxnum_t start, myxfs_rtxnum_t end,
		myxfs_rtalloc_query_range_fn fn, void *priv);
int myxfs_rtalloc_query_all(struct myxfs_rtgroup *rtg, struct myxfs_trans *tp,
		myxfs_rtalloc_query_range_fn fn, void *priv);
int myxfs_rtalloc_extent_is_free(struct myxfs_rtgroup *rtg, struct myxfs_trans *tp,
		myxfs_rtxnum_t start, myxfs_rtxlen_t len, bool *is_free);
int myxfs_rtfree_extent(struct myxfs_trans *tp, struct myxfs_rtgroup *rtg,
		myxfs_rtxnum_t start, myxfs_rtxlen_t len);
/* Same as above, but in units of rt blocks. */
int myxfs_rtfree_blocks(struct myxfs_trans *tp, struct myxfs_rtgroup *rtg,
		myxfs_fsblock_t rtbno, myxfs_filblks_t rtlen);

myxfs_rtxnum_t myxfs_rtbitmap_rtx_per_rbmblock(struct myxfs_mount *mp);
myxfs_filblks_t myxfs_rtbitmap_blockcount(struct myxfs_mount *mp);
myxfs_filblks_t myxfs_rtbitmap_blockcount_len(struct myxfs_mount *mp,
		myxfs_rtbxlen_t rtextents);
myxfs_filblks_t myxfs_rtsummary_blockcount(struct myxfs_mount *mp,
		unsigned int *rsumlevels);

int myxfs_rtfile_initialize_blocks(struct myxfs_rtgroup *rtg,
		enum myxfs_rtg_inodes type, myxfs_fileoff_t offset_fsb,
		myxfs_fileoff_t end_fsb, void *data);
int myxfs_rtbitmap_create(struct myxfs_rtgroup *rtg, struct myxfs_inode *ip,
		struct myxfs_trans *tp, bool init);
int myxfs_rtsummary_create(struct myxfs_rtgroup *rtg, struct myxfs_inode *ip,
		struct myxfs_trans *tp, bool init);

#else /* CONFIG_XFS_RT */
# define myxfs_rtfree_extent(t,b,l)			(-ENOSYS)

static inline int myxfs_rtfree_blocks(struct myxfs_trans *tp,
		struct myxfs_rtgroup *rtg, myxfs_fsblock_t rtbno,
		myxfs_filblks_t rtlen)
{
	return -ENOSYS;
}
# define myxfs_rtalloc_query_range(m,t,l,h,f,p)		(-ENOSYS)
# define myxfs_rtalloc_query_all(m,t,f,p)			(-ENOSYS)
# define myxfs_rtbitmap_read_buf(a,b)			(-ENOSYS)
# define myxfs_rtsummary_read_buf(a,b)			(-ENOSYS)
# define myxfs_rtbuf_cache_relse(a)			(0)
# define myxfs_rtalloc_extent_is_free(m,t,s,l,i)		(-ENOSYS)
static inline myxfs_filblks_t
myxfs_rtbitmap_blockcount_len(struct myxfs_mount *mp, myxfs_rtbxlen_t rtextents)
{
	/* shut up gcc */
	return 0;
}
#endif /* CONFIG_XFS_RT */

#endif /* __MYXFS_RTBITMAP_H__ */
