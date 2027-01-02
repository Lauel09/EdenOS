/*
 * SPDX-License-Identifier: MPL-2.0
 * Contributor name: Siddharth Upadhyay
 * Contributor email: siddharthu333@gmail.com
 * Year: 2026
 */
/*
 * What ihidev.c, hid.c and hidms.c need from their host.
 * EdenI2CHIDDevice.cpp implements it in the kext; the host unit test
 * implements it over the C library and a simulated device.
 */
#ifndef EDEN_IHIDEV_OS_H
#define EDEN_IHIDEV_OS_H

#include <sys/errno.h>
#include <sys/types.h>
#include <stddef.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

/* zeroed memory, or NULL */
void	*eden_ihid_alloc(size_t);
void	 eden_ihid_free(void *, size_t);
void	 eden_ihid_sleep(unsigned int ms);
void	 eden_ihid_log(const char *, ...) __attribute__((format(printf, 1, 2)));

#ifdef __cplusplus
}
#endif

/* a name for messages; hidms.c reports through two of these */
struct device {
	char	dv_xname[16];
};

#ifndef _KERNEL
#define _KERNEL 1
#endif

/* the C files keep their BSD spellings */
#ifndef __cplusplus
#define M_WAITOK	0
#define M_ZERO		0
#define M_NOWAIT	0
#define malloc(size, type, flags)	eden_ihid_alloc(size)
#define free(ptr, type, size)		eden_ihid_free((ptr), (size))
#ifndef EDEN_IHIDEV_HOST
#define printf		eden_ihid_log
#define memcpy(d, s, n)	__builtin_memcpy((d), (s), (n))
#define memset(d, c, n)	__builtin_memset((d), (c), (n))
#endif
#define spltty()	0
#define splx(s)		((void)(s))
#endif

/* both architectures are little endian */
#ifndef letoh16
#define letoh16(x)	((uint16_t)(x))
#endif
#ifndef htole16
#define htole16(x)	((uint16_t)(x))
#endif
#ifndef __packed
#define __packed	__attribute__((packed))
#endif

#endif /* EDEN_IHIDEV_OS_H */
