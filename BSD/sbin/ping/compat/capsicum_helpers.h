// SPDX-License-Identifier: MPL-2.0
// Capsicum helper shims for the FreeBSD ping import on Darwin.
#ifndef _PING_COMPAT_CAPSICUM_HELPERS_H
#define _PING_COMPAT_CAPSICUM_HELPERS_H

#include <sys/capsicum.h>

static inline void
caph_cache_catpages(void)
{
}

static inline int
caph_enter_casper(void)
{
	return (0);
}

static inline int
caph_rights_limit(int fd, const cap_rights_t *rights)
{
	(void)fd;
	(void)rights;
	return (0);
}

static inline int
caph_limit_stdout(void)
{
	return (0);
}

static inline int
caph_limit_stderr(void)
{
	return (0);
}

#endif
