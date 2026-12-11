/*	TargetConditionals.h
	Copyright (c) 2010-2014, Apple Inc. All rights reserved.
	For CF on Linux ONLY; on Apple platforms use the SDK header.
*/

#if defined(__APPLE__)
#include_next <TargetConditionals.h>
#else
#ifndef __TARGETCONDITIONALS__
#define __TARGETCONDITIONALS__

#define TARGET_OS_MAC               0
#define TARGET_OS_WIN32             0
#define TARGET_OS_UNIX              0
#define TARGET_OS_EMBEDDED          0 
#define TARGET_OS_IPHONE            0 
#define TARGET_IPHONE_SIMULATOR     0 
#define TARGET_OS_LINUX             1

#endif  /* __TARGETCONDITIONALS__ */
#endif
