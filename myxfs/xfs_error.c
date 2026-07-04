// SPDX-License-Identifier: GPL-2.0
/*
 * Copyright (c) 2000-2001,2005 Silicon Graphics, Inc.
 * All Rights Reserved.
 */
#include "xfs.h"
#include "xfs_shared.h"
#include "xfs_format.h"
#include "xfs_fs.h"
#include "xfs_log_format.h"
#include "xfs_trans_resv.h"
#include "xfs_mount.h"
#include "xfs_errortag.h"
#include "xfs_error.h"
#include "xfs_sysfs.h"
#include "xfs_inode.h"

#ifdef DEBUG

static unsigned int myxfs_errortag_random_default[] = {
	MYXFS_RANDOM_DEFAULT,
	MYXFS_RANDOM_IFLUSH_1,
	MYXFS_RANDOM_IFLUSH_2,
	MYXFS_RANDOM_IFLUSH_3,
	MYXFS_RANDOM_IFLUSH_4,
	MYXFS_RANDOM_IFLUSH_5,
	MYXFS_RANDOM_IFLUSH_6,
	MYXFS_RANDOM_DA_READ_BUF,
	MYXFS_RANDOM_BTREE_CHECK_LBLOCK,
	MYXFS_RANDOM_BTREE_CHECK_SBLOCK,
	MYXFS_RANDOM_ALLOC_READ_AGF,
	MYXFS_RANDOM_IALLOC_READ_AGI,
	MYXFS_RANDOM_ITOBP_INOTOBP,
	MYXFS_RANDOM_IUNLINK,
	MYXFS_RANDOM_IUNLINK_REMOVE,
	MYXFS_RANDOM_DIR_INO_VALIDATE,
	MYXFS_RANDOM_BULKSTAT_READ_CHUNK,
	MYXFS_RANDOM_IODONE_IOERR,
	MYXFS_RANDOM_STRATREAD_IOERR,
	MYXFS_RANDOM_STRATCMPL_IOERR,
	MYXFS_RANDOM_DIOWRITE_IOERR,
	MYXFS_RANDOM_BMAPIFORMAT,
	MYXFS_RANDOM_FREE_EXTENT,
	MYXFS_RANDOM_RMAP_FINISH_ONE,
	MYXFS_RANDOM_REFCOUNT_CONTINUE_UPDATE,
	MYXFS_RANDOM_REFCOUNT_FINISH_ONE,
	MYXFS_RANDOM_BMAP_FINISH_ONE,
	MYXFS_RANDOM_AG_RESV_CRITICAL,
	0, /* MYXFS_RANDOM_DROP_WRITES has been removed */
	MYXFS_RANDOM_LOG_BAD_CRC,
	MYXFS_RANDOM_LOG_ITEM_PIN,
	MYXFS_RANDOM_BUF_LRU_REF,
	MYXFS_RANDOM_FORCE_SCRUB_REPAIR,
	MYXFS_RANDOM_FORCE_SUMMARY_RECALC,
	MYXFS_RANDOM_IUNLINK_FALLBACK,
	MYXFS_RANDOM_BUF_IOERROR,
	MYXFS_RANDOM_REDUCE_MAX_IEXTENTS,
	MYXFS_RANDOM_BMAP_ALLOC_MINLEN_EXTENT,
	MYXFS_RANDOM_AG_RESV_FAIL,
	MYXFS_RANDOM_LARP,
	MYXFS_RANDOM_DA_LEAF_SPLIT,
	MYXFS_RANDOM_ATTR_LEAF_TO_NODE,
	MYXFS_RANDOM_WB_DELAY_MS,
	MYXFS_RANDOM_WRITE_DELAY_MS,
	MYXFS_RANDOM_EXCHMAPS_FINISH_ONE,
};

struct myxfs_errortag_attr {
	struct attribute	attr;
	unsigned int		tag;
};

static inline struct myxfs_errortag_attr *
to_attr(struct attribute *attr)
{
	return container_of(attr, struct myxfs_errortag_attr, attr);
}

static inline struct myxfs_mount *
to_mp(struct kobject *kobject)
{
	struct myxfs_kobj *kobj = to_kobj(kobject);

	return container_of(kobj, struct myxfs_mount, m_errortag_kobj);
}

