/* SPDX-License-Identifier: MPL-2.0 */
#ifndef WebKitAvailability_h
#define WebKitAvailability_h

#include <Availability.h>
#include <TargetConditionals.h>

#ifndef JSC_API_AVAILABLE
#if defined(API_AVAILABLE)
#define JSC_API_AVAILABLE(...) API_AVAILABLE(__VA_ARGS__)
#else
#define JSC_API_AVAILABLE(...)
#endif
#endif

#ifndef JSC_NULLABLE
#if __has_feature(nullability)
#define JSC_NULLABLE _Nullable
#define JSC_NONNULL _Nonnull
#define JSC_NULL_UNSPECIFIED _Null_unspecified
#else
#define JSC_NULLABLE
#define JSC_NONNULL
#define JSC_NULL_UNSPECIFIED
#endif
#endif

#endif /* WebKitAvailability_h */
