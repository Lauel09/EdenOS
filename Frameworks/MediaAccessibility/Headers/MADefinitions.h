/*
 * SPDX-License-Identifier: MPL-2.0
 *
 * MediaAccessibility public macro definitions for EdenOS.
 */

#ifndef MediaAccessibility_Definitions_h
#define MediaAccessibility_Definitions_h

#if defined(__cplusplus)
#define MA_EXTERN_C_BEGIN extern "C" {
#define MA_EXTERN_C_END }
#define MA_EXTERN extern "C"
#else
#define MA_EXTERN_C_BEGIN
#define MA_EXTERN_C_END
#define MA_EXTERN extern
#endif

#define MA_VISIBLE __attribute__((visibility("default")))
#define MA_EXPORT MA_EXTERN MA_VISIBLE

#endif /* MediaAccessibility_Definitions_h */
