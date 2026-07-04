// SPDX-License-Identifier: GPL-2.0
/*
 * Copyright (c) 2022-2024 Oracle.
 * All Rights Reserved.
 */
#ifndef	__MYXFS_PARENT_H__
#define	__MYXFS_PARENT_H__

/* Metadata validators */
bool myxfs_parent_namecheck(unsigned int attr_flags, const void *name,
		size_t length);
bool myxfs_parent_valuecheck(struct myxfs_mount *mp, const void *value,
		size_t valuelen);

myxfs_dahash_t myxfs_parent_hashval(struct myxfs_mount *mp, const uint8_t *name,
		int namelen, myxfs_ino_t parent_ino);
myxfs_dahash_t myxfs_parent_hashattr(struct myxfs_mount *mp, const uint8_t *name,
		int namelen, const void *value, int valuelen);

/* Initializes a myxfs_parent_rec to be stored as an attribute name. */
static inline void
myxfs_parent_rec_init(
	struct myxfs_parent_rec	*rec,
	myxfs_ino_t		ino,
	uint32_t		gen)
{
	rec->p_ino = cpu_to_be64(ino);
	rec->p_gen = cpu_to_be32(gen);
}

/* Initializes a myxfs_parent_rec to be stored as an attribute name. */
static inline void
myxfs_inode_to_parent_rec(
	struct myxfs_parent_rec	*rec,
	const struct myxfs_inode	*dp)
{
	myxfs_parent_rec_init(rec, dp->i_ino, VFS_IC(dp)->i_generation);
}

extern struct kmem_cache	*myxfs_parent_args_cache;

/*
 * Parent pointer information needed to pass around the deferred xattr update
 * machinery.
 */
struct myxfs_parent_args {
	struct myxfs_parent_rec	rec;
	struct myxfs_parent_rec	new_rec;
	struct myxfs_da_args	args;
};

/*
 * Start a parent pointer update by allocating the context object we need to
 * perform a parent pointer update.
 */
static inline int
myxfs_parent_start(
	struct myxfs_mount	*mp,
	struct myxfs_parent_args	**ppargsp)
{
	if (!myxfs_has_parent(mp)) {
		*ppargsp = NULL;
		return 0;
	}

	*ppargsp = kmem_cache_zalloc(myxfs_parent_args_cache, GFP_KERNEL);
	if (!*ppargsp)
		return -ENOMEM;
	return 0;
}

/* Finish a parent pointer update by freeing the context object. */
static inline void
myxfs_parent_finish(
	struct myxfs_mount	*mp,
	struct myxfs_parent_args	*ppargs)
{
	if (ppargs)
		kmem_cache_free(myxfs_parent_args_cache, ppargs);
}

int myxfs_parent_addname(struct myxfs_trans *tp, struct myxfs_parent_args *ppargs,
		struct myxfs_inode *dp, const struct myxfs_name *parent_name,
		struct myxfs_inode *child);
int myxfs_parent_removename(struct myxfs_trans *tp, struct myxfs_parent_args *ppargs,
		struct myxfs_inode *dp, const struct myxfs_name *parent_name,
		struct myxfs_inode *child);
int myxfs_parent_replacename(struct myxfs_trans *tp,
		struct myxfs_parent_args *ppargs,
		struct myxfs_inode *old_dp, const struct myxfs_name *old_name,
		struct myxfs_inode *new_dp, const struct myxfs_name *new_name,
		struct myxfs_inode *child);

int myxfs_parent_from_attr(struct myxfs_mount *mp, unsigned int attr_flags,
		const unsigned char *name, unsigned int namelen,
		const void *value, unsigned int valuelen,
		myxfs_ino_t *parent_ino, uint32_t *parent_gen);

/* Repair functions */
int myxfs_parent_lookup(struct myxfs_trans *tp, struct myxfs_inode *ip,
		const struct myxfs_name *name, struct myxfs_parent_rec *pptr,
		struct myxfs_da_args *scratch);
int myxfs_parent_set(struct myxfs_inode *ip, myxfs_ino_t owner,
		const struct myxfs_name *name, struct myxfs_parent_rec *pptr,
		struct myxfs_da_args *scratch);
int myxfs_parent_unset(struct myxfs_inode *ip, myxfs_ino_t owner,
		const struct myxfs_name *name, struct myxfs_parent_rec *pptr,
		struct myxfs_da_args *scratch);

#endif /* __MYXFS_PARENT_H__ */
