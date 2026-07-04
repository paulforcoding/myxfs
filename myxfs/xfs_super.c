// SPDX-License-Identifier: GPL-2.0
/*
 * Copyright (c) 2000-2006 Silicon Graphics, Inc.
 * All Rights Reserved.
 */

#include "xfs.h"
#include "xfs_shared.h"
#include "xfs_format.h"
#include "xfs_log_format.h"
#include "xfs_trans_resv.h"
#include "xfs_sb.h"
#include "xfs_mount.h"
#include "xfs_inode.h"
#include "xfs_btree.h"
#include "xfs_bmap.h"
#include "xfs_alloc.h"
#include "xfs_fsops.h"
#include "xfs_trans.h"
#include "xfs_buf_item.h"
#include "xfs_log.h"
#include "xfs_log_priv.h"
#include "xfs_dir2.h"
#include "xfs_extfree_item.h"
#include "xfs_mru_cache.h"
#include "xfs_inode_item.h"
#include "xfs_icache.h"
#include "xfs_trace.h"
#include "xfs_icreate_item.h"
#include "xfs_filestream.h"
#include "xfs_quota.h"
#include "xfs_sysfs.h"
#include "xfs_ondisk.h"
#include "xfs_rmap_item.h"
#include "xfs_refcount_item.h"
#include "xfs_bmap_item.h"
#include "xfs_reflink.h"
#include "xfs_pwork.h"
#include "xfs_ag.h"
#include "xfs_defer.h"
#include "xfs_attr_item.h"
#include "xfs_xattr.h"
#include "xfs_iunlink_item.h"
#include "xfs_dahash_test.h"
#include "xfs_rtbitmap.h"
#include "xfs_exchmaps_item.h"
#include "xfs_parent.h"
#include "xfs_rtalloc.h"
#include "scrub/stats.h"
#include "scrub/rcbag_btree.h"

#include <linux/magic.h>
#include <linux/fs_context.h>
#include <linux/fs_parser.h>

static const struct super_operations myxfs_super_operations;

static struct dentry *myxfs_debugfs;	/* top-level myxfs debugfs dir */
static struct kset *myxfs_kset;		/* top-level myxfs sysfs dir */
#ifdef DEBUG
static struct myxfs_kobj myxfs_dbg_kobj;	/* global debug sysfs attrs */
#endif

enum myxfs_dax_mode {
	MYXFS_DAX_INODE = 0,
	MYXFS_DAX_ALWAYS = 1,
	MYXFS_DAX_NEVER = 2,
};

/* Were quota mount options provided?  Must use the upper 16 bits of qflags. */
#define MYXFS_QFLAGS_MNTOPTS	(1U << 31)

static void
myxfs_mount_set_dax_mode(
	struct myxfs_mount	*mp,
	enum myxfs_dax_mode	mode)
{
	switch (mode) {
	case MYXFS_DAX_INODE:
		mp->m_features &= ~(MYXFS_FEAT_DAX_ALWAYS | MYXFS_FEAT_DAX_NEVER);
		break;
	case MYXFS_DAX_ALWAYS:
		mp->m_features |= MYXFS_FEAT_DAX_ALWAYS;
		mp->m_features &= ~MYXFS_FEAT_DAX_NEVER;
		break;
	case MYXFS_DAX_NEVER:
		mp->m_features |= MYXFS_FEAT_DAX_NEVER;
		mp->m_features &= ~MYXFS_FEAT_DAX_ALWAYS;
		break;
	}
}

static const struct constant_table dax_param_enums[] = {
	{"inode",	MYXFS_DAX_INODE },
	{"always",	MYXFS_DAX_ALWAYS },
	{"never",	MYXFS_DAX_NEVER },
	{}
};

/*
 * Table driven mount option parser.
 */
enum {
	Opt_logbufs, Opt_logbsize, Opt_logdev, Opt_rtdev,
	Opt_wsync, Opt_noalign, Opt_swalloc, Opt_sunit, Opt_swidth, Opt_nouuid,
	Opt_grpid, Opt_nogrpid, Opt_bsdgroups, Opt_sysvgroups,
	Opt_allocsize, Opt_norecovery, Opt_inode64, Opt_inode32, Opt_ikeep,
	Opt_noikeep, Opt_largeio, Opt_nolargeio, Opt_attr2, Opt_noattr2,
	Opt_filestreams, Opt_quota, Opt_noquota, Opt_usrquota, Opt_grpquota,
	Opt_prjquota, Opt_uquota, Opt_gquota, Opt_pquota,
	Opt_uqnoenforce, Opt_gqnoenforce, Opt_pqnoenforce, Opt_qnoenforce,
	Opt_discard, Opt_nodiscard, Opt_dax, Opt_dax_enum,
};

static const struct fs_parameter_spec myxfs_fs_parameters[] = {
	fsparam_u32("logbufs",		Opt_logbufs),
	fsparam_string("logbsize",	Opt_logbsize),
	fsparam_string("logdev",	Opt_logdev),
	fsparam_string("rtdev",		Opt_rtdev),
	fsparam_flag("wsync",		Opt_wsync),
	fsparam_flag("noalign",		Opt_noalign),
	fsparam_flag("swalloc",		Opt_swalloc),
	fsparam_u32("sunit",		Opt_sunit),
	fsparam_u32("swidth",		Opt_swidth),
	fsparam_flag("nouuid",		Opt_nouuid),
	fsparam_flag("grpid",		Opt_grpid),
	fsparam_flag("nogrpid",		Opt_nogrpid),
	fsparam_flag("bsdgroups",	Opt_bsdgroups),
	fsparam_flag("sysvgroups",	Opt_sysvgroups),
	fsparam_string("allocsize",	Opt_allocsize),
	fsparam_flag("norecovery",	Opt_norecovery),
	fsparam_flag("inode64",		Opt_inode64),
	fsparam_flag("inode32",		Opt_inode32),
	fsparam_flag("ikeep",		Opt_ikeep),
	fsparam_flag("noikeep",		Opt_noikeep),
	fsparam_flag("largeio",		Opt_largeio),
	fsparam_flag("nolargeio",	Opt_nolargeio),
	fsparam_flag("attr2",		Opt_attr2),
	fsparam_flag("noattr2",		Opt_noattr2),
	fsparam_flag("filestreams",	Opt_filestreams),
	fsparam_flag("quota",		Opt_quota),
	fsparam_flag("noquota",		Opt_noquota),
	fsparam_flag("usrquota",	Opt_usrquota),
	fsparam_flag("grpquota",	Opt_grpquota),
	fsparam_flag("prjquota",	Opt_prjquota),
	fsparam_flag("uquota",		Opt_uquota),
	fsparam_flag("gquota",		Opt_gquota),
	fsparam_flag("pquota",		Opt_pquota),
	fsparam_flag("uqnoenforce",	Opt_uqnoenforce),
	fsparam_flag("gqnoenforce",	Opt_gqnoenforce),
	fsparam_flag("pqnoenforce",	Opt_pqnoenforce),
	fsparam_flag("qnoenforce",	Opt_qnoenforce),
	fsparam_flag("discard",		Opt_discard),
	fsparam_flag("nodiscard",	Opt_nodiscard),
	fsparam_flag("dax",		Opt_dax),
	fsparam_enum("dax",		Opt_dax_enum, dax_param_enums),
	{}
};

struct proc_myxfs_info {
	uint64_t	flag;
	char		*str;
};

static int
myxfs_fs_show_options(
	struct seq_file		*m,
	struct dentry		*root)
{
	static struct proc_myxfs_info myxfs_info_set[] = {
		/* the few simple ones we can get from the mount struct */
		{ MYXFS_FEAT_IKEEP,		",ikeep" },
		{ MYXFS_FEAT_WSYNC,		",wsync" },
		{ MYXFS_FEAT_NOALIGN,		",noalign" },
		{ MYXFS_FEAT_SWALLOC,		",swalloc" },
		{ MYXFS_FEAT_NOUUID,		",nouuid" },
		{ MYXFS_FEAT_NORECOVERY,		",norecovery" },
		{ MYXFS_FEAT_ATTR2,		",attr2" },
		{ MYXFS_FEAT_FILESTREAMS,		",filestreams" },
		{ MYXFS_FEAT_GRPID,		",grpid" },
		{ MYXFS_FEAT_DISCARD,		",discard" },
		{ MYXFS_FEAT_LARGE_IOSIZE,	",largeio" },
		{ MYXFS_FEAT_DAX_ALWAYS,		",dax=always" },
		{ MYXFS_FEAT_DAX_NEVER,		",dax=never" },
		{ 0, NULL }
	};
	struct myxfs_mount	*mp = MYXFS_M(root->d_sb);
	struct proc_myxfs_info	*myxfs_infop;

	for (myxfs_infop = myxfs_info_set; myxfs_infop->flag; myxfs_infop++) {
		if (mp->m_features & myxfs_infop->flag)
			seq_puts(m, myxfs_infop->str);
	}

	seq_printf(m, ",inode%d", myxfs_has_small_inums(mp) ? 32 : 64);

	if (myxfs_has_allocsize(mp))
		seq_printf(m, ",allocsize=%dk",
			   (1 << mp->m_allocsize_log) >> 10);

	if (mp->m_logbufs > 0)
		seq_printf(m, ",logbufs=%d", mp->m_logbufs);
	if (mp->m_logbsize > 0)
		seq_printf(m, ",logbsize=%dk", mp->m_logbsize >> 10);

	if (mp->m_logname)
		seq_show_option(m, "logdev", mp->m_logname);
	if (mp->m_rtname)
		seq_show_option(m, "rtdev", mp->m_rtname);

	if (mp->m_dalign > 0)
		seq_printf(m, ",sunit=%d",
				(int)MYXFS_FSB_TO_BB(mp, mp->m_dalign));
	if (mp->m_swidth > 0)
		seq_printf(m, ",swidth=%d",
				(int)MYXFS_FSB_TO_BB(mp, mp->m_swidth));

	if (mp->m_qflags & MYXFS_UQUOTA_ENFD)
		seq_puts(m, ",usrquota");
	else if (mp->m_qflags & MYXFS_UQUOTA_ACCT)
		seq_puts(m, ",uqnoenforce");

	if (mp->m_qflags & MYXFS_PQUOTA_ENFD)
		seq_puts(m, ",prjquota");
	else if (mp->m_qflags & MYXFS_PQUOTA_ACCT)
		seq_puts(m, ",pqnoenforce");

	if (mp->m_qflags & MYXFS_GQUOTA_ENFD)
		seq_puts(m, ",grpquota");
	else if (mp->m_qflags & MYXFS_GQUOTA_ACCT)
		seq_puts(m, ",gqnoenforce");

	if (!(mp->m_qflags & MYXFS_ALL_QUOTA_ACCT))
		seq_puts(m, ",noquota");

	return 0;
}

static bool
myxfs_set_inode_alloc_perag(
	struct myxfs_perag	*pag,
	myxfs_ino_t		ino,
	myxfs_agnumber_t		max_metadata)
{
	if (!myxfs_is_inode32(pag_mount(pag))) {
		set_bit(MYXFS_AGSTATE_ALLOWS_INODES, &pag->pag_opstate);
		clear_bit(MYXFS_AGSTATE_PREFERS_METADATA, &pag->pag_opstate);
		return false;
	}

	if (ino > MYXFS_MAXINUMBER_32) {
		clear_bit(MYXFS_AGSTATE_ALLOWS_INODES, &pag->pag_opstate);
		clear_bit(MYXFS_AGSTATE_PREFERS_METADATA, &pag->pag_opstate);
		return false;
	}

	set_bit(MYXFS_AGSTATE_ALLOWS_INODES, &pag->pag_opstate);
	if (pag_agno(pag) < max_metadata)
		set_bit(MYXFS_AGSTATE_PREFERS_METADATA, &pag->pag_opstate);
	else
		clear_bit(MYXFS_AGSTATE_PREFERS_METADATA, &pag->pag_opstate);
	return true;
}

