// SPDX-License-Identifier: GPL-2.0
/*
 * Copyright (c) 2000-2003,2005 Silicon Graphics, Inc.
 * All Rights Reserved.
 */
#ifndef	__MYXFS_INODE_H__
#define	__MYXFS_INODE_H__

#include "xfs_inode_buf.h"
#include "xfs_inode_fork.h"
#include "xfs_inode_util.h"

/*
 * Kernel only inode definitions
 */
struct myxfs_dinode;
struct myxfs_inode;
struct myxfs_buf;
struct myxfs_bmbt_irec;
struct myxfs_inode_log_item;
struct myxfs_mount;
struct myxfs_trans;
struct myxfs_dquot;

typedef struct myxfs_inode {
	/* Inode linking and identification information. */
	struct myxfs_mount	*i_mount;	/* fs mount struct ptr */
	struct myxfs_dquot	*i_udquot;	/* user dquot */
	struct myxfs_dquot	*i_gdquot;	/* group dquot */
	struct myxfs_dquot	*i_pdquot;	/* project dquot */

	/* Inode location stuff */
	myxfs_ino_t		i_ino;		/* inode number (agno/agino)*/
	struct myxfs_imap		i_imap;		/* location for myxfs_imap() */

	/* Extent information. */
	struct myxfs_ifork	*i_cowfp;	/* copy on write extents */
	struct myxfs_ifork	i_df;		/* data fork */
	struct myxfs_ifork	i_af;		/* attribute fork */

	/* Transaction and locking information. */
	struct myxfs_inode_log_item *i_itemp;	/* logging information */
	struct rw_semaphore	i_lock;		/* inode lock */
	atomic_t		i_pincount;	/* inode pin count */
	struct llist_node	i_gclist;	/* deferred inactivation list */

	/*
	 * Bitsets of inode metadata that have been checked and/or are sick.
	 * Callers must hold i_flags_lock before accessing this field.
	 */
	uint16_t		i_checked;
	uint16_t		i_sick;

	spinlock_t		i_flags_lock;	/* inode i_flags lock */
	/* Miscellaneous state. */
	unsigned long		i_flags;	/* see defined flags below */
	uint64_t		i_delayed_blks;	/* count of delay alloc blks */
	myxfs_fsize_t		i_disk_size;	/* number of bytes in file */
	myxfs_rfsblock_t		i_nblocks;	/* # of direct & btree blocks */
	prid_t			i_projid;	/* owner's project id */
	myxfs_extlen_t		i_extsize;	/* basic/minimum extent size */
	/* cowextsize is only used for v3 inodes, flushiter for v1/2 */
	union {
		myxfs_extlen_t	i_cowextsize;	/* basic cow extent size */
		uint16_t	i_flushiter;	/* incremented on flush */
	};
	uint8_t			i_forkoff;	/* attr fork offset >> 3 */
	enum myxfs_metafile_type	i_metatype;	/* MYXFS_METAFILE_* */
	uint16_t		i_diflags;	/* MYXFS_DIFLAG_... */
	uint64_t		i_diflags2;	/* MYXFS_DIFLAG2_... */
	struct timespec64	i_crtime;	/* time created */

	/*
	 * Unlinked list pointers.  These point to the next and previous inodes
	 * in the AGI unlinked bucket list, respectively.  These fields can
	 * only be updated with the AGI locked.
	 *
	 * i_next_unlinked caches di_next_unlinked.
	 */
	myxfs_agino_t		i_next_unlinked;

	/*
	 * If the inode is not on an unlinked list, this field is zero.  If the
	 * inode is the first element in an unlinked list, this field is
	 * NULLAGINO.  Otherwise, i_prev_unlinked points to the previous inode
	 * in the unlinked list.
	 */
	myxfs_agino_t		i_prev_unlinked;

	/* VFS inode */
	struct inode		i_vnode;	/* embedded VFS inode */

	/* pending io completions */
	spinlock_t		i_ioend_lock;
	struct work_struct	i_ioend_work;
	struct list_head	i_ioend_list;
} myxfs_inode_t;

