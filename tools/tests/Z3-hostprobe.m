/* Z3-hostprobe.m -- host (Apple Foundation) ground-truth probe.  Built with
 * clang -framework Foundation and run on the host only; the output is the spec
 * for the Z3 guest probe and the ravyn Foundation fixes. */
#import <Foundation/Foundation.h>
#include <stdio.h>

static void p(const char *k, id v) {
    printf("%s %s\n", k, v ? [[v description] UTF8String] : "(nil)");
}

int main(void) {
    NSAutoreleasePool *pool = [NSAutoreleasePool new];
    printf("=== positional ===\n");
    p("pos_int", [NSString stringWithFormat:@"%2$d %1$d", 7, 42]);
    p("pos_obj", [NSString stringWithFormat:@"%2@ %1@", @"A", @"B"]);
    p("pos_mix", [NSString stringWithFormat:@"%3$d %1$@ %2$f", @"x", 2.5, 9]);
    printf("=== case ===\n");
    p("up_sharp_s", [@"ß" uppercaseString]);
    p("up_ligature", [@"ﬁ" uppercaseString]);
    p("up_dotless_i", [@"ı" uppercaseString]);
    p("up_eacute", [@"Héllo" uppercaseString]);
    p("lo_I.dot", [@"İ" lowercaseString]);
    p("cap_sharp_s", [@"straße" capitalizedString]);
    NSLocale *tr = [[NSLocale alloc] initWithLocaleIdentifier:@"tr_TR"];
    p("up_tr_i", [@"i" uppercaseStringWithLocale:tr]);
    NSLocale *de = [[NSLocale alloc] initWithLocaleIdentifier:@"de_DE"];
    p("up_de_sharp", [@"ß" uppercaseStringWithLocale:de]);
    printf("=== date/number ICU ===\n");
    NSDate *d = [NSDate dateWithTimeIntervalSince1970:1234567890];
    NSTimeZone *utc = [NSTimeZone timeZoneWithAbbreviation:@"UTC"];
    const char *ids[] = {"en_US_POSIX", "en_US", "de_DE"};
    for (int i = 0; i < 3; i++) {
        NSString *ident = [NSString stringWithUTF8String:ids[i]];
        NSLocale *loc = [[NSLocale alloc] initWithLocaleIdentifier:ident];
        NSDateFormatter *df = [[NSDateFormatter alloc] init];
        [df setLocale:loc]; [df setTimeZone:utc];
        [df setDateFormat:@"yyyy-MM-dd HH:mm:ss"];
        printf("%s_date1 %s\n", ids[i], [[df stringFromDate:d] UTF8String]);
        [df setDateStyle:NSDateFormatterFullStyle];
        [df setTimeStyle:NSDateFormatterShortStyle];
        printf("%s_datefull %s\n", ids[i], [[df stringFromDate:d] UTF8String]);
        NSNumberFormatter *nf = [[NSNumberFormatter alloc] init];
        [nf setLocale:loc];
        [nf setNumberStyle:NSNumberFormatterDecimalStyle];
        printf("%s_dec %s\n", ids[i], [[nf stringFromNumber:[NSNumber numberWithDouble:1234.5678]] UTF8String]);
        [nf setNumberStyle:NSNumberFormatterPercentStyle];
        printf("%s_pct %s\n", ids[i], [[nf stringFromNumber:[NSNumber numberWithDouble:0.125]] UTF8String]);
        [nf setNumberStyle:NSNumberFormatterCurrencyStyle];
        printf("%s_cur %s\n", ids[i], [[nf stringFromNumber:[NSNumber numberWithDouble:1234.5]] UTF8String]);
        [nf setNumberStyle:NSNumberFormatterScientificStyle];
        printf("%s_sci %s\n", ids[i], [[nf stringFromNumber:[NSNumber numberWithDouble:12345.0]] UTF8String]);
    }
    printf("=== CFLocale / NSCalendar identifiers ===\n");
    for (int i = 0; i < 3; i++) {
        NSLocale *loc = [[NSLocale alloc] initWithLocaleIdentifier:[NSString stringWithUTF8String:ids[i]]];
        printf("%s_loccopy %s\n", ids[i], [[loc localeIdentifier] UTF8String]);
        printf("%s_calid %s\n", ids[i], [[[NSCalendar currentCalendar] calendarIdentifier] UTF8String]);
    }
    [pool release];
    return 0;
}