/*
 * Set parameters for inode allocation heuristics, taking into account
 * filesystem size and inode32/inode64 mount options; i.e. specifically
 * whether or not MYXFS_FEAT_SMALL_INUMS is set.
 *
 * Inode allocation patterns are altered only if inode32 is requested
 * (MYXFS_FEAT_SMALL_INUMS), and the filesystem is sufficiently large.
 * If altered, MYXFS_OPSTATE_INODE32 is set as well.
 *
 * An agcount independent of that in the mount structure is provided
 * because in the growfs case, mp->m_sb.sb_agcount is not yet updated
 * to the potentially higher ag count.
 *
 * Returns the maximum AG index which may contain inodes.
 */
myxfs_agnumber_t
myxfs_set_inode_alloc(
	struct myxfs_mount *mp,
	myxfs_agnumber_t	agcount)
{
	myxfs_agnumber_t	index;
	myxfs_agnumber_t	maxagi = 0;
	myxfs_sb_t	*sbp = &mp->m_sb;
	myxfs_agnumber_t	max_metadata;
	myxfs_agino_t	agino;
	myxfs_ino_t	ino;

	/*
	 * Calculate how much should be reserved for inodes to meet
	 * the max inode percentage.  Used only for inode32.
	 */
	if (M_IGEO(mp)->maxicount) {
		uint64_t	icount;

		icount = sbp->sb_dblocks * sbp->sb_imax_pct;
		do_div(icount, 100);
		icount += sbp->sb_agblocks - 1;
		do_div(icount, sbp->sb_agblocks);
		max_metadata = icount;
	} else {
		max_metadata = agcount;
	}

	/* Get the last possible inode in the filesystem */
	agino =	MYXFS_AGB_TO_AGINO(mp, sbp->sb_agblocks - 1);
	ino = MYXFS_AGINO_TO_INO(mp, agcount - 1, agino);

	/*
	 * If user asked for no more than 32-bit inodes, and the fs is
	 * sufficiently large, set MYXFS_OPSTATE_INODE32 if we must alter
	 * the allocator to accommodate the request.
	 */
	if (myxfs_has_small_inums(mp) && ino > MYXFS_MAXINUMBER_32)
		myxfs_set_inode32(mp);
	else
		myxfs_clear_inode32(mp);

	for (index = 0; index < agcount; index++) {
		struct myxfs_perag	*pag;

		ino = MYXFS_AGINO_TO_INO(mp, index, agino);

		pag = myxfs_perag_get(mp, index);
		if (myxfs_set_inode_alloc_perag(pag, ino, max_metadata))
			maxagi++;
		myxfs_perag_put(pag);
	}

	return myxfs_is_inode32(mp) ? maxagi : agcount;
}

static int
myxfs_setup_dax_always(
	struct myxfs_mount	*mp)
{
	if (!mp->m_ddev_targp->bt_daxdev &&
	    (!mp->m_rtdev_targp || !mp->m_rtdev_targp->bt_daxdev)) {
		myxfs_alert(mp,
			"DAX unsupported by block device. Turning off DAX.");
		goto disable_dax;
	}

	if (mp->m_super->s_blocksize != PAGE_SIZE) {
		myxfs_alert(mp,
			"DAX not supported for blocksize. Turning off DAX.");
		goto disable_dax;
	}

	if (myxfs_has_reflink(mp) &&
	    bdev_is_partition(mp->m_ddev_targp->bt_bdev)) {
		myxfs_alert(mp,
			"DAX and reflink cannot work with multi-partitions!");
		return -EINVAL;
	}

	return 0;

disable_dax:
	myxfs_mount_set_dax_mode(mp, MYXFS_DAX_NEVER);
	return 0;
}

STATIC int
myxfs_blkdev_get(
	myxfs_mount_t		*mp,
	const char		*name,
	struct file		**bdev_filep)
{
	int			error = 0;

	*bdev_filep = bdev_file_open_by_path(name,
		BLK_OPEN_READ | BLK_OPEN_WRITE | BLK_OPEN_RESTRICT_WRITES,
		mp->m_super, &fs_holder_ops);
	if (IS_ERR(*bdev_filep)) {
		error = PTR_ERR(*bdev_filep);
		*bdev_filep = NULL;
		myxfs_warn(mp, "Invalid device [%s], error=%d", name, error);
	}

	return error;
}

STATIC void
myxfs_shutdown_devices(
	struct myxfs_mount	*mp)
{
	/*
	 * Udev is triggered whenever anyone closes a block device or unmounts
	 * a file systemm on a block device.
	 * The default udev rules invoke blkid to read the fs super and create
	 * symlinks to the bdev under /dev/disk.  For this, it uses buffered
	 * reads through the page cache.
	 *
	 * myxfs_db also uses buffered reads to examine metadata.  There is no
	 * coordination between myxfs_db and udev, which means that they can run
	 * concurrently.  Note there is no coordination between the kernel and
	 * blkid either.
	 *
	 * On a system with 64k pages, the page cache can cache the superblock
	 * and the root inode (and hence the root directory) with the same 64k
	 * page.  If udev spawns blkid after the mkfs and the system is busy
	 * enough that it is still running when myxfs_db starts up, they'll both
	 * read from the same page in the pagecache.
	 *
	 * The unmount writes updated inode metadata to disk directly.  The MYXFS
	 * buffer cache does not use the bdev pagecache, so it needs to
	 * invalidate that pagecache on unmount.  If the above scenario occurs,
	 * the pagecache no longer reflects what's on disk, myxfs_db reads the
	 * stale metadata, and fails to find /a.  Most of the time this succeeds
	 * because closing a bdev invalidates the page cache, but when processes
	 * race, everyone loses.
	 */
	if (mp->m_logdev_targp && mp->m_logdev_targp != mp->m_ddev_targp) {
		blkdev_issue_flush(mp->m_logdev_targp->bt_bdev);
		invalidate_bdev(mp->m_logdev_targp->bt_bdev);
	}
	if (mp->m_rtdev_targp) {
		blkdev_issue_flush(mp->m_rtdev_targp->bt_bdev);
		invalidate_bdev(mp->m_rtdev_targp->bt_bdev);
	}
	blkdev_issue_flush(mp->m_ddev_targp->bt_bdev);
	invalidate_bdev(mp->m_ddev_targp->bt_bdev);
}

/*
 * The file system configurations are:
 *	(1) device (partition) with data and internal log
 *	(2) logical volume with data and log subvolumes.
 *	(3) logical volume with data, log, and realtime subvolumes.
 *
 * We only have to handle opening the log and realtime volumes here if
 * they are present.  The data subvolume has already been opened by
 * get_sb_bdev() and is stored in sb->s_bdev.
 */
STATIC int
myxfs_open_devices(
	struct myxfs_mount	*mp)
{
	struct super_block	*sb = mp->m_super;
	struct block_device	*ddev = sb->s_bdev;
	struct file		*logdev_file = NULL, *rtdev_file = NULL;
	int			error;

	/*
	 * blkdev_put() can't be called under s_umount, see the comment
	 * in get_tree_bdev() for more details
	 */
	up_write(&sb->s_umount);

	/*
	 * Open real time and log devices - order is important.
	 */
	if (mp->m_logname) {
		error = myxfs_blkdev_get(mp, mp->m_logname, &logdev_file);
		if (error)
			goto out_relock;
	}

	if (mp->m_rtname) {
		error = myxfs_blkdev_get(mp, mp->m_rtname, &rtdev_file);
		if (error)
			goto out_close_logdev;

		if (file_bdev(rtdev_file) == ddev ||
		    (logdev_file &&
		     file_bdev(rtdev_file) == file_bdev(logdev_file))) {
			myxfs_warn(mp,
	"Cannot mount filesystem with identical rtdev and ddev/logdev.");
			error = -EINVAL;
			goto out_close_rtdev;
		}
	}

	/*
	 * Setup myxfs_mount buffer target pointers
	 */
	error = -ENOMEM;
	mp->m_ddev_targp = myxfs_alloc_buftarg(mp, sb->s_bdev_file);
	if (!mp->m_ddev_targp)
		goto out_close_rtdev;

	if (rtdev_file) {
		mp->m_rtdev_targp = myxfs_alloc_buftarg(mp, rtdev_file);
		if (!mp->m_rtdev_targp)
			goto out_free_ddev_targ;
	}

	if (logdev_file && file_bdev(logdev_file) != ddev) {
		mp->m_logdev_targp = myxfs_alloc_buftarg(mp, logdev_file);
		if (!mp->m_logdev_targp)
			goto out_free_rtdev_targ;
	} else {
		mp->m_logdev_targp = mp->m_ddev_targp;
		/* Handle won't be used, drop it */
		if (logdev_file)
			bdev_fput(logdev_file);
	}

	error = 0;
out_relock:
	down_write(&sb->s_umount);
	return error;

 out_free_rtdev_targ:
	if (mp->m_rtdev_targp)
		myxfs_free_buftarg(mp->m_rtdev_targp);
 out_free_ddev_targ:
	myxfs_free_buftarg(mp->m_ddev_targp);
 out_close_rtdev:
	 if (rtdev_file)
		bdev_fput(rtdev_file);
 out_close_logdev:
	if (logdev_file)
		bdev_fput(logdev_file);
	goto out_relock;
}

/*
 * Setup myxfs_mount buffer target pointers based on superblock
 */
STATIC int
myxfs_setup_devices(
	struct myxfs_mount	*mp)
{
	int			error;

	error = myxfs_setsize_buftarg(mp->m_ddev_targp, mp->m_sb.sb_sectsize);
	if (error)
		return error;

	if (mp->m_logdev_targp && mp->m_logdev_targp != mp->m_ddev_targp) {
		unsigned int	log_sector_size = BBSIZE;

		if (myxfs_has_sector(mp))
			log_sector_size = mp->m_sb.sb_logsectsize;
		error = myxfs_setsize_buftarg(mp->m_logdev_targp,
					    log_sector_size);
		if (error)
			return error;
	}
	if (mp->m_rtdev_targp) {
		error = myxfs_setsize_buftarg(mp->m_rtdev_targp,
					    mp->m_sb.sb_sectsize);
		if (error)
			return error;
	}

	return 0;
}

STATIC int
myxfs_init_mount_workqueues(
	struct myxfs_mount	*mp)
{
	mp->m_buf_workqueue = alloc_workqueue("myxfs-buf/%s",
			MYXFS_WQFLAGS(WQ_FREEZABLE | WQ_MEM_RECLAIM),
			1, mp->m_super->s_id);
	if (!mp->m_buf_workqueue)
		goto out;

	mp->m_unwritten_workqueue = alloc_workqueue("myxfs-conv/%s",
			MYXFS_WQFLAGS(WQ_FREEZABLE | WQ_MEM_RECLAIM),
			0, mp->m_super->s_id);
	if (!mp->m_unwritten_workqueue)
		goto out_destroy_buf;

	mp->m_reclaim_workqueue = alloc_workqueue("myxfs-reclaim/%s",
			MYXFS_WQFLAGS(WQ_FREEZABLE | WQ_MEM_RECLAIM),
			0, mp->m_super->s_id);
	if (!mp->m_reclaim_workqueue)
		goto out_destroy_unwritten;

	mp->m_blockgc_wq = alloc_workqueue("myxfs-blockgc/%s",
			MYXFS_WQFLAGS(WQ_UNBOUND | WQ_FREEZABLE | WQ_MEM_RECLAIM),
			0, mp->m_super->s_id);
	if (!mp->m_blockgc_wq)
		goto out_destroy_reclaim;