STATIC ssize_t
myxfs_errortag_attr_store(
	struct kobject		*kobject,
	struct attribute	*attr,
	const char		*buf,
	size_t			count)
{
	struct myxfs_mount	*mp = to_mp(kobject);
	struct myxfs_errortag_attr *myxfs_attr = to_attr(attr);
	int			ret;
	unsigned int		val;

	if (strcmp(buf, "default") == 0) {
		val = myxfs_errortag_random_default[myxfs_attr->tag];
	} else {
		ret = kstrtouint(buf, 0, &val);
		if (ret)
			return ret;
	}

	ret = myxfs_errortag_set(mp, myxfs_attr->tag, val);
	if (ret)
		return ret;
	return count;
}

STATIC ssize_t
myxfs_errortag_attr_show(
	struct kobject		*kobject,
	struct attribute	*attr,
	char			*buf)
{
	struct myxfs_mount	*mp = to_mp(kobject);
	struct myxfs_errortag_attr *myxfs_attr = to_attr(attr);

	return snprintf(buf, PAGE_SIZE, "%u\n",
			myxfs_errortag_get(mp, myxfs_attr->tag));
}

static const struct sysfs_ops myxfs_errortag_sysfs_ops = {
	.show = myxfs_errortag_attr_show,
	.store = myxfs_errortag_attr_store,
};

#define MYXFS_ERRORTAG_ATTR_RW(_name, _tag) \
static struct myxfs_errortag_attr myxfs_errortag_attr_##_name = {		\
	.attr = {.name = __stringify(_name),				\
		 .mode = VERIFY_OCTAL_PERMISSIONS(S_IWUSR | S_IRUGO) },	\
	.tag	= (_tag),						\
}

#define MYXFS_ERRORTAG_ATTR_LIST(_name) &myxfs_errortag_attr_##_name.attr

