// SPDX-License-Identifier: GPL-2.0
/*
 * Copyright (c) 2000-2005 Silicon Graphics, Inc.
 * All Rights Reserved.
 */
#include "xfs.h"
#include "xfs_fs.h"
#include "xfs_shared.h"
#include "xfs_format.h"
#include "xfs_log_format.h"
#include "xfs_trans_resv.h"
#include "xfs_bit.h"
#include "xfs_mount.h"
#include "xfs_inode.h"
#include "xfs_bmap.h"
#include "xfs_bmap_btree.h"
#include "xfs_trans_space.h"
#include "xfs_trans.h"
#include "xfs_rtalloc.h"
#include "xfs_error.h"
#include "xfs_rtbitmap.h"
#include "xfs_health.h"
#include "xfs_sb.h"
#include "xfs_errortag.h"
#include "xfs_log.h"
#include "xfs_buf_item.h"
#include "xfs_extent_busy.h"

/*
 * Realtime allocator bitmap functions shared with userspace.
 */

static myxfs_failaddr_t
myxfs_rtbuf_verify(
	struct myxfs_buf			*bp)
{
	struct myxfs_mount		*mp = bp->b_mount;
	struct myxfs_rtbuf_blkinfo	*hdr = bp->b_addr;

	if (!myxfs_verify_magic(bp, hdr->rt_magic))
		return __this_address;
	if (!myxfs_has_rtgroups(mp))
		return __this_address;
	if (!myxfs_has_crc(mp))
		return __this_address;
	if (!uuid_equal(&hdr->rt_uuid, &mp->m_sb.sb_meta_uuid))
		return __this_address;
	if (hdr->rt_blkno != cpu_to_be64(myxfs_buf_daddr(bp)))
		return __this_address;
	return NULL;
}

static void
myxfs_rtbuf_verify_read(
	struct myxfs_buf			*bp)
{
	struct myxfs_mount		*mp = bp->b_mount;
	struct myxfs_rtbuf_blkinfo	*hdr = bp->b_addr;
	myxfs_failaddr_t			fa;

	if (!myxfs_has_rtgroups(mp))
		return;

	if (!myxfs_log_check_lsn(mp, be64_to_cpu(hdr->rt_lsn))) {
		fa = __this_address;
		goto fail;
	}

	if (!myxfs_buf_verify_cksum(bp, MYXFS_RTBUF_CRC_OFF)) {
		fa = __this_address;
		goto fail;
	}

	fa = myxfs_rtbuf_verify(bp);
	if (fa)
		goto fail;

	return;
fail:
	myxfs_verifier_error(bp, -EFSCORRUPTED, fa);
}

static void
myxfs_rtbuf_verify_write(
	struct myxfs_buf	*bp)
{
	struct myxfs_mount		*mp = bp->b_mount;
	struct myxfs_rtbuf_blkinfo	*hdr = bp->b_addr;
	struct myxfs_buf_log_item		*bip = bp->b_log_item;
	myxfs_failaddr_t			fa;

	if (!myxfs_has_rtgroups(mp))
		return;

	fa = myxfs_rtbuf_verify(bp);
	if (fa) {
		myxfs_verifier_error(bp, -EFSCORRUPTED, fa);
		return;
	}

	if (bip)
		hdr->rt_lsn = cpu_to_be64(bip->bli_item.li_lsn);
	myxfs_buf_update_cksum(bp, MYXFS_RTBUF_CRC_OFF);
}

const struct myxfs_buf_ops myxfs_rtbuf_ops = {
	.name = "rtbuf",
	.verify_read = myxfs_rtbuf_verify_read,
	.verify_write = myxfs_rtbuf_verify_write,
};

const struct myxfs_buf_ops myxfs_rtbitmap_buf_ops = {
	.name		= "myxfs_rtbitmap",
	.magic		= { 0, cpu_to_be32(MYXFS_RTBITMAP_MAGIC) },
	.verify_read	= myxfs_rtbuf_verify_read,
	.verify_write	= myxfs_rtbuf_verify_write,
	.verify_struct	= myxfs_rtbuf_verify,
};

const struct myxfs_buf_ops myxfs_rtsummary_buf_ops = {
	.name		= "myxfs_rtsummary",
	.magic		= { 0, cpu_to_be32(MYXFS_RTSUMMARY_MAGIC) },
	.verify_read	= myxfs_rtbuf_verify_read,
	.verify_write	= myxfs_rtbuf_verify_write,
	.verify_struct	= myxfs_rtbuf_verify,
};

/* Release cached rt bitmap and summary buffers. */
void
myxfs_rtbuf_cache_relse(
	struct myxfs_rtalloc_args	*args)
{
	if (args->rbmbp) {
		myxfs_trans_brelse(args->tp, args->rbmbp);
		args->rbmbp = NULL;
		args->rbmoff = NULLFILEOFF;
	}
	if (args->sumbp) {
		myxfs_trans_brelse(args->tp, args->sumbp);
		args->sumbp = NULL;
		args->sumoff = NULLFILEOFF;
	}
}

/*
 * Get a buffer for the bitmap or summary file block specified.
 * The buffer is returned read and locked.
 */
static int
myxfs_rtbuf_get(
	struct myxfs_rtalloc_args	*args,
	myxfs_fileoff_t		block,	/* block number in bitmap or summary */
	enum myxfs_rtg_inodes	type)
{
	struct myxfs_inode	*ip = args->rtg->rtg_inodes[type];
	struct myxfs_mount	*mp = args->mp;
	struct myxfs_buf		**cbpp;	/* cached block buffer */
	myxfs_fileoff_t		*coffp;	/* cached block number */
	struct myxfs_buf		*bp;	/* block buffer, result */
	struct myxfs_bmbt_irec	map;
	enum myxfs_blft		buf_type;
	int			nmap = 1;
	int			error;

	switch (type) {
	case MYXFS_RTGI_SUMMARY:
		cbpp = &args->sumbp;
		coffp = &args->sumoff;
		buf_type = MYXFS_BLFT_RTSUMMARY_BUF;
		break;
	case MYXFS_RTGI_BITMAP:
		cbpp = &args->rbmbp;
		coffp = &args->rbmoff;
		buf_type = MYXFS_BLFT_RTBITMAP_BUF;
		break;
	default:
		return -EINVAL;
	}

