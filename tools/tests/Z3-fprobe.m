/* Z3-fprobe.m -- Foundation parity probe for sprint 5 Z3.
 *
 * Same source compiled against the host SDK (Apple Foundation == spec) and the
 * ravyn SDK.  Output is ASCII-escaped because the QEMU serial line is 7-bit.
 * Sections: positional formatting, full Unicode case mapping, and ICU
 * date/number patterns for en_US_POSIX, en_US and de_DE.
 */
#ifdef Z3_HOST
#import <Foundation/Foundation.h>
#else
#import <Foundation/NSObject.h>
#import <Foundation/NSAutoreleasePool.h>
#import <Foundation/NSString.h>
#import <Foundation/NSArray.h>
#import <Foundation/NSDictionary.h>
#import <Foundation/NSNumber.h>
#import <Foundation/NSDate.h>
#import <Foundation/NSDateFormatter.h>
#import <Foundation/NSNumberFormatter.h>
#import <Foundation/NSLocale.h>
#import <Foundation/NSTimeZone.h>
#import <Foundation/NSTask.h>
#import <Foundation/NSException.h>
#endif

/* The ravyn NSDateFormatter header omits these; on the host they exist. */
@interface NSDateFormatter (Z3Styles)
- (void)setDateStyle:(NSInteger)style;
- (void)setTimeStyle:(NSInteger)style;
@end

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static const char *esc(const char *s) {
    static char buf[8192];
    size_t j = 0;
    if (!s) return "(nil)";
    for (; *s && j < sizeof(buf) - 5; s++) {
        if (*s == '\n') { buf[j++]='\\'; buf[j++]='n'; }
        else if (*s == '\t') { buf[j++]='\\'; buf[j++]='t'; }
        else if ((unsigned char)*s >= 0x80) {
            snprintf(buf+j, sizeof(buf)-j, "\\x%02x", (unsigned char)*s); j += 4;
        } else buf[j++] = *s;
    }
    buf[j]=0;
    return buf;
}
static void outc(const char *key, const char *val) {
    printf("Z3_%s %s\n", key, val ? esc(val) : "(nil)");
    fflush(stdout);
}
static void outn(const char *key, id val) {
    outc(key, val ? [[val description] UTF8String] : "(nil)");
}

int main(void) {
    setenv("LC_ALL", "en_US_POSIX", 1);
    setenv("TZ", "UTC", 1);
    NSAutoreleasePool *pool = [[NSAutoreleasePool alloc] init];

    /* --- positional format specifiers (Y3 leftover S1_fmt_pos) --- */
    outc("pos_int", [[NSString stringWithFormat:@"%2$d %1$d", 7, 42] UTF8String]);
    outc("pos_obj", [[NSString stringWithFormat:@"%2$@ %1$@", @"A", @"B"] UTF8String]);
    outc("pos_mix", [[NSString stringWithFormat:@"%3$d %1$@ %2$f", @"x", 2.5, 9] UTF8String]);

    /* --- full Unicode case mapping (Y3 next step 3) --- */
    outn("up_sharp_s", [@"ß" uppercaseString]);
    outn("up_ligature", [@"ﬁ" uppercaseString]);
    outn("up_dotless_i", [@"ı" uppercaseString]);
    outn("up_eacute", [@"Héllo" uppercaseString]);
    outn("lo_I_dot", [@"İ" lowercaseString]);
    outn("cap_sharp_s", [@"straße" capitalizedString]);

    /* --- ICU date/number patterns (backlog 1) --- */
    NSDate *d = [NSDate dateWithTimeIntervalSince1970:1234567890];
    NSTimeZone *utc = [NSTimeZone timeZoneWithAbbreviation:@"UTC"];
    const char *ids[] = {"en_US_POSIX", "en_US", "de_DE"};
    for (int i = 0; i < 3; i++) {
        NSString *ident = [NSString stringWithUTF8String:ids[i]];
        NSLocale *loc = [[NSLocale alloc] initWithLocaleIdentifier:ident];
        NSDateFormatter *df = [[NSDateFormatter alloc] init];
        if ([df respondsToSelector:@selector(setLocale:)]) [(id)df setLocale:loc];
        [df setTimeZone:utc];
        [df setDateFormat:@"yyyy-MM-dd HH:mm:ss"];
        char k[64];
        snprintf(k, sizeof(k), "%s_date1", ids[i]); outn(k, [df stringFromDate:d]);
        if ([df respondsToSelector:@selector(setDateStyle:)]) {
            [(id)df setDateStyle:4]; /* NSDateFormatterFullStyle */
            [(id)df setTimeStyle:1]; /* NSDateFormatterShortStyle */
            snprintf(k, sizeof(k), "%s_datefull", ids[i]); outn(k, [df stringFromDate:d]);
        } else outc(k, "NO_STYLES");
        NSNumberFormatter *nf = [[NSNumberFormatter alloc] init];
        if ([nf respondsToSelector:@selector(setLocale:)]) [nf setLocale:loc];
        [nf setNumberStyle:NSNumberFormatterDecimalStyle];
        snprintf(k, sizeof(k), "%s_dec", ids[i]);
        outn(k, [nf stringFromNumber:[NSNumber numberWithDouble:1234.5678]]);
        [nf setNumberStyle:NSNumberFormatterPercentStyle];
        snprintf(k, sizeof(k), "%s_pct", ids[i]);
        outn(k, [nf stringFromNumber:[NSNumber numberWithDouble:0.125]]);
        [nf setNumberStyle:NSNumberFormatterCurrencyStyle];
        snprintf(k, sizeof(k), "%s_cur", ids[i]);
        outn(k, [nf stringFromNumber:[NSNumber numberWithDouble:1234.5]]);
        [nf setNumberStyle:NSNumberFormatterScientificStyle];
        snprintf(k, sizeof(k), "%s_sci", ids[i]);
        outn(k, [nf stringFromNumber:[NSNumber numberWithDouble:12345.0]]);
    }

    outc("DONE", "1");
    [pool release];
    return 0;
}
