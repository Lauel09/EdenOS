/* SPDX-License-Identifier: MPL-2.0
 * WebPreferences.m -- Legacy WebKit1 WebPreferences compatibility layer.
 */
#import <WebKit/WebPreferences.h>

@implementation WebPreferences

+ (WebPreferences *)standardPreferences
{
    static WebPreferences *sStandard = nil;
    static dispatch_once_t onceToken;
    dispatch_once(&onceToken, ^{
        sStandard = [[WebPreferences alloc] initWithIdentifier:@"com.apple.WebKit.standardPreferences"];
    });
    return sStandard;
}

- (instancetype)init
{
    return [self initWithIdentifier:nil];
}

- (instancetype)initWithIdentifier:(nullable NSString *)anIdentifier
{
    self = [super init];
    if (self != nil) {
        _identifier = [anIdentifier copy];
        _standardFontFamily = @"Times";
        _fixedFontFamily = @"Courier";
        _serifFontFamily = @"Times";
        _sansSerifFontFamily = @"Helvetica";
        _defaultFontSize = 16;
        _defaultFixedFontSize = 13;
        _minimumFontSize = 0;
        _minimumLogicalFontSize = 9;
        _defaultTextEncodingName = @"utf-8";
        _javaEnabled = NO;
        _javaScriptEnabled = YES;
        _javaScriptCanOpenWindowsAutomatically = YES;
        _plugInsEnabled = NO;
        _loadsImagesAutomatically = YES;
        _allowsAnimatedImages = YES;
        _allowsAnimatedImageLooping = YES;
        _shouldPrintBackgrounds = NO;
        _privateBrowsingEnabled = NO;
        _tabsToLinks = NO;
        _usesPageCache = YES;
        _autosaves = NO;
        _userStyleSheetEnabled = NO;
    }
    return self;
}

- (void)encodeWithCoder:(NSCoder *)coder
{
    [coder encodeObject:_identifier forKey:@"identifier"];
    [coder encodeBool:_javaScriptEnabled forKey:@"javaScriptEnabled"];
    [coder encodeInt:_defaultFontSize forKey:@"defaultFontSize"];
}

- (nullable instancetype)initWithCoder:(NSCoder *)coder
{
    NSString *ident = [coder decodeObjectForKey:@"identifier"];
    self = [self initWithIdentifier:ident];
    if (self != nil) {
        if ([coder containsValueForKey:@"javaScriptEnabled"]) {
            _javaScriptEnabled = [coder decodeBoolForKey:@"javaScriptEnabled"];
        }
        if ([coder containsValueForKey:@"defaultFontSize"]) {
            _defaultFontSize = [coder decodeIntForKey:@"defaultFontSize"];
        }
    }
    return self;
}

@end