	/*
	 * If we have a cached buffer, and the block number matches, use that.
	 */
	if (*cbpp && *coffp == block)
		return 0;

	/*
	 * Otherwise we have to have to get the buffer.  If there was an old
	 * one, get rid of it first.
	 */
	if (*cbpp) {
		myxfs_trans_brelse(args->tp, *cbpp);
		*cbpp = NULL;
	}

	error = myxfs_bmapi_read(ip, block, 1, &map, &nmap, 0);
	if (error)
		return error;

	if (MYXFS_IS_CORRUPT(mp, nmap == 0 || !myxfs_bmap_is_written_extent(&map))) {
		myxfs_rtginode_mark_sick(args->rtg, type);
		return -EFSCORRUPTED;
	}

	ASSERT(map.br_startblock != NULLFSBLOCK);
	error = myxfs_trans_read_buf(mp, args->tp, mp->m_ddev_targp,
				   MYXFS_FSB_TO_DADDR(mp, map.br_startblock),
				   mp->m_bsize, 0, &bp,
				   myxfs_rtblock_ops(mp, type));
	if (myxfs_metadata_is_sick(error))
		myxfs_rtginode_mark_sick(args->rtg, type);
	if (error)
		return error;

	if (myxfs_has_rtgroups(mp)) {
		struct myxfs_rtbuf_blkinfo	*hdr = bp->b_addr;

		if (hdr->rt_owner != cpu_to_be64(ip->i_ino)) {
			myxfs_buf_mark_corrupt(bp);
			myxfs_trans_brelse(args->tp, bp);
			myxfs_rtginode_mark_sick(args->rtg, type);
			return -EFSCORRUPTED;
		}
	}

	myxfs_trans_buf_set_type(args->tp, bp, buf_type);
	*cbpp = bp;
	*coffp = block;
	return 0;
}

int
myxfs_rtbitmap_read_buf(
	struct myxfs_rtalloc_args		*args,
	myxfs_fileoff_t			block)
{
	struct myxfs_mount		*mp = args->mp;

	if (MYXFS_IS_CORRUPT(mp, block >= mp->m_sb.sb_rbmblocks)) {
		myxfs_rtginode_mark_sick(args->rtg, MYXFS_RTGI_BITMAP);
		return -EFSCORRUPTED;
	}

	return myxfs_rtbuf_get(args, block, MYXFS_RTGI_BITMAP);
}

int
myxfs_rtsummary_read_buf(
	struct myxfs_rtalloc_args		*args,
	myxfs_fileoff_t			block)
{
	struct myxfs_mount		*mp = args->mp;

	if (MYXFS_IS_CORRUPT(mp, block >= mp->m_rsumblocks)) {
		myxfs_rtginode_mark_sick(args->rtg, MYXFS_RTGI_SUMMARY);
		return -EFSCORRUPTED;
	}
	return myxfs_rtbuf_get(args, block, MYXFS_RTGI_SUMMARY);
}

/*
 * Searching backward from start find the first block whose allocated/free state
 * is different from start's.
 */
int
myxfs_rtfind_back(
	struct myxfs_rtalloc_args	*args,
	myxfs_rtxnum_t		start,	/* starting rtext to look at */
	myxfs_rtxnum_t		*rtx)	/* out: start rtext found */
{
	struct myxfs_mount	*mp = args->mp;
	int			bit;	/* bit number in the word */
	myxfs_fileoff_t		block;	/* bitmap block number */
	int			error;	/* error value */
	myxfs_rtxnum_t		firstbit; /* first useful bit in the word */
	myxfs_rtxnum_t		i;	/* current bit number rel. to start */
	myxfs_rtxnum_t		len;	/* length of inspected area */
	myxfs_rtword_t		mask;	/* mask of relevant bits for value */
	myxfs_rtword_t		want;	/* mask for "good" values */
	myxfs_rtword_t		wdiff;	/* difference from wanted value */
	myxfs_rtword_t		incore;
	unsigned int		word;	/* word number in the buffer */

	/*
	 * Compute and read in starting bitmap block for starting block.
	 */
	block = myxfs_rtx_to_rbmblock(mp, start);
	error = myxfs_rtbitmap_read_buf(args, block);
	if (error)
		return error;

	/*
	 * Get the first word's index & point to it.
	 */
	word = myxfs_rtx_to_rbmword(mp, start);
	bit = (int)(start & (MYXFS_NBWORD - 1));
	len = start + 1;
	/*
	 * Compute match value, based on the bit at start: if 1 (free)
	 * then all-ones, else all-zeroes.
	 */
	incore = myxfs_rtbitmap_getword(args, word);
	want = (incore & ((myxfs_rtword_t)1 << bit)) ? -1 : 0;
	/*
	 * If the starting position is not word-aligned, deal with the
	 * partial word.
	 */
	if (bit < MYXFS_NBWORD - 1) {
		/*
		 * Calculate first (leftmost) bit number to look at,
		 * and mask for all the relevant bits in this word.
		 */
		firstbit = max_t(myxfs_srtblock_t, bit - len + 1, 0);
		mask = (((myxfs_rtword_t)1 << (bit - firstbit + 1)) - 1) <<
			firstbit;
		/*
		 * Calculate the difference between the value there
		 * and what we're looking for.
		 */
		if ((wdiff = (incore ^ want) & mask)) {
			/*
			 * Different.  Mark where we are and return.
			 */
			i = bit - myxfs_highbit32(wdiff);
			*rtx = start - i + 1;
			return 0;
		}
		i = bit - firstbit + 1;
		/*
		 * Go on to previous block if that's where the previous word is
		 * and we need the previous word.
		 */
		if (--word == -1 && i < len) {
			/*
			 * If done with this block, get the previous one.
			 */
			error = myxfs_rtbitmap_read_buf(args, --block);
			if (error)
				return error;

			word = mp->m_blockwsize - 1;
		}
	} else {
		/*
		 * Starting on a word boundary, no partial word.
		 */
		i = 0;
	}
	/*
	 * Loop over whole words in buffers.  When we use up one buffer
	 * we move on to the previous one.
	 */
	while (len - i >= MYXFS_NBWORD) {
		/*
		 * Compute difference between actual and desired value.
		 */
		incore = myxfs_rtbitmap_getword(args, word);
		if ((wdiff = incore ^ want)) {
			/*
			 * Different, mark where we are and return.
			 */
			i += MYXFS_NBWORD - 1 - myxfs_highbit32(wdiff);
			*rtx = start - i + 1;
			return 0;
		}
		i += MYXFS_NBWORD;
		/*
		 * Go on to previous block if that's where the previous word is
		 * and we need the previous word.
		 */
		if (--word == -1 && i < len) {
			/*
			 * If done with this block, get the previous one.
			 */
			error = myxfs_rtbitmap_read_buf(args, --block);
			if (error)
				return error;

			word = mp->m_blockwsize - 1;
		}
	}
	/*
	 * If not ending on a word boundary, deal with the last
	 * (partial) word.
	 */
	if (len - i) {
		/*
		 * Calculate first (leftmost) bit number to look at,
		 * and mask for all the relevant bits in this word.
		 */
		firstbit = MYXFS_NBWORD - (len - i);
		mask = (((myxfs_rtword_t)1 << (len - i)) - 1) << firstbit;
		/*
		 * Compute difference between actual and desired value.
		 */
		incore = myxfs_rtbitmap_getword(args, word);
		if ((wdiff = (incore ^ want) & mask)) {
			/*
			 * Different, mark where we are and return.
			 */
			i += MYXFS_NBWORD - 1 - myxfs_highbit32(wdiff);
			*rtx = start - i + 1;
			return 0;
		} else
			i = len;
	}
	/*
	 * No match, return that we scanned the whole area.
	 */
	*rtx = start - i + 1;
	return 0;
}

