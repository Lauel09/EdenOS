/*
 * Cross building xnu from Linux using my ravynOS.sdk and toolchain works
 * up to the final link, which has a few unresolved symbols that seem to be
 * artifacts of the hybrid build environment. For now, we try to resolve them
 * with aliases and stubs, and hope it works.
 * -- zoe 1/24/26
 */

#ifdef __x86_64__
#include <architecture/i386/asm_help.h>
#elif defined(__arm64__)
/* arm64 equivalents of the x86_64 stubs below (same symbols; cf. the
 * arm64 kernel lane's generated stub in tools/kbuild-arm64.sh). */
.text

.globl ___ulock_wait
___ulock_wait = _ulock_wait

.globl ___ulock_wake
___ulock_wake = _ulock_wake

.globl ___cxa_atexit
___cxa_atexit:
	mov	x0, #0
	ret

.globl _OSSpinLockTry
_OSSpinLockTry:
	mov	w2, #1
1:	ldaxr	w1, [x0]
	cmp	w1, #0
	b.ne	2f
	stlxr	w1, w2, [x0]
	cbnz	w1, 1b
	mov	w0, #1
	ret
2:	mov	w0, #0
	ret

.globl _OSSpinLockLock
_OSSpinLockLock:
	mov	w2, #1
1:	ldaxr	w1, [x0]
	cmp	w1, #0
	b.ne	1b
	stlxr	w1, w2, [x0]
	cbnz	w1, 1b
	ret

.globl _OSSpinLockUnlock
_OSSpinLockUnlock:
	mov	w1, #0
	stlr	w1, [x0]
	ret
#else
#error Unsupported platform
#endif

#ifdef __x86_64__
.text

.globl ___ulock_wait
___ulock_wait = _ulock_wait

.globl ___ulock_wake
___ulock_wake = _ulock_wake

LEAF(___cxa_atexit, 0)
        xorq %rax, %rax
        ret

X_LEAF(_OSSpinLockLock, _OSSpinLockTry)
#endif /* __x86_64__ */
