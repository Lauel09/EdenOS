/* SPDX-License-Identifier: MPL-2.0 */
#ifndef WKFoundation_h
#define WKFoundation_h

#import <Foundation/Foundation.h>

#ifdef __cplusplus
#define WK_EXTERN extern "C" __attribute__((visibility("default")))
#else
#define WK_EXTERN extern __attribute__((visibility("default")))
#endif

#ifndef WK_NULLABLE_RESULT
#define WK_NULLABLE_RESULT _Nullable
#endif

#ifndef WK_SWIFT_UI_ACTOR
#define WK_SWIFT_UI_ACTOR
#endif

#endif /* WKFoundation_h */
