// SPDX-License-Identifier: MPL-2.0
// FreeBSD <sys/param.h> helpers used by the ping import.
#ifndef _PING_COMPAT_SYS_PARAM_H
#define _PING_COMPAT_SYS_PARAM_H

#include_next <sys/param.h>

#ifndef nitems
#define nitems(x)	(sizeof(x) / sizeof((x)[0]))
#endif

#endif
