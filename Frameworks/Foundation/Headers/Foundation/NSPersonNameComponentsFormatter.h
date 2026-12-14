/* ravynOS NSPersonNameComponentsFormatter: API per macOS SDK
   Foundation/NSPersonNameComponentsFormatter.h. */
#import <Foundation/NSFormatter.h>

@class NSPersonNameComponents, NSLocale, NSAttributedString;

typedef NSInteger NSPersonNameComponentsFormatterStyle;
enum {
    NSPersonNameComponentsFormatterStyleDefault = 0,
    NSPersonNameComponentsFormatterStyleShort,
    NSPersonNameComponentsFormatterStyleMedium,
    NSPersonNameComponentsFormatterStyleLong,
    NSPersonNameComponentsFormatterStyleAbbreviated
};

typedef NSUInteger NSPersonNameComponentsFormatterOptions;
enum {
    NSPersonNameComponentsFormatterPhonetic = (1UL << 1)
};

@interface NSPersonNameComponentsFormatter : NSFormatter {
    NSPersonNameComponentsFormatterStyle _style;
    BOOL _phonetic;
    NSLocale *_locale;
}

@property NSPersonNameComponentsFormatterStyle style;
@property (getter = isPhonetic) BOOL phonetic;
@property (null_resettable, copy) NSLocale *locale;

+ (NSString *)localizedStringFromPersonNameComponents:(NSPersonNameComponents *)components
                                                style:(NSPersonNameComponentsFormatterStyle)nameFormatStyle
                                              options:(NSPersonNameComponentsFormatterOptions)nameOptions;
- (NSString *)stringFromPersonNameComponents:(NSPersonNameComponents *)components;
- (NSAttributedString *)annotatedStringFromPersonNameComponents:(NSPersonNameComponents *)components;
- (NSPersonNameComponents *)personNameComponentsFromString:(NSString *)string;
- (BOOL)getObjectValue:(id *)obj forString:(NSString *)string errorDescription:(NSString **)error;

@end

FOUNDATION_EXPORT NSString * const NSPersonNameComponentKey;
FOUNDATION_EXPORT NSString * const NSPersonNameComponentGivenName;
FOUNDATION_EXPORT NSString * const NSPersonNameComponentFamilyName;
FOUNDATION_EXPORT NSString * const NSPersonNameComponentMiddleName;
FOUNDATION_EXPORT NSString * const NSPersonNameComponentPrefix;
FOUNDATION_EXPORT NSString * const NSPersonNameComponentSuffix;
FOUNDATION_EXPORT NSString * const NSPersonNameComponentNickname;
FOUNDATION_EXPORT NSString * const NSPersonNameComponentDelimiter;