static inline bool myxfs_inode_on_unlinked_list(const struct myxfs_inode *ip)
{
	return ip->i_prev_unlinked != 0;
}

static inline bool myxfs_inode_has_attr_fork(const struct myxfs_inode *ip)
{
	return ip->i_forkoff > 0;
}

static inline struct myxfs_ifork *
myxfs_ifork_ptr(
	struct myxfs_inode	*ip,
	int			whichfork)
{
	switch (whichfork) {
	case MYXFS_DATA_FORK:
		return &ip->i_df;
	case MYXFS_ATTR_FORK:
		if (!myxfs_inode_has_attr_fork(ip))
			return NULL;
		return &ip->i_af;
	case MYXFS_COW_FORK:
		return ip->i_cowfp;
	default:
		ASSERT(0);
		return NULL;
	}
}

static inline unsigned int myxfs_inode_fork_boff(struct myxfs_inode *ip)
{
	return ip->i_forkoff << 3;
}

static inline unsigned int myxfs_inode_data_fork_size(struct myxfs_inode *ip)
{
	if (myxfs_inode_has_attr_fork(ip))
		return myxfs_inode_fork_boff(ip);

	return MYXFS_LITINO(ip->i_mount);
}

static inline unsigned int myxfs_inode_attr_fork_size(struct myxfs_inode *ip)
{
	if (myxfs_inode_has_attr_fork(ip))
		return MYXFS_LITINO(ip->i_mount) - myxfs_inode_fork_boff(ip);
	return 0;
}

static inline unsigned int
myxfs_inode_fork_size(
	struct myxfs_inode	*ip,
	int			whichfork)
{
	switch (whichfork) {
	case MYXFS_DATA_FORK:
		return myxfs_inode_data_fork_size(ip);
	case MYXFS_ATTR_FORK:
		return myxfs_inode_attr_fork_size(ip);
	default:
		return 0;
	}
}

/* Convert from vfs inode to myxfs inode */
static inline struct myxfs_inode *MYXFS_I(struct inode *inode)
{
	return container_of(inode, struct myxfs_inode, i_vnode);
}

/* convert from myxfs inode to vfs inode */
static inline struct inode *VFS_I(struct myxfs_inode *ip)
{
	return &ip->i_vnode;
}

/* convert from const myxfs inode to const vfs inode */
static inline const struct inode *VFS_IC(const struct myxfs_inode *ip)
{
	return &ip->i_vnode;
}

/*
 * For regular files we only update the on-disk filesize when actually
 * writing data back to disk.  Until then only the copy in the VFS inode
 * is uptodate.
 */
static inline myxfs_fsize_t MYXFS_ISIZE(struct myxfs_inode *ip)
{
	if (S_ISREG(VFS_I(ip)->i_mode))
		return i_size_read(VFS_I(ip));
	return ip->i_disk_size;
}

/*
 * If this I/O goes past the on-disk inode size update it unless it would
 * be past the current in-core inode size.
 */
static inline myxfs_fsize_t
myxfs_new_eof(struct myxfs_inode *ip, myxfs_fsize_t new_size)
{
	myxfs_fsize_t i_size = i_size_read(VFS_I(ip));

	if (new_size > i_size || new_size < 0)
		new_size = i_size;
	return new_size > ip->i_disk_size ? new_size : 0;
}

/*
 * i_flags helper functions
 */
static inline void
__myxfs_iflags_set(myxfs_inode_t *ip, unsigned long flags)
{
	ip->i_flags |= flags;
}

static inline void
myxfs_iflags_set(myxfs_inode_t *ip, unsigned long flags)
{
	spin_lock(&ip->i_flags_lock);
	__myxfs_iflags_set(ip, flags);
	spin_unlock(&ip->i_flags_lock);
}

static inline void
myxfs_iflags_clear(myxfs_inode_t *ip, unsigned long flags)
{
	spin_lock(&ip->i_flags_lock);
	ip->i_flags &= ~flags;
	spin_unlock(&ip->i_flags_lock);
}