	mp->m_inodegc_wq = alloc_workqueue("myxfs-inodegc/%s",
			MYXFS_WQFLAGS(WQ_FREEZABLE | WQ_MEM_RECLAIM),
			1, mp->m_super->s_id);
	if (!mp->m_inodegc_wq)
		goto out_destroy_blockgc;

	mp->m_sync_workqueue = alloc_workqueue("myxfs-sync/%s",
			MYXFS_WQFLAGS(WQ_FREEZABLE), 0, mp->m_super->s_id);
	if (!mp->m_sync_workqueue)
		goto out_destroy_inodegc;

	return 0;

out_destroy_inodegc:
	destroy_workqueue(mp->m_inodegc_wq);
out_destroy_blockgc:
	destroy_workqueue(mp->m_blockgc_wq);
out_destroy_reclaim:
	destroy_workqueue(mp->m_reclaim_workqueue);
out_destroy_unwritten:
	destroy_workqueue(mp->m_unwritten_workqueue);
out_destroy_buf:
	destroy_workqueue(mp->m_buf_workqueue);
out:
	return -ENOMEM;
}

STATIC void
myxfs_destroy_mount_workqueues(
	struct myxfs_mount	*mp)
{
	destroy_workqueue(mp->m_sync_workqueue);
	destroy_workqueue(mp->m_blockgc_wq);
	destroy_workqueue(mp->m_inodegc_wq);
	destroy_workqueue(mp->m_reclaim_workqueue);
	destroy_workqueue(mp->m_unwritten_workqueue);
	destroy_workqueue(mp->m_buf_workqueue);
}

static void
myxfs_flush_inodes_worker(
	struct work_struct	*work)
{
	struct myxfs_mount	*mp = container_of(work, struct myxfs_mount,
						   m_flush_inodes_work);
	struct super_block	*sb = mp->m_super;

	if (down_read_trylock(&sb->s_umount)) {
		sync_inodes_sb(sb);
		up_read(&sb->s_umount);
	}
}

/*
 * Flush all dirty data to disk. Must not be called while holding an MYXFS_ILOCK
 * or a page lock. We use sync_inodes_sb() here to ensure we block while waiting
 * for IO to complete so that we effectively throttle multiple callers to the
 * rate at which IO is completing.
 */
void
myxfs_flush_inodes(
	struct myxfs_mount	*mp)
{
	/*
	 * If flush_work() returns true then that means we waited for a flush
	 * which was already in progress.  Don't bother running another scan.
	 */
	if (flush_work(&mp->m_flush_inodes_work))
		return;

	queue_work(mp->m_sync_workqueue, &mp->m_flush_inodes_work);
	flush_work(&mp->m_flush_inodes_work);
}

/* Catch misguided souls that try to use this interface on MYXFS */
STATIC struct inode *
myxfs_fs_alloc_inode(
	struct super_block	*sb)
{
	BUG();
	return NULL;
}

/*
 * Now that the generic code is guaranteed not to be accessing
 * the linux inode, we can inactivate and reclaim the inode.
 */
STATIC void
myxfs_fs_destroy_inode(
	struct inode		*inode)
{
	struct myxfs_inode	*ip = MYXFS_I(inode);

	trace_myxfs_destroy_inode(ip);

	ASSERT(!rwsem_is_locked(&inode->i_rwsem));
	MYXFS_STATS_INC(ip->i_mount, vn_rele);
	MYXFS_STATS_INC(ip->i_mount, vn_remove);
	myxfs_inode_mark_reclaimable(ip);
}

static void
myxfs_fs_dirty_inode(
	struct inode			*inode,
	int				flags)
{
	struct myxfs_inode		*ip = MYXFS_I(inode);
	struct myxfs_mount		*mp = ip->i_mount;
	struct myxfs_trans		*tp;

	if (!(inode->i_sb->s_flags & SB_LAZYTIME))
		return;

	/*
	 * Only do the timestamp update if the inode is dirty (I_DIRTY_SYNC)
	 * and has dirty timestamp (I_DIRTY_TIME). I_DIRTY_TIME can be passed
	 * in flags possibly together with I_DIRTY_SYNC.
	 */
	if ((flags & ~I_DIRTY_TIME) != I_DIRTY_SYNC || !(flags & I_DIRTY_TIME))
		return;

	if (myxfs_trans_alloc(mp, &M_RES(mp)->tr_fsyncts, 0, 0, 0, &tp))
		return;
	myxfs_ilock(ip, MYXFS_ILOCK_EXCL);
	myxfs_trans_ijoin(tp, ip, MYXFS_ILOCK_EXCL);
	myxfs_trans_log_inode(tp, ip, MYXFS_ILOG_TIMESTAMP);
	myxfs_trans_commit(tp);
}

/*
 * Slab object creation initialisation for the MYXFS inode.
 * This covers only the idempotent fields in the MYXFS inode;
 * all other fields need to be initialised on allocation
 * from the slab. This avoids the need to repeatedly initialise
 * fields in the myxfs inode that left in the initialise state
 * when freeing the inode.
 */
STATIC void
myxfs_fs_inode_init_once(
	void			*inode)
{
	struct myxfs_inode	*ip = inode;

	memset(ip, 0, sizeof(struct myxfs_inode));

	/* vfs inode */
	inode_init_once(VFS_I(ip));

	/* myxfs inode */
	atomic_set(&ip->i_pincount, 0);
	spin_lock_init(&ip->i_flags_lock);
	init_rwsem(&ip->i_lock);
}

/*
 * We do an unlocked check for MYXFS_IDONTCACHE here because we are already
 * serialised against cache hits here via the inode->i_lock and igrab() in
 * myxfs_iget_cache_hit(). Hence a lookup that might clear this flag will not be
 * racing with us, and it avoids needing to grab a spinlock here for every inode
 * we drop the final reference on.
 */
STATIC int
myxfs_fs_drop_inode(
	struct inode		*inode)
{
	struct myxfs_inode	*ip = MYXFS_I(inode);

	/*
	 * If this unlinked inode is in the middle of recovery, don't
	 * drop the inode just yet; log recovery will take care of
	 * that.  See the comment for this inode flag.
	 */
	if (ip->i_flags & MYXFS_IRECOVERY) {
		ASSERT(xlog_recovery_needed(ip->i_mount->m_log));
		return 0;
	}

	return generic_drop_inode(inode);
}

static void
myxfs_mount_free(
	struct myxfs_mount	*mp)
{
	debugfs_remove(mp->m_debugfs);

	/*
	 * Free the buftargs here because blkdev_put needs to be called outside
	 * of sb->s_umount, which is held around the call to ->put_super.
	 */
	if (mp->m_logdev_targp && mp->m_logdev_targp != mp->m_ddev_targp)
		myxfs_free_buftarg(mp->m_logdev_targp);
	if (mp->m_rtdev_targp)
		myxfs_free_buftarg(mp->m_rtdev_targp);
	if (mp->m_ddev_targp)
		myxfs_free_buftarg(mp->m_ddev_targp);

	kfree(mp->m_rtname);
	kfree(mp->m_logname);
	kfree(mp);
}

STATIC int
myxfs_fs_sync_fs(
	struct super_block	*sb,
	int			wait)
{
	struct myxfs_mount	*mp = MYXFS_M(sb);
	int			error;

	trace_myxfs_fs_sync_fs(mp, __return_address);

	/*
	 * Doing anything during the async pass would be counterproductive.
	 */
	if (!wait)
		return 0;

	error = myxfs_log_force(mp, MYXFS_LOG_SYNC);
	if (error)
		return error;

	if (laptop_mode) {
		/*
		 * The disk must be active because we're syncing.
		 * We schedule log work now (now that the disk is
		 * active) instead of later (when it might not be).
		 */
		flush_delayed_work(&mp->m_log->l_work);
	}

	/*
	 * If we are called with page faults frozen out, it means we are about
	 * to freeze the transaction subsystem. Take the opportunity to shut
	 * down inodegc because once SB_FREEZE_FS is set it's too late to
	 * prevent inactivation races with freeze. The fs doesn't get called
	 * again by the freezing process until after SB_FREEZE_FS has been set,
	 * so it's now or never.  Same logic applies to speculative allocation
	 * garbage collection.
	 *
	 * We don't care if this is a normal syncfs call that does this or
	 * freeze that does this - we can run this multiple times without issue
	 * and we won't race with a restart because a restart can only occur
	 * when the state is either SB_FREEZE_FS or SB_FREEZE_COMPLETE.
	 */
	if (sb->s_writers.frozen == SB_FREEZE_PAGEFAULT) {
		myxfs_inodegc_stop(mp);
		myxfs_blockgc_stop(mp);
	}

	return 0;
}

STATIC int
myxfs_fs_statfs(
	struct dentry		*dentry,
	struct kstatfs		*statp)
{
	struct myxfs_mount	*mp = MYXFS_M(dentry->d_sb);
	myxfs_sb_t		*sbp = &mp->m_sb;
	struct myxfs_inode	*ip = MYXFS_I(d_inode(dentry));
	uint64_t		fakeinos, id;
	uint64_t		icount;
	uint64_t		ifree;
	uint64_t		fdblocks;
	myxfs_extlen_t		lsize;
	int64_t			ffree;

	/*
	 * Expedite background inodegc but don't wait. We do not want to block
	 * here waiting hours for a billion extent file to be truncated.
	 */
	myxfs_inodegc_push(mp);

	statp->f_type = XFS_SUPER_MAGIC;
	statp->f_namelen = MAXNAMELEN - 1;

	id = huge_encode_dev(mp->m_ddev_targp->bt_dev);
	statp->f_fsid = u64_to_fsid(id);

	icount = percpu_counter_sum(&mp->m_icount);
	ifree = percpu_counter_sum(&mp->m_ifree);
	fdblocks = percpu_counter_sum(&mp->m_fdblocks);

	spin_lock(&mp->m_sb_lock);
	statp->f_bsize = sbp->sb_blocksize;
	lsize = sbp->sb_logstart ? sbp->sb_logblocks : 0;
	statp->f_blocks = sbp->sb_dblocks - lsize;
	spin_unlock(&mp->m_sb_lock);

	/* make sure statp->f_bfree does not underflow */
	statp->f_bfree = max_t(int64_t, 0,
				fdblocks - myxfs_fdblocks_unavailable(mp));
	statp->f_bavail = statp->f_bfree;

	fakeinos = MYXFS_FSB_TO_INO(mp, statp->f_bfree);
	statp->f_files = min(icount + fakeinos, (uint64_t)MYXFS_MAXINUMBER);
	if (M_IGEO(mp)->maxicount)
		statp->f_files = min_t(typeof(statp->f_files),
					statp->f_files,
					M_IGEO(mp)->maxicount);

	/* If sb_icount overshot maxicount, report actual allocation */
	statp->f_files = max_t(typeof(statp->f_files),
					statp->f_files,
					sbp->sb_icount);

	/* make sure statp->f_ffree does not underflow */
	ffree = statp->f_files - (icount - ifree);
	statp->f_ffree = max_t(int64_t, ffree, 0);

	if (MYXFS_IS_REALTIME_MOUNT(mp) &&
	    (ip->i_diflags & (MYXFS_DIFLAG_RTINHERIT | MYXFS_DIFLAG_REALTIME))) {
		s64	freertx;

		statp->f_blocks = sbp->sb_rblocks;
		freertx = percpu_counter_sum_positive(&mp->m_frextents);
		statp->f_bavail = statp->f_bfree =
			myxfs_rtbxlen_to_blen(mp, freertx);
	}

	if ((ip->i_diflags & MYXFS_DIFLAG_PROJINHERIT) &&
	    ((mp->m_qflags & (MYXFS_PQUOTA_ACCT|MYXFS_PQUOTA_ENFD))) ==
			      (MYXFS_PQUOTA_ACCT|MYXFS_PQUOTA_ENFD))
		myxfs_qm_statvfs(ip, statp);

	return 0;
}

