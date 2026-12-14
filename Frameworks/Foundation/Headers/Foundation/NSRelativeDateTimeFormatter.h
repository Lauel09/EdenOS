/* ravynOS NSRelativeDateTimeFormatter: API per macOS SDK
   Foundation/NSRelativeDateTimeFormatter.h. */
#import <Foundation/NSFormatter.h>
#import <Foundation/NSDate.h>

@class NSCalendar, NSDateComponents, NSLocale;

typedef NSInteger NSRelativeDateTimeFormatterStyle;
enum {
    NSRelativeDateTimeFormatterStyleNumeric = 0,
    NSRelativeDateTimeFormatterStyleNamed
};

typedef NSInteger NSRelativeDateTimeFormatterUnitsStyle;
enum {
    NSRelativeDateTimeFormatterUnitsStyleFull = 0,
    NSRelativeDateTimeFormatterUnitsStyleSpellOut,
    NSRelativeDateTimeFormatterUnitsStyleShort,
    NSRelativeDateTimeFormatterUnitsStyleAbbreviated
};

@interface NSRelativeDateTimeFormatter : NSFormatter {
    NSRelativeDateTimeFormatterStyle _dateTimeStyle;
    NSRelativeDateTimeFormatterUnitsStyle _unitsStyle;
    NSFormattingContext _formattingContext;
    NSCalendar *_calendar;
    NSLocale *_locale;
}

@property NSRelativeDateTimeFormatterStyle dateTimeStyle;
@property NSRelativeDateTimeFormatterUnitsStyle unitsStyle;
@property NSFormattingContext formattingContext;
@property (null_resettable, copy) NSCalendar *calendar;
@property (null_resettable, copy) NSLocale *locale;

- (NSString *)localizedStringFromDateComponents:(NSDateComponents *)dateComponents;
- (NSString *)localizedStringFromTimeInterval:(NSTimeInterval)timeInterval;

@end