static inline int
__myxfs_iflags_test(const struct myxfs_inode *ip, unsigned long flags)
{
	return (ip->i_flags & flags);
}

static inline int
myxfs_iflags_test(myxfs_inode_t *ip, unsigned long flags)
{
	int ret;
	spin_lock(&ip->i_flags_lock);
	ret = __myxfs_iflags_test(ip, flags);
	spin_unlock(&ip->i_flags_lock);
	return ret;
}

static inline int
myxfs_iflags_test_and_clear(myxfs_inode_t *ip, unsigned long flags)
{
	int ret;

	spin_lock(&ip->i_flags_lock);
	ret = ip->i_flags & flags;
	if (ret)
		ip->i_flags &= ~flags;
	spin_unlock(&ip->i_flags_lock);
	return ret;
}

static inline int
myxfs_iflags_test_and_set(myxfs_inode_t *ip, unsigned long flags)
{
	int ret;

	spin_lock(&ip->i_flags_lock);
	ret = ip->i_flags & flags;
	if (!ret)
		ip->i_flags |= flags;
	spin_unlock(&ip->i_flags_lock);
	return ret;
}

static inline bool myxfs_is_reflink_inode(const struct myxfs_inode *ip)
{
	return ip->i_diflags2 & MYXFS_DIFLAG2_REFLINK;
}

static inline bool myxfs_is_metadir_inode(const struct myxfs_inode *ip)
{
	return ip->i_diflags2 & MYXFS_DIFLAG2_METADATA;
}

static inline bool myxfs_is_internal_inode(const struct myxfs_inode *ip)
{
	struct myxfs_mount	*mp = ip->i_mount;

	/* Any file in the metadata directory tree is a metadata inode. */
	if (myxfs_has_metadir(mp))
		return myxfs_is_metadir_inode(ip);

	/*
	 * Before metadata directories, the only metadata inodes were the
	 * three quota files, the realtime bitmap, and the realtime summary.
	 */
	return ip->i_ino == mp->m_sb.sb_rbmino ||
	       ip->i_ino == mp->m_sb.sb_rsumino ||
	       myxfs_is_quota_inode(&mp->m_sb, ip->i_ino);
}

bool myxfs_is_always_cow_inode(const struct myxfs_inode *ip);

static inline bool myxfs_is_cow_inode(const struct myxfs_inode *ip)
{
	return myxfs_is_reflink_inode(ip) || myxfs_is_always_cow_inode(ip);
}

static inline bool myxfs_inode_has_filedata(const struct myxfs_inode *ip)
{
	return ip->i_df.if_nextents > 0 || ip->i_delayed_blks > 0;
}

/*
 * Check if an inode has any data in the COW fork.  This might be often false
 * even for inodes with the reflink flag when there is no pending COW operation.
 */
static inline bool myxfs_inode_has_cow_data(const struct myxfs_inode *ip)
{
	return ip->i_cowfp && ip->i_cowfp->if_bytes;
}

static inline bool myxfs_inode_has_bigtime(const struct myxfs_inode *ip)
{
	return ip->i_diflags2 & MYXFS_DIFLAG2_BIGTIME;
}

static inline bool myxfs_inode_has_large_extent_counts(const struct myxfs_inode *ip)
{
	return ip->i_diflags2 & MYXFS_DIFLAG2_NREXT64;
}

/*
 * Decide if this file is a realtime file whose data allocation unit is larger
 * than a single filesystem block.
 */
static inline bool myxfs_inode_has_bigrtalloc(const struct myxfs_inode *ip)
{
	return MYXFS_IS_REALTIME_INODE(ip) && ip->i_mount->m_sb.sb_rextsize > 1;
}

/*
 * Return the buftarg used for data allocations on a given inode.
 */
#define myxfs_inode_buftarg(ip) \
	(MYXFS_IS_REALTIME_INODE(ip) ? \
		(ip)->i_mount->m_rtdev_targp : (ip)->i_mount->m_ddev_targp)

/*
 * In-core inode flags.
 */