STATIC void
myxfs_save_resvblks(struct myxfs_mount *mp)
{
	mp->m_resblks_save = mp->m_resblks;
	myxfs_reserve_blocks(mp, 0);
}

STATIC void
myxfs_restore_resvblks(struct myxfs_mount *mp)
{
	uint64_t resblks;

	if (mp->m_resblks_save) {
		resblks = mp->m_resblks_save;
		mp->m_resblks_save = 0;
	} else
		resblks = myxfs_default_resblks(mp);

	myxfs_reserve_blocks(mp, resblks);
}

/*
 * Second stage of a freeze. The data is already frozen so we only
 * need to take care of the metadata. Once that's done sync the superblock
 * to the log to dirty it in case of a crash while frozen. This ensures that we
 * will recover the unlinked inode lists on the next mount.
 */
STATIC int
myxfs_fs_freeze(
	struct super_block	*sb)
{
	struct myxfs_mount	*mp = MYXFS_M(sb);
	unsigned int		flags;
	int			ret;

	/*
	 * The filesystem is now frozen far enough that memory reclaim
	 * cannot safely operate on the filesystem. Hence we need to
	 * set a GFP_NOFS context here to avoid recursion deadlocks.
	 */
	flags = memalloc_nofs_save();
	myxfs_save_resvblks(mp);
	ret = myxfs_log_quiesce(mp);
	memalloc_nofs_restore(flags);

	/*
	 * For read-write filesystems, we need to restart the inodegc on error
	 * because we stopped it at SB_FREEZE_PAGEFAULT level and a thaw is not
	 * going to be run to restart it now.  We are at SB_FREEZE_FS level
	 * here, so we can restart safely without racing with a stop in
	 * myxfs_fs_sync_fs().
	 */
	if (ret && !myxfs_is_readonly(mp)) {
		myxfs_blockgc_start(mp);
		myxfs_inodegc_start(mp);
	}

	return ret;
}

STATIC int
myxfs_fs_unfreeze(
	struct super_block	*sb)
{
	struct myxfs_mount	*mp = MYXFS_M(sb);

	myxfs_restore_resvblks(mp);
	myxfs_log_work_queue(mp);

	/*
	 * Don't reactivate the inodegc worker on a readonly filesystem because
	 * inodes are sent directly to reclaim.  Don't reactivate the blockgc
	 * worker because there are no speculative preallocations on a readonly
	 * filesystem.
	 */
	if (!myxfs_is_readonly(mp)) {
		myxfs_blockgc_start(mp);
		myxfs_inodegc_start(mp);
	}

	return 0;
}

/*
 * This function fills in myxfs_mount_t fields based on mount args.
 * Note: the superblock _has_ now been read in.
 */
STATIC int
myxfs_finish_flags(
	struct myxfs_mount	*mp)
{
	/* Fail a mount where the logbuf is smaller than the log stripe */
	if (myxfs_has_logv2(mp)) {
		if (mp->m_logbsize <= 0 &&
		    mp->m_sb.sb_logsunit > XLOG_BIG_RECORD_BSIZE) {
			mp->m_logbsize = mp->m_sb.sb_logsunit;
		} else if (mp->m_logbsize > 0 &&
			   mp->m_logbsize < mp->m_sb.sb_logsunit) {
			myxfs_warn(mp,
		"logbuf size must be greater than or equal to log stripe size");
			return -EINVAL;
		}
	} else {
		/* Fail a mount if the logbuf is larger than 32K */
		if (mp->m_logbsize > XLOG_BIG_RECORD_BSIZE) {
			myxfs_warn(mp,
		"logbuf size for version 1 logs must be 16K or 32K");
			return -EINVAL;
		}
	}

	/*
	 * V5 filesystems always use attr2 format for attributes.
	 */
	if (myxfs_has_crc(mp) && myxfs_has_noattr2(mp)) {
		myxfs_warn(mp, "Cannot mount a V5 filesystem as noattr2. "
			     "attr2 is always enabled for V5 filesystems.");
		return -EINVAL;
	}

	/*
	 * prohibit r/w mounts of read-only filesystems
	 */
	if ((mp->m_sb.sb_flags & MYXFS_SBF_READONLY) && !myxfs_is_readonly(mp)) {
		myxfs_warn(mp,
			"cannot mount a read-only filesystem as read-write");
		return -EROFS;
	}

	if ((mp->m_qflags & MYXFS_GQUOTA_ACCT) &&
	    (mp->m_qflags & MYXFS_PQUOTA_ACCT) &&
	    !myxfs_has_pquotino(mp)) {
		myxfs_warn(mp,
		  "Super block does not support project and group quota together");
		return -EINVAL;
	}

	return 0;
}

static int
myxfs_init_percpu_counters(
	struct myxfs_mount	*mp)
{
	int		error;

	error = percpu_counter_init(&mp->m_icount, 0, GFP_KERNEL);
	if (error)
		return -ENOMEM;

	error = percpu_counter_init(&mp->m_ifree, 0, GFP_KERNEL);
	if (error)
		goto free_icount;

	error = percpu_counter_init(&mp->m_fdblocks, 0, GFP_KERNEL);
	if (error)
		goto free_ifree;

	error = percpu_counter_init(&mp->m_delalloc_blks, 0, GFP_KERNEL);
	if (error)
		goto free_fdblocks;

	error = percpu_counter_init(&mp->m_delalloc_rtextents, 0, GFP_KERNEL);
	if (error)
		goto free_delalloc;

	error = percpu_counter_init(&mp->m_frextents, 0, GFP_KERNEL);
	if (error)
		goto free_delalloc_rt;

	return 0;

free_delalloc_rt:
	percpu_counter_destroy(&mp->m_delalloc_rtextents);
free_delalloc:
	percpu_counter_destroy(&mp->m_delalloc_blks);
free_fdblocks:
	percpu_counter_destroy(&mp->m_fdblocks);
free_ifree:
	percpu_counter_destroy(&mp->m_ifree);
free_icount:
	percpu_counter_destroy(&mp->m_icount);
	return -ENOMEM;
}

void
myxfs_reinit_percpu_counters(
	struct myxfs_mount	*mp)
{
	percpu_counter_set(&mp->m_icount, mp->m_sb.sb_icount);
	percpu_counter_set(&mp->m_ifree, mp->m_sb.sb_ifree);
	percpu_counter_set(&mp->m_fdblocks, mp->m_sb.sb_fdblocks);
	percpu_counter_set(&mp->m_frextents, mp->m_sb.sb_frextents);
}

static void
myxfs_destroy_percpu_counters(
	struct myxfs_mount	*mp)
{
	percpu_counter_destroy(&mp->m_icount);
	percpu_counter_destroy(&mp->m_ifree);
	percpu_counter_destroy(&mp->m_fdblocks);
	ASSERT(myxfs_is_shutdown(mp) ||
	       percpu_counter_sum(&mp->m_delalloc_rtextents) == 0);
	percpu_counter_destroy(&mp->m_delalloc_rtextents);
	ASSERT(myxfs_is_shutdown(mp) ||
	       percpu_counter_sum(&mp->m_delalloc_blks) == 0);
	percpu_counter_destroy(&mp->m_delalloc_blks);
	percpu_counter_destroy(&mp->m_frextents);
}

static int
myxfs_inodegc_init_percpu(
	struct myxfs_mount	*mp)
{
	struct myxfs_inodegc	*gc;
	int			cpu;

	mp->m_inodegc = alloc_percpu(struct myxfs_inodegc);
	if (!mp->m_inodegc)
		return -ENOMEM;

	for_each_possible_cpu(cpu) {
		gc = per_cpu_ptr(mp->m_inodegc, cpu);
		gc->cpu = cpu;
		gc->mp = mp;
		init_llist_head(&gc->list);
		gc->items = 0;
		gc->error = 0;
		INIT_DELAYED_WORK(&gc->work, myxfs_inodegc_worker);
	}
	return 0;
}

static void
myxfs_inodegc_free_percpu(
	struct myxfs_mount	*mp)
{
	if (!mp->m_inodegc)
		return;
	free_percpu(mp->m_inodegc);
}

static void
myxfs_fs_put_super(
	struct super_block	*sb)
{
	struct myxfs_mount	*mp = MYXFS_M(sb);

	myxfs_notice(mp, "Unmounting Filesystem %pU", &mp->m_sb.sb_uuid);
	myxfs_filestream_unmount(mp);
	myxfs_unmountfs(mp);

	myxfs_rtmount_freesb(mp);
	myxfs_freesb(mp);
	xchk_mount_stats_free(mp);
	free_percpu(mp->m_stats.xs_stats);
	myxfs_inodegc_free_percpu(mp);
	myxfs_destroy_percpu_counters(mp);
	myxfs_destroy_mount_workqueues(mp);
	myxfs_shutdown_devices(mp);
}

static long
myxfs_fs_nr_cached_objects(
	struct super_block	*sb,
	struct shrink_control	*sc)
{
	/* Paranoia: catch incorrect calls during mount setup or teardown */
	if (WARN_ON_ONCE(!sb->s_fs_info))
		return 0;
	return myxfs_reclaim_inodes_count(MYXFS_M(sb));
}

static long
myxfs_fs_free_cached_objects(
	struct super_block	*sb,
	struct shrink_control	*sc)
{
	return myxfs_reclaim_inodes_nr(MYXFS_M(sb), sc->nr_to_scan);
}

static void
myxfs_fs_shutdown(
	struct super_block	*sb)
{
	myxfs_force_shutdown(MYXFS_M(sb), SHUTDOWN_DEVICE_REMOVED);
}

static const struct super_operations myxfs_super_operations = {
	.alloc_inode		= myxfs_fs_alloc_inode,
	.destroy_inode		= myxfs_fs_destroy_inode,
	.dirty_inode		= myxfs_fs_dirty_inode,
	.drop_inode		= myxfs_fs_drop_inode,
	.put_super		= myxfs_fs_put_super,
	.sync_fs		= myxfs_fs_sync_fs,
	.freeze_fs		= myxfs_fs_freeze,
	.unfreeze_fs		= myxfs_fs_unfreeze,
	.statfs			= myxfs_fs_statfs,
	.show_options		= myxfs_fs_show_options,
	.nr_cached_objects	= myxfs_fs_nr_cached_objects,
	.free_cached_objects	= myxfs_fs_free_cached_objects,
	.shutdown		= myxfs_fs_shutdown,
};

static int
suffix_kstrtoint(
	const char	*s,
	unsigned int	base,
	int		*res)
{
	int		last, shift_left_factor = 0, _res;
	char		*value;
	int		ret = 0;

	value = kstrdup(s, GFP_KERNEL);
	if (!value)
		return -ENOMEM;

	last = strlen(value) - 1;
	if (value[last] == 'K' || value[last] == 'k') {
		shift_left_factor = 10;
		value[last] = '\0';
	}
	if (value[last] == 'M' || value[last] == 'm') {
		shift_left_factor = 20;
		value[last] = '\0';
	}
	if (value[last] == 'G' || value[last] == 'g') {
		shift_left_factor = 30;
		value[last] = '\0';
	}

	if (kstrtoint(value, base, &_res))
		ret = -EINVAL;
	kfree(value);
	*res = _res << shift_left_factor;
	return ret;
}

static inline void
myxfs_fs_warn_deprecated(
	struct fs_context	*fc,
	struct fs_parameter	*param,
	uint64_t		flag,
	bool			value)
{
	/* Don't print the warning if reconfiguring and current mount point
	 * already had the flag set
	 */
	if ((fc->purpose & FS_CONTEXT_FOR_RECONFIGURE) &&
            !!(MYXFS_M(fc->root->d_sb)->m_features & flag) == value)
		return;
	myxfs_warn(fc->s_fs_info, "%s mount option is deprecated.", param->key);
}

/*
 * Set mount state from a mount option.
 *
 * NOTE: mp->m_super is NULL here!
 */