/*
 * Searching forward from start to limit, find the first block whose
 * allocated/free state is different from start's.
 */
int
myxfs_rtfind_forw(
	struct myxfs_rtalloc_args	*args,
	myxfs_rtxnum_t		start,	/* starting rtext to look at */
	myxfs_rtxnum_t		limit,	/* last rtext to look at */
	myxfs_rtxnum_t		*rtx)	/* out: start rtext found */
{
	struct myxfs_mount	*mp = args->mp;
	int			bit;	/* bit number in the word */
	myxfs_fileoff_t		block;	/* bitmap block number */
	int			error;
	myxfs_rtxnum_t		i;	/* current bit number rel. to start */
	myxfs_rtxnum_t		lastbit;/* last useful bit in the word */
	myxfs_rtxnum_t		len;	/* length of inspected area */
	myxfs_rtword_t		mask;	/* mask of relevant bits for value */
	myxfs_rtword_t		want;	/* mask for "good" values */
	myxfs_rtword_t		wdiff;	/* difference from wanted value */
	myxfs_rtword_t		incore;
	unsigned int		word;	/* word number in the buffer */

	ASSERT(start <= limit);

	/*
	 * Compute and read in starting bitmap block for starting block.
	 */
	block = myxfs_rtx_to_rbmblock(mp, start);
	error = myxfs_rtbitmap_read_buf(args, block);
	if (error)
		return error;

	/*
	 * Get the first word's index & point to it.
	 */
	word = myxfs_rtx_to_rbmword(mp, start);
	bit = (int)(start & (MYXFS_NBWORD - 1));
	len = limit - start + 1;
	/*
	 * Compute match value, based on the bit at start: if 1 (free)
	 * then all-ones, else all-zeroes.
	 */
	incore = myxfs_rtbitmap_getword(args, word);
	want = (incore & ((myxfs_rtword_t)1 << bit)) ? -1 : 0;
	/*
	 * If the starting position is not word-aligned, deal with the
	 * partial word.
	 */
	if (bit) {
		/*
		 * Calculate last (rightmost) bit number to look at,
		 * and mask for all the relevant bits in this word.
		 */
		lastbit = min(bit + len, MYXFS_NBWORD);
		mask = (((myxfs_rtword_t)1 << (lastbit - bit)) - 1) << bit;
		/*
		 * Calculate the difference between the value there
		 * and what we're looking for.
		 */
		if ((wdiff = (incore ^ want) & mask)) {
			/*
			 * Different.  Mark where we are and return.
			 */
			i = myxfs_lowbit32(wdiff) - bit;
			*rtx = start + i - 1;
			return 0;
		}
		i = lastbit - bit;
		/*
		 * Go on to next block if that's where the next word is
		 * and we need the next word.
		 */
		if (++word == mp->m_blockwsize && i < len) {
			/*
			 * If done with this block, get the previous one.
			 */
			error = myxfs_rtbitmap_read_buf(args, ++block);
			if (error)
				return error;

			word = 0;
		}
	} else {
		/*
		 * Starting on a word boundary, no partial word.
		 */
		i = 0;
	}
	/*
	 * Loop over whole words in buffers.  When we use up one buffer
	 * we move on to the next one.
	 */
	while (len - i >= MYXFS_NBWORD) {
		/*
		 * Compute difference between actual and desired value.
		 */
		incore = myxfs_rtbitmap_getword(args, word);
		if ((wdiff = incore ^ want)) {
			/*
			 * Different, mark where we are and return.
			 */
			i += myxfs_lowbit32(wdiff);
			*rtx = start + i - 1;
			return 0;
		}
		i += MYXFS_NBWORD;
		/*
		 * Go on to next block if that's where the next word is
		 * and we need the next word.
		 */
		if (++word == mp->m_blockwsize && i < len) {
			/*
			 * If done with this block, get the next one.
			 */
			error = myxfs_rtbitmap_read_buf(args, ++block);
			if (error)
				return error;

			word = 0;
		}
	}
	/*
	 * If not ending on a word boundary, deal with the last
	 * (partial) word.
	 */
	if ((lastbit = len - i)) {
		/*
		 * Calculate mask for all the relevant bits in this word.
		 */
		mask = ((myxfs_rtword_t)1 << lastbit) - 1;
		/*
		 * Compute difference between actual and desired value.
		 */
		incore = myxfs_rtbitmap_getword(args, word);
		if ((wdiff = (incore ^ want) & mask)) {
			/*
			 * Different, mark where we are and return.
			 */
			i += myxfs_lowbit32(wdiff);
			*rtx = start + i - 1;
			return 0;
		} else
			i = len;
	}
	/*
	 * No match, return that we scanned the whole area.
	 */
	*rtx = start + i - 1;
	return 0;
}