#define MYXFS_IRECLAIM		(1 << 0) /* started reclaiming this inode */
#define MYXFS_ISTALE		(1 << 1) /* inode has been staled */
#define MYXFS_IRECLAIMABLE	(1 << 2) /* inode can be reclaimed */
#define MYXFS_INEW		(1 << 3) /* inode has just been allocated */
#define MYXFS_IPRESERVE_DM_FIELDS	(1 << 4) /* has legacy DMAPI fields set */
#define MYXFS_ITRUNCATED		(1 << 5) /* truncated down so flush-on-close */
#define MYXFS_EOFBLOCKS_RELEASED	(1 << 6) /* eofblocks were freed in ->release */
#define MYXFS_IFLUSHING		(1 << 7) /* inode is being flushed */
#define __MYXFS_IPINNED_BIT	8	 /* wakeup key for zero pin count */
#define MYXFS_IPINNED		(1 << __MYXFS_IPINNED_BIT)
#define MYXFS_IEOFBLOCKS		(1 << 9) /* has the preallocblocks tag set */
#define MYXFS_NEED_INACTIVE	(1 << 10) /* see MYXFS_INACTIVATING below */
/*
 * If this unlinked inode is in the middle of recovery, don't let drop_inode
 * truncate and free the inode.  This can happen if we iget the inode during
 * log recovery to replay a bmap operation on the inode.
 */
#define MYXFS_IRECOVERY		(1 << 11)
#define MYXFS_ICOWBLOCKS		(1 << 12)/* has the cowblocks tag set */

/*
 * If we need to update on-disk metadata before this IRECLAIMABLE inode can be
 * freed, then NEED_INACTIVE will be set.  Once we start the updates, the
 * INACTIVATING bit will be set to keep iget away from this inode.  After the
 * inactivation completes, both flags will be cleared and the inode is a
 * plain old IRECLAIMABLE inode.
 */
#define MYXFS_INACTIVATING	(1 << 13)

/* Quotacheck is running but inode has not been added to quota counts. */
#define MYXFS_IQUOTAUNCHECKED	(1 << 14)

/*
 * Remap in progress. Callers that wish to update file data while
 * holding a shared IOLOCK or MMAPLOCK must drop the lock and retake
 * the lock in exclusive mode. Relocking the file will block until
 * IREMAPPING is cleared.
 */
#define MYXFS_IREMAPPING		(1U << 15)

/* All inode state flags related to inode reclaim. */
#define MYXFS_ALL_IRECLAIM_FLAGS	(MYXFS_IRECLAIMABLE | \
				 MYXFS_IRECLAIM | \
				 MYXFS_NEED_INACTIVE | \
				 MYXFS_INACTIVATING)

/*
 * Per-lifetime flags need to be reset when re-using a reclaimable inode during
 * inode lookup. This prevents unintended behaviour on the new inode from
 * ocurring.
 */
#define MYXFS_IRECLAIM_RESET_FLAGS	\
	(MYXFS_IRECLAIMABLE | MYXFS_IRECLAIM | \
	 MYXFS_EOFBLOCKS_RELEASED | MYXFS_ITRUNCATED | MYXFS_NEED_INACTIVE | \
	 MYXFS_INACTIVATING | MYXFS_IQUOTAUNCHECKED)

/*
 * Flags for inode locking.
 * Bit ranges:	1<<1  - 1<<16-1 -- iolock/ilock modes (bitfield)
 *		1<<16 - 1<<32-1 -- lockdep annotation (integers)
 */
#define	MYXFS_IOLOCK_EXCL		(1u << 0)
#define	MYXFS_IOLOCK_SHARED	(1u << 1)
#define	MYXFS_ILOCK_EXCL		(1u << 2)
#define	MYXFS_ILOCK_SHARED	(1u << 3)
#define	MYXFS_MMAPLOCK_EXCL	(1u << 4)
#define	MYXFS_MMAPLOCK_SHARED	(1u << 5)

