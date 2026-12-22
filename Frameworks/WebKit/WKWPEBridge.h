/* SPDX-License-Identifier: MPL-2.0 */
#ifndef WKWPEBridge_h
#define WKWPEBridge_h

#import <CoreGraphics/CoreGraphics.h>
#import <Foundation/Foundation.h>
#ifdef __cplusplus
extern "C" {
#endif
#import <IOSurface/IOSurfaceRef.h>
#ifdef __cplusplus
}
#endif
#import "WebKit.h"

NS_ASSUME_NONNULL_BEGIN

@interface WKWPEBridge : NSObject

@property (nonatomic, readonly) uint64_t frameCount;
@property (nonatomic, readonly) CGSize latestFramePixelSize;

- (nullable instancetype)initWithWebView:(WKWebView *)webView
                           configuration:(WKWebViewConfiguration *)configuration
                             initialSize:(CGSize)size
                                   scale:(CGFloat)scale;

- (void)invalidate;

- (void)resizeToSize:(CGSize)size scale:(CGFloat)scale;

- (void)loadHTMLString:(NSString *)html baseURL:(nullable NSURL *)baseURL;
- (void)loadRequest:(NSURLRequest *)request;
- (void)loadData:(NSData *)data
                 MIMEType:(nullable NSString *)mimeType
    characterEncodingName:(nullable NSString *)encoding
                  baseURL:(nullable NSURL *)baseURL;

- (void)stopLoading;
- (void)reloadFromOrigin:(BOOL)fromOrigin;
- (void)goBack;
- (void)goForward;
- (BOOL)canGoBack;
- (BOOL)canGoForward;

- (void)evaluateJavaScript:(NSString *)script
                 worldName:(nullable NSString *)worldName
         completionHandler:(void (^ _Nullable)(id _Nullable result, NSError * _Nullable error))completionHandler;

- (void)setCustomUserAgent:(nullable NSString *)userAgent;
- (void)setPageZoom:(CGFloat)zoom;
- (void)setMagnification:(CGFloat)magnification;

- (nullable IOSurfaceRef)copyLatestIOSurface CF_RETURNS_RETAINED;
- (nullable CGImageRef)createCurrentFrameCGImage CF_RETURNS_RETAINED;
- (nullable CGImageRef)createSnapshotCGImageForRect:(CGRect)rect
                                        outputWidth:(size_t)outW
                                       outputHeight:(size_t)outH CF_RETURNS_RETAINED;

- (void)pumpEventsOnce;

@end

NS_ASSUME_NONNULL_END

#endif /* WKWPEBridge_h */