static int
myxfs_fs_parse_param(
	struct fs_context	*fc,
	struct fs_parameter	*param)
{
	struct myxfs_mount	*parsing_mp = fc->s_fs_info;
	struct fs_parse_result	result;
	int			size = 0;
	int			opt;

	BUILD_BUG_ON(MYXFS_QFLAGS_MNTOPTS & MYXFS_MOUNT_QUOTA_ALL);

	opt = fs_parse(fc, myxfs_fs_parameters, param, &result);
	if (opt < 0)
		return opt;

	switch (opt) {
	case Opt_logbufs:
		parsing_mp->m_logbufs = result.uint_32;
		return 0;
	case Opt_logbsize:
		if (suffix_kstrtoint(param->string, 10, &parsing_mp->m_logbsize))
			return -EINVAL;
		return 0;
	case Opt_logdev:
		kfree(parsing_mp->m_logname);
		parsing_mp->m_logname = kstrdup(param->string, GFP_KERNEL);
		if (!parsing_mp->m_logname)
			return -ENOMEM;
		return 0;
	case Opt_rtdev:
		kfree(parsing_mp->m_rtname);
		parsing_mp->m_rtname = kstrdup(param->string, GFP_KERNEL);
		if (!parsing_mp->m_rtname)
			return -ENOMEM;
		return 0;
	case Opt_allocsize:
		if (suffix_kstrtoint(param->string, 10, &size))
			return -EINVAL;
		parsing_mp->m_allocsize_log = ffs(size) - 1;
		parsing_mp->m_features |= MYXFS_FEAT_ALLOCSIZE;
		return 0;
	case Opt_grpid:
	case Opt_bsdgroups:
		parsing_mp->m_features |= MYXFS_FEAT_GRPID;
		return 0;
	case Opt_nogrpid:
	case Opt_sysvgroups:
		parsing_mp->m_features &= ~MYXFS_FEAT_GRPID;
		return 0;
	case Opt_wsync:
		parsing_mp->m_features |= MYXFS_FEAT_WSYNC;
		return 0;
	case Opt_norecovery:
		parsing_mp->m_features |= MYXFS_FEAT_NORECOVERY;
		return 0;
	case Opt_noalign:
		parsing_mp->m_features |= MYXFS_FEAT_NOALIGN;
		return 0;
	case Opt_swalloc:
		parsing_mp->m_features |= MYXFS_FEAT_SWALLOC;
		return 0;
	case Opt_sunit:
		parsing_mp->m_dalign = result.uint_32;
		return 0;
	case Opt_swidth:
		parsing_mp->m_swidth = result.uint_32;
		return 0;
	case Opt_inode32:
		parsing_mp->m_features |= MYXFS_FEAT_SMALL_INUMS;
		return 0;
	case Opt_inode64:
		parsing_mp->m_features &= ~MYXFS_FEAT_SMALL_INUMS;
		return 0;
	case Opt_nouuid:
		parsing_mp->m_features |= MYXFS_FEAT_NOUUID;
		return 0;
	case Opt_largeio:
		parsing_mp->m_features |= MYXFS_FEAT_LARGE_IOSIZE;
		return 0;
	case Opt_nolargeio:
		parsing_mp->m_features &= ~MYXFS_FEAT_LARGE_IOSIZE;
		return 0;
	case Opt_filestreams:
		parsing_mp->m_features |= MYXFS_FEAT_FILESTREAMS;
		return 0;
	case Opt_noquota:
		parsing_mp->m_qflags &= ~MYXFS_ALL_QUOTA_ACCT;
		parsing_mp->m_qflags &= ~MYXFS_ALL_QUOTA_ENFD;
		parsing_mp->m_qflags |= MYXFS_QFLAGS_MNTOPTS;
		return 0;
	case Opt_quota:
	case Opt_uquota:
	case Opt_usrquota:
		parsing_mp->m_qflags |= (MYXFS_UQUOTA_ACCT | MYXFS_UQUOTA_ENFD);
		parsing_mp->m_qflags |= MYXFS_QFLAGS_MNTOPTS;
		return 0;
	case Opt_qnoenforce:
	case Opt_uqnoenforce:
		parsing_mp->m_qflags |= MYXFS_UQUOTA_ACCT;
		parsing_mp->m_qflags &= ~MYXFS_UQUOTA_ENFD;
		parsing_mp->m_qflags |= MYXFS_QFLAGS_MNTOPTS;
		return 0;
	case Opt_pquota:
	case Opt_prjquota:
		parsing_mp->m_qflags |= (MYXFS_PQUOTA_ACCT | MYXFS_PQUOTA_ENFD);
		parsing_mp->m_qflags |= MYXFS_QFLAGS_MNTOPTS;
		return 0;
	case Opt_pqnoenforce:
		parsing_mp->m_qflags |= MYXFS_PQUOTA_ACCT;
		parsing_mp->m_qflags &= ~MYXFS_PQUOTA_ENFD;
		parsing_mp->m_qflags |= MYXFS_QFLAGS_MNTOPTS;
		return 0;
	case Opt_gquota:
	case Opt_grpquota:
		parsing_mp->m_qflags |= (MYXFS_GQUOTA_ACCT | MYXFS_GQUOTA_ENFD);
		parsing_mp->m_qflags |= MYXFS_QFLAGS_MNTOPTS;
		return 0;
	case Opt_gqnoenforce:
		parsing_mp->m_qflags |= MYXFS_GQUOTA_ACCT;
		parsing_mp->m_qflags &= ~MYXFS_GQUOTA_ENFD;
		parsing_mp->m_qflags |= MYXFS_QFLAGS_MNTOPTS;
		return 0;
	case Opt_discard:
		parsing_mp->m_features |= MYXFS_FEAT_DISCARD;
		return 0;
	case Opt_nodiscard:
		parsing_mp->m_features &= ~MYXFS_FEAT_DISCARD;
		return 0;
#ifdef CONFIG_FS_DAX
	case Opt_dax:
		myxfs_mount_set_dax_mode(parsing_mp, MYXFS_DAX_ALWAYS);
		return 0;
	case Opt_dax_enum:
		myxfs_mount_set_dax_mode(parsing_mp, result.uint_32);
		return 0;
#endif
	/* Following mount options will be removed in September 2025 */
	case Opt_ikeep:
		myxfs_fs_warn_deprecated(fc, param, MYXFS_FEAT_IKEEP, true);
		parsing_mp->m_features |= MYXFS_FEAT_IKEEP;
		return 0;
	case Opt_noikeep:
		myxfs_fs_warn_deprecated(fc, param, MYXFS_FEAT_IKEEP, false);
		parsing_mp->m_features &= ~MYXFS_FEAT_IKEEP;
		return 0;
	case Opt_attr2:
		myxfs_fs_warn_deprecated(fc, param, MYXFS_FEAT_ATTR2, true);
		parsing_mp->m_features |= MYXFS_FEAT_ATTR2;
		return 0;
	case Opt_noattr2:
		myxfs_fs_warn_deprecated(fc, param, MYXFS_FEAT_NOATTR2, true);
		parsing_mp->m_features |= MYXFS_FEAT_NOATTR2;
		return 0;
	default:
		myxfs_warn(parsing_mp, "unknown mount option [%s].", param->key);
		return -EINVAL;
	}

	return 0;
}

static int
myxfs_fs_validate_params(
	struct myxfs_mount	*mp)
{
	/* No recovery flag requires a read-only mount */
	if (myxfs_has_norecovery(mp) && !myxfs_is_readonly(mp)) {
		myxfs_warn(mp, "no-recovery mounts must be read-only.");
		return -EINVAL;
	}

	/*
	 * We have not read the superblock at this point, so only the attr2
	 * mount option can set the attr2 feature by this stage.
	 */
	if (myxfs_has_attr2(mp) && myxfs_has_noattr2(mp)) {
		myxfs_warn(mp, "attr2 and noattr2 cannot both be specified.");
		return -EINVAL;
	}


	if (myxfs_has_noalign(mp) && (mp->m_dalign || mp->m_swidth)) {
		myxfs_warn(mp,
	"sunit and swidth options incompatible with the noalign option");
		return -EINVAL;
	}

	if (!IS_ENABLED(CONFIG_XFS_QUOTA) &&
	    (mp->m_qflags & ~MYXFS_QFLAGS_MNTOPTS)) {
		myxfs_warn(mp, "quota support not available in this kernel.");
		return -EINVAL;
	}

	if ((mp->m_dalign && !mp->m_swidth) ||
	    (!mp->m_dalign && mp->m_swidth)) {
		myxfs_warn(mp, "sunit and swidth must be specified together");
		return -EINVAL;
	}

	if (mp->m_dalign && (mp->m_swidth % mp->m_dalign != 0)) {
		myxfs_warn(mp,
	"stripe width (%d) must be a multiple of the stripe unit (%d)",
			mp->m_swidth, mp->m_dalign);
		return -EINVAL;
	}

	if (mp->m_logbufs != -1 &&
	    mp->m_logbufs != 0 &&
	    (mp->m_logbufs < XLOG_MIN_ICLOGS ||
	     mp->m_logbufs > XLOG_MAX_ICLOGS)) {
		myxfs_warn(mp, "invalid logbufs value: %d [not %d-%d]",
			mp->m_logbufs, XLOG_MIN_ICLOGS, XLOG_MAX_ICLOGS);
		return -EINVAL;
	}

	if (mp->m_logbsize != -1 &&
	    mp->m_logbsize !=  0 &&
	    (mp->m_logbsize < XLOG_MIN_RECORD_BSIZE ||
	     mp->m_logbsize > XLOG_MAX_RECORD_BSIZE ||
	     !is_power_of_2(mp->m_logbsize))) {
		myxfs_warn(mp,
			"invalid logbufsize: %d [not 16k,32k,64k,128k or 256k]",
			mp->m_logbsize);
		return -EINVAL;
	}

	if (myxfs_has_allocsize(mp) &&
	    (mp->m_allocsize_log > MYXFS_MAX_IO_LOG ||
	     mp->m_allocsize_log < MYXFS_MIN_IO_LOG)) {
		myxfs_warn(mp, "invalid log iosize: %d [not %d-%d]",
			mp->m_allocsize_log, MYXFS_MIN_IO_LOG, MYXFS_MAX_IO_LOG);
		return -EINVAL;
	}

	return 0;
}

struct dentry *
myxfs_debugfs_mkdir(
	const char	*name,
	struct dentry	*parent)
{
	struct dentry	*child;

	/* Apparently we're expected to ignore error returns?? */
	child = debugfs_create_dir(name, parent);
	if (IS_ERR(child))
		return NULL;

	return child;
}

static int
myxfs_fs_fill_super(
	struct super_block	*sb,
	struct fs_context	*fc)
{
	struct myxfs_mount	*mp = sb->s_fs_info;
	struct inode		*root;
	int			flags = 0, error;

	mp->m_super = sb;

	/*
	 * Copy VFS mount flags from the context now that all parameter parsing
	 * is guaranteed to have been completed by either the old mount API or
	 * the newer fsopen/fsconfig API.
	 */
	if (fc->sb_flags & SB_RDONLY)
		myxfs_set_readonly(mp);
	if (fc->sb_flags & SB_DIRSYNC)
		mp->m_features |= MYXFS_FEAT_DIRSYNC;
	if (fc->sb_flags & SB_SYNCHRONOUS)
		mp->m_features |= MYXFS_FEAT_WSYNC;

	error = myxfs_fs_validate_params(mp);
	if (error)
		return error;

	if (!sb_min_blocksize(sb, BBSIZE)) {
		myxfs_err(mp, "unable to set blocksize");
		return -EINVAL;
	}
	sb->s_xattr = myxfs_xattr_handlers;
	sb->s_export_op = &myxfs_export_operations;
#ifdef CONFIG_XFS_QUOTA
	sb->s_qcop = &myxfs_quotactl_operations;
	sb->s_quota_types = QTYPE_MASK_USR | QTYPE_MASK_GRP | QTYPE_MASK_PRJ;
#endif
	sb->s_op = &myxfs_super_operations;