#define MYXFS_LOCK_MASK		(MYXFS_IOLOCK_EXCL | MYXFS_IOLOCK_SHARED \
				| MYXFS_ILOCK_EXCL | MYXFS_ILOCK_SHARED \
				| MYXFS_MMAPLOCK_EXCL | MYXFS_MMAPLOCK_SHARED)

#define MYXFS_LOCK_FLAGS \
	{ MYXFS_IOLOCK_EXCL,	"IOLOCK_EXCL" }, \
	{ MYXFS_IOLOCK_SHARED,	"IOLOCK_SHARED" }, \
	{ MYXFS_ILOCK_EXCL,	"ILOCK_EXCL" }, \
	{ MYXFS_ILOCK_SHARED,	"ILOCK_SHARED" }, \
	{ MYXFS_MMAPLOCK_EXCL,	"MMAPLOCK_EXCL" }, \
	{ MYXFS_MMAPLOCK_SHARED,	"MMAPLOCK_SHARED" }


/*
 * Flags for lockdep annotations.
 *
 * MYXFS_LOCK_PARENT - for directory operations that require locking a
 * parent directory inode and a child entry inode. IOLOCK requires nesting,
 * MMAPLOCK does not support this class, ILOCK requires a single subclass
 * to differentiate parent from child.
 *
 * MYXFS_LOCK_RTBITMAP/MYXFS_LOCK_RTSUM - the realtime device bitmap and summary
 * inodes do not participate in the normal lock order, and thus have their
 * own subclasses.
 *
 * MYXFS_LOCK_INUMORDER - for locking several inodes at the some time
 * with myxfs_lock_inodes().  This flag is used as the starting subclass
 * and each subsequent lock acquired will increment the subclass by one.
 * However, MAX_LOCKDEP_SUBCLASSES == 8, which means we are greatly
 * limited to the subclasses we can represent via nesting. We need at least
 * 5 inodes nest depth for the ILOCK through rename, and we also have to support
 * MYXFS_ILOCK_PARENT, which gives 6 subclasses.  That's 6 of the 8 subclasses
 * supported by lockdep.
 *
 * This also means we have to number the sub-classes in the lowest bits of
 * the mask we keep, and we have to ensure we never exceed 3 bits of lockdep
 * mask and we can't use bit-masking to build the subclasses. What a mess.
 *
 * Bit layout:
 *
 * Bit		Lock Region
 * 16-19	MYXFS_IOLOCK_SHIFT dependencies
 * 20-23	MYXFS_MMAPLOCK_SHIFT dependencies
 * 24-31	MYXFS_ILOCK_SHIFT dependencies
 *
 * IOLOCK values
 *
 * 0-3		subclass value
 * 4-7		unused
 *
 * MMAPLOCK values
 *
 * 0-3		subclass value
 * 4-7		unused
 *
 * ILOCK values
 * 0-4		subclass values
 * 5		PARENT subclass (not nestable)
 * 6		unused
 * 7		unused
 * 
 */
#define MYXFS_IOLOCK_SHIFT		16
#define MYXFS_IOLOCK_MAX_SUBCLASS		3
#define MYXFS_IOLOCK_DEP_MASK		0x000f0000u

#define MYXFS_MMAPLOCK_SHIFT		20
#define MYXFS_MMAPLOCK_NUMORDER		0
#define MYXFS_MMAPLOCK_MAX_SUBCLASS	3
#define MYXFS_MMAPLOCK_DEP_MASK		0x00f00000u

#define MYXFS_ILOCK_SHIFT			24
#define MYXFS_ILOCK_PARENT_VAL		5u
#define MYXFS_ILOCK_MAX_SUBCLASS		(MYXFS_ILOCK_PARENT_VAL - 1)
#define MYXFS_ILOCK_DEP_MASK		0xff000000u
#define	MYXFS_ILOCK_PARENT		(MYXFS_ILOCK_PARENT_VAL << MYXFS_ILOCK_SHIFT)

#define MYXFS_LOCK_SUBCLASS_MASK	(MYXFS_IOLOCK_DEP_MASK | \
				 MYXFS_MMAPLOCK_DEP_MASK | \
				 MYXFS_ILOCK_DEP_MASK)