/* Log rtsummary counter at @infoword. */
static inline void
myxfs_trans_log_rtsummary(
	struct myxfs_rtalloc_args	*args,
	unsigned int		infoword)
{
	struct myxfs_buf		*bp = args->sumbp;
	size_t			first, last;

	first = (void *)myxfs_rsumblock_infoptr(args, infoword) - bp->b_addr;
	last = first + sizeof(myxfs_suminfo_t) - 1;

	myxfs_trans_log_buf(args->tp, bp, first, last);
}

/*
 * Modify the summary information for a given extent size, bitmap block
 * combination.
 */
int
myxfs_rtmodify_summary(
	struct myxfs_rtalloc_args	*args,
	int			log,	/* log2 of extent size */
	myxfs_fileoff_t		bbno,	/* bitmap block number */
	int			delta)	/* in/out: summary block number */
{
	struct myxfs_mount	*mp = args->mp;
	myxfs_rtsumoff_t		so = myxfs_rtsumoffs(mp, log, bbno);
	uint8_t			*rsum_cache = args->rtg->rtg_rsum_cache;
	unsigned int		infoword;
	myxfs_suminfo_t		val;
	int			error;

	error = myxfs_rtsummary_read_buf(args, myxfs_rtsumoffs_to_block(mp, so));
	if (error)
		return error;

	infoword = myxfs_rtsumoffs_to_infoword(mp, so);
	val = myxfs_suminfo_add(args, infoword, delta);

	if (rsum_cache) {
		if (val == 0 && log + 1 == rsum_cache[bbno])
			rsum_cache[bbno] = log;
		if (val != 0 && log >= rsum_cache[bbno])
			rsum_cache[bbno] = log + 1;
	}

	myxfs_trans_log_rtsummary(args, infoword);
	return 0;
}

/*
 * Read and return the summary information for a given extent size, bitmap block
 * combination.
 */
int
myxfs_rtget_summary(
	struct myxfs_rtalloc_args	*args,
	int			log,	/* log2 of extent size */
	myxfs_fileoff_t		bbno,	/* bitmap block number */
	myxfs_suminfo_t		*sum)	/* out: summary info for this block */
{
	struct myxfs_mount	*mp = args->mp;
	myxfs_rtsumoff_t		so = myxfs_rtsumoffs(mp, log, bbno);
	int			error;

	error = myxfs_rtsummary_read_buf(args, myxfs_rtsumoffs_to_block(mp, so));
	if (!error)
		*sum = myxfs_suminfo_get(args, myxfs_rtsumoffs_to_infoword(mp, so));
	return error;
}

/* Log rtbitmap block from the word @from to the byte before @next. */
static inline void
myxfs_trans_log_rtbitmap(
	struct myxfs_rtalloc_args	*args,
	unsigned int		from,
	unsigned int		next)
{
	struct myxfs_buf		*bp = args->rbmbp;
	size_t			first, last;

	first = (void *)myxfs_rbmblock_wordptr(args, from) - bp->b_addr;
	last = ((void *)myxfs_rbmblock_wordptr(args, next) - 1) - bp->b_addr;

	myxfs_trans_log_buf(args->tp, bp, first, last);
}

/*
 * Set the given range of bitmap bits to the given value.
 * Do whatever I/O and logging is required.
 */
int
myxfs_rtmodify_range(
	struct myxfs_rtalloc_args	*args,
	myxfs_rtxnum_t		start,	/* starting rtext to modify */
	myxfs_rtxlen_t		len,	/* length of extent to modify */
	int			val)	/* 1 for free, 0 for allocated */
{
	struct myxfs_mount	*mp = args->mp;
	int			bit;	/* bit number in the word */
	myxfs_fileoff_t		block;	/* bitmap block number */
	int			error;
	int			i;	/* current bit number rel. to start */
	int			lastbit; /* last useful bit in word */
	myxfs_rtword_t		mask;	 /* mask of relevant bits for value */
	myxfs_rtword_t		incore;
	unsigned int		firstword; /* first word used in the buffer */
	unsigned int		word;	/* word number in the buffer */

	/*
	 * Compute starting bitmap block number.
	 */
	block = myxfs_rtx_to_rbmblock(mp, start);
	/*
	 * Read the bitmap block, and point to its data.
	 */
	error = myxfs_rtbitmap_read_buf(args, block);
	if (error)
		return error;

	/*
	 * Compute the starting word's address, and starting bit.
	 */
	firstword = word = myxfs_rtx_to_rbmword(mp, start);
	bit = (int)(start & (MYXFS_NBWORD - 1));
	/*
	 * 0 (allocated) => all zeroes; 1 (free) => all ones.
	 */
	val = -val;
	/*
	 * If not starting on a word boundary, deal with the first
	 * (partial) word.
	 */
	if (bit) {
		/*
		 * Compute first bit not changed and mask of relevant bits.
		 */
		lastbit = min(bit + len, MYXFS_NBWORD);
		mask = (((myxfs_rtword_t)1 << (lastbit - bit)) - 1) << bit;
		/*
		 * Set/clear the active bits.
		 */
		incore = myxfs_rtbitmap_getword(args, word);
		if (val)
			incore |= mask;
		else
			incore &= ~mask;
		myxfs_rtbitmap_setword(args, word, incore);
		i = lastbit - bit;
		/*
		 * Go on to the next block if that's where the next word is
		 * and we need the next word.
		 */
		if (++word == mp->m_blockwsize && i < len) {
			/*
			 * Log the changed part of this block.
			 * Get the next one.
			 */
			myxfs_trans_log_rtbitmap(args, firstword, word);
			error = myxfs_rtbitmap_read_buf(args, ++block);
			if (error)
				return error;

			firstword = word = 0;
		}
	} else {
		/*
		 * Starting on a word boundary, no partial word.
		 */
		i = 0;
	}
	/*
	 * Loop over whole words in buffers.  When we use up one buffer
	 * we move on to the next one.
	 */
	while (len - i >= MYXFS_NBWORD) {
		/*
		 * Set the word value correctly.
		 */
		myxfs_rtbitmap_setword(args, word, val);
		i += MYXFS_NBWORD;
		/*
		 * Go on to the next block if that's where the next word is
		 * and we need the next word.
		 */
		if (++word == mp->m_blockwsize && i < len) {
			/*
			 * Log the changed part of this block.
			 * Get the next one.
			 */
			myxfs_trans_log_rtbitmap(args, firstword, word);
			error = myxfs_rtbitmap_read_buf(args, ++block);
			if (error)
				return error;

			firstword = word = 0;
		}
	}
	/*
	 * If not ending on a word boundary, deal with the last
	 * (partial) word.
	 */
	if ((lastbit = len - i)) {
		/*
		 * Compute a mask of relevant bits.
		 */
		mask = ((myxfs_rtword_t)1 << lastbit) - 1;
		/*
		 * Set/clear the active bits.
		 */
		incore = myxfs_rtbitmap_getword(args, word);
		if (val)
			incore |= mask;
		else
			incore &= ~mask;
		myxfs_rtbitmap_setword(args, word, incore);
		word++;
	}
	/*
	 * Log any remaining changed bytes.
	 */
	if (word > firstword)
		myxfs_trans_log_rtbitmap(args, firstword, word);
	return 0;
}

