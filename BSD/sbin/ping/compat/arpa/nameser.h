// SPDX-License-Identifier: MPL-2.0
// FreeBSD's <arpa/nameser.h> provides MAXDNAME; Darwin keeps it in
// <arpa/nameser_compat.h>.
#ifndef _PING_COMPAT_ARPA_NAMESER_H
#define _PING_COMPAT_ARPA_NAMESER_H

#include_next <arpa/nameser.h>
#include <arpa/nameser_compat.h>

#endif