#define MYXFS_IOLOCK_DEP(flags)	(((flags) & MYXFS_IOLOCK_DEP_MASK) \
					>> MYXFS_IOLOCK_SHIFT)
#define MYXFS_MMAPLOCK_DEP(flags)	(((flags) & MYXFS_MMAPLOCK_DEP_MASK) \
					>> MYXFS_MMAPLOCK_SHIFT)
#define MYXFS_ILOCK_DEP(flags)	(((flags) & MYXFS_ILOCK_DEP_MASK) \
					>> MYXFS_ILOCK_SHIFT)

/*
 * Layouts are broken in the BREAK_WRITE case to ensure that
 * layout-holders do not collide with local writes. Additionally,
 * layouts are broken in the BREAK_UNMAP case to make sure the
 * layout-holder has a consistent view of the file's extent map. While
 * BREAK_WRITE breaks can be satisfied by recalling FL_LAYOUT leases,
 * BREAK_UNMAP breaks additionally require waiting for busy dax-pages to
 * go idle.
 */
enum layout_break_reason {
        BREAK_WRITE,
        BREAK_UNMAP,
};

/*
 * For multiple groups support: if S_ISGID bit is set in the parent
 * directory, group of new file is set to that of the parent, and
 * new subdirectory gets S_ISGID bit from parent.
 */
#define MYXFS_INHERIT_GID(pip)	\
	(myxfs_has_grpid((pip)->i_mount) || (VFS_I(pip)->i_mode & S_ISGID))

int		myxfs_inactive(struct myxfs_inode *ip);
int		myxfs_lookup(struct myxfs_inode *dp, const struct myxfs_name *name,
			   struct myxfs_inode **ipp, struct myxfs_name *ci_name);
int		myxfs_create(const struct myxfs_icreate_args *iargs,
			   struct myxfs_name *name, struct myxfs_inode **ipp);
int		myxfs_create_tmpfile(const struct myxfs_icreate_args *iargs,
			   struct myxfs_inode **ipp);
int		myxfs_remove(struct myxfs_inode *dp, struct myxfs_name *name,
			   struct myxfs_inode *ip);
int		myxfs_link(struct myxfs_inode *tdp, struct myxfs_inode *sip,
			 struct myxfs_name *target_name);
int		myxfs_rename(struct mnt_idmap *idmap,
			   struct myxfs_inode *src_dp, struct myxfs_name *src_name,
			   struct myxfs_inode *src_ip, struct myxfs_inode *target_dp,
			   struct myxfs_name *target_name,
			   struct myxfs_inode *target_ip, unsigned int flags);

void		myxfs_ilock(myxfs_inode_t *, uint);
int		myxfs_ilock_nowait(myxfs_inode_t *, uint);
void		myxfs_iunlock(myxfs_inode_t *, uint);
void		myxfs_ilock_demote(myxfs_inode_t *, uint);
void		myxfs_assert_ilocked(struct myxfs_inode *, uint);
uint		myxfs_ilock_data_map_shared(struct myxfs_inode *);
uint		myxfs_ilock_attr_map_shared(struct myxfs_inode *);

int		myxfs_ifree(struct myxfs_trans *, struct myxfs_inode *);
int		myxfs_itruncate_extents_flags(struct myxfs_trans **,
				struct myxfs_inode *, int, myxfs_fsize_t, int);
void		myxfs_iext_realloc(myxfs_inode_t *, int, int);

int		myxfs_log_force_inode(struct myxfs_inode *ip);
void		myxfs_iunpin_wait(myxfs_inode_t *);
#define myxfs_ipincount(ip)	((unsigned int) atomic_read(&ip->i_pincount))

int		myxfs_iflush_cluster(struct myxfs_buf *);
void		myxfs_lock_two_inodes(struct myxfs_inode *ip0, uint ip0_mode,
				struct myxfs_inode *ip1, uint ip1_mode);