MYXFS_ERRORTAG_ATTR_RW(noerror,		MYXFS_ERRTAG_NOERROR);
MYXFS_ERRORTAG_ATTR_RW(iflush1,		MYXFS_ERRTAG_IFLUSH_1);
MYXFS_ERRORTAG_ATTR_RW(iflush2,		MYXFS_ERRTAG_IFLUSH_2);
MYXFS_ERRORTAG_ATTR_RW(iflush3,		MYXFS_ERRTAG_IFLUSH_3);
MYXFS_ERRORTAG_ATTR_RW(iflush4,		MYXFS_ERRTAG_IFLUSH_4);
MYXFS_ERRORTAG_ATTR_RW(iflush5,		MYXFS_ERRTAG_IFLUSH_5);
MYXFS_ERRORTAG_ATTR_RW(iflush6,		MYXFS_ERRTAG_IFLUSH_6);
MYXFS_ERRORTAG_ATTR_RW(dareadbuf,		MYXFS_ERRTAG_DA_READ_BUF);
MYXFS_ERRORTAG_ATTR_RW(btree_chk_lblk,	MYXFS_ERRTAG_BTREE_CHECK_LBLOCK);
MYXFS_ERRORTAG_ATTR_RW(btree_chk_sblk,	MYXFS_ERRTAG_BTREE_CHECK_SBLOCK);
MYXFS_ERRORTAG_ATTR_RW(readagf,		MYXFS_ERRTAG_ALLOC_READ_AGF);
MYXFS_ERRORTAG_ATTR_RW(readagi,		MYXFS_ERRTAG_IALLOC_READ_AGI);
MYXFS_ERRORTAG_ATTR_RW(itobp,		MYXFS_ERRTAG_ITOBP_INOTOBP);
MYXFS_ERRORTAG_ATTR_RW(iunlink,		MYXFS_ERRTAG_IUNLINK);
MYXFS_ERRORTAG_ATTR_RW(iunlinkrm,		MYXFS_ERRTAG_IUNLINK_REMOVE);
MYXFS_ERRORTAG_ATTR_RW(dirinovalid,	MYXFS_ERRTAG_DIR_INO_VALIDATE);
MYXFS_ERRORTAG_ATTR_RW(bulkstat,		MYXFS_ERRTAG_BULKSTAT_READ_CHUNK);
MYXFS_ERRORTAG_ATTR_RW(logiodone,		MYXFS_ERRTAG_IODONE_IOERR);
MYXFS_ERRORTAG_ATTR_RW(stratread,		MYXFS_ERRTAG_STRATREAD_IOERR);
MYXFS_ERRORTAG_ATTR_RW(stratcmpl,		MYXFS_ERRTAG_STRATCMPL_IOERR);
MYXFS_ERRORTAG_ATTR_RW(diowrite,		MYXFS_ERRTAG_DIOWRITE_IOERR);
MYXFS_ERRORTAG_ATTR_RW(bmapifmt,		MYXFS_ERRTAG_BMAPIFORMAT);
MYXFS_ERRORTAG_ATTR_RW(free_extent,	MYXFS_ERRTAG_FREE_EXTENT);
MYXFS_ERRORTAG_ATTR_RW(rmap_finish_one,	MYXFS_ERRTAG_RMAP_FINISH_ONE);
MYXFS_ERRORTAG_ATTR_RW(refcount_continue_update,	MYXFS_ERRTAG_REFCOUNT_CONTINUE_UPDATE);
MYXFS_ERRORTAG_ATTR_RW(refcount_finish_one,	MYXFS_ERRTAG_REFCOUNT_FINISH_ONE);
MYXFS_ERRORTAG_ATTR_RW(bmap_finish_one,	MYXFS_ERRTAG_BMAP_FINISH_ONE);
MYXFS_ERRORTAG_ATTR_RW(ag_resv_critical,	MYXFS_ERRTAG_AG_RESV_CRITICAL);
MYXFS_ERRORTAG_ATTR_RW(log_bad_crc,	MYXFS_ERRTAG_LOG_BAD_CRC);
MYXFS_ERRORTAG_ATTR_RW(log_item_pin,	MYXFS_ERRTAG_LOG_ITEM_PIN);
MYXFS_ERRORTAG_ATTR_RW(buf_lru_ref,	MYXFS_ERRTAG_BUF_LRU_REF);
MYXFS_ERRORTAG_ATTR_RW(force_repair,	MYXFS_ERRTAG_FORCE_SCRUB_REPAIR);
MYXFS_ERRORTAG_ATTR_RW(bad_summary,	MYXFS_ERRTAG_FORCE_SUMMARY_RECALC);
MYXFS_ERRORTAG_ATTR_RW(iunlink_fallback,	MYXFS_ERRTAG_IUNLINK_FALLBACK);
MYXFS_ERRORTAG_ATTR_RW(buf_ioerror,	MYXFS_ERRTAG_BUF_IOERROR);
MYXFS_ERRORTAG_ATTR_RW(reduce_max_iextents,	MYXFS_ERRTAG_REDUCE_MAX_IEXTENTS);
MYXFS_ERRORTAG_ATTR_RW(bmap_alloc_minlen_extent,	MYXFS_ERRTAG_BMAP_ALLOC_MINLEN_EXTENT);
MYXFS_ERRORTAG_ATTR_RW(ag_resv_fail, MYXFS_ERRTAG_AG_RESV_FAIL);
MYXFS_ERRORTAG_ATTR_RW(larp,		MYXFS_ERRTAG_LARP);
MYXFS_ERRORTAG_ATTR_RW(da_leaf_split,	MYXFS_ERRTAG_DA_LEAF_SPLIT);
MYXFS_ERRORTAG_ATTR_RW(attr_leaf_to_node,	MYXFS_ERRTAG_ATTR_LEAF_TO_NODE);
MYXFS_ERRORTAG_ATTR_RW(wb_delay_ms,	MYXFS_ERRTAG_WB_DELAY_MS);
MYXFS_ERRORTAG_ATTR_RW(write_delay_ms,	MYXFS_ERRTAG_WRITE_DELAY_MS);
MYXFS_ERRORTAG_ATTR_RW(exchmaps_finish_one, MYXFS_ERRTAG_EXCHMAPS_FINISH_ONE);

