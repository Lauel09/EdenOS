/*-
 * X1 port note: Apple macOS Libsystem does not ship FreeBSD's libutil.h.
 * The Apple OSS du source includes it for humanize_number(3), expand_number(3)
 * and the HN_* flags.  humanize_number is provided by BSD/lib/libutil; the
 * other two use local X1 compatibility copies.  Keep the Apple-derived tool
 * unchanged.
 */
#ifndef _X1_DU_LIBUTIL_H_
#define _X1_DU_LIBUTIL_H_

#include <stdint.h>

#define HN_DECIMAL		0x01
#define HN_NOSPACE		0x02
#define HN_B			0x04
#define HN_DIVISOR_1000		0x08
#define HN_IEC_PREFIXES		0x10
#define HN_GETSCALE		0x10
#define HN_AUTOSCALE		0x20

int humanize_number(char *, size_t, int64_t, const char *, int, int);
int expand_number(const char *, uint64_t *);
long long strtonum(const char *, long long, long long, const char **);

#endif
