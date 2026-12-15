// SPDX-License-Identifier: MPL-2.0
// FreeBSD strtonum(3) semantics on Darwin.
#ifndef _PING_COMPAT_STDLIB_H
#define _PING_COMPAT_STDLIB_H

#include_next <stdlib.h>
#include <errno.h>
#include <limits.h>

static inline long long
strtonum(const char *numstr, long long minval, long long maxval,
    const char **errstrp)
{
	long long ll;
	char *ep;
	const char *errstr;
	int err;

	ll = 0;
	errstr = NULL;
	err = 0;
	if (minval > maxval) {
		err = EINVAL;
		errstr = "invalid";
	} else {
		errno = 0;
		ll = strtoll(numstr, &ep, 10);
		if (numstr == ep || *ep != '\0') {
			err = EINVAL;
			errstr = "invalid";
		} else if ((ll == LLONG_MIN && errno == ERANGE) || ll < minval) {
			err = ERANGE;
			errstr = "too small";
		} else if ((ll == LLONG_MAX && errno == ERANGE) || ll > maxval) {
			err = ERANGE;
			errstr = "too large";
		}
	}
	if (errstrp != NULL)
		*errstrp = errstr;
	errno = err;
	if (err != 0)
		ll = 0;
	return (ll);
}

#endif