int myxfs_icreate(struct myxfs_trans *tp, myxfs_ino_t ino,
		const struct myxfs_icreate_args *args, struct myxfs_inode **ipp);

static inline int
myxfs_itruncate_extents(
	struct myxfs_trans	**tpp,
	struct myxfs_inode	*ip,
	int			whichfork,
	myxfs_fsize_t		new_size)
{
	return myxfs_itruncate_extents_flags(tpp, ip, whichfork, new_size, 0);
}

int	myxfs_break_dax_layouts(struct inode *inode, bool *retry);
int	myxfs_break_layouts(struct inode *inode, uint *iolock,
		enum layout_break_reason reason);

static inline void myxfs_update_stable_writes(struct myxfs_inode *ip)
{
	if (bdev_stable_writes(myxfs_inode_buftarg(ip)->bt_bdev))
		mapping_set_stable_writes(VFS_I(ip)->i_mapping);
	else
		mapping_clear_stable_writes(VFS_I(ip)->i_mapping);
}

/*
 * When setting up a newly allocated inode, we need to call
 * myxfs_finish_inode_setup() once the inode is fully instantiated at
 * the VFS level to prevent the rest of the world seeing the inode
 * before we've completed instantiation. Otherwise we can do it
 * the moment the inode lookup is complete.
 */
static inline void myxfs_finish_inode_setup(struct myxfs_inode *ip)
{
	myxfs_iflags_clear(ip, MYXFS_INEW);
	barrier();
	unlock_new_inode(VFS_I(ip));
}

static inline void myxfs_setup_existing_inode(struct myxfs_inode *ip)
{
	myxfs_setup_inode(ip);
	myxfs_setup_iops(ip);
	myxfs_finish_inode_setup(ip);
}

void myxfs_irele(struct myxfs_inode *ip);

extern struct kmem_cache	*myxfs_inode_cache;

/* The default CoW extent size hint. */
#define MYXFS_DEFAULT_COWEXTSZ_HINT 32

bool myxfs_inode_needs_inactive(struct myxfs_inode *ip);

struct myxfs_inode *myxfs_iunlink_lookup(struct myxfs_perag *pag, myxfs_agino_t agino);
int myxfs_iunlink_reload_next(struct myxfs_trans *tp, struct myxfs_buf *agibp,
		myxfs_agino_t prev_agino, myxfs_agino_t next_agino);

void myxfs_end_io(struct work_struct *work);

int myxfs_ilock2_io_mmap(struct myxfs_inode *ip1, struct myxfs_inode *ip2);
void myxfs_iunlock2_io_mmap(struct myxfs_inode *ip1, struct myxfs_inode *ip2);
void myxfs_iunlock2_remapping(struct myxfs_inode *ip1, struct myxfs_inode *ip2);
void myxfs_lock_inodes(struct myxfs_inode **ips, int inodes, uint lock_mode);
void myxfs_sort_inodes(struct myxfs_inode **i_tab, unsigned int num_inodes);

static inline bool
myxfs_inode_unlinked_incomplete(
	const struct myxfs_inode	*ip)
{
	return VFS_IC(ip)->i_nlink == 0 && !myxfs_inode_on_unlinked_list(ip);
}
int myxfs_inode_reload_unlinked_bucket(struct myxfs_trans *tp, struct myxfs_inode *ip);
int myxfs_inode_reload_unlinked(struct myxfs_inode *ip);

bool myxfs_ifork_zapped(const struct myxfs_inode *ip, int whichfork);
void myxfs_inode_count_blocks(struct myxfs_trans *tp, struct myxfs_inode *ip,
		myxfs_filblks_t *dblocks, myxfs_filblks_t *rblocks);
unsigned int myxfs_inode_alloc_unitsize(struct myxfs_inode *ip);

int myxfs_icreate_dqalloc(const struct myxfs_icreate_args *args,
		struct myxfs_dquot **udqpp, struct myxfs_dquot **gdqpp,
		struct myxfs_dquot **pdqpp);

#endif	/* __MYXFS_INODE_H__ */
