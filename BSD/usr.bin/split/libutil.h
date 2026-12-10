/*-
 * X1 port note: Apple macOS Libsystem does not ship FreeBSD's libutil.h.
 * The Apple OSS split source includes it for expand_number(3) and strtonum(3).
 * Provide the declarations locally rather than bending the Apple-derived tool.
 */
#ifndef _X1_LIBUTIL_H_
#define _X1_LIBUTIL_H_

#include <stdint.h>

int expand_number(const char *buf, uint64_t *num);
long long strtonum(const char *numstr, long long minval, long long maxval,
    const char **errstrp);

#endif
