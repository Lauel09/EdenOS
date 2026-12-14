/* ravynOS NSListFormatter: API per macOS SDK Foundation/NSListFormatter.h. */
#import <Foundation/NSFormatter.h>

@class NSArray, NSLocale, NSString;

@interface NSListFormatter : NSFormatter {
    NSLocale *_locale;
    NSFormatter *_itemFormatter;
}

@property (null_resettable, copy) NSLocale *locale;
@property (nullable, copy) NSFormatter *itemFormatter;

+ (NSString *)localizedStringByJoiningStrings:(NSArray *)strings;
- (NSString *)stringFromItems:(NSArray *)items;
- (NSString *)stringForObjectValue:(id)obj;

@end