static struct attribute *myxfs_errortag_attrs[] = {
	MYXFS_ERRORTAG_ATTR_LIST(noerror),
	MYXFS_ERRORTAG_ATTR_LIST(iflush1),
	MYXFS_ERRORTAG_ATTR_LIST(iflush2),
	MYXFS_ERRORTAG_ATTR_LIST(iflush3),
	MYXFS_ERRORTAG_ATTR_LIST(iflush4),
	MYXFS_ERRORTAG_ATTR_LIST(iflush5),
	MYXFS_ERRORTAG_ATTR_LIST(iflush6),
	MYXFS_ERRORTAG_ATTR_LIST(dareadbuf),
	MYXFS_ERRORTAG_ATTR_LIST(btree_chk_lblk),
	MYXFS_ERRORTAG_ATTR_LIST(btree_chk_sblk),
	MYXFS_ERRORTAG_ATTR_LIST(readagf),
	MYXFS_ERRORTAG_ATTR_LIST(readagi),
	MYXFS_ERRORTAG_ATTR_LIST(itobp),
	MYXFS_ERRORTAG_ATTR_LIST(iunlink),
	MYXFS_ERRORTAG_ATTR_LIST(iunlinkrm),
	MYXFS_ERRORTAG_ATTR_LIST(dirinovalid),
	MYXFS_ERRORTAG_ATTR_LIST(bulkstat),
	MYXFS_ERRORTAG_ATTR_LIST(logiodone),
	MYXFS_ERRORTAG_ATTR_LIST(stratread),
	MYXFS_ERRORTAG_ATTR_LIST(stratcmpl),
	MYXFS_ERRORTAG_ATTR_LIST(diowrite),
	MYXFS_ERRORTAG_ATTR_LIST(bmapifmt),
	MYXFS_ERRORTAG_ATTR_LIST(free_extent),
	MYXFS_ERRORTAG_ATTR_LIST(rmap_finish_one),
	MYXFS_ERRORTAG_ATTR_LIST(refcount_continue_update),
	MYXFS_ERRORTAG_ATTR_LIST(refcount_finish_one),
	MYXFS_ERRORTAG_ATTR_LIST(bmap_finish_one),
	MYXFS_ERRORTAG_ATTR_LIST(ag_resv_critical),
	MYXFS_ERRORTAG_ATTR_LIST(log_bad_crc),
	MYXFS_ERRORTAG_ATTR_LIST(log_item_pin),
	MYXFS_ERRORTAG_ATTR_LIST(buf_lru_ref),
	MYXFS_ERRORTAG_ATTR_LIST(force_repair),
	MYXFS_ERRORTAG_ATTR_LIST(bad_summary),
	MYXFS_ERRORTAG_ATTR_LIST(iunlink_fallback),
	MYXFS_ERRORTAG_ATTR_LIST(buf_ioerror),
	MYXFS_ERRORTAG_ATTR_LIST(reduce_max_iextents),
	MYXFS_ERRORTAG_ATTR_LIST(bmap_alloc_minlen_extent),
	MYXFS_ERRORTAG_ATTR_LIST(ag_resv_fail),
	MYXFS_ERRORTAG_ATTR_LIST(larp),
	MYXFS_ERRORTAG_ATTR_LIST(da_leaf_split),
	MYXFS_ERRORTAG_ATTR_LIST(attr_leaf_to_node),
	MYXFS_ERRORTAG_ATTR_LIST(wb_delay_ms),
	MYXFS_ERRORTAG_ATTR_LIST(write_delay_ms),
	MYXFS_ERRORTAG_ATTR_LIST(exchmaps_finish_one),
	NULL,
};
ATTRIBUTE_GROUPS(myxfs_errortag);

static const struct kobj_type myxfs_errortag_ktype = {
	.release = myxfs_sysfs_release,
	.sysfs_ops = &myxfs_errortag_sysfs_ops,
	.default_groups = myxfs_errortag_groups,
};

int
myxfs_errortag_init(
	struct myxfs_mount	*mp)
{
	int ret;

	mp->m_errortag = kzalloc(sizeof(unsigned int) * MYXFS_ERRTAG_MAX,
				GFP_KERNEL | __GFP_RETRY_MAYFAIL);
	if (!mp->m_errortag)
		return -ENOMEM;

