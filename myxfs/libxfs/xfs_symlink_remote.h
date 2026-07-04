// SPDX-License-Identifier: GPL-2.0
/*
 * Copyright (c) 2000-2005 Silicon Graphics, Inc.
 * Copyright (c) 2013 Red Hat, Inc.
 * All Rights Reserved.
 */
#ifndef __MYXFS_SYMLINK_REMOTE_H
#define __MYXFS_SYMLINK_REMOTE_H

/*
 * Symlink decoding/encoding functions
 */
int myxfs_symlink_blocks(struct myxfs_mount *mp, int pathlen);
int myxfs_symlink_hdr_set(struct myxfs_mount *mp, myxfs_ino_t ino, uint32_t offset,
			uint32_t size, struct myxfs_buf *bp);
bool myxfs_symlink_hdr_ok(myxfs_ino_t ino, uint32_t offset,
			uint32_t size, struct myxfs_buf *bp);
void myxfs_symlink_local_to_remote(struct myxfs_trans *tp, struct myxfs_buf *bp,
				 struct myxfs_inode *ip, struct myxfs_ifork *ifp,
				 void *priv);
myxfs_failaddr_t myxfs_symlink_shortform_verify(void *sfp, int64_t size);
int myxfs_symlink_remote_read(struct myxfs_inode *ip, char *link);
int myxfs_symlink_write_target(struct myxfs_trans *tp, struct myxfs_inode *ip,
		myxfs_ino_t owner, const char *target_path, int pathlen,
		myxfs_fsblock_t fs_blocks, uint resblks);
int myxfs_symlink_remote_truncate(struct myxfs_trans *tp, struct myxfs_inode *ip);

#endif /* __MYXFS_SYMLINK_REMOTE_H */
