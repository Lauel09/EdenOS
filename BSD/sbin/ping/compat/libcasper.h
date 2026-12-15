// SPDX-License-Identifier: MPL-2.0
// Darwin has no casper(4) service. Name resolution goes straight to libc.
#ifndef _PING_COMPAT_LIBCASPER_H
#define _PING_COMPAT_LIBCASPER_H

#include <netdb.h>
#include <sys/socket.h>

typedef void *cap_channel_t;

struct hostent *gethostbyname2(const char *, int);

static inline cap_channel_t *
cap_init(void)
{
	static int dummy;

	return ((cap_channel_t *)&dummy);
}

#define cap_service_open(cas, name)	((void)(name), (cas))
#define cap_close(c)			((void)(c), (void)0)

#define cap_gethostbyname2(c, name, af)	gethostbyname2((name), (af))
#define cap_gethostbyaddr(c, addr, len, af) \
	gethostbyaddr((addr), (len), (af))
#define cap_getaddrinfo(c, node, service, hints, res) \
	getaddrinfo((node), (service), (hints), (res))
#define cap_getnameinfo(c, sa, salen, host, hostlen, serv, servlen, flags) \
	getnameinfo((sa), (salen), (host), (hostlen), (serv), (servlen), (flags))

#endif
