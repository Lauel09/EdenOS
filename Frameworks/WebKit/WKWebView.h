/* SPDX-License-Identifier: MPL-2.0 */
#ifndef WKWebView_h
#define WKWebView_h

#import <WebKit/WKFoundation.h>
#import <AppKit/NSView.h>
#import <AppKit/NSImage.h>
#import <CoreGraphics/CGGeometry.h>

NS_ASSUME_NONNULL_BEGIN

@class WKBackForwardList;
@class WKBackForwardListItem;
@class WKContentWorld;
@class WKFrameInfo;
@class WKNavigation;
@class WKSnapshotConfiguration;
@class WKWebViewConfiguration;
@protocol WKNavigationDelegate;
@protocol WKUIDelegate;

WK_EXTERN
@interface WKFindConfiguration : NSObject <NSCopying>
@property (nonatomic) BOOL backwards;
@property (nonatomic) BOOL caseSensitive;
@property (nonatomic) BOOL wraps;
@end

WK_EXTERN
@interface WKFindResult : NSObject <NSCopying>
@property (nonatomic, readonly) BOOL matchFound;
@property (nonatomic, readonly) NSUInteger matchCount;
@end

WK_EXTERN
@interface WKPDFConfiguration : NSObject <NSCopying>
@property (nonatomic) CGRect rect;
@end

WK_EXTERN
@interface WKWebView : NSView

@property (nonatomic, readonly, copy) WKWebViewConfiguration *configuration;
@property (nullable, nonatomic, weak) id<WKNavigationDelegate> navigationDelegate;
@property (nullable, nonatomic, weak) id<WKUIDelegate> UIDelegate;
@property (nonatomic, readonly, strong) WKBackForwardList *backForwardList;

- (instancetype)initWithFrame:(CGRect)frame
                configuration:(WKWebViewConfiguration *)configuration NS_DESIGNATED_INITIALIZER;
- (nullable instancetype)initWithCoder:(NSCoder *)coder NS_DESIGNATED_INITIALIZER;

- (nullable WKNavigation *)loadRequest:(NSURLRequest *)request;
- (nullable WKNavigation *)loadFileURL:(NSURL *)URL
               allowingReadAccessToURL:(NSURL *)readAccessURL;
- (nullable WKNavigation *)loadHTMLString:(NSString *)string
                                  baseURL:(nullable NSURL *)baseURL;
- (nullable WKNavigation *)loadData:(NSData *)data
                           MIMEType:(NSString *)MIMEType
              characterEncodingName:(NSString *)characterEncodingName
                            baseURL:(NSURL *)baseURL;
- (nullable WKNavigation *)goToBackForwardListItem:(WKBackForwardListItem *)item;

@property (nullable, nonatomic, readonly, copy) NSString *title;
@property (nullable, nonatomic, readonly, copy) NSURL *URL;
@property (nonatomic, readonly, getter=isLoading) BOOL loading;
@property (nonatomic, readonly) double estimatedProgress;
@property (nonatomic, readonly) BOOL hasOnlySecureContent;
@property (nonatomic, readonly) BOOL canGoBack;
@property (nonatomic, readonly) BOOL canGoForward;

- (nullable WKNavigation *)goBack;
- (nullable WKNavigation *)goForward;
- (nullable WKNavigation *)reload;
- (nullable WKNavigation *)reloadFromOrigin;
- (void)stopLoading;

- (void)evaluateJavaScript:(NSString *)javaScriptString
         completionHandler:(WK_SWIFT_UI_ACTOR void (^ _Nullable)(id WK_NULLABLE_RESULT, NSError * _Nullable error))completionHandler;

- (void)evaluateJavaScript:(NSString *)javaScriptString
                   inFrame:(nullable WKFrameInfo *)frame
            inContentWorld:(WKContentWorld *)contentWorld
         completionHandler:(WK_SWIFT_UI_ACTOR void (^ _Nullable)(id WK_NULLABLE_RESULT, NSError * _Nullable error))completionHandler;

- (void)callAsyncJavaScript:(NSString *)functionBody
                  arguments:(nullable NSDictionary *)arguments
                    inFrame:(nullable WKFrameInfo *)frame
             inContentWorld:(WKContentWorld *)contentWorld
          completionHandler:(WK_SWIFT_UI_ACTOR void (^ _Nullable)(id WK_NULLABLE_RESULT result, NSError * _Nullable error))completionHandler;

- (void)findString:(NSString *)string
    withConfiguration:(nullable WKFindConfiguration *)configuration
    completionHandler:(WK_SWIFT_UI_ACTOR void (^)(WKFindResult *result))completionHandler;

- (void)createPDFWithConfiguration:(nullable WKPDFConfiguration *)pdfConfiguration
                 completionHandler:(WK_SWIFT_UI_ACTOR void (^)(NSData * _Nullable pdfDocumentData, NSError * _Nullable error))completionHandler;

- (void)takeSnapshotWithConfiguration:(nullable WKSnapshotConfiguration *)snapshotConfiguration
                    completionHandler:(WK_SWIFT_UI_ACTOR void (^)(NSImage * _Nullable snapshotImage, NSError * _Nullable error))completionHandler;

@property (nonatomic) BOOL allowsBackForwardNavigationGestures;
@property (nullable, nonatomic, copy) NSString *customUserAgent;
@property (nonatomic) BOOL allowsLinkPreview;
@property (nonatomic) BOOL allowsMagnification;
@property (nonatomic) CGFloat magnification;
@property (nonatomic) CGFloat pageZoom;

+ (BOOL)handlesURLScheme:(NSString *)urlScheme;

@end

NS_ASSUME_NONNULL_END

#endif /* WKWebView_h */