	/*
	 * Delay mount work if the debug hook is set. This is debug
	 * instrumention to coordinate simulation of myxfs mount failures with
	 * VFS superblock operations
	 */
	if (myxfs_globals.mount_delay) {
		myxfs_notice(mp, "Delaying mount for %d seconds.",
			myxfs_globals.mount_delay);
		msleep(myxfs_globals.mount_delay * 1000);
	}

	if (fc->sb_flags & SB_SILENT)
		flags |= MYXFS_MFSI_QUIET;

	error = myxfs_open_devices(mp);
	if (error)
		return error;

	if (myxfs_debugfs) {
		mp->m_debugfs = myxfs_debugfs_mkdir(mp->m_super->s_id,
						  myxfs_debugfs);
	} else {
		mp->m_debugfs = NULL;
	}

	error = myxfs_init_mount_workqueues(mp);
	if (error)
		goto out_shutdown_devices;

	error = myxfs_init_percpu_counters(mp);
	if (error)
		goto out_destroy_workqueues;

	error = myxfs_inodegc_init_percpu(mp);
	if (error)
		goto out_destroy_counters;

	/* Allocate stats memory before we do operations that might use it */
	mp->m_stats.xs_stats = alloc_percpu(struct myxfsstats);
	if (!mp->m_stats.xs_stats) {
		error = -ENOMEM;
		goto out_destroy_inodegc;
	}

	error = xchk_mount_stats_alloc(mp);
	if (error)
		goto out_free_stats;

	error = myxfs_readsb(mp, flags);
	if (error)
		goto out_free_scrub_stats;

	error = myxfs_finish_flags(mp);
	if (error)
		goto out_free_sb;

	error = myxfs_setup_devices(mp);
	if (error)
		goto out_free_sb;

	/*
	 * V4 support is undergoing deprecation.
	 *
	 * Note: this has to use an open coded m_features check as myxfs_has_crc
	 * always returns false for !CONFIG_XFS_SUPPORT_V4.
	 */
	if (!(mp->m_features & MYXFS_FEAT_CRC)) {
		if (!IS_ENABLED(CONFIG_XFS_SUPPORT_V4)) {
			myxfs_warn(mp,
	"Deprecated V4 format (crc=0) not supported by kernel.");
			error = -EINVAL;
			goto out_free_sb;
		}
		myxfs_warn_once(mp,
	"Deprecated V4 format (crc=0) will not be supported beginning with RHEL10");
	}

	/* ASCII case insensitivity is undergoing deprecation. */
	if (myxfs_has_asciici(mp)) {
#ifdef CONFIG_XFS_SUPPORT_ASCII_CI
		myxfs_warn_once(mp,
	"Deprecated ASCII case-insensitivity feature (ascii-ci=1) will not be supported in RHEL10 forward.");
#else
		myxfs_warn(mp,
	"Deprecated ASCII case-insensitivity feature (ascii-ci=1) not supported by kernel.");
		error = -EINVAL;
		goto out_free_sb;
#endif
	}

	/*
	 * Filesystem claims it needs repair, so refuse the mount unless
	 * norecovery is also specified, in which case the filesystem can
	 * be mounted with no risk of further damage.
	 */
	if (myxfs_has_needsrepair(mp) && !myxfs_has_norecovery(mp)) {
		myxfs_warn(mp, "Filesystem needs repair.  Please run myxfs_repair.");
		error = -EFSCORRUPTED;
		goto out_free_sb;
	}

	/*
	 * Don't touch the filesystem if a user tool thinks it owns the primary
	 * superblock.  mkfs doesn't clear the flag from secondary supers, so
	 * we don't check them at all.
	 */
	if (mp->m_sb.sb_inprogress) {
		myxfs_warn(mp, "Offline file system operation in progress!");
		error = -EFSCORRUPTED;
		goto out_free_sb;
	}

	/*
	 * Until this is fixed only page-sized or smaller data blocks work.
	 */
	if (mp->m_sb.sb_blocksize > PAGE_SIZE) {
		myxfs_warn(mp,
		"File system with blocksize %d bytes. "
		"Only pagesize (%ld) or less will currently work.",
				mp->m_sb.sb_blocksize, PAGE_SIZE);
		error = -ENOSYS;
		goto out_free_sb;
	}

	/* Ensure this filesystem fits in the page cache limits */
	if (myxfs_sb_validate_fsb_count(&mp->m_sb, mp->m_sb.sb_dblocks) ||
	    myxfs_sb_validate_fsb_count(&mp->m_sb, mp->m_sb.sb_rblocks)) {
		myxfs_warn(mp,
		"file system too large to be mounted on this system.");
		error = -EFBIG;
		goto out_free_sb;
	}

	/*
	 * MYXFS block mappings use 54 bits to store the logical block offset.
	 * This should suffice to handle the maximum file size that the VFS
	 * supports (currently 2^63 bytes on 64-bit and ULONG_MAX << PAGE_SHIFT
	 * bytes on 32-bit), but as MYXFS and VFS have gotten the s_maxbytes
	 * calculation wrong on 32-bit kernels in the past, we'll add a WARN_ON
	 * to check this assertion.
	 *
	 * Avoid integer overflow by comparing the maximum bmbt offset to the
	 * maximum pagecache offset in units of fs blocks.
	 */
	if (!myxfs_verify_fileoff(mp, MYXFS_B_TO_FSBT(mp, MAX_LFS_FILESIZE))) {
		myxfs_warn(mp,
"MAX_LFS_FILESIZE block offset (%llu) exceeds extent map maximum (%llu)!",
			 MYXFS_B_TO_FSBT(mp, MAX_LFS_FILESIZE),
			 MYXFS_MAX_FILEOFF);
		error = -EINVAL;
		goto out_free_sb;
	}

	error = myxfs_rtmount_readsb(mp);
	if (error)
		goto out_free_sb;

	error = myxfs_filestream_mount(mp);
	if (error)
		goto out_free_rtsb;

	/*
	 * we must configure the block size in the superblock before we run the
	 * full mount process as the mount process can lookup and cache inodes.
	 */
	sb->s_magic = XFS_SUPER_MAGIC;
	sb->s_blocksize = mp->m_sb.sb_blocksize;
	sb->s_blocksize_bits = ffs(sb->s_blocksize) - 1;
	sb->s_maxbytes = MAX_LFS_FILESIZE;
	sb->s_max_links = MYXFS_MAXLINK;
	sb->s_time_gran = 1;
	if (myxfs_has_bigtime(mp)) {
		sb->s_time_min = myxfs_bigtime_to_unix(MYXFS_BIGTIME_TIME_MIN);
		sb->s_time_max = myxfs_bigtime_to_unix(MYXFS_BIGTIME_TIME_MAX);
	} else {
		sb->s_time_min = MYXFS_LEGACY_TIME_MIN;
		sb->s_time_max = MYXFS_LEGACY_TIME_MAX;
	}
	trace_myxfs_inode_timestamp_range(mp, sb->s_time_min, sb->s_time_max);
	sb->s_iflags |= SB_I_CGROUPWB;

	set_posix_acl_flag(sb);

	/* version 5 superblocks support inode version counters. */
	if (myxfs_has_crc(mp))
		sb->s_flags |= SB_I_VERSION;

	if (myxfs_has_dax_always(mp)) {
		error = myxfs_setup_dax_always(mp);
		if (error)
			goto out_filestream_unmount;
	}

	if (myxfs_has_discard(mp) && !bdev_max_discard_sectors(sb->s_bdev)) {
		myxfs_warn(mp,
	"mounting with \"discard\" option, but the device does not support discard");
		mp->m_features &= ~MYXFS_FEAT_DISCARD;
	}

	if (myxfs_has_metadir(mp))
		myxfs_warn_experimental(mp, MYXFS_EXPERIMENTAL_METADIR);

	if (myxfs_has_reflink(mp)) {
		if (mp->m_sb.sb_rblocks) {
			myxfs_alert(mp,
	"reflink not compatible with realtime device!");
			error = -EINVAL;
			goto out_filestream_unmount;
		}

		if (myxfs_globals.always_cow) {
			myxfs_info(mp, "using DEBUG-only always_cow mode.");
			mp->m_always_cow = true;
		}
	}

	if (myxfs_has_rmapbt(mp) && mp->m_sb.sb_rblocks) {
		myxfs_alert(mp,
	"reverse mapping btree not compatible with realtime device!");
		error = -EINVAL;
		goto out_filestream_unmount;
	}

	if (myxfs_has_exchange_range(mp))
		myxfs_warn_experimental(mp, MYXFS_EXPERIMENTAL_EXCHRANGE);

	if (myxfs_has_parent(mp))
		myxfs_warn_experimental(mp, MYXFS_EXPERIMENTAL_PPTR);

	/*
	 * If no quota mount options were provided, maybe we'll try to pick
	 * up the quota accounting and enforcement flags from the ondisk sb.
	 */
	if (!(mp->m_qflags & MYXFS_QFLAGS_MNTOPTS))
		myxfs_set_resuming_quotaon(mp);
	mp->m_qflags &= ~MYXFS_QFLAGS_MNTOPTS;

	error = myxfs_mountfs(mp);
	if (error)
		goto out_filestream_unmount;

	root = igrab(VFS_I(mp->m_rootip));
	if (!root) {
		error = -ENOENT;
		goto out_unmount;
	}
	sb->s_root = d_make_root(root);
	if (!sb->s_root) {
		error = -ENOMEM;
		goto out_unmount;
	}

	return 0;

 out_filestream_unmount:
	myxfs_filestream_unmount(mp);
 out_free_rtsb:
	myxfs_rtmount_freesb(mp);
 out_free_sb:
	myxfs_freesb(mp);
 out_free_scrub_stats:
	xchk_mount_stats_free(mp);
 out_free_stats:
	free_percpu(mp->m_stats.xs_stats);
 out_destroy_inodegc:
	myxfs_inodegc_free_percpu(mp);
 out_destroy_counters:
	myxfs_destroy_percpu_counters(mp);
 out_destroy_workqueues:
	myxfs_destroy_mount_workqueues(mp);
 out_shutdown_devices:
	myxfs_shutdown_devices(mp);
	return error;

 out_unmount:
	myxfs_filestream_unmount(mp);
	myxfs_unmountfs(mp);
	goto out_free_rtsb;
}

static int
myxfs_fs_get_tree(
	struct fs_context	*fc)
{
	return get_tree_bdev(fc, myxfs_fs_fill_super);
}

static int
myxfs_remount_rw(
	struct myxfs_mount	*mp)
{
	struct myxfs_sb		*sbp = &mp->m_sb;
	int error;

	if (myxfs_has_norecovery(mp)) {
		myxfs_warn(mp,
			"ro->rw transition prohibited on norecovery mount");
		return -EINVAL;
	}

	if (myxfs_sb_is_v5(sbp) &&
	    myxfs_sb_has_ro_compat_feature(sbp, MYXFS_SB_FEAT_RO_COMPAT_UNKNOWN)) {
		myxfs_warn(mp,
	"ro->rw transition prohibited on unknown (0x%x) ro-compat filesystem",
			(sbp->sb_features_ro_compat &
				MYXFS_SB_FEAT_RO_COMPAT_UNKNOWN));
		return -EINVAL;
	}

	myxfs_clear_readonly(mp);

	/*
	 * If this is the first remount to writeable state we might have some
	 * superblock changes to update.
	 */
	if (mp->m_update_sb) {
		error = myxfs_sync_sb(mp, false);
		if (error) {
			myxfs_warn(mp, "failed to write sb changes");
			return error;
		}
		mp->m_update_sb = false;
	}

