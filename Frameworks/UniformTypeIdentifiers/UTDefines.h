/*
 * SPDX-License-Identifier: MPL-2.0
 *
 * EdenOS UniformTypeIdentifiers - export macros.
 */

#ifndef __UNIFORMTYPEIDENTIFIERS_UTDEFINES__
#define __UNIFORMTYPEIDENTIFIERS_UTDEFINES__

#include <Availability.h>

#if !defined(UT_EXPORT)
#if defined(__cplusplus)
#define UT_EXPORT extern "C" __attribute__((visibility("default")))
#else
#define UT_EXPORT extern __attribute__((visibility("default")))
#endif
#endif

#if !defined(UT_EXPORT_CLASS)
#define UT_EXPORT_CLASS __attribute__((visibility("default")))
#endif

#if !defined(UT_SUBCLASSING_RESTRICTED)
#define UT_SUBCLASSING_RESTRICTED __attribute__((__objc_subclassing_restricted__))
#endif

/* API_AVAILABLE_BEGIN expands only when the SDK's os/availability.h can reach
 * the matching internal macro; some SDK builds ship the BEGIN form without
 * aliasing it, so fall back to no annotation rather than a broken expansion. */
#if !defined(UT_AVAILABLE_BEGIN)
#if defined(API_AVAILABLE_BEGIN) && defined(__API_AVAILABLE_BEGIN_GET_MACRO)
#define UT_AVAILABLE_BEGIN API_AVAILABLE_BEGIN(macos(11.0), macCatalyst(14.0), ios(14.0), watchos(7.0), tvos(14.0))
#define UT_AVAILABLE_END API_AVAILABLE_END
#else
#define UT_AVAILABLE_BEGIN
#define UT_AVAILABLE_END
#endif
#endif

#endif /* __UNIFORMTYPEIDENTIFIERS_UTDEFINES__ */
