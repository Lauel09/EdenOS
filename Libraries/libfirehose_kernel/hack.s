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

/* Embedded arm64 (CONFIG_EMBEDDED) has APPLE_KEXT_VTABLE_PADDING=0,
 * so OSMetaClassDefineReservedUnused defines none of the _RESERVED
 * vtable slots that generic Private.exports lists and all-kpi.exp
 * requires (28 symbols; list generated from
 * Kernel/xnu/config/Private.exports, cf. tools/kbuild-arm64.sh).
 * Inert ret stubs; they occupy no vtable slot on this config. */
.globl __ZN16IOPlatformExpert26_RESERVEDIOPlatformExpert5Ev
__ZN16IOPlatformExpert26_RESERVEDIOPlatformExpert5Ev:
	ret
.globl __ZN16IOPlatformExpert26_RESERVEDIOPlatformExpert6Ev
__ZN16IOPlatformExpert26_RESERVEDIOPlatformExpert6Ev:
	ret
.globl __ZN16IOPlatformExpert26_RESERVEDIOPlatformExpert7Ev
__ZN16IOPlatformExpert26_RESERVEDIOPlatformExpert7Ev:
	ret
.globl __ZN16IOPlatformExpert26_RESERVEDIOPlatformExpert8Ev
__ZN16IOPlatformExpert26_RESERVEDIOPlatformExpert8Ev:
	ret
.globl __ZN16IOPlatformExpert26_RESERVEDIOPlatformExpert9Ev
__ZN16IOPlatformExpert26_RESERVEDIOPlatformExpert9Ev:
	ret
.globl __ZN16IOPlatformExpert27_RESERVEDIOPlatformExpert10Ev
__ZN16IOPlatformExpert27_RESERVEDIOPlatformExpert10Ev:
	ret
.globl __ZN16IOPlatformExpert27_RESERVEDIOPlatformExpert11Ev
__ZN16IOPlatformExpert27_RESERVEDIOPlatformExpert11Ev:
	ret
.globl __ZN18IODTPlatformExpert28_RESERVEDIODTPlatformExpert0Ev
__ZN18IODTPlatformExpert28_RESERVEDIODTPlatformExpert0Ev:
	ret
.globl __ZN18IODTPlatformExpert28_RESERVEDIODTPlatformExpert1Ev
__ZN18IODTPlatformExpert28_RESERVEDIODTPlatformExpert1Ev:
	ret
.globl __ZN18IODTPlatformExpert28_RESERVEDIODTPlatformExpert2Ev
__ZN18IODTPlatformExpert28_RESERVEDIODTPlatformExpert2Ev:
	ret
.globl __ZN18IODTPlatformExpert28_RESERVEDIODTPlatformExpert3Ev
__ZN18IODTPlatformExpert28_RESERVEDIODTPlatformExpert3Ev:
	ret
.globl __ZN18IODTPlatformExpert28_RESERVEDIODTPlatformExpert4Ev
__ZN18IODTPlatformExpert28_RESERVEDIODTPlatformExpert4Ev:
	ret
.globl __ZN18IODTPlatformExpert28_RESERVEDIODTPlatformExpert5Ev
__ZN18IODTPlatformExpert28_RESERVEDIODTPlatformExpert5Ev:
	ret
.globl __ZN18IODTPlatformExpert28_RESERVEDIODTPlatformExpert6Ev
__ZN18IODTPlatformExpert28_RESERVEDIODTPlatformExpert6Ev:
	ret
.globl __ZN18IODTPlatformExpert28_RESERVEDIODTPlatformExpert7Ev
__ZN18IODTPlatformExpert28_RESERVEDIODTPlatformExpert7Ev:
	ret
.globl __ZN5IOCPU15_RESERVEDIOCPU0Ev
__ZN5IOCPU15_RESERVEDIOCPU0Ev:
	ret
.globl __ZN5IOCPU15_RESERVEDIOCPU1Ev
__ZN5IOCPU15_RESERVEDIOCPU1Ev:
	ret
.globl __ZN5IOCPU15_RESERVEDIOCPU2Ev
__ZN5IOCPU15_RESERVEDIOCPU2Ev:
	ret
.globl __ZN5IOCPU15_RESERVEDIOCPU3Ev
__ZN5IOCPU15_RESERVEDIOCPU3Ev:
	ret
.globl __ZN5IOCPU15_RESERVEDIOCPU4Ev
__ZN5IOCPU15_RESERVEDIOCPU4Ev:
	ret
.globl __ZN5IOCPU15_RESERVEDIOCPU5Ev
__ZN5IOCPU15_RESERVEDIOCPU5Ev:
	ret
.globl __ZN5IOCPU15_RESERVEDIOCPU6Ev
__ZN5IOCPU15_RESERVEDIOCPU6Ev:
	ret
.globl __ZN5IOCPU15_RESERVEDIOCPU7Ev
__ZN5IOCPU15_RESERVEDIOCPU7Ev:
	ret
.globl __ZN24IOCPUInterruptController34_RESERVEDIOCPUInterruptController1Ev
__ZN24IOCPUInterruptController34_RESERVEDIOCPUInterruptController1Ev:
	ret
.globl __ZN24IOCPUInterruptController34_RESERVEDIOCPUInterruptController2Ev
__ZN24IOCPUInterruptController34_RESERVEDIOCPUInterruptController2Ev:
	ret
.globl __ZN24IOCPUInterruptController34_RESERVEDIOCPUInterruptController3Ev
__ZN24IOCPUInterruptController34_RESERVEDIOCPUInterruptController3Ev:
	ret
.globl __ZN24IOCPUInterruptController34_RESERVEDIOCPUInterruptController4Ev
__ZN24IOCPUInterruptController34_RESERVEDIOCPUInterruptController4Ev:
	ret
.globl __ZN24IOCPUInterruptController34_RESERVEDIOCPUInterruptController5Ev
__ZN24IOCPUInterruptController34_RESERVEDIOCPUInterruptController5Ev:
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