/*
 * Mark an extent specified by start and len freed.
 * Updates all the summary information as well as the bitmap.
 */
int
myxfs_rtfree_range(
	struct myxfs_rtalloc_args	*args,
	myxfs_rtxnum_t		start,	/* starting rtext to free */
	myxfs_rtxlen_t		len)	/* in/out: summary block number */
{
	struct myxfs_mount	*mp = args->mp;
	myxfs_rtxnum_t		end;	/* end of the freed extent */
	int			error;	/* error value */
	myxfs_rtxnum_t		postblock; /* first rtext freed > end */
	myxfs_rtxnum_t		preblock;  /* first rtext freed < start */

	end = start + len - 1;
	/*
	 * Modify the bitmap to mark this extent freed.
	 */
	error = myxfs_rtmodify_range(args, start, len, 1);
	if (error) {
		return error;
	}
	/*
	 * Assume we're freeing out of the middle of an allocated extent.
	 * We need to find the beginning and end of the extent so we can
	 * properly update the summary.
	 */
	error = myxfs_rtfind_back(args, start, &preblock);
	if (error) {
		return error;
	}
	/*
	 * Find the next allocated block (end of allocated extent).
	 */
	error = myxfs_rtfind_forw(args, end, args->rtg->rtg_extents - 1,
			&postblock);
	if (error)
		return error;
	/*
	 * If there are blocks not being freed at the front of the
	 * old extent, add summary data for them to be allocated.
	 */
	if (preblock < start) {
		error = myxfs_rtmodify_summary(args,
				myxfs_highbit64(start - preblock),
				myxfs_rtx_to_rbmblock(mp, preblock), -1);
		if (error) {
			return error;
		}
	}
	/*
	 * If there are blocks not being freed at the end of the
	 * old extent, add summary data for them to be allocated.
	 */
	if (postblock > end) {
		error = myxfs_rtmodify_summary(args,
				myxfs_highbit64(postblock - end),
				myxfs_rtx_to_rbmblock(mp, end + 1), -1);
		if (error) {
			return error;
		}
	}
	/*
	 * Increment the summary information corresponding to the entire
	 * (new) free extent.
	 */
	return myxfs_rtmodify_summary(args,
			myxfs_highbit64(postblock + 1 - preblock),
			myxfs_rtx_to_rbmblock(mp, preblock), 1);
}

/*
 * Check that the given range is either all allocated (val = 0) or
 * all free (val = 1).
 */
