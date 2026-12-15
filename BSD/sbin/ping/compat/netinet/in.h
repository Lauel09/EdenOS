// SPDX-License-Identifier: MPL-2.0
// FreeBSD's <netinet/in.h> exposes the RFC 3542 IPv6 socket options;
// Darwin's in6.h (included from in.h) gates them on __APPLE_USE_RFC_3542.
#ifndef _PING_COMPAT_NETINET_IN_H
#define _PING_COMPAT_NETINET_IN_H

#ifndef __APPLE_USE_RFC_3542
#define __APPLE_USE_RFC_3542
#endif
#include_next <netinet/in.h>

#endif
