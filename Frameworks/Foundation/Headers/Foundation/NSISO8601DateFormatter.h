/* ravynOS NSISO8601DateFormatter: API per macOS SDK Foundation/NSISO8601DateFormatter.h. */
#import <Foundation/NSFormatter.h>
#import <Foundation/NSString.h>

@class NSDate, NSTimeZone;

typedef NSUInteger NSISO8601DateFormatOptions;
enum {
    NSISO8601DateFormatWithYear = (1UL << 0),
    NSISO8601DateFormatWithMonth = (1UL << 1),
    NSISO8601DateFormatWithWeekOfYear = (1UL << 2),
    NSISO8601DateFormatWithDay = (1UL << 4),
    NSISO8601DateFormatWithTime = (1UL << 5),
    NSISO8601DateFormatWithTimeZone = (1UL << 6),
    NSISO8601DateFormatWithSpaceBetweenDateAndTime = (1UL << 7),
    NSISO8601DateFormatWithDashSeparatorInDate = (1UL << 8),
    NSISO8601DateFormatWithColonSeparatorInTime = (1UL << 9),
    NSISO8601DateFormatWithColonSeparatorInTimeZone = (1UL << 10),
    NSISO8601DateFormatWithFractionalSeconds = (1UL << 11),
    NSISO8601DateFormatWithFullDate = NSISO8601DateFormatWithYear | NSISO8601DateFormatWithMonth | NSISO8601DateFormatWithDay | NSISO8601DateFormatWithDashSeparatorInDate,
    NSISO8601DateFormatWithFullTime = NSISO8601DateFormatWithTime | NSISO8601DateFormatWithColonSeparatorInTime | NSISO8601DateFormatWithTimeZone | NSISO8601DateFormatWithColonSeparatorInTimeZone,
    NSISO8601DateFormatWithInternetDateTime = NSISO8601DateFormatWithFullDate | NSISO8601DateFormatWithFullTime
};

@interface NSISO8601DateFormatter : NSFormatter <NSSecureCoding> {
    NSTimeZone *_timeZone;
    NSISO8601DateFormatOptions _formatOptions;
}

@property (copy) NSTimeZone *timeZone;
@property NSISO8601DateFormatOptions formatOptions;

- (NSString *)stringFromDate:(NSDate *)date;
- (NSDate *)dateFromString:(NSString *)string;
+ (NSString *)stringFromDate:(NSDate *)date timeZone:(NSTimeZone *)timeZone formatOptions:(NSISO8601DateFormatOptions)formatOptions;

@end