int
myxfs_rtcheck_range(
	struct myxfs_rtalloc_args	*args,
	myxfs_rtxnum_t		start,	/* starting rtext number of extent */
	myxfs_rtxlen_t		len,	/* length of extent */
	int			val,	/* 1 for free, 0 for allocated */
	myxfs_rtxnum_t		*new,	/* out: first rtext not matching */
	int			*stat)	/* out: 1 for matches, 0 for not */
{
	struct myxfs_mount	*mp = args->mp;
	int			bit;	/* bit number in the word */
	myxfs_fileoff_t		block;	/* bitmap block number */
	int			error;
	myxfs_rtxnum_t		i;	/* current bit number rel. to start */
	myxfs_rtxnum_t		lastbit; /* last useful bit in word */
	myxfs_rtword_t		mask;	/* mask of relevant bits for value */
	myxfs_rtword_t		wdiff;	/* difference from wanted value */
	myxfs_rtword_t		incore;
	unsigned int		word;	/* word number in the buffer */

	/*
	 * Compute starting bitmap block number
	 */
	block = myxfs_rtx_to_rbmblock(mp, start);
	/*
	 * Read the bitmap block.
	 */
	error = myxfs_rtbitmap_read_buf(args, block);
	if (error)
		return error;

	/*
	 * Compute the starting word's address, and starting bit.
	 */
	word = myxfs_rtx_to_rbmword(mp, start);
	bit = (int)(start & (MYXFS_NBWORD - 1));
	/*
	 * 0 (allocated) => all zero's; 1 (free) => all one's.
	 */
	val = -val;
	/*
	 * If not starting on a word boundary, deal with the first
	 * (partial) word.
	 */
	if (bit) {
		/*
		 * Compute first bit not examined.
		 */
		lastbit = min(bit + len, MYXFS_NBWORD);
		/*
		 * Mask of relevant bits.
		 */
		mask = (((myxfs_rtword_t)1 << (lastbit - bit)) - 1) << bit;
		/*
		 * Compute difference between actual and desired value.
		 */
		incore = myxfs_rtbitmap_getword(args, word);
		if ((wdiff = (incore ^ val) & mask)) {
			/*
			 * Different, compute first wrong bit and return.
			 */
			i = myxfs_lowbit32(wdiff) - bit;
			*new = start + i;
			*stat = 0;
			return 0;
		}
		i = lastbit - bit;
		/*
		 * Go on to next block if that's where the next word is
		 * and we need the next word.
		 */
		if (++word == mp->m_blockwsize && i < len) {
			/*
			 * If done with this block, get the next one.
			 */
			error = myxfs_rtbitmap_read_buf(args, ++block);
			if (error)
				return error;

			word = 0;
		}
	} else {
		/*
		 * Starting on a word boundary, no partial word.
		 */
		i = 0;
	}
	/*
	 * Loop over whole words in buffers.  When we use up one buffer
	 * we move on to the next one.
	 */
	while (len - i >= MYXFS_NBWORD) {
		/*
		 * Compute difference between actual and desired value.
		 */
		incore = myxfs_rtbitmap_getword(args, word);
		if ((wdiff = incore ^ val)) {
			/*
			 * Different, compute first wrong bit and return.
			 */
			i += myxfs_lowbit32(wdiff);
			*new = start + i;
			*stat = 0;
			return 0;
		}
		i += MYXFS_NBWORD;
		/*
		 * Go on to next block if that's where the next word is
		 * and we need the next word.
		 */
		if (++word == mp->m_blockwsize && i < len) {
			/*
			 * If done with this block, get the next one.
			 */
			error = myxfs_rtbitmap_read_buf(args, ++block);
			if (error)
				return error;

			word = 0;
		}
	}
	/*
	 * If not ending on a word boundary, deal with the last
	 * (partial) word.
	 */
	if ((lastbit = len - i)) {
		/*
		 * Mask of relevant bits.
		 */
		mask = ((myxfs_rtword_t)1 << lastbit) - 1;
		/*
		 * Compute difference between actual and desired value.
		 */
		incore = myxfs_rtbitmap_getword(args, word);
		if ((wdiff = (incore ^ val) & mask)) {
			/*
			 * Different, compute first wrong bit and return.
			 */
			i += myxfs_lowbit32(wdiff);
			*new = start + i;
			*stat = 0;
			return 0;
		} else
			i = len;
	}
	/*
	 * Successful, return.
	 */
	*new = start + i;
	*stat = 1;
	return 0;
}

#ifdef DEBUG
/*
 * Check that the given extent (block range) is allocated already.
 */
STATIC int
myxfs_rtcheck_alloc_range(
	struct myxfs_rtalloc_args	*args,
	myxfs_rtxnum_t		start,	/* starting rtext number of extent */
	myxfs_rtxlen_t		len)	/* length of extent */
{
	myxfs_rtxnum_t		new;	/* dummy for myxfs_rtcheck_range */
	int			stat;
	int			error;

	error = myxfs_rtcheck_range(args, start, len, 0, &new, &stat);
	if (error)
		return error;
	ASSERT(stat);
	return 0;
}
#else
#define myxfs_rtcheck_alloc_range(a,b,l)	(0)
#endif
/*
 * Free an extent in the realtime subvolume.  Length is expressed in
 * realtime extents, as is the block number.
 */
int
myxfs_rtfree_extent(
	struct myxfs_trans	*tp,	/* transaction pointer */
	struct myxfs_rtgroup	*rtg,
	myxfs_rtxnum_t		start,	/* starting rtext number to free */
	myxfs_rtxlen_t		len)	/* length of extent freed */
{
	struct myxfs_mount	*mp = tp->t_mountp;
	struct myxfs_inode	*rbmip = rtg->rtg_inodes[MYXFS_RTGI_BITMAP];
	struct myxfs_rtalloc_args	args = {
		.mp		= mp,
		.tp		= tp,
		.rtg		= rtg,
	};
	int			error;

	ASSERT(rbmip->i_itemp != NULL);
	myxfs_assert_ilocked(rbmip, MYXFS_ILOCK_EXCL);

	if (MYXFS_TEST_ERROR(false, mp, MYXFS_ERRTAG_FREE_EXTENT))
		return -EIO;

	error = myxfs_rtcheck_alloc_range(&args, start, len);
	if (error)
		return error;

	/*
	 * Free the range of realtime blocks.
	 */
	error = myxfs_rtfree_range(&args, start, len);
	if (error)
		goto out;

	/*
	 * Mark more blocks free in the superblock.
	 */
	myxfs_trans_mod_sb(tp, MYXFS_TRANS_SB_FREXTENTS, (long)len);

	/*
	 * If we've now freed all the blocks, reset the file sequence
	 * number to 0 for pre-RTG file systems.
	 */
	if (!myxfs_has_rtgroups(mp) &&
	    tp->t_frextents_delta + mp->m_sb.sb_frextents ==
	    mp->m_sb.sb_rextents) {
		if (!(rbmip->i_diflags & MYXFS_DIFLAG_NEWRTBM))
			rbmip->i_diflags |= MYXFS_DIFLAG_NEWRTBM;
		*(uint64_t *)&VFS_I(rbmip)->i_atime = 0;
		myxfs_trans_log_inode(tp, rbmip, MYXFS_ILOG_CORE);
	}
	error = 0;
out:
	myxfs_rtbuf_cache_relse(&args);
	return error;
}

/*
 * Free some blocks in the realtime subvolume.  rtbno and rtlen are in units of
 * rt blocks, not rt extents; must be aligned to the rt extent size; and rtlen
 * cannot exceed MYXFS_MAX_BMBT_EXTLEN.
 */
int
myxfs_rtfree_blocks(
	struct myxfs_trans	*tp,
	struct myxfs_rtgroup	*rtg,
	myxfs_fsblock_t		rtbno,
	myxfs_filblks_t		rtlen)
{
	struct myxfs_mount	*mp = tp->t_mountp;
	myxfs_extlen_t		mod;
	int			error;

	ASSERT(rtlen <= MYXFS_MAX_BMBT_EXTLEN);

	mod = myxfs_blen_to_rtxoff(mp, rtlen);
	if (mod) {
		ASSERT(mod == 0);
		return -EIO;
	}

	mod = myxfs_rtb_to_rtxoff(mp, rtbno);
	if (mod) {
		ASSERT(mod == 0);
		return -EIO;
	}

	error = myxfs_rtfree_extent(tp, rtg, myxfs_rtb_to_rtx(mp, rtbno),
			myxfs_extlen_to_rtxlen(mp, rtlen));
	if (error)
		return error;

	if (myxfs_has_rtgroups(mp))
		myxfs_extent_busy_insert(tp, rtg_group(rtg),
				myxfs_rtb_to_rgbno(mp, rtbno), rtlen, 0);

	return 0;
}

