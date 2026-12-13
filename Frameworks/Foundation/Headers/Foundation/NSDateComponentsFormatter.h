/* ravynOS NSDateComponentsFormatter: API per macOS SDK
   Foundation/NSDateComponentsFormatter.h. */
#import <Foundation/NSFormatter.h>
#import <Foundation/NSString.h>
#import <Foundation/NSCalendar.h>
#import <Foundation/NSDate.h>

@class NSDateComponents, NSCalendar, NSDate;

typedef NSInteger NSDateComponentsFormatterUnitsStyle;
enum {
    NSDateComponentsFormatterUnitsStylePositional = 0,
    NSDateComponentsFormatterUnitsStyleAbbreviated = 1,
    NSDateComponentsFormatterUnitsStyleShort = 2,
    NSDateComponentsFormatterUnitsStyleFull = 3,
    NSDateComponentsFormatterUnitsStyleSpellOut = 4,
    NSDateComponentsFormatterUnitsStyleBrief = 5
};

typedef NSUInteger NSDateComponentsFormatterZeroFormattingBehavior;
enum {
    NSDateComponentsFormatterZeroFormattingBehaviorNone = 0,
    NSDateComponentsFormatterZeroFormattingBehaviorDefault = (1UL << 0),
    NSDateComponentsFormatterZeroFormattingBehaviorDropLeading = (1UL << 1),
    NSDateComponentsFormatterZeroFormattingBehaviorDropMiddle = (1UL << 2),
    NSDateComponentsFormatterZeroFormattingBehaviorDropTrailing = (1UL << 3),
    NSDateComponentsFormatterZeroFormattingBehaviorDropAll =
        (NSDateComponentsFormatterZeroFormattingBehaviorDropLeading |
         NSDateComponentsFormatterZeroFormattingBehaviorDropMiddle |
         NSDateComponentsFormatterZeroFormattingBehaviorDropTrailing),
    NSDateComponentsFormatterZeroFormattingBehaviorPad = (1UL << 16)
};

@interface NSDateComponentsFormatter : NSFormatter {
    NSInteger _unitsStyle;
    NSUInteger _allowedUnits;
    NSUInteger _zeroFormattingBehavior;
    NSCalendar *_calendar;
    NSDate *_referenceDate;
    BOOL _allowsFractionalUnits;
    NSInteger _maximumUnitCount;
    BOOL _collapsesLargestUnit;
    BOOL _includesApproximationPhrase;
    BOOL _includesTimeRemainingPhrase;
    NSInteger _formattingContext;
}

- (NSString *)stringForObjectValue:(id)obj;
- (NSString *)stringFromDateComponents:(NSDateComponents *)components;
- (NSString *)stringFromDate:(NSDate *)startDate toDate:(NSDate *)endDate;
- (NSString *)stringFromTimeInterval:(double)ti;
+ (NSString *)localizedStringFromDateComponents:(NSDateComponents *)components unitsStyle:(NSDateComponentsFormatterUnitsStyle)unitsStyle;

@property NSInteger unitsStyle;
@property NSUInteger allowedUnits;
@property NSUInteger zeroFormattingBehavior;
@property (copy) NSCalendar *calendar;
@property (copy) NSDate *referenceDate;
@property BOOL allowsFractionalUnits;
@property NSInteger maximumUnitCount;
@property BOOL collapsesLargestUnit;
@property BOOL includesApproximationPhrase;
@property BOOL includesTimeRemainingPhrase;
@property NSInteger formattingContext;
- (BOOL)getObjectValue:(id *)obj forString:(NSString *)string errorDescription:(NSString **)error;

@end