	ret = myxfs_sysfs_init(&mp->m_errortag_kobj, &myxfs_errortag_ktype,
				&mp->m_kobj, "errortag");
	if (ret)
		kfree(mp->m_errortag);
	return ret;
}

void
myxfs_errortag_del(
	struct myxfs_mount	*mp)
{
	myxfs_sysfs_del(&mp->m_errortag_kobj);
	kfree(mp->m_errortag);
}

static bool
myxfs_errortag_valid(
	unsigned int		error_tag)
{
	if (error_tag >= MYXFS_ERRTAG_MAX)
		return false;

	/* Error out removed injection types */
	if (error_tag == MYXFS_ERRTAG_DROP_WRITES)
		return false;
	return true;
}

bool
myxfs_errortag_enabled(
	struct myxfs_mount	*mp,
	unsigned int		tag)
{
	if (!mp->m_errortag)
		return false;
	if (!myxfs_errortag_valid(tag))
		return false;

	return mp->m_errortag[tag] != 0;
}

bool
myxfs_errortag_test(
	struct myxfs_mount	*mp,
	const char		*expression,
	const char		*file,
	int			line,
	unsigned int		error_tag)
{
	unsigned int		randfactor;

	/*
	 * To be able to use error injection anywhere, we need to ensure error
	 * injection mechanism is already initialized.
	 *
	 * Code paths like I/O completion can be called before the
	 * initialization is complete, but be able to inject errors in such
	 * places is still useful.
	 */
	if (!mp->m_errortag)
		return false;

	if (!myxfs_errortag_valid(error_tag))
		return false;

	randfactor = mp->m_errortag[error_tag];
	if (!randfactor || get_random_u32_below(randfactor))
		return false;

	myxfs_warn_ratelimited(mp,
"Injecting error (%s) at file %s, line %d, on filesystem \"%s\"",
			expression, file, line, mp->m_super->s_id);
	return true;
}

int
myxfs_errortag_get(
	struct myxfs_mount	*mp,
	unsigned int		error_tag)
{
	if (!myxfs_errortag_valid(error_tag))
		return -EINVAL;

	return mp->m_errortag[error_tag];
}

int
myxfs_errortag_set(
	struct myxfs_mount	*mp,
	unsigned int		error_tag,
	unsigned int		tag_value)
{
	if (!myxfs_errortag_valid(error_tag))
		return -EINVAL;

	mp->m_errortag[error_tag] = tag_value;
	return 0;
}

int
myxfs_errortag_add(
	struct myxfs_mount	*mp,
	unsigned int		error_tag)
{
	BUILD_BUG_ON(ARRAY_SIZE(myxfs_errortag_random_default) != MYXFS_ERRTAG_MAX);

	if (!myxfs_errortag_valid(error_tag))
		return -EINVAL;

	return myxfs_errortag_set(mp, error_tag,
			myxfs_errortag_random_default[error_tag]);
}

int
myxfs_errortag_clearall(
	struct myxfs_mount	*mp)
{
	memset(mp->m_errortag, 0, sizeof(unsigned int) * MYXFS_ERRTAG_MAX);
	return 0;
}
#endif /* DEBUG */

void
myxfs_error_report(
	const char		*tag,
	int			level,
	struct myxfs_mount	*mp,
	const char		*filename,
	int			linenum,
	myxfs_failaddr_t		failaddr)
{
	if (level <= myxfs_error_level) {
		myxfs_alert_tag(mp, MYXFS_PTAG_ERROR_REPORT,
		"Internal error %s at line %d of file %s.  Caller %pS",
			    tag, linenum, filename, failaddr);

		myxfs_stack_trace();
	}
}

void
myxfs_corruption_error(
	const char		*tag,
	int			level,
	struct myxfs_mount	*mp,
	const void		*buf,
	size_t			bufsize,
	const char		*filename,
	int			linenum,
	myxfs_failaddr_t		failaddr)
{
	if (buf && level <= myxfs_error_level)
		myxfs_hex_dump(buf, bufsize);
	myxfs_error_report(tag, level, mp, filename, linenum, failaddr);
	myxfs_alert(mp, "Corruption detected. Unmount and run myxfs_repair");
}

