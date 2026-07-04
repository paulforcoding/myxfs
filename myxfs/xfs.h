// SPDX-License-Identifier: GPL-2.0
/*
 * Copyright (c) 2000-2003,2005 Silicon Graphics, Inc.
 * All Rights Reserved.
 */
#ifndef __MYXFS_H__
#define __MYXFS_H__

#ifdef CONFIG_XFS_DEBUG
#define DEBUG 1
#endif

#ifdef CONFIG_XFS_DEBUG_EXPENSIVE
#define DEBUG_EXPENSIVE 1
#endif

#ifdef CONFIG_XFS_ASSERT_FATAL
#define MYXFS_ASSERT_FATAL 1
#endif

#ifdef CONFIG_XFS_WARN
#define MYXFS_WARN 1
#endif


#include "xfs_linux.h"

#endif	/* __MYXFS_H__ */
