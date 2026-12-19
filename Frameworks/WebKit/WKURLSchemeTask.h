/* SPDX-License-Identifier: MPL-2.0 */
#ifndef WKURLSchemeTask_h
#define WKURLSchemeTask_h

#import <WebKit/WKFoundation.h>

NS_ASSUME_NONNULL_BEGIN

@protocol WKURLSchemeTask <NSObject>

@property (nonatomic, readonly, copy) NSURLRequest *request;

- (void)didReceiveResponse:(NSURLResponse *)response;
- (void)didReceiveData:(NSData *)data;
- (void)didFinish;
- (void)didFailWithError:(NSError *)error;

@end

NS_ASSUME_NONNULL_END

#endif /* WKURLSchemeTask_h */