/*
 * Complain about the kinds of metadata corruption that we can't detect from a
 * verifier, such as incorrect inter-block relationship data.  Does not set
 * bp->b_error.
 *
 * Call myxfs_buf_mark_corrupt, not this function.
 */
void
myxfs_buf_corruption_error(
	struct myxfs_buf		*bp,
	myxfs_failaddr_t		fa)
{
	struct myxfs_mount	*mp = bp->b_mount;

	myxfs_alert_tag(mp, MYXFS_PTAG_VERIFIER_ERROR,
		  "Metadata corruption detected at %pS, %s block 0x%llx",
		  fa, bp->b_ops->name, myxfs_buf_daddr(bp));

	myxfs_alert(mp, "Unmount and run myxfs_repair");

	if (myxfs_error_level >= MYXFS_ERRLEVEL_HIGH)
		myxfs_stack_trace();
}

/*
 * Warnings specifically for verifier errors.  Differentiate CRC vs. invalid
 * values, and omit the stack trace unless the error level is tuned high.
 */
void
myxfs_buf_verifier_error(
	struct myxfs_buf		*bp,
	int			error,
	const char		*name,
	const void		*buf,
	size_t			bufsz,
	myxfs_failaddr_t		failaddr)
{
	struct myxfs_mount	*mp = bp->b_mount;
	myxfs_failaddr_t		fa;
	int			sz;

	fa = failaddr ? failaddr : __return_address;
	__myxfs_buf_ioerror(bp, error, fa);

	myxfs_alert_tag(mp, MYXFS_PTAG_VERIFIER_ERROR,
		  "Metadata %s detected at %pS, %s block 0x%llx %s",
		  bp->b_error == -EFSBADCRC ? "CRC error" : "corruption",
		  fa, bp->b_ops->name, myxfs_buf_daddr(bp), name);

	myxfs_alert(mp, "Unmount and run myxfs_repair");

	if (myxfs_error_level >= MYXFS_ERRLEVEL_LOW) {
		sz = min_t(size_t, MYXFS_CORRUPTION_DUMP_LEN, bufsz);
		myxfs_alert(mp, "First %d bytes of corrupted metadata buffer:",
				sz);
		myxfs_hex_dump(buf, sz);
	}

	if (myxfs_error_level >= MYXFS_ERRLEVEL_HIGH)
		myxfs_stack_trace();
}

/*
 * Warnings specifically for verifier errors.  Differentiate CRC vs. invalid
 * values, and omit the stack trace unless the error level is tuned high.
 */
void
myxfs_verifier_error(
	struct myxfs_buf		*bp,
	int			error,
	myxfs_failaddr_t		failaddr)
{
	return myxfs_buf_verifier_error(bp, error, "", myxfs_buf_offset(bp, 0),
			MYXFS_CORRUPTION_DUMP_LEN, failaddr);
}

/*
 * Warnings for inode corruption problems.  Don't bother with the stack
 * trace unless the error level is turned up high.
 */
void
myxfs_inode_verifier_error(
	struct myxfs_inode	*ip,
	int			error,
	const char		*name,
	const void		*buf,
	size_t			bufsz,
	myxfs_failaddr_t		failaddr)
{
	struct myxfs_mount	*mp = ip->i_mount;
	myxfs_failaddr_t		fa;
	int			sz;

	fa = failaddr ? failaddr : __return_address;

	myxfs_alert(mp, "Metadata %s detected at %pS, inode 0x%llx %s",
		  error == -EFSBADCRC ? "CRC error" : "corruption",
		  fa, ip->i_ino, name);

	myxfs_alert(mp, "Unmount and run myxfs_repair");

	if (buf && myxfs_error_level >= MYXFS_ERRLEVEL_LOW) {
		sz = min_t(size_t, MYXFS_CORRUPTION_DUMP_LEN, bufsz);
		myxfs_alert(mp, "First %d bytes of corrupted metadata buffer:",
				sz);
		myxfs_hex_dump(buf, sz);
	}

	if (myxfs_error_level >= MYXFS_ERRLEVEL_HIGH)
		myxfs_stack_trace();
}
