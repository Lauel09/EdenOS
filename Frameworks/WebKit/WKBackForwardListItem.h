/* SPDX-License-Identifier: MPL-2.0 */
#ifndef WKBackForwardListItem_h
#define WKBackForwardListItem_h

#import <WebKit/WKFoundation.h>

NS_ASSUME_NONNULL_BEGIN

WK_EXTERN
@interface WKBackForwardListItem : NSObject

- (instancetype)init NS_UNAVAILABLE;

@property (readonly, copy) NSURL *URL;
@property (nullable, readonly, copy) NSString *title;
@property (readonly, copy) NSURL *initialURL;

@end

NS_ASSUME_NONNULL_END

#endif /* WKBackForwardListItem_h */
