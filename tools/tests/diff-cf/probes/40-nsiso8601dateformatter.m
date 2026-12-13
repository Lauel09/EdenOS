#import <Foundation/Foundation.h>

static void show(NSISO8601DateFormatter *f, NSDate *d, const char *tag) {
    NSString *s = [f stringFromDate:d];
    printf("%s %s\n", tag, s ? [s UTF8String] : "(nil)");
}

int main(void) {
    @autoreleasepool {
        NSDate *d = [NSDate dateWithTimeIntervalSince1970:1609459200.25]; // 2021-01-01T00:00:00.25Z
        NSDate *d2 = [NSDate dateWithTimeIntervalSince1970:0];
        NSISO8601DateFormatter *def = [[NSISO8601DateFormatter alloc] init];
        show(def, d, "default");
        show(def, d2, "epoch");
        NSDate *back = [def dateFromString:@"2021-01-01T00:00:00Z"];
        printf("parse %lld\n", (long long)[back timeIntervalSince1970]);
        NSDate *back2 = [def dateFromString:@"2021-01-01T01:00:00+01:00"];
        printf("parse2 %lld\n", (long long)[back2 timeIntervalSince1970]);
        printf("bad %d %d\n", [def dateFromString:@"garbage"] == nil,
            [def dateFromString:@"2021-13-40T99:99:99Z"] == nil);
        printf("class %s fmt %lu\n", object_getClassName(def), (unsigned long)[def formatOptions]);

        NSISO8601DateFormatter *f = [[NSISO8601DateFormatter alloc] init];
        [f setFormatOptions:NSISO8601DateFormatWithFullDate | NSISO8601DateFormatWithFullTime | NSISO8601DateFormatWithTimeZone | NSISO8601DateFormatWithDashSeparatorInDate | NSISO8601DateFormatWithColonSeparatorInTime | NSISO8601DateFormatWithColonSeparatorInTimeZone];
        show(f, d, "fulltz");
        [f setFormatOptions:NSISO8601DateFormatWithFullDate];
        show(f, d, "fulldate");
        [f setFormatOptions:NSISO8601DateFormatWithFullTime];
        show(f, d, "fulltime");
        [f setFormatOptions:NSISO8601DateFormatWithYear | NSISO8601DateFormatWithWeekOfYear | NSISO8601DateFormatWithDay];
        show(f, d, "weekdate");
        [f setFormatOptions:NSISO8601DateFormatWithYear | NSISO8601DateFormatWithMonth | NSISO8601DateFormatWithDay | NSISO8601DateFormatWithTime];
        show(f, d, "compact");
        [f setFormatOptions:NSISO8601DateFormatWithYear | NSISO8601DateFormatWithMonth | NSISO8601DateFormatWithDay | NSISO8601DateFormatWithTime | NSISO8601DateFormatWithFractionalSeconds | NSISO8601DateFormatWithDashSeparatorInDate | NSISO8601DateFormatWithColonSeparatorInTime];
        show(f, d, "frac");
        [f setTimeZone:[NSTimeZone timeZoneForSecondsFromGMT:3600 * 5 + 1800]];
        show(f, d, "tz530");
        [f setFormatOptions:NSISO8601DateFormatWithInternetDateTime | NSISO8601DateFormatWithDashSeparatorInDate | NSISO8601DateFormatWithColonSeparatorInTime | NSISO8601DateFormatWithColonSeparatorInTimeZone | NSISO8601DateFormatWithSpaceBetweenDateAndTime];
        show(f, d, "space");
        printf("classfmt %s\n",
            [[NSISO8601DateFormatter stringFromDate:d timeZone:[NSTimeZone timeZoneForSecondsFromGMT:-18000]
                formatOptions:NSISO8601DateFormatWithInternetDateTime | NSISO8601DateFormatWithDashSeparatorInDate | NSISO8601DateFormatWithColonSeparatorInTime | NSISO8601DateFormatWithColonSeparatorInTimeZone] UTF8String]);
        NSDate *p = [def dateFromString:@"2021-01-01T05:30:00.250+05:30"];
        printf("parsefrac %d %lld\n", p != nil, (long long)(p ? [p timeIntervalSince1970] : -1));
    }
    return 0;
}
