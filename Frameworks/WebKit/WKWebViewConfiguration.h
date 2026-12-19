/* SPDX-License-Identifier: MPL-2.0 */
#ifndef WKWebViewConfiguration_h
#define WKWebViewConfiguration_h

#import <WebKit/WKFoundation.h>

NS_ASSUME_NONNULL_BEGIN

@class WKPreferences;
@class WKUserContentController;
@class WKWebpagePreferences;
@class WKWebsiteDataStore;
@protocol WKURLSchemeHandler;

typedef NS_OPTIONS(NSUInteger, WKAudiovisualMediaTypes) {
    WKAudiovisualMediaTypeNone = 0,
    WKAudiovisualMediaTypeAudio = 1 << 0,
    WKAudiovisualMediaTypeVideo = 1 << 1,
    WKAudiovisualMediaTypeAll = NSUIntegerMax,
};

typedef NS_ENUM(NSInteger, WKUserInterfaceDirectionPolicy) {
    WKUserInterfaceDirectionPolicyContent,
    WKUserInterfaceDirectionPolicySystem,
};

WK_EXTERN
@interface WKProcessPool : NSObject <NSSecureCoding>
@end

WK_EXTERN
@interface WKWebViewConfiguration : NSObject <NSSecureCoding, NSCopying>

@property (nonatomic, strong) WKProcessPool *processPool;
@property (nonatomic, strong) WKPreferences *preferences;
@property (nonatomic, strong) WKUserContentController *userContentController;
@property (nonatomic, strong) WKWebsiteDataStore *websiteDataStore;
@property (nonatomic) BOOL suppressesIncrementalRendering;
@property (nullable, nonatomic, copy) NSString *applicationNameForUserAgent;
@property (nonatomic) BOOL allowsAirPlayForMediaPlayback;
@property (nonatomic) BOOL upgradeKnownHostsToHTTPS;
@property (nonatomic) WKAudiovisualMediaTypes mediaTypesRequiringUserActionForPlayback;
@property (null_resettable, nonatomic, copy) WKWebpagePreferences *defaultWebpagePreferences;
@property (nonatomic) BOOL limitsNavigationsToAppBoundDomains;
@property (nonatomic) WKUserInterfaceDirectionPolicy userInterfaceDirectionPolicy;

- (void)setURLSchemeHandler:(nullable id<WKURLSchemeHandler>)urlSchemeHandler
               forURLScheme:(NSString *)urlScheme;

- (nullable id<WKURLSchemeHandler>)urlSchemeHandlerForURLScheme:(NSString *)urlScheme;

@end

NS_ASSUME_NONNULL_END

#endif /* WKWebViewConfiguration_h */
