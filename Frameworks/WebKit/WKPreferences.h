/* SPDX-License-Identifier: MPL-2.0 */
#ifndef WKPreferences_h
#define WKPreferences_h

#import <WebKit/WKFoundation.h>
#import <CoreGraphics/CGGeometry.h>

NS_ASSUME_NONNULL_BEGIN

WK_EXTERN
@interface WKPreferences : NSObject <NSSecureCoding>

@property (nonatomic) CGFloat minimumFontSize;
@property (nonatomic) BOOL javaScriptCanOpenWindowsAutomatically;
@property (nonatomic, getter=isFraudulentWebsiteWarningEnabled) BOOL fraudulentWebsiteWarningEnabled;
@property (nonatomic) BOOL shouldPrintBackgrounds;
@property (nonatomic) BOOL tabFocusesLinks;
@property (nonatomic, getter=isTextInteractionEnabled) BOOL textInteractionEnabled;
@property (nonatomic, getter=isSiteSpecificQuirksModeEnabled) BOOL siteSpecificQuirksModeEnabled;
@property (nonatomic, getter=isElementFullscreenEnabled) BOOL elementFullscreenEnabled;

@end

@interface WKPreferences (WKDeprecated)
@property (nonatomic) BOOL javaEnabled;
@property (nonatomic) BOOL plugInsEnabled;
@property (nonatomic) BOOL javaScriptEnabled;
@end

NS_ASSUME_NONNULL_END

#endif /* WKPreferences_h */
