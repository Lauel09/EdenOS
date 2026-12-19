/* SPDX-License-Identifier: MPL-2.0 */
#ifndef WKSnapshotConfiguration_h
#define WKSnapshotConfiguration_h

#import <WebKit/WKFoundation.h>
#import <CoreGraphics/CGGeometry.h>

NS_ASSUME_NONNULL_BEGIN

WK_EXTERN
@interface WKSnapshotConfiguration : NSObject <NSCopying>

@property (nonatomic) CGRect rect;
@property (nullable, nonatomic, copy) NSNumber *snapshotWidth;
@property (nonatomic) BOOL afterScreenUpdates;

@end

NS_ASSUME_NONNULL_END

#endif /* WKSnapshotConfiguration_h */