	/*
	 * Fill out the reserve pool if it is empty. Use the stashed value if
	 * it is non-zero, otherwise go with the default.
	 */
	myxfs_restore_resvblks(mp);
	myxfs_log_work_queue(mp);
	myxfs_blockgc_start(mp);

	/* Create the per-AG metadata reservation pool .*/
	error = myxfs_fs_reserve_ag_blocks(mp);
	if (error && error != -ENOSPC)
		return error;

	/* Re-enable the background inode inactivation worker. */
	myxfs_inodegc_start(mp);

	return 0;
}

static int
myxfs_remount_ro(
	struct myxfs_mount	*mp)
{
	struct myxfs_icwalk	icw = {
		.icw_flags	= MYXFS_ICWALK_FLAG_SYNC,
	};
	int			error;

	/* Flush all the dirty data to disk. */
	error = sync_filesystem(mp->m_super);
	if (error)
		return error;

	/*
	 * Cancel background eofb scanning so it cannot race with the final
	 * log force+buftarg wait and deadlock the remount.
	 */
	myxfs_blockgc_stop(mp);

	/*
	 * Clear out all remaining COW staging extents and speculative post-EOF
	 * preallocations so that we don't leave inodes requiring inactivation
	 * cleanups during reclaim on a read-only mount.  We must process every
	 * cached inode, so this requires a synchronous cache scan.
	 */
	error = myxfs_blockgc_free_space(mp, &icw);
	if (error) {
		myxfs_force_shutdown(mp, SHUTDOWN_CORRUPT_INCORE);
		return error;
	}

	/*
	 * Stop the inodegc background worker.  myxfs_fs_reconfigure already
	 * flushed all pending inodegc work when it sync'd the filesystem.
	 * The VFS holds s_umount, so we know that inodes cannot enter
	 * myxfs_fs_destroy_inode during a remount operation.  In readonly mode
	 * we send inodes straight to reclaim, so no inodes will be queued.
	 */
	myxfs_inodegc_stop(mp);

	/* Free the per-AG metadata reservation pool. */
	myxfs_fs_unreserve_ag_blocks(mp);

	/*
	 * Before we sync the metadata, we need to free up the reserve block
	 * pool so that the used block count in the superblock on disk is
	 * correct at the end of the remount. Stash the current* reserve pool
	 * size so that if we get remounted rw, we can return it to the same
	 * size.
	 */
	myxfs_save_resvblks(mp);

	myxfs_log_clean(mp);
	myxfs_set_readonly(mp);

	return 0;
}

/*
 * Logically we would return an error here to prevent users from believing
 * they might have changed mount options using remount which can't be changed.
 *
 * But unfortunately mount(8) adds all options from mtab and fstab to the mount
 * arguments in some cases so we can't blindly reject options, but have to
 * check for each specified option if it actually differs from the currently
 * set option and only reject it if that's the case.
 *
 * Until that is implemented we return success for every remount request, and
 * silently ignore all options that we can't actually change.
 */
static int
myxfs_fs_reconfigure(
	struct fs_context *fc)
{
	struct myxfs_mount	*mp = MYXFS_M(fc->root->d_sb);
	struct myxfs_mount        *new_mp = fc->s_fs_info;
	int			flags = fc->sb_flags;
	int			error;

	new_mp->m_qflags &= ~MYXFS_QFLAGS_MNTOPTS;

	/* version 5 superblocks always support version counters. */
	if (myxfs_has_crc(mp))
		fc->sb_flags |= SB_I_VERSION;

	error = myxfs_fs_validate_params(new_mp);
	if (error)
		return error;

	/* inode32 -> inode64 */
	if (myxfs_has_small_inums(mp) && !myxfs_has_small_inums(new_mp)) {
		mp->m_features &= ~MYXFS_FEAT_SMALL_INUMS;
		mp->m_maxagi = myxfs_set_inode_alloc(mp, mp->m_sb.sb_agcount);
	}

	/* inode64 -> inode32 */
	if (!myxfs_has_small_inums(mp) && myxfs_has_small_inums(new_mp)) {
		mp->m_features |= MYXFS_FEAT_SMALL_INUMS;
		mp->m_maxagi = myxfs_set_inode_alloc(mp, mp->m_sb.sb_agcount);
	}

	/* ro -> rw */
	if (myxfs_is_readonly(mp) && !(flags & SB_RDONLY)) {
		error = myxfs_remount_rw(mp);
		if (error)
			return error;
	}

	/* rw -> ro */
	if (!myxfs_is_readonly(mp) && (flags & SB_RDONLY)) {
		error = myxfs_remount_ro(mp);
		if (error)
			return error;
	}

	return 0;
}

static void
myxfs_fs_free(
	struct fs_context	*fc)
{
	struct myxfs_mount	*mp = fc->s_fs_info;

	/*
	 * mp is stored in the fs_context when it is initialized.
	 * mp is transferred to the superblock on a successful mount,
	 * but if an error occurs before the transfer we have to free
	 * it here.
	 */
	if (mp)
		myxfs_mount_free(mp);
}

static const struct fs_context_operations myxfs_context_ops = {
	.parse_param = myxfs_fs_parse_param,
	.get_tree    = myxfs_fs_get_tree,
	.reconfigure = myxfs_fs_reconfigure,
	.free        = myxfs_fs_free,
};

/*
 * WARNING: do not initialise any parameters in this function that depend on
 * mount option parsing having already been performed as this can be called from
 * fsopen() before any parameters have been set.
 */
static int
myxfs_init_fs_context(
	struct fs_context	*fc)
{
	struct myxfs_mount	*mp;
	int			i;

	mp = kzalloc(sizeof(struct myxfs_mount), GFP_KERNEL | __GFP_NOFAIL);
	if (!mp)
		return -ENOMEM;

	spin_lock_init(&mp->m_sb_lock);
	for (i = 0; i < XG_TYPE_MAX; i++)
		xa_init(&mp->m_groups[i].xa);
	mutex_init(&mp->m_growlock);
	INIT_WORK(&mp->m_flush_inodes_work, myxfs_flush_inodes_worker);
	INIT_DELAYED_WORK(&mp->m_reclaim_work, myxfs_reclaim_worker);
	mp->m_kobj.kobject.kset = myxfs_kset;
	/*
	 * We don't create the finobt per-ag space reservation until after log
	 * recovery, so we must set this to true so that an ifree transaction
	 * started during log recovery will not depend on space reservations
	 * for finobt expansion.
	 */
	mp->m_finobt_nores = true;

	/*
	 * These can be overridden by the mount option parsing.
	 */
	mp->m_logbufs = -1;
	mp->m_logbsize = -1;
	mp->m_allocsize_log = 16; /* 64k */

	myxfs_hooks_init(&mp->m_dir_update_hooks);

	fc->s_fs_info = mp;
	fc->ops = &myxfs_context_ops;

	return 0;
}

static void
myxfs_kill_sb(
	struct super_block		*sb)
{
	kill_block_super(sb);
	myxfs_mount_free(MYXFS_M(sb));
}

static struct file_system_type myxfs_fs_type = {
	.owner			= THIS_MODULE,
	.name			= "myxfs",
	.init_fs_context	= myxfs_init_fs_context,
	.parameters		= myxfs_fs_parameters,
	.kill_sb		= myxfs_kill_sb,
	.fs_flags		= FS_REQUIRES_DEV | FS_ALLOW_IDMAP,
};
MODULE_ALIAS_FS("myxfs");

