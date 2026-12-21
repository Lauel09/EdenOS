/*
 * EdenOS — derived from ravynOS (2021-2026, ravynOS Project).
 * EdenOS modifications: Copyright (C) 2026 Siddharth Upadhyay.
 * Licensed under this file's existing license terms.
 */

#ifndef _ravyn_arm64_private_
#define _ravyn_arm64_private_
/* arm64 kext builds only (force-included by the arm64 blocks in the A5
 * kext Makefiles that build in XNU_KERNEL_PRIVATE mode paired with the
 * embedded BCM2837 kernel): XNU_KERNEL_PRIVATE exposes libkern/os
 * private headers (refcnt_internal.h) that use C11 atomics
 * unqualified; include them before any other header.
 * EXTERNAL_HEADERS/stdatomic.h in hosted mode include_nexts into the
 * clang resource header, whose guard it has just defined, so
 * memory_order never gets declared; forcing the non-hosted branch
 * makes that header define the atomics itself. */
#define __STDC_HOSTED__ 0
#include <stdatomic.h>
#define __STDC_HOSTED__ 1
/* EXPORT_HDRS sys/event.h keeps the kevent_copyout_* declarations
 * (bsd/sys/event.h:1131) but unifdef stripped the PRIVATE-guarded
 * typedef (event.h:153); redeclare it (same-type duplicate typedef
 * is legal where the in-tree header is used instead). */
#include <stdint.h>
typedef uint64_t kqueue_id_t;
/* The SDK IOUSBHostFamily.h is an empty stub (see IOHIDFamily/Makefile
 * copyheaders); IOHIDKeyboard.cpp needs Apple's vendor ID (0x05AC, as in
 * host hidutil output). */
#ifndef kUSBHostVendorIDAppleComputer
#define kUSBHostVendorIDAppleComputer 0x05AC
#endif
/* The installed Kernel.framework OSMetaClass.h has its XNU_KERNEL_PRIVATE
 * section stripped, so it would pad vtables unlike the kernel (padding 0).
 * Include it once with TARGET_OS_IPHONE=1; its include guard keeps that
 * layout, and the value is restored for everything else. */
#ifdef __cplusplus
#include <TargetConditionals.h>
#pragma push_macro("TARGET_OS_IPHONE")
#undef TARGET_OS_IPHONE
#define TARGET_OS_IPHONE 1
#include <libkern/c++/OSMetaClass.h>
#pragma pop_macro("TARGET_OS_IPHONE")
#endif
#endif /* _ravyn_arm64_private_ */
