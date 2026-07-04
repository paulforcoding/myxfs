# SPDX-License-Identifier: GPL-2.0
#
# MyXfs Kernel Module Makefile
# Build: make -j4   (on target kernel: CentOS Stream 9 aarch64)
# Module: myxfs.ko  (filesystem type "myxfs")

obj-m := myxfs.o

ccflags-y := -I$(src) -I$(src)/libxfs

# Config defines matching VM kernel (5.14.0-719.el9.aarch64)
ccflags-y += -DCONFIG_XFS_FS
ccflags-y += -DCONFIG_XFS_QUOTA
ccflags-y += -DCONFIG_XFS_POSIX_ACL
ccflags-y += -DCONFIG_XFS_DRAIN_INTENTS
ccflags-y += -DCONFIG_XFS_LIVE_HOOKS
ccflags-y += -DCONFIG_XFS_MEMORY_BUFS
ccflags-y += -DCONFIG_XFS_ONLINE_SCRUB
ccflags-y += -DCONFIG_XFS_SUPPORT_V4
ccflags-y += -DCONFIG_XFS_SUPPORT_ASCII_CI
# Kernel-wide configs (SYSCTL, EXPORTFS_BLOCK_OPS, MEMORY_FAILURE, FS_DAX, etc.)
# are provided by the kernel build system's autoconf.h — do NOT redefine here.
# CONFIG_COMPAT=n on this VM: xfs_ioctl32.o is excluded.

# Trace objects (compile first — tracing macros blow up easily)
myxfs-y := xfs_trace.o

# libxfs core code
myxfs-y += $(addprefix libxfs/, \
    xfs_group.o xfs_ag.o xfs_ag_resv.o \
    xfs_alloc.o xfs_alloc_btree.o \
    xfs_attr.o xfs_attr_leaf.o xfs_attr_remote.o \
    xfs_bit.o xfs_bmap.o xfs_bmap_btree.o \
    xfs_btree.o xfs_btree_staging.o \
    xfs_da_btree.o xfs_defer.o \
    xfs_dir2.o xfs_dir2_block.o xfs_dir2_data.o \
    xfs_dir2_leaf.o xfs_dir2_node.o xfs_dir2_sf.o \
    xfs_dquot_buf.o xfs_exchmaps.o \
    xfs_ialloc.o xfs_ialloc_btree.o \
    xfs_iext_tree.o xfs_inode_fork.o \
    xfs_inode_buf.o xfs_inode_util.o \
    xfs_log_rlimit.o xfs_metadir.o xfs_metafile.o \
    xfs_parent.o xfs_rmap.o xfs_rmap_btree.o \
    xfs_refcount.o xfs_refcount_btree.o \
    xfs_sb.o xfs_symlink_remote.o \
    xfs_trans_inode.o xfs_trans_resv.o \
    xfs_trans_space.o xfs_types.o \
)
# Note: libxfs/xfs_rtbitmap.c, xfs_rtgroup.c, xfs_btree_mem.c excluded (RT=n, BTREE_IN_MEM=n)

# highlevel code
myxfs-y += xfs_aops.o xfs_attr_inactive.o xfs_attr_list.o \
    xfs_bmap_util.o xfs_bio_io.o xfs_buf.o \
    xfs_dahash_test.o xfs_dir2_readdir.o xfs_discard.o \
    xfs_error.o xfs_exchrange.o xfs_export.o \
    xfs_extent_busy.o xfs_file.o xfs_filestream.o \
    xfs_fsmap.o xfs_fsops.o xfs_globals.o xfs_handle.o \
    xfs_health.o xfs_icache.o xfs_ioctl.o \
    xfs_iomap.o xfs_iops.o xfs_inode.o \
    xfs_itable.o xfs_iwalk.o xfs_message.o \
    xfs_mount.o xfs_mru_cache.o xfs_pwork.o \
    xfs_reflink.o xfs_stats.o xfs_super.o \
    xfs_symlink.o xfs_sysfs.o xfs_trans.o xfs_xattr.o

# low-level transaction/log code
myxfs-y += xfs_log.o xfs_log_cil.o \
    xfs_bmap_item.o xfs_buf_item.o xfs_buf_item_recover.o \
    xfs_dquot_item_recover.o xfs_exchmaps_item.o \
    xfs_extfree_item.o xfs_attr_item.o \
    xfs_icreate_item.o xfs_inode_item.o \
    xfs_inode_item_recover.o xfs_iunlink_item.o \
    xfs_refcount_item.o xfs_rmap_item.o \
    xfs_log_recover.o xfs_trans_ail.o xfs_trans_buf.o

# quota (CONFIG_XFS_QUOTA=y)
myxfs-y += xfs_dquot.o xfs_dquot_item.o xfs_trans_dquot.o \
    xfs_qm_syscalls.o xfs_qm_bhv.o xfs_qm.o xfs_quotaops.o

# POSIX ACL (CONFIG_XFS_POSIX_ACL=y)
myxfs-y += xfs_acl.o

# compatibility (CONFIG_SYSCTL=y, CONFIG_EXPORTFS_BLOCK_OPS=y)
# CONFIG_COMPAT=n: xfs_ioctl32.o excluded; MEMORY_FAILURE=y + FS_DAX=y: notify_failure included
myxfs-y += xfs_sysctl.o xfs_pnfs.o xfs_notify_failure.o

# Drain intents / live hooks / memory bufs
myxfs-y += xfs_drain.o xfs_hooks.o xfs_buf_mem.o

# online scrub (CONFIG_XFS_ONLINE_SCRUB=y, CONFIG_XFS_ONLINE_REPAIR=n)
myxfs-y += $(addprefix scrub/, \
    trace.o agb_bitmap.o agheader.o alloc.o attr.o \
    bitmap.o bmap.o btree.o common.o dabtree.o dir.o \
    dirtree.o fscounters.o health.o ialloc.o inode.o \
    iscan.o listxattr.o metapath.o nlinks.o parent.o \
    readdir.o refcount.o rmap.o scrub.o symlink.o \
    xfarray.o xfblob.o xfile.o \
)
# scrub quota files (CONFIG_XFS_QUOTA=y under scrub)
myxfs-y += scrub/dqiterate.o scrub/quota.o scrub/quotacheck.o
# Note: scrub RT files (rgsuper, rtbitmap, rtsummary) excluded (RT=n)
# Note: scrub repair files excluded (ONLINE_REPAIR=n)
# Note: scrub/stats.o excluded (ONLINE_SCRUB_STATS=n)

KDIR := /lib/modules/$(shell uname -r)/build
PWD  := $(shell pwd)

all:
	$(MAKE) -C $(KDIR) M=$(PWD) modules

clean:
	$(MAKE) -C $(KDIR) M=$(PWD) clean
