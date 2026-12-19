/* SPDX-License-Identifier: MPL-2.0 */
#ifndef WKNavigationResponse_h
#define WKNavigationResponse_h

#import <WebKit/WKFoundation.h>

NS_ASSUME_NONNULL_BEGIN

WK_EXTERN
@interface WKNavigationResponse : NSObject

@property (nonatomic, readonly, getter=isForMainFrame) BOOL forMainFrame;
@property (nonatomic, readonly, copy) NSURLResponse *response;
@property (nonatomic, readonly) BOOL canShowMIMEType;

@end

NS_ASSUME_NONNULL_END

#endif /* WKNavigationResponse_h */
