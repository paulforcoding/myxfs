/* SPDX-License-Identifier: GPL-2.0 */
#ifndef __MYXFS_MESSAGE_H
#define __MYXFS_MESSAGE_H 1

#include <linux/once_lite.h>

struct myxfs_mount;

extern __printf(3, 4)
void myxfs_printk_level(const char *kern_level, const struct myxfs_mount *mp,
			const char *fmt, ...);

#define myxfs_printk_index_wrap(kern_level, mp, fmt, ...)		\
({								\
	printk_index_subsys_emit("%sMYXFS%s: ", kern_level, fmt);	\
	myxfs_printk_level(kern_level, mp, fmt, ##__VA_ARGS__);	\
})
#define myxfs_emerg(mp, fmt, ...) \
	myxfs_printk_index_wrap(KERN_EMERG, mp, fmt, ##__VA_ARGS__)
#define myxfs_alert(mp, fmt, ...) \
	myxfs_printk_index_wrap(KERN_ALERT, mp, fmt, ##__VA_ARGS__)
#define myxfs_crit(mp, fmt, ...) \
	myxfs_printk_index_wrap(KERN_CRIT, mp, fmt, ##__VA_ARGS__)
#define myxfs_err(mp, fmt, ...) \
	myxfs_printk_index_wrap(KERN_ERR, mp, fmt, ##__VA_ARGS__)
#define myxfs_warn(mp, fmt, ...) \
	myxfs_printk_index_wrap(KERN_WARNING, mp, fmt, ##__VA_ARGS__)
#define myxfs_notice(mp, fmt, ...) \
	myxfs_printk_index_wrap(KERN_NOTICE, mp, fmt, ##__VA_ARGS__)
#define myxfs_info(mp, fmt, ...) \
	myxfs_printk_index_wrap(KERN_INFO, mp, fmt, ##__VA_ARGS__)
#ifdef DEBUG
#define myxfs_debug(mp, fmt, ...) \
	myxfs_printk_index_wrap(KERN_DEBUG, mp, fmt, ##__VA_ARGS__)
#else
#define myxfs_debug(mp, fmt, ...) do {} while (0)
#endif

#define myxfs_alert_tag(mp, tag, fmt, ...)			\
({								\
	printk_index_subsys_emit("%sMYXFS%s: ", KERN_ALERT, fmt);	\
	_myxfs_alert_tag(mp, tag, fmt, ##__VA_ARGS__);		\
})

extern __printf(3, 4)
void _myxfs_alert_tag(const struct myxfs_mount *mp, uint32_t tag,
		    const char *fmt, ...);

#define myxfs_printk_ratelimited(func, dev, fmt, ...)			\
do {									\
	static DEFINE_RATELIMIT_STATE(_rs,				\
				      DEFAULT_RATELIMIT_INTERVAL,	\
				      DEFAULT_RATELIMIT_BURST);		\
	if (__ratelimit(&_rs))						\
		func(dev, fmt, ##__VA_ARGS__);				\
} while (0)

#define myxfs_printk_once(func, dev, fmt, ...)			\
	DO_ONCE_LITE(func, dev, fmt, ##__VA_ARGS__)

#define myxfs_emerg_ratelimited(dev, fmt, ...)				\
	myxfs_printk_ratelimited(myxfs_emerg, dev, fmt, ##__VA_ARGS__)
#define myxfs_alert_ratelimited(dev, fmt, ...)				\
	myxfs_printk_ratelimited(myxfs_alert, dev, fmt, ##__VA_ARGS__)
#define myxfs_crit_ratelimited(dev, fmt, ...)				\
	myxfs_printk_ratelimited(myxfs_crit, dev, fmt, ##__VA_ARGS__)
#define myxfs_err_ratelimited(dev, fmt, ...)				\
	myxfs_printk_ratelimited(myxfs_err, dev, fmt, ##__VA_ARGS__)
#define myxfs_warn_ratelimited(dev, fmt, ...)				\
	myxfs_printk_ratelimited(myxfs_warn, dev, fmt, ##__VA_ARGS__)
#define myxfs_notice_ratelimited(dev, fmt, ...)				\
	myxfs_printk_ratelimited(myxfs_notice, dev, fmt, ##__VA_ARGS__)
#define myxfs_info_ratelimited(dev, fmt, ...)				\
	myxfs_printk_ratelimited(myxfs_info, dev, fmt, ##__VA_ARGS__)
#define myxfs_debug_ratelimited(dev, fmt, ...)				\
	myxfs_printk_ratelimited(myxfs_debug, dev, fmt, ##__VA_ARGS__)

#define myxfs_warn_once(dev, fmt, ...)				\
	myxfs_printk_once(myxfs_warn, dev, fmt, ##__VA_ARGS__)
#define myxfs_notice_once(dev, fmt, ...)				\
	myxfs_printk_once(myxfs_notice, dev, fmt, ##__VA_ARGS__)
#define myxfs_info_once(dev, fmt, ...)				\
	myxfs_printk_once(myxfs_info, dev, fmt, ##__VA_ARGS__)

void assfail(struct myxfs_mount *mp, char *expr, char *f, int l);
void asswarn(struct myxfs_mount *mp, char *expr, char *f, int l);

extern void myxfs_hex_dump(const void *p, int length);

void myxfs_buf_alert_ratelimited(struct myxfs_buf *bp, const char *rlmsg,
			       const char *fmt, ...);

enum myxfs_experimental_feat {
	MYXFS_EXPERIMENTAL_PNFS,
	MYXFS_EXPERIMENTAL_SCRUB,
	MYXFS_EXPERIMENTAL_SHRINK,
	MYXFS_EXPERIMENTAL_LARP,
	MYXFS_EXPERIMENTAL_EXCHRANGE,
	MYXFS_EXPERIMENTAL_PPTR,
	MYXFS_EXPERIMENTAL_METADIR,

	MYXFS_EXPERIMENTAL_MAX,
};
void myxfs_warn_experimental(struct myxfs_mount *mp, enum myxfs_experimental_feat f);

#endif	/* __MYXFS_MESSAGE_H */
