/* SPDX-License-Identifier: MPL-2.0 */
#ifndef _ACCESSIBILITY_AXCOLORUTILITIES_H_
#define _ACCESSIBILITY_AXCOLORUTILITIES_H_

#import <CoreGraphics/CoreGraphics.h>
#import <Foundation/Foundation.h>

#ifndef AX_EXTERN
#ifdef __cplusplus
#define AX_EXTERN extern "C" __attribute__((visibility("default")))
#else
#define AX_EXTERN extern __attribute__((visibility("default")))
#endif
#endif

NS_ASSUME_NONNULL_BEGIN

AX_EXTERN NSString *AXNameFromColor(CGColorRef color);

NS_ASSUME_NONNULL_END

#endif /* _ACCESSIBILITY_AXCOLORUTILITIES_H_ */
