#import <Foundation/Foundation.h>
#import "probeutil.h"

int main(void) {
    @autoreleasepool {
        NSDate *d = [NSDate dateWithTimeIntervalSinceReferenceDate:0];
        NSDateFormatter *f = [[NSDateFormatter alloc] init];
        [f setLocale:[[[NSLocale alloc] initWithLocaleIdentifier:@"en_US_POSIX"] autorelease]];
        [f setTimeZone:[NSTimeZone timeZoneWithName:@"UTC"]];

        [f setDateFormat:@"yyyy-MM-dd HH:mm:ss"];
        printf("iso %s\n", [[f stringFromDate:d] UTF8String]);
        NSDate *p = [f dateFromString:@"2001-01-01 00:00:00"];
        printf("parse eq=%d t=%.1f\n", [p isEqualToDate:d], [p timeIntervalSinceReferenceDate]);
        printf("parsebad nil=%d\n", [f dateFromString:@"not a date"] == nil);

        [f setDateFormat:@"EEE MMM d"];
        printf("day %s\n", [[f stringFromDate:d] UTF8String]);
        [f setDateFormat:@"hh:mm a"];
        printf("clock %s\n", [[f stringFromDate:d] UTF8String]);
        [f setDateFormat:@"yyyy/MM/dd HH:mm:ss ZZZ"];
        printf("zone %s\n", [[f stringFromDate:d] UTF8String]);

        [f setDateStyle:NSDateFormatterMediumStyle];
        [f setTimeStyle:NSDateFormatterShortStyle];
        printf("style %s\n", [[f stringFromDate:d] UTF8String]);

        [f setDateStyle:NSDateFormatterNoStyle];
        [f setTimeStyle:NSDateFormatterNoStyle];
        [f setDateFormat:@"yyyy"];
        NSDate *y = [f dateFromString:@"1999"];
        printf("year t=%.1f\n", [y timeIntervalSinceReferenceDate]);

        [f setDateFormat:@"'literal' yyyy"];
        printf("literal %s\n", [[f stringFromDate:d] UTF8String]);

        [f setDateFormat:@"yyyy-MM-dd"];
        NSDate *z = [f dateFromString:@"2001-01-02"];
        printf("day2 t=%.1f\n", [z timeIntervalSinceReferenceDate]);

        [f setDateFormat:@""];
        printf("empty fmt nil=%d\n", [f stringFromDate:d] == nil || [[f stringFromDate:d] length] == 0);

        [f release];
    }
    return 0;
}