/* Find all the free records within a given range. */
int
myxfs_rtalloc_query_range(
	struct myxfs_rtgroup		*rtg,
	struct myxfs_trans		*tp,
	myxfs_rtxnum_t			start,
	myxfs_rtxnum_t			end,
	myxfs_rtalloc_query_range_fn	fn,
	void				*priv)
{
	struct myxfs_mount		*mp = rtg_mount(rtg);
	struct myxfs_rtalloc_args		args = {
		.rtg			= rtg,
		.mp			= mp,
		.tp			= tp,
	};
	int				error = 0;

	if (start > end)
		return -EINVAL;
	if (start == end || start >= rtg->rtg_extents)
		return 0;

	end = min(end, rtg->rtg_extents - 1);

	/* Iterate the bitmap, looking for discrepancies. */
	while (start <= end) {
		struct myxfs_rtalloc_rec	rec;
		int			is_free;
		myxfs_rtxnum_t		rtend;

		/* Is the first block free? */
		error = myxfs_rtcheck_range(&args, start, 1, 1, &rtend,
				&is_free);
		if (error)
			break;

		/* How long does the extent go for? */
		error = myxfs_rtfind_forw(&args, start, end, &rtend);
		if (error)
			break;

		if (is_free) {
			rec.ar_startext = start;
			rec.ar_extcount = rtend - start + 1;

			error = fn(rtg, tp, &rec, priv);
			if (error)
				break;
		}

		start = rtend + 1;
	}

	myxfs_rtbuf_cache_relse(&args);
	return error;
}

/* Find all the free records. */
int
myxfs_rtalloc_query_all(
	struct myxfs_rtgroup		*rtg,
	struct myxfs_trans		*tp,
	myxfs_rtalloc_query_range_fn	fn,
	void				*priv)
{
	return myxfs_rtalloc_query_range(rtg, tp, 0, rtg->rtg_extents - 1, fn,
			priv);
}

/* Is the given extent all free? */
int
myxfs_rtalloc_extent_is_free(
	struct myxfs_rtgroup		*rtg,
	struct myxfs_trans		*tp,
	myxfs_rtxnum_t			start,
	myxfs_rtxlen_t			len,
	bool				*is_free)
{
	struct myxfs_rtalloc_args		args = {
		.mp			= rtg_mount(rtg),
		.rtg			= rtg,
		.tp			= tp,
	};
	myxfs_rtxnum_t			end;
	int				matches;
	int				error;

	error = myxfs_rtcheck_range(&args, start, len, 1, &end, &matches);
	myxfs_rtbuf_cache_relse(&args);
	if (error)
		return error;

	*is_free = matches;
	return 0;
}

/* Compute the number of rt extents tracked by a single bitmap block. */
myxfs_rtxnum_t
myxfs_rtbitmap_rtx_per_rbmblock(
	struct myxfs_mount	*mp)
{
	unsigned int		rbmblock_bytes = mp->m_sb.sb_blocksize;

	if (myxfs_has_rtgroups(mp))
		rbmblock_bytes -= sizeof(struct myxfs_rtbuf_blkinfo);

	return rbmblock_bytes * NBBY;
}

/*
 * Compute the number of rtbitmap blocks needed to track the given number of rt
 * extents.
 */
myxfs_filblks_t
myxfs_rtbitmap_blockcount_len(
	struct myxfs_mount	*mp,
	myxfs_rtbxlen_t		rtextents)
{
	return howmany_64(rtextents, myxfs_rtbitmap_rtx_per_rbmblock(mp));
}

/* How many rt extents does each rtbitmap file track? */
static inline myxfs_rtbxlen_t
myxfs_rtbitmap_bitcount(
	struct myxfs_mount	*mp)
{
	if (!mp->m_sb.sb_rextents)
		return 0;

	/* rtgroup size can be nonzero even if rextents is zero */
	if (myxfs_has_rtgroups(mp))
		return mp->m_sb.sb_rgextents;

	return mp->m_sb.sb_rextents;
}

/*
 * Compute the number of rtbitmap blocks used for a given file system.
 */
myxfs_filblks_t
myxfs_rtbitmap_blockcount(
	struct myxfs_mount	*mp)
{
	return myxfs_rtbitmap_blockcount_len(mp, myxfs_rtbitmap_bitcount(mp));
}

/*
 * Compute the geometry of the rtsummary file needed to track the given rt
 * space.
 */
myxfs_filblks_t
myxfs_rtsummary_blockcount(
	struct myxfs_mount	*mp,
	unsigned int		*rsumlevels)
{
	myxfs_rtbxlen_t		rextents = myxfs_rtbitmap_bitcount(mp);
	unsigned long long	rsumwords;

	*rsumlevels = myxfs_compute_rextslog(rextents) + 1;
	rsumwords = myxfs_rtbitmap_blockcount_len(mp, rextents) * (*rsumlevels);
	return howmany_64(rsumwords, mp->m_blockwsize);
}

static int
myxfs_rtfile_alloc_blocks(
	struct myxfs_inode	*ip,
	myxfs_fileoff_t		offset_fsb,
	myxfs_filblks_t		count_fsb,
	struct myxfs_bmbt_irec	*map)
{
	struct myxfs_mount	*mp = ip->i_mount;
	struct myxfs_trans	*tp;
	int			nmap = 1;
	int			error;

	error = myxfs_trans_alloc(mp, &M_RES(mp)->tr_growrtalloc,
			MYXFS_GROWFSRT_SPACE_RES(mp, count_fsb), 0, 0, &tp);
	if (error)
		return error;

