/*
 * EdenOS — derived from ravynOS (2021-2026, ravynOS Project).
 * EdenOS modifications: Copyright (C) 2026 Siddharth Upadhyay.
 * Licensed under this file's existing license terms.
 */

#ifndef _ravyn_arm64_embedded_
#define _ravyn_arm64_embedded_
/* arm64 kext builds only (force-included by the arm64 blocks in the A5
 * kext Makefiles that build in public-header mode): pair these kexts
 * with the embedded BCM2837 kernel. OSMetaClass.h selects
 * APPLE_KEXT_VTABLE_PADDING=0 for TARGET_OS_IPHONE in its
 * non-XNU_KERNEL_PRIVATE branch; the kernel itself is built
 * XNU_KERNEL_PRIVATE + CONFIG_EMBEDDED (padding 0 there).
 * TargetConditionals.h is include-guarded (__TARGETCONDITIONALS__), so
 * redefining TARGET_OS_IPHONE after including it survives the later
 * inclusion from OSMetaClass.h. XNU_KERNEL_PRIVATE is deliberately not
 * defined here: several of these kexts' public-mode include orders do
 * not pull the private declarations it exposes. */
#include <TargetConditionals.h>
#undef TARGET_OS_IPHONE
#define TARGET_OS_IPHONE 1
#endif /* _ravyn_arm64_embedded_ */