STATIC int __init
myxfs_init_caches(void)
{
	int		error;

	myxfs_buf_cache = kmem_cache_create("myxfs_buf", sizeof(struct myxfs_buf), 0,
					 SLAB_HWCACHE_ALIGN |
					 SLAB_RECLAIM_ACCOUNT |
					 SLAB_MEM_SPREAD,
					 NULL);
	if (!myxfs_buf_cache)
		goto out;

	myxfs_log_ticket_cache = kmem_cache_create("myxfs_log_ticket",
						sizeof(struct xlog_ticket),
						0, 0, NULL);
	if (!myxfs_log_ticket_cache)
		goto out_destroy_buf_cache;

	error = myxfs_btree_init_cur_caches();
	if (error)
		goto out_destroy_log_ticket_cache;

	error = rcbagbt_init_cur_cache();
	if (error)
		goto out_destroy_btree_cur_cache;

	error = myxfs_defer_init_item_caches();
	if (error)
		goto out_destroy_rcbagbt_cur_cache;

	myxfs_da_state_cache = kmem_cache_create("myxfs_da_state",
					      sizeof(struct myxfs_da_state),
					      0, 0, NULL);
	if (!myxfs_da_state_cache)
		goto out_destroy_defer_item_cache;

	myxfs_ifork_cache = kmem_cache_create("myxfs_ifork",
					   sizeof(struct myxfs_ifork),
					   0, 0, NULL);
	if (!myxfs_ifork_cache)
		goto out_destroy_da_state_cache;

	myxfs_trans_cache = kmem_cache_create("myxfs_trans",
					   sizeof(struct myxfs_trans),
					   0, 0, NULL);
	if (!myxfs_trans_cache)
		goto out_destroy_ifork_cache;


	/*
	 * The size of the cache-allocated buf log item is the maximum
	 * size possible under MYXFS.  This wastes a little bit of memory,
	 * but it is much faster.
	 */
	myxfs_buf_item_cache = kmem_cache_create("myxfs_buf_item",
					      sizeof(struct myxfs_buf_log_item),
					      0, 0, NULL);
	if (!myxfs_buf_item_cache)
		goto out_destroy_trans_cache;

	myxfs_efd_cache = kmem_cache_create("myxfs_efd_item",
			myxfs_efd_log_item_sizeof(MYXFS_EFD_MAX_FAST_EXTENTS),
			0, 0, NULL);
	if (!myxfs_efd_cache)
		goto out_destroy_buf_item_cache;

	myxfs_efi_cache = kmem_cache_create("myxfs_efi_item",
			myxfs_efi_log_item_sizeof(MYXFS_EFI_MAX_FAST_EXTENTS),
			0, 0, NULL);
	if (!myxfs_efi_cache)
		goto out_destroy_efd_cache;

	myxfs_inode_cache = kmem_cache_create("myxfs_inode",
					   sizeof(struct myxfs_inode), 0,
					   (SLAB_HWCACHE_ALIGN |
					    SLAB_RECLAIM_ACCOUNT |
					    SLAB_MEM_SPREAD | SLAB_ACCOUNT),
					   myxfs_fs_inode_init_once);
	if (!myxfs_inode_cache)
		goto out_destroy_efi_cache;

	myxfs_ili_cache = kmem_cache_create("myxfs_ili",
					 sizeof(struct myxfs_inode_log_item), 0,
					 SLAB_RECLAIM_ACCOUNT | SLAB_MEM_SPREAD,
					 NULL);
	if (!myxfs_ili_cache)
		goto out_destroy_inode_cache;

	myxfs_icreate_cache = kmem_cache_create("myxfs_icr",
					     sizeof(struct myxfs_icreate_item),
					     0, 0, NULL);
	if (!myxfs_icreate_cache)
		goto out_destroy_ili_cache;

	myxfs_rud_cache = kmem_cache_create("myxfs_rud_item",
					 sizeof(struct myxfs_rud_log_item),
					 0, 0, NULL);
	if (!myxfs_rud_cache)
		goto out_destroy_icreate_cache;

	myxfs_rui_cache = kmem_cache_create("myxfs_rui_item",
			myxfs_rui_log_item_sizeof(MYXFS_RUI_MAX_FAST_EXTENTS),
			0, 0, NULL);
	if (!myxfs_rui_cache)
		goto out_destroy_rud_cache;

	myxfs_cud_cache = kmem_cache_create("myxfs_cud_item",
					 sizeof(struct myxfs_cud_log_item),
					 0, 0, NULL);
	if (!myxfs_cud_cache)
		goto out_destroy_rui_cache;

	myxfs_cui_cache = kmem_cache_create("myxfs_cui_item",
			myxfs_cui_log_item_sizeof(MYXFS_CUI_MAX_FAST_EXTENTS),
			0, 0, NULL);
	if (!myxfs_cui_cache)
		goto out_destroy_cud_cache;

	myxfs_bud_cache = kmem_cache_create("myxfs_bud_item",
					 sizeof(struct myxfs_bud_log_item),
					 0, 0, NULL);
	if (!myxfs_bud_cache)
		goto out_destroy_cui_cache;

	myxfs_bui_cache = kmem_cache_create("myxfs_bui_item",
			myxfs_bui_log_item_sizeof(MYXFS_BUI_MAX_FAST_EXTENTS),
			0, 0, NULL);
	if (!myxfs_bui_cache)
		goto out_destroy_bud_cache;

	myxfs_attrd_cache = kmem_cache_create("myxfs_attrd_item",
					    sizeof(struct myxfs_attrd_log_item),
					    0, 0, NULL);
	if (!myxfs_attrd_cache)
		goto out_destroy_bui_cache;

	myxfs_attri_cache = kmem_cache_create("myxfs_attri_item",
					    sizeof(struct myxfs_attri_log_item),
					    0, 0, NULL);
	if (!myxfs_attri_cache)
		goto out_destroy_attrd_cache;

	myxfs_iunlink_cache = kmem_cache_create("myxfs_iul_item",
					     sizeof(struct myxfs_iunlink_item),
					     0, 0, NULL);
	if (!myxfs_iunlink_cache)
		goto out_destroy_attri_cache;

	myxfs_xmd_cache = kmem_cache_create("myxfs_xmd_item",
					 sizeof(struct myxfs_xmd_log_item),
					 0, 0, NULL);
	if (!myxfs_xmd_cache)
		goto out_destroy_iul_cache;

	myxfs_xmi_cache = kmem_cache_create("myxfs_xmi_item",
					 sizeof(struct myxfs_xmi_log_item),
					 0, 0, NULL);
	if (!myxfs_xmi_cache)
		goto out_destroy_xmd_cache;

	myxfs_parent_args_cache = kmem_cache_create("myxfs_parent_args",
					     sizeof(struct myxfs_parent_args),
					     0, 0, NULL);
	if (!myxfs_parent_args_cache)
		goto out_destroy_xmi_cache;

	return 0;

 out_destroy_xmi_cache:
	kmem_cache_destroy(myxfs_xmi_cache);
 out_destroy_xmd_cache:
	kmem_cache_destroy(myxfs_xmd_cache);
 out_destroy_iul_cache:
	kmem_cache_destroy(myxfs_iunlink_cache);
 out_destroy_attri_cache:
	kmem_cache_destroy(myxfs_attri_cache);
 out_destroy_attrd_cache:
	kmem_cache_destroy(myxfs_attrd_cache);
 out_destroy_bui_cache:
	kmem_cache_destroy(myxfs_bui_cache);
 out_destroy_bud_cache:
	kmem_cache_destroy(myxfs_bud_cache);
 out_destroy_cui_cache:
	kmem_cache_destroy(myxfs_cui_cache);
 out_destroy_cud_cache:
	kmem_cache_destroy(myxfs_cud_cache);
 out_destroy_rui_cache:
	kmem_cache_destroy(myxfs_rui_cache);
 out_destroy_rud_cache:
	kmem_cache_destroy(myxfs_rud_cache);
 out_destroy_icreate_cache:
	kmem_cache_destroy(myxfs_icreate_cache);
 out_destroy_ili_cache:
	kmem_cache_destroy(myxfs_ili_cache);
 out_destroy_inode_cache:
	kmem_cache_destroy(myxfs_inode_cache);
 out_destroy_efi_cache:
	kmem_cache_destroy(myxfs_efi_cache);
 out_destroy_efd_cache:
	kmem_cache_destroy(myxfs_efd_cache);
 out_destroy_buf_item_cache:
	kmem_cache_destroy(myxfs_buf_item_cache);
 out_destroy_trans_cache:
	kmem_cache_destroy(myxfs_trans_cache);
 out_destroy_ifork_cache:
	kmem_cache_destroy(myxfs_ifork_cache);
 out_destroy_da_state_cache:
	kmem_cache_destroy(myxfs_da_state_cache);
 out_destroy_defer_item_cache:
	myxfs_defer_destroy_item_caches();
 out_destroy_rcbagbt_cur_cache:
	rcbagbt_destroy_cur_cache();
 out_destroy_btree_cur_cache:
	myxfs_btree_destroy_cur_caches();
 out_destroy_log_ticket_cache:
	kmem_cache_destroy(myxfs_log_ticket_cache);
 out_destroy_buf_cache:
	kmem_cache_destroy(myxfs_buf_cache);
 out:
	return -ENOMEM;
}

STATIC void
myxfs_destroy_caches(void)
{
	/*
	 * Make sure all delayed rcu free are flushed before we
	 * destroy caches.
	 */
	rcu_barrier();
	kmem_cache_destroy(myxfs_parent_args_cache);
	kmem_cache_destroy(myxfs_xmd_cache);
	kmem_cache_destroy(myxfs_xmi_cache);
	kmem_cache_destroy(myxfs_iunlink_cache);
	kmem_cache_destroy(myxfs_attri_cache);
	kmem_cache_destroy(myxfs_attrd_cache);
	kmem_cache_destroy(myxfs_bui_cache);
	kmem_cache_destroy(myxfs_bud_cache);
	kmem_cache_destroy(myxfs_cui_cache);
	kmem_cache_destroy(myxfs_cud_cache);
	kmem_cache_destroy(myxfs_rui_cache);
	kmem_cache_destroy(myxfs_rud_cache);
	kmem_cache_destroy(myxfs_icreate_cache);
	kmem_cache_destroy(myxfs_ili_cache);
	kmem_cache_destroy(myxfs_inode_cache);
	kmem_cache_destroy(myxfs_efi_cache);
	kmem_cache_destroy(myxfs_efd_cache);
	kmem_cache_destroy(myxfs_buf_item_cache);
	kmem_cache_destroy(myxfs_trans_cache);
	kmem_cache_destroy(myxfs_ifork_cache);
	kmem_cache_destroy(myxfs_da_state_cache);
	myxfs_defer_destroy_item_caches();
	rcbagbt_destroy_cur_cache();
	myxfs_btree_destroy_cur_caches();
	kmem_cache_destroy(myxfs_log_ticket_cache);
	kmem_cache_destroy(myxfs_buf_cache);
}

STATIC int __init
myxfs_init_workqueues(void)
{
	/*
	 * The allocation workqueue can be used in memory reclaim situations
	 * (writepage path), and parallelism is only limited by the number of
	 * AGs in all the filesystems mounted. Hence use the default large
	 * max_active value for this workqueue.
	 */
	myxfs_alloc_wq = alloc_workqueue("myxfsalloc",
			MYXFS_WQFLAGS(WQ_MEM_RECLAIM | WQ_FREEZABLE), 0);
	if (!myxfs_alloc_wq)
		return -ENOMEM;

	myxfs_discard_wq = alloc_workqueue("myxfsdiscard", MYXFS_WQFLAGS(WQ_UNBOUND),
			0);
	if (!myxfs_discard_wq)
		goto out_free_alloc_wq;

	return 0;
out_free_alloc_wq:
	destroy_workqueue(myxfs_alloc_wq);
	return -ENOMEM;
}

STATIC void
myxfs_destroy_workqueues(void)
{
	destroy_workqueue(myxfs_discard_wq);
	destroy_workqueue(myxfs_alloc_wq);
}

STATIC int __init
init_myxfs_fs(void)
{
	int			error;

	myxfs_check_ondisk_structs();

	error = myxfs_dahash_test();
	if (error)
		return error;

	printk(KERN_INFO MYXFS_VERSION_STRING " with "
			 MYXFS_BUILD_OPTIONS " enabled\n");

	myxfs_dir_startup();

	error = myxfs_init_caches();
	if (error)
		goto out;

	error = myxfs_init_workqueues();
	if (error)
		goto out_destroy_caches;

	error = myxfs_mru_cache_init();
	if (error)
		goto out_destroy_wq;

	error = myxfs_init_procfs();
	if (error)
		goto out_mru_cache_uninit;

	error = myxfs_sysctl_register();
	if (error)
		goto out_cleanup_procfs;

	myxfs_debugfs = myxfs_debugfs_mkdir("myxfs", NULL);

	myxfs_kset = kset_create_and_add("myxfs", NULL, fs_kobj);
	if (!myxfs_kset) {
		error = -ENOMEM;
		goto out_debugfs_unregister;
	}

	myxfsstats.xs_kobj.kobject.kset = myxfs_kset;

	myxfsstats.xs_stats = alloc_percpu(struct myxfsstats);
	if (!myxfsstats.xs_stats) {
		error = -ENOMEM;
		goto out_kset_unregister;
	}

	error = myxfs_sysfs_init(&myxfsstats.xs_kobj, &myxfs_stats_ktype, NULL,
			       "stats");
	if (error)
		goto out_free_stats;

	error = xchk_global_stats_setup(myxfs_debugfs);
	if (error)
		goto out_remove_stats_kobj;

#ifdef DEBUG
	myxfs_dbg_kobj.kobject.kset = myxfs_kset;
	error = myxfs_sysfs_init(&myxfs_dbg_kobj, &myxfs_dbg_ktype, NULL, "debug");
	if (error)
		goto out_remove_scrub_stats;
#endif

	error = myxfs_qm_init();
	if (error)
		goto out_remove_dbg_kobj;

	error = register_filesystem(&myxfs_fs_type);
	if (error)
		goto out_qm_exit;
	return 0;

 out_qm_exit:
	myxfs_qm_exit();
 out_remove_dbg_kobj:
#ifdef DEBUG
	myxfs_sysfs_del(&myxfs_dbg_kobj);
 out_remove_scrub_stats:
#endif
	xchk_global_stats_teardown();
 out_remove_stats_kobj:
	myxfs_sysfs_del(&myxfsstats.xs_kobj);
 out_free_stats:
	free_percpu(myxfsstats.xs_stats);
 out_kset_unregister:
	kset_unregister(myxfs_kset);
 out_debugfs_unregister:
	debugfs_remove(myxfs_debugfs);
	myxfs_sysctl_unregister();
 out_cleanup_procfs:
	myxfs_cleanup_procfs();
 out_mru_cache_uninit:
	myxfs_mru_cache_uninit();
 out_destroy_wq:
	myxfs_destroy_workqueues();
 out_destroy_caches:
	myxfs_destroy_caches();
 out:
	return error;
}

STATIC void __exit
exit_myxfs_fs(void)
{
	myxfs_qm_exit();
	unregister_filesystem(&myxfs_fs_type);
#ifdef DEBUG
	myxfs_sysfs_del(&myxfs_dbg_kobj);
#endif
	xchk_global_stats_teardown();
	myxfs_sysfs_del(&myxfsstats.xs_kobj);
	free_percpu(myxfsstats.xs_stats);
	kset_unregister(myxfs_kset);
	debugfs_remove(myxfs_debugfs);
	myxfs_sysctl_unregister();
	myxfs_cleanup_procfs();
	myxfs_mru_cache_uninit();
	myxfs_destroy_workqueues();
	myxfs_destroy_caches();
	myxfs_uuid_table_free();
}

module_init(init_myxfs_fs);
module_exit(exit_myxfs_fs);

MODULE_AUTHOR("Silicon Graphics, Inc.");
MODULE_DESCRIPTION(MYXFS_VERSION_STRING " with " MYXFS_BUILD_OPTIONS " enabled");
MODULE_LICENSE("GPL");
