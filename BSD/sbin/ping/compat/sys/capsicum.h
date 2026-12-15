// SPDX-License-Identifier: MPL-2.0
// Darwin has no Capsicum. This shim satisfies the FreeBSD ping import:
// capability rights become no-ops so the imported source stays unchanged.
#ifndef _PING_COMPAT_SYS_CAPSICUM_H
#define _PING_COMPAT_SYS_CAPSICUM_H

typedef struct {
	unsigned long bits;
} cap_rights_t;

#define CAP_RECV		0x0001
#define CAP_EVENT		0x0002
#define CAP_SETSOCKOPT		0x0004
#define CAP_SEND		0x0008

#define cap_rights_init(r, ...)	((void)(r), (void)0)
#define cap_rights_clear(r, ...)	((void)(r), (void)0)

#endif
