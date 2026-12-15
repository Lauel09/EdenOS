// SPDX-License-Identifier: MPL-2.0
// FreeBSD <sys/cdefs.h> extensions used by the ping import, on Darwin.
#ifndef _PING_COMPAT_SYS_CDEFS_H
#define _PING_COMPAT_SYS_CDEFS_H

#include_next <sys/cdefs.h>

#ifndef __aligned
#define __aligned(n)	__attribute__((aligned(n)))
#endif

#endif
