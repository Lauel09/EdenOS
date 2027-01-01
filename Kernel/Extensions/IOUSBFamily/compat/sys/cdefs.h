/*
 * SPDX-License-Identifier: MPL-2.0
 * Contributor name: Siddharth Upadhyay
 * Contributor email: siddharthu333@gmail.com
 * Year: 2026
 *
 * The sys/cdefs.h macros the FreeBSD sources use.
 */
#ifndef EDEN_USB_SYS_CDEFS_H
#define EDEN_USB_SYS_CDEFS_H

#define	__CONCAT1(x, y) x ## y
#define	__CONCAT(x, y) __CONCAT1(x, y)
#define	__STRING(x) #x
#define	__unused __attribute__((__unused__))
#define	__used __attribute__((__used__))
#define	__diagused __attribute__((__unused__))
#define	__witness_used __attribute__((__unused__))
#define	__packed __attribute__((__packed__))
#define	__aligned(x) __attribute__((__aligned__(x)))
#define	__dead2 __attribute__((__noreturn__))
#define	__pure2 __attribute__((__const__))
#define	__printflike(a, b) __attribute__((__format__(__printf__, a, b)))
#define	__predict_true(x) __builtin_expect(!!(x), 1)
#define	__predict_false(x) __builtin_expect(!!(x), 0)
#define	__DECONST(type, var) ((type)(uintptr_t)(const void *)(var))
#define	__containerof(x, s, m) \
	((s *)(void *)((char *)(uintptr_t)(x) - __builtin_offsetof(s, m)))
#define	__BEGIN_DECLS
#define	__END_DECLS
#define	__FBSDID(s)

#endif /* EDEN_USB_SYS_CDEFS_H */
