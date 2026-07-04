/* SPDX-License-Identifier: GPL-2.0+ */
/*
 * Copyright (C) 2016 Oracle.  All Rights Reserved.
 * Author: Darrick J. Wong <darrick.wong@oracle.com>
 */
#ifndef __MYXFS_AG_RESV_H__
#define	__MYXFS_AG_RESV_H__

void myxfs_ag_resv_free(struct myxfs_perag *pag);
int myxfs_ag_resv_init(struct myxfs_perag *pag, struct myxfs_trans *tp);

bool myxfs_ag_resv_critical(struct myxfs_perag *pag, enum myxfs_ag_resv_type type);
myxfs_extlen_t myxfs_ag_resv_needed(struct myxfs_perag *pag,
		enum myxfs_ag_resv_type type);

void myxfs_ag_resv_alloc_extent(struct myxfs_perag *pag, enum myxfs_ag_resv_type type,
		struct myxfs_alloc_arg *args);
void myxfs_ag_resv_free_extent(struct myxfs_perag *pag, enum myxfs_ag_resv_type type,
		struct myxfs_trans *tp, myxfs_extlen_t len);

static inline struct myxfs_ag_resv *
myxfs_perag_resv(
	struct myxfs_perag	*pag,
	enum myxfs_ag_resv_type	type)
{
	switch (type) {
	case MYXFS_AG_RESV_METADATA:
		return &pag->pag_meta_resv;
	case MYXFS_AG_RESV_RMAPBT:
		return &pag->pag_rmapbt_resv;
	default:
		return NULL;
	}
}

#endif	/* __MYXFS_AG_RESV_H__ */
