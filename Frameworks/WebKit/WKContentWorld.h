/* SPDX-License-Identifier: MPL-2.0 */
#ifndef WKContentWorld_h
#define WKContentWorld_h

#import <WebKit/WKFoundation.h>

NS_ASSUME_NONNULL_BEGIN

WK_EXTERN
@interface WKContentWorld : NSObject

+ (instancetype)new NS_UNAVAILABLE;
- (instancetype)init NS_UNAVAILABLE;

@property (class, nonatomic, readonly) WKContentWorld *pageWorld;
@property (class, nonatomic, readonly) WKContentWorld *defaultClientWorld;

+ (WKContentWorld *)worldWithName:(NSString *)name;

@property (nullable, nonatomic, readonly, copy) NSString *name;

@end

NS_ASSUME_NONNULL_END

#endif /* WKContentWorld_h */
