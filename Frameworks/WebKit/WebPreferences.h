/* SPDX-License-Identifier: MPL-2.0 */
#ifndef WebPreferences_h
#define WebPreferences_h

#import <WebKit/WKFoundation.h>
#import <Foundation/Foundation.h>

NS_ASSUME_NONNULL_BEGIN

WK_EXTERN
@interface WebPreferences : NSObject <NSCoding>

+ (WebPreferences *)standardPreferences;
- (instancetype)initWithIdentifier:(nullable NSString *)anIdentifier;

@property (nonatomic, readonly, copy, nullable) NSString *identifier;
@property (nonatomic, copy) NSString *standardFontFamily;
@property (nonatomic, copy) NSString *fixedFontFamily;
@property (nonatomic, copy) NSString *serifFontFamily;
@property (nonatomic, copy) NSString *sansSerifFontFamily;
@property (nonatomic) int defaultFontSize;
@property (nonatomic) int defaultFixedFontSize;
@property (nonatomic) int minimumFontSize;
@property (nonatomic) int minimumLogicalFontSize;
@property (nonatomic, copy) NSString *defaultTextEncodingName;
@property (nonatomic, getter=isJavaEnabled) BOOL javaEnabled;
@property (nonatomic, getter=isJavaScriptEnabled) BOOL javaScriptEnabled;
@property (nonatomic) BOOL javaScriptCanOpenWindowsAutomatically;
@property (nonatomic, getter=arePlugInsEnabled) BOOL plugInsEnabled;
@property (nonatomic) BOOL loadsImagesAutomatically;
@property (nonatomic) BOOL allowsAnimatedImages;
@property (nonatomic) BOOL allowsAnimatedImageLooping;
@property (nonatomic) BOOL shouldPrintBackgrounds;
@property (nonatomic) BOOL privateBrowsingEnabled;
@property (nonatomic) BOOL tabsToLinks;
@property (nonatomic) BOOL usesPageCache;
@property (nonatomic) BOOL autosaves;
@property (nonatomic) BOOL userStyleSheetEnabled;
@property (nonatomic, strong, nullable) NSURL *userStyleSheetLocation;

@end

NS_ASSUME_NONNULL_END

#endif /* WebPreferences_h */
