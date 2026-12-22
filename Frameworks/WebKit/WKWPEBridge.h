/* SPDX-License-Identifier: MPL-2.0 */
#ifndef WKWPEBridge_h
#define WKWPEBridge_h

#import <AppKit/NSEvent.h>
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

@interface WKWPEContentFilterBridge : NSObject
@property (nonatomic, readonly, copy) NSString *identifier;
@property (nonatomic, readonly, copy, nullable) NSArray *fallbackRules;
- (nullable void *)wpeFilterPtr;
@end

@interface WKWPEContentRuleListStoreBridge : NSObject
- (instancetype)initWithStoragePath:(NSString *)storagePath;
- (void)compileRuleListForIdentifier:(NSString *)identifier
                         encodedJSON:(NSString *)encodedJSON
                   completionHandler:(void (^ _Nullable)(WKWPEContentFilterBridge * _Nullable filter,
                                                         NSError * _Nullable error))completionHandler;
- (void)lookUpRuleListForIdentifier:(NSString *)identifier
                  completionHandler:(void (^)(WKWPEContentFilterBridge * _Nullable filter,
                                              NSError * _Nullable error))completionHandler;
- (void)removeRuleListForIdentifier:(NSString *)identifier
                  completionHandler:(void (^ _Nullable)(NSError * _Nullable error))completionHandler;
- (void)fetchIdentifiersWithCompletionHandler:(void (^)(NSArray * _Nullable identifiers))completionHandler;
@end

@interface WKWPEDataStoreBridge : NSObject

- (instancetype)initPersistent:(BOOL)persistent;
- (nullable void *)networkSessionPtr;

- (void)getAllCookies:(void (^)(NSArray *cookies))completionHandler;
- (void)setCookie:(NSHTTPCookie *)cookie completionHandler:(void (^ _Nullable)(void))completionHandler;
- (void)deleteCookie:(NSHTTPCookie *)cookie completionHandler:(void (^ _Nullable)(void))completionHandler;
- (void)setCookiePolicy:(WKCookiePolicy)policy completionHandler:(void (^ _Nullable)(void))completionHandler;
- (void)removeDataOfTypes:(NSSet *)dataTypes
            modifiedSince:(NSDate *)date
        completionHandler:(void (^ _Nullable)(void))completionHandler;

@end

@interface WKWPEBridge : NSObject

@property (nonatomic, readonly) uint64_t frameCount;
@property (nonatomic, readonly) CGSize latestFramePixelSize;

- (nullable instancetype)initWithWebView:(WKWebView *)webView
                           configuration:(WKWebViewConfiguration *)configuration
                             initialSize:(CGSize)size
                                   scale:(CGFloat)scale;

- (void)invalidate;
- (nullable void *)wpeWebViewPtr;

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
- (BOOL)goToBackForwardListOffset:(NSInteger)offset;
- (void)syncBackForwardList:(WKBackForwardList *)list;

- (void)evaluateJavaScript:(NSString *)script
                 worldName:(nullable NSString *)worldName
         completionHandler:(void (^ _Nullable)(id _Nullable result, NSError * _Nullable error))completionHandler;

- (void)setCustomUserAgent:(nullable NSString *)userAgent;
- (void)setPageZoom:(CGFloat)zoom;
- (void)setMagnification:(CGFloat)magnification;

/* Input & editing forwarding */
- (void)setFocused:(BOOL)focused;
- (void)sendPointerButton:(NSInteger)button
                  pressed:(BOOL)pressed
                  atPoint:(CGPoint)point
               clickCount:(NSInteger)clickCount
                modifiers:(NSEventModifierFlags)modifiers
                timestamp:(NSTimeInterval)timestamp;
- (void)sendPointerMoveToPoint:(CGPoint)point
                        deltaX:(CGFloat)deltaX
                        deltaY:(CGFloat)deltaY
                     modifiers:(NSEventModifierFlags)modifiers
                     timestamp:(NSTimeInterval)timestamp;
- (void)sendScrollDeltaX:(CGFloat)deltaX
                  deltaY:(CGFloat)deltaY
                 precise:(BOOL)precise
                 atPoint:(CGPoint)point
               modifiers:(NSEventModifierFlags)modifiers
               timestamp:(NSTimeInterval)timestamp;
- (void)sendKeyDown:(BOOL)isDown
         characters:(nullable NSString *)characters
    unmodifiedChars:(nullable NSString *)unmodifiedChars
            keyCode:(unsigned short)keyCode
          modifiers:(NSEventModifierFlags)modifiers
          timestamp:(NSTimeInterval)timestamp;
- (void)sendFlagsChanged:(NSEventModifierFlags)modifiers
                 keyCode:(unsigned short)keyCode
               timestamp:(NSTimeInterval)timestamp;
- (void)executeEditingCommand:(NSString *)command;
- (void)insertText:(NSString *)text;

- (nullable IOSurfaceRef)copyLatestIOSurface CF_RETURNS_RETAINED;
- (nullable CGImageRef)createCurrentFrameCGImage CF_RETURNS_RETAINED;
- (nullable CGImageRef)createSnapshotCGImageForRect:(CGRect)rect
                                        outputWidth:(size_t)outW
                                       outputHeight:(size_t)outH CF_RETURNS_RETAINED;

- (void)addContentFilter:(WKWPEContentFilterBridge *)filter;
- (void)removeContentFilter:(WKWPEContentFilterBridge *)filter;
- (void)removeAllContentFilters;

- (void)findString:(NSString *)string
         backwards:(BOOL)backwards
     caseSensitive:(BOOL)caseSensitive
             wraps:(BOOL)wraps
 completionHandler:(void (^)(BOOL matchFound, NSUInteger matchCount))completionHandler;

- (void)pumpEventsOnce;

@end

NS_ASSUME_NONNULL_END

#endif /* WKWPEBridge_h */