	myxfs_ilock(ip, MYXFS_ILOCK_EXCL);
	myxfs_trans_ijoin(tp, ip, MYXFS_ILOCK_EXCL);

	error = myxfs_iext_count_extend(tp, ip, MYXFS_DATA_FORK,
				MYXFS_IEXT_ADD_NOSPLIT_CNT);
	if (error)
		goto out_trans_cancel;

	error = myxfs_bmapi_write(tp, ip, offset_fsb, count_fsb,
			MYXFS_BMAPI_METADATA, 0, map, &nmap);
	if (error)
		goto out_trans_cancel;

	return myxfs_trans_commit(tp);

out_trans_cancel:
	myxfs_trans_cancel(tp);
	return error;
}

/* Get a buffer for the block. */
static int
myxfs_rtfile_initialize_block(
	struct myxfs_rtgroup	*rtg,
	enum myxfs_rtg_inodes	type,
	myxfs_fsblock_t		fsbno,
	void			*data)
{
	struct myxfs_mount	*mp = rtg_mount(rtg);
	struct myxfs_inode	*ip = rtg->rtg_inodes[type];
	struct myxfs_trans	*tp;
	struct myxfs_buf		*bp;
	void			*bufdata;
	const size_t		copylen = mp->m_blockwsize << MYXFS_WORDLOG;
	enum myxfs_blft		buf_type;
	int			error;

	if (type == MYXFS_RTGI_BITMAP)
		buf_type = MYXFS_BLFT_RTBITMAP_BUF;
	else if (type == MYXFS_RTGI_SUMMARY)
		buf_type = MYXFS_BLFT_RTSUMMARY_BUF;
	else
		return -EINVAL;

	error = myxfs_trans_alloc(mp, &M_RES(mp)->tr_growrtzero, 0, 0, 0, &tp);
	if (error)
		return error;
	myxfs_ilock(ip, MYXFS_ILOCK_EXCL);
	myxfs_trans_ijoin(tp, ip, MYXFS_ILOCK_EXCL);

	error = myxfs_trans_get_buf(tp, mp->m_ddev_targp,
			MYXFS_FSB_TO_DADDR(mp, fsbno), mp->m_bsize, 0, &bp);
	if (error) {
		myxfs_trans_cancel(tp);
		return error;
	}
	bufdata = bp->b_addr;

	myxfs_trans_buf_set_type(tp, bp, buf_type);
	bp->b_ops = myxfs_rtblock_ops(mp, type);

	if (myxfs_has_rtgroups(mp)) {
		struct myxfs_rtbuf_blkinfo	*hdr = bp->b_addr;

		if (type == MYXFS_RTGI_BITMAP)
			hdr->rt_magic = cpu_to_be32(MYXFS_RTBITMAP_MAGIC);
		else
			hdr->rt_magic = cpu_to_be32(MYXFS_RTSUMMARY_MAGIC);
		hdr->rt_owner = cpu_to_be64(ip->i_ino);
		hdr->rt_blkno = cpu_to_be64(MYXFS_FSB_TO_DADDR(mp, fsbno));
		hdr->rt_lsn = 0;
		uuid_copy(&hdr->rt_uuid, &mp->m_sb.sb_meta_uuid);

		bufdata += sizeof(*hdr);
	}

	if (data)
		memcpy(bufdata, data, copylen);
	else
		memset(bufdata, 0, copylen);
	myxfs_trans_log_buf(tp, bp, 0, mp->m_sb.sb_blocksize - 1);
	return myxfs_trans_commit(tp);
}

/*
 * Allocate space to the bitmap or summary file, and zero it, for growfs.
 * @data must be a contiguous buffer large enough to fill all blocks in the
 * file; or NULL to initialize the contents to zeroes.
 */
int
myxfs_rtfile_initialize_blocks(
	struct myxfs_rtgroup	*rtg,
	enum myxfs_rtg_inodes	type,
	myxfs_fileoff_t		offset_fsb,	/* offset to start from */
	myxfs_fileoff_t		end_fsb,	/* offset to allocate to */
	void			*data)		/* data to fill the blocks */
{
	struct myxfs_mount	*mp = rtg_mount(rtg);
	const size_t		copylen = mp->m_blockwsize << MYXFS_WORDLOG;

	while (offset_fsb < end_fsb) {
		struct myxfs_bmbt_irec	map;
		myxfs_filblks_t		i;
		int			error;

		error = myxfs_rtfile_alloc_blocks(rtg->rtg_inodes[type],
				offset_fsb, end_fsb - offset_fsb, &map);
		if (error)
			return error;

		/*
		 * Now we need to clear the allocated blocks.
		 *
		 * Do this one block per transaction, to keep it simple.
		 */
		for (i = 0; i < map.br_blockcount; i++) {
			error = myxfs_rtfile_initialize_block(rtg, type,
					map.br_startblock + i, data);
			if (error)
				return error;
			if (data)
				data += copylen;
		}

		offset_fsb = map.br_startoff + map.br_blockcount;
	}

	return 0;
}

int
myxfs_rtbitmap_create(
	struct myxfs_rtgroup	*rtg,
	struct myxfs_inode	*ip,
	struct myxfs_trans	*tp,
	bool			init)
{
	struct myxfs_mount	*mp = rtg_mount(rtg);

	ip->i_disk_size = mp->m_sb.sb_rbmblocks * mp->m_sb.sb_blocksize;
	if (init && !myxfs_has_rtgroups(mp)) {
		ip->i_diflags |= MYXFS_DIFLAG_NEWRTBM;
		inode_set_atime(VFS_I(ip), 0, 0);
	}
	myxfs_trans_log_inode(tp, ip, MYXFS_ILOG_CORE);
	return 0;
}

int
myxfs_rtsummary_create(
	struct myxfs_rtgroup	*rtg,
	struct myxfs_inode	*ip,
	struct myxfs_trans	*tp,
	bool			init)
{
	struct myxfs_mount	*mp = rtg_mount(rtg);

	ip->i_disk_size = mp->m_rsumblocks * mp->m_sb.sb_blocksize;
	myxfs_trans_log_inode(tp, ip, MYXFS_ILOG_CORE);
	return 0;
}
