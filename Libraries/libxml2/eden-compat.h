/*
 * EdenOS — derived from ravynOS (2021-2026, ravynOS Project).
 * EdenOS modifications: Copyright (C) 2026 Siddharth Upadhyay.
 * Licensed under this file's existing license terms.
 */

/* ravynOS build compat for Apple open-source libxml2 2.9.13.
 *
 * This is ravyn-side build glue only: Apple's sources are unmodified.  It
 * supplies macros that Apple's internal SDK provides but the ravynOS SDK's
 * original os/log.h and older dyld_priv.h do not.
 */
#ifndef RAVYN_C2_LIBXML2_COMPAT_H
#define RAVYN_C2_LIBXML2_COMPAT_H

#include <errno.h>

#ifndef OS_EXPORT
#define OS_EXPORT extern
#endif
#ifndef OS_NOTHROW
#define OS_NOTHROW
#endif
#ifndef OS_COLD
#define OS_COLD
#endif

/* The ravynOS SDK predates these dyld version aliases.  These two symbols are
 * used only by Apple's internal linkedOnOrAfter* helpers, which are not part
 * of the public ABI (they are absent from libxml2.exp / libxml2.2.tbd). */
#ifndef dyld_fall_2022_os_versions
#define dyld_fall_2022_os_versions dyld_platform_version_macOS_10_15
#endif
#ifndef dyld_2024_SU_E_os_versions
#define dyld_2024_SU_E_os_versions dyld_platform_version_macOS_10_15
#endif

#endif
