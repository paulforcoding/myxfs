// SPDX-License-Identifier: GPL-2.0
/*
 * Copyright (c) 2000-2002,2005 Silicon Graphics, Inc.
 * All Rights Reserved.
 */
#ifndef	__MYXFS_ERROR_H__
#define	__MYXFS_ERROR_H__

struct myxfs_mount;

extern void myxfs_error_report(const char *tag, int level, struct myxfs_mount *mp,
			const char *filename, int linenum,
			myxfs_failaddr_t failaddr);
extern void myxfs_corruption_error(const char *tag, int level,
			struct myxfs_mount *mp, const void *buf, size_t bufsize,
			const char *filename, int linenum,
			myxfs_failaddr_t failaddr);
void myxfs_buf_corruption_error(struct myxfs_buf *bp, myxfs_failaddr_t fa);
extern void myxfs_buf_verifier_error(struct myxfs_buf *bp, int error,
			const char *name, const void *buf, size_t bufsz,
			myxfs_failaddr_t failaddr);
extern void myxfs_verifier_error(struct myxfs_buf *bp, int error,
			myxfs_failaddr_t failaddr);
extern void myxfs_inode_verifier_error(struct myxfs_inode *ip, int error,
			const char *name, const void *buf, size_t bufsz,
			myxfs_failaddr_t failaddr);

#define	MYXFS_ERROR_REPORT(e, lvl, mp)	\
	myxfs_error_report(e, lvl, mp, __FILE__, __LINE__, __return_address)
#define	MYXFS_CORRUPTION_ERROR(e, lvl, mp, buf, bufsize)	\
	myxfs_corruption_error(e, lvl, mp, buf, bufsize, \
			     __FILE__, __LINE__, __return_address)

#define MYXFS_ERRLEVEL_OFF	0
#define MYXFS_ERRLEVEL_LOW	1
#define MYXFS_ERRLEVEL_HIGH	5

/* Dump 128 bytes of any corrupt buffer */
#define MYXFS_CORRUPTION_DUMP_LEN		(128)

#ifdef DEBUG
extern int myxfs_errortag_init(struct myxfs_mount *mp);
extern void myxfs_errortag_del(struct myxfs_mount *mp);
extern bool myxfs_errortag_test(struct myxfs_mount *mp, const char *expression,
		const char *file, int line, unsigned int error_tag);
#define MYXFS_TEST_ERROR(expr, mp, tag)		\
	((expr) || myxfs_errortag_test((mp), #expr, __FILE__, __LINE__, (tag)))
bool myxfs_errortag_enabled(struct myxfs_mount *mp, unsigned int tag);
#define MYXFS_ERRORTAG_DELAY(mp, tag)		\
	do { \
		might_sleep(); \
		if (!myxfs_errortag_enabled((mp), (tag))) \
			break; \
		myxfs_warn_ratelimited((mp), \
"Injecting %ums delay at file %s, line %d, on filesystem \"%s\"", \
				(mp)->m_errortag[(tag)], __FILE__, __LINE__, \
				(mp)->m_super->s_id); \
		mdelay((mp)->m_errortag[(tag)]); \
	} while (0)

extern int myxfs_errortag_get(struct myxfs_mount *mp, unsigned int error_tag);
extern int myxfs_errortag_set(struct myxfs_mount *mp, unsigned int error_tag,
		unsigned int tag_value);
extern int myxfs_errortag_add(struct myxfs_mount *mp, unsigned int error_tag);
extern int myxfs_errortag_clearall(struct myxfs_mount *mp);
#else
#define myxfs_errortag_init(mp)			(0)
#define myxfs_errortag_del(mp)
#define MYXFS_TEST_ERROR(expr, mp, tag)		(expr)
#define MYXFS_ERRORTAG_DELAY(mp, tag)		((void)0)
#define myxfs_errortag_set(mp, tag, val)		(ENOSYS)
#define myxfs_errortag_add(mp, tag)		(ENOSYS)
#define myxfs_errortag_clearall(mp)		(ENOSYS)
#endif /* DEBUG */

/*
 * MYXFS panic tags -- allow a call to myxfs_alert_tag() be turned into
 *			a panic by setting fs.myxfs.panic_mask in a sysctl.
 */
#define		MYXFS_NO_PTAG			0u
#define		MYXFS_PTAG_IFLUSH			(1u << 0)
#define		MYXFS_PTAG_LOGRES			(1u << 1)
#define		MYXFS_PTAG_AILDELETE		(1u << 2)
#define		MYXFS_PTAG_ERROR_REPORT		(1u << 3)
#define		MYXFS_PTAG_SHUTDOWN_CORRUPT	(1u << 4)
#define		MYXFS_PTAG_SHUTDOWN_IOERROR	(1u << 5)
#define		MYXFS_PTAG_SHUTDOWN_LOGERROR	(1u << 6)
#define		MYXFS_PTAG_FSBLOCK_ZERO		(1u << 7)
#define		MYXFS_PTAG_VERIFIER_ERROR		(1u << 8)

#define		MYXFS_PTAG_MASK	(MYXFS_PTAG_IFLUSH | \
				 MYXFS_PTAG_LOGRES | \
				 MYXFS_PTAG_AILDELETE | \
				 MYXFS_PTAG_ERROR_REPORT | \
				 MYXFS_PTAG_SHUTDOWN_CORRUPT | \
				 MYXFS_PTAG_SHUTDOWN_IOERROR | \
				 MYXFS_PTAG_SHUTDOWN_LOGERROR | \
				 MYXFS_PTAG_FSBLOCK_ZERO | \
				 MYXFS_PTAG_VERIFIER_ERROR)

#define MYXFS_PTAG_STRINGS \
	{ MYXFS_NO_PTAG,			"none" }, \
	{ MYXFS_PTAG_IFLUSH,		"iflush" }, \
	{ MYXFS_PTAG_LOGRES,		"logres" }, \
	{ MYXFS_PTAG_AILDELETE,		"aildelete" }, \
	{ MYXFS_PTAG_ERROR_REPORT	,	"error_report" }, \
	{ MYXFS_PTAG_SHUTDOWN_CORRUPT,	"corrupt" }, \
	{ MYXFS_PTAG_SHUTDOWN_IOERROR,	"ioerror" }, \
	{ MYXFS_PTAG_SHUTDOWN_LOGERROR,	"logerror" }, \
	{ MYXFS_PTAG_FSBLOCK_ZERO,	"fsb_zero" }, \
	{ MYXFS_PTAG_VERIFIER_ERROR,	"verifier" }

#endif	/* __MYXFS_ERROR_H__ */
