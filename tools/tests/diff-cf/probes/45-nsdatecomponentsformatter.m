#import <Foundation/Foundation.h>
#include <stdio.h>

#define U NSIntegerMax
static NSDateComponents *mk8(NSInteger y, NSInteger mo, NSInteger w, NSInteger d, NSInteger h, NSInteger mi, NSInteger s) {
    NSDateComponents *c = [[NSDateComponents alloc] init];
    if (y != U) [c setYear:y];
    if (mo != U) [c setMonth:mo];
    if (w != U) [c setWeekOfMonth:w];
    if (d != U) [c setDay:d];
    if (h != U) [c setHour:h];
    if (mi != U) [c setMinute:mi];
    if (s != U) [c setSecond:s];
    return [c autorelease];
}
static void showtry(const char *l, NSString *s) { printf("%s [%s]\n", l, s ? [s UTF8String] : "(nil)"); }
#define SHOW(l, expr) @try { showtry(l, (expr)); } @catch (NSException *e) { printf("%s EXC %s\n", l, [e.name UTF8String]); }
static NSDateComponentsFormatter *mkf(NSDateComponentsFormatterUnitsStyle st) {
    NSDateComponentsFormatter *f = [[NSDateComponentsFormatter alloc] init];
    f.unitsStyle = st;
    return [f autorelease];
}

int main(void) {
    setvbuf(stdout, NULL, _IOLBF, 0);
    @autoreleasepool {
        NSDateComponentsFormatter *def = [[NSDateComponentsFormatter alloc] init];
        printf("defaults style=%ld allowed=%lu zero=%lu frac=%d max=%ld collapse=%d approx=%d remaining=%d ctx=%ld cal=%s refNil=%d\n",
            (long)def.unitsStyle, (unsigned long)def.allowedUnits, (unsigned long)def.zeroFormattingBehavior,
            def.allowsFractionalUnits, (long)def.maximumUnitCount, def.collapsesLargestUnit,
            def.includesApproximationPhrase, def.includesTimeRemainingPhrase, (long)def.formattingContext,
            [[def.calendar calendarIdentifier] UTF8String], def.referenceDate == nil);

        NSDateComponents *c123456 = mk8(1, 2, U, 3, 4, 5, 6);
        SHOW("full-123456", [mkf(NSDateComponentsFormatterUnitsStyleFull) stringFromDateComponents:c123456]);
        SHOW("abbrev-123456", [mkf(NSDateComponentsFormatterUnitsStyleAbbreviated) stringFromDateComponents:c123456]);
        SHOW("short-123456", [mkf(NSDateComponentsFormatterUnitsStyleShort) stringFromDateComponents:c123456]);
        SHOW("brief-123456", [mkf(NSDateComponentsFormatterUnitsStyleBrief) stringFromDateComponents:c123456]);
        SHOW("spell-123456", [mkf(NSDateComponentsFormatterUnitsStyleSpellOut) stringFromDateComponents:c123456]);
        SHOW("positional-fullcomp", [def stringFromDateComponents:c123456]);
        SHOW("classmethod-full", [NSDateComponentsFormatter localizedStringFromDateComponents:c123456 unitsStyle:NSDateComponentsFormatterUnitsStyleFull]);
        SHOW("objvalue", [mkf(NSDateComponentsFormatterUnitsStyleFull) stringForObjectValue:c123456]);

        NSDateComponentsFormatter *full = mkf(NSDateComponentsFormatterUnitsStyleFull);
        SHOW("full-100000", [full stringFromDateComponents:mk8(1, U, U, U, U, U, U)]);
        SHOW("full-000001", [full stringFromDateComponents:mk8(U, U, U, U, U, U, 1)]);
        SHOW("full-week", [full stringFromDateComponents:mk8(U, U, 2, U, U, U, U)]);
        SHOW("full-2wk3d", [full stringFromDateComponents:mk8(U, U, 2, 3, U, U, U)]);
        SHOW("full-allzero", [full stringFromDateComponents:mk8(0, 0, U, 0, 0, 0, 0)]);
        SHOW("full-empty", [full stringFromDateComponents:mk8(U, U, U, U, U, U, U)]);
        SHOW("full-bigyear", [full stringFromDateComponents:mk8(10000, U, U, U, U, U, U)]);
        SHOW("full-neg", [full stringFromDateComponents:mk8(U, U, U, U, -1, -30, U)]);
        SHOW("full-neg90m", [full stringFromDateComponents:mk8(U, U, U, U, U, -90, U)]);
        SHOW("full-mixed", [full stringFromDateComponents:mk8(1, U, U, -3, U, U, U)]);
        SHOW("spell-21s", [mkf(NSDateComponentsFormatterUnitsStyleSpellOut) stringFromDateComponents:mk8(U, U, U, U, U, U, 21)]);
        SHOW("spell-115s", [mkf(NSDateComponentsFormatterUnitsStyleSpellOut) stringFromDateComponents:mk8(U, U, U, U, U, U, 115)]);
        SHOW("spell-1000s", [mkf(NSDateComponentsFormatterUnitsStyleSpellOut) stringFromDateComponents:mk8(U, U, U, U, U, U, 1000)]);
        SHOW("short-plurals", [mkf(NSDateComponentsFormatterUnitsStyleShort) stringFromDateComponents:mk8(2, 2, 2, 2, 2, 2, 2)]);
        SHOW("brief-plurals", [mkf(NSDateComponentsFormatterUnitsStyleBrief) stringFromDateComponents:mk8(2, 2, 2, 2, 2, 2, 2)]);
        SHOW("abbrev-big", [mkf(NSDateComponentsFormatterUnitsStyleAbbreviated) stringFromDateComponents:mk8(U, U, U, U, U, 10252, U)]);

        NSDateComponentsFormatter *hm = mkf(NSDateComponentsFormatterUnitsStyleFull);
        hm.allowedUnits = NSCalendarUnitHour | NSCalendarUnitMinute;
        SHOW("allowed-hm", [hm stringFromDateComponents:c123456]);
        hm.maximumUnitCount = 1;
        SHOW("allowed-hm-max1", [hm stringFromDateComponents:c123456]);
        hm.maximumUnitCount = 0;
        hm.includesApproximationPhrase = YES;
        SHOW("approx", [hm stringFromDateComponents:c123456]);
        hm.includesApproximationPhrase = NO;
        hm.includesTimeRemainingPhrase = YES;
        SHOW("remaining", [hm stringFromDateComponents:c123456]);

        NSDateComponentsFormatter *z = mkf(NSDateComponentsFormatterUnitsStyleFull);
        NSDateComponents *c105 = mk8(U, U, U, U, 1, 0, 5);
        z.zeroFormattingBehavior = NSDateComponentsFormatterZeroFormattingBehaviorNone;
        SHOW("zero-none", [z stringFromDateComponents:mk8(0, 0, U, 0, 1, 0, 5)]);
        z.zeroFormattingBehavior = NSDateComponentsFormatterZeroFormattingBehaviorDropLeading;
        SHOW("zero-dropleading", [z stringFromDateComponents:c105]);
        z.zeroFormattingBehavior = NSDateComponentsFormatterZeroFormattingBehaviorDropMiddle;
        SHOW("zero-dropmiddle", [z stringFromDateComponents:c105]);
        z.zeroFormattingBehavior = NSDateComponentsFormatterZeroFormattingBehaviorDropTrailing;
        SHOW("zero-droptrailing", [z stringFromDateComponents:c105]);
        z.zeroFormattingBehavior = NSDateComponentsFormatterZeroFormattingBehaviorDropAll;
        SHOW("zero-dropall-zero", [z stringFromDateComponents:mk8(U, U, U, U, 0, 0, 0)]);

        NSDateComponentsFormatter *col = mkf(NSDateComponentsFormatterUnitsStyleFull);
        col.collapsesLargestUnit = YES;
        col.allowedUnits = NSCalendarUnitHour | NSCalendarUnitMinute;
        SHOW("collapse-1h30m", [col stringFromDateComponents:mk8(U, U, U, U, 1, 30, U)]);
        SHOW("collapse-1h1m", [col stringFromDateComponents:mk8(U, U, U, U, 1, 1, U)]);
        SHOW("collapse-1h7m", [col stringFromDateComponents:mk8(U, U, U, U, 1, 7, U)]);
        SHOW("collapse-1h0m", [col stringFromDateComponents:mk8(U, U, U, U, 1, 0, U)]);
        col.allowedUnits = NSCalendarUnitMinute | NSCalendarUnitSecond;
        SHOW("collapse-1m3s", [col stringFromDateComponents:mk8(U, U, U, U, U, 1, 3)]);
        SHOW("collapse-1m7s", [col stringFromDateComponents:mk8(U, U, U, U, U, 1, 7)]);
        SHOW("collapse-2m3s", [col stringFromDateComponents:mk8(U, U, U, U, U, 2, 3)]);
        col.allowedUnits = NSCalendarUnitDay | NSCalendarUnitHour;
        SHOW("collapse-1d3h", [col stringFromDateComponents:mk8(U, U, U, 1, 3, U, U)]);
        SHOW("collapse-1d0h", [col stringFromDateComponents:mk8(U, U, U, 1, 0, U, U)]);

        NSDateComponentsFormatter *pos = mkf(NSDateComponentsFormatterUnitsStylePositional);
        NSDateComponents *hms = mk8(U, U, U, U, 1, 2, 3);
        SHOW("pos-hms", [pos stringFromDateComponents:hms]);
        SHOW("pos-ms", [pos stringFromDateComponents:mk8(U, U, U, U, U, 2, 3)]);
        SHOW("pos-hs-gap", [pos stringFromDateComponents:mk8(U, U, U, U, 1, U, 3)]);
        SHOW("pos-0h2m3s", [pos stringFromDateComponents:mk8(U, U, U, U, 0, 2, 3)]);
        pos.zeroFormattingBehavior = NSDateComponentsFormatterZeroFormattingBehaviorPad;
        SHOW("pos-pad", [pos stringFromDateComponents:hms]);
        pos.zeroFormattingBehavior = NSDateComponentsFormatterZeroFormattingBehaviorNone;
        SHOW("pos-none", [pos stringFromDateComponents:mk8(U, U, U, U, 1, 2, 3)]);
        pos.zeroFormattingBehavior = NSDateComponentsFormatterZeroFormattingBehaviorDropTrailing;
        SHOW("pos-droptrail", [pos stringFromDateComponents:mk8(U, U, U, U, 1, 2, 0)]);
        pos.zeroFormattingBehavior = NSDateComponentsFormatterZeroFormattingBehaviorDefault;
        pos.maximumUnitCount = 2;
        SHOW("pos-max2", [pos stringFromDateComponents:hms]);
        pos.maximumUnitCount = 0;
        SHOW("pos-empty", [pos stringFromDateComponents:mk8(U, U, U, U, U, U, U)]);
        SHOW("pos-interval59", [pos stringFromTimeInterval:59]);
        SHOW("pos-interval90", [pos stringFromTimeInterval:90]);
        SHOW("pos-interval3661", [pos stringFromTimeInterval:3661]);
        SHOW("pos-interval90061", [pos stringFromTimeInterval:90061]);
        SHOW("pos-interval0", [pos stringFromTimeInterval:0]);
        SHOW("pos-interval-neg90", [pos stringFromTimeInterval:-90]);

        NSDateComponentsFormatter *ti = mkf(NSDateComponentsFormatterUnitsStyleFull);
        SHOW("interval-3661", [ti stringFromTimeInterval:3661]);
        SHOW("interval-90061", [ti stringFromTimeInterval:90061]);
        SHOW("interval-0", [ti stringFromTimeInterval:0]);
        SHOW("interval-neg3661", [ti stringFromTimeInterval:-3661]);
        SHOW("interval-1year", [ti stringFromTimeInterval:31536000]);
        SHOW("interval-2weeks", [ti stringFromTimeInterval:1209600]);
        SHOW("interval-30d", [ti stringFromTimeInterval:2592000]);
        SHOW("interval-31d", [ti stringFromTimeInterval:2678400]);
        SHOW("interval-365.25d", [ti stringFromTimeInterval:31556952]);
        NSDate *d1 = [NSDate dateWithTimeIntervalSince1970:1700000000];
        NSDate *d2 = [NSDate dateWithTimeIntervalSince1970:1700000000 + 3661];
        SHOW("dates-diff", [ti stringFromDate:d1 toDate:d2]);
        SHOW("dates-rev", [ti stringFromDate:d2 toDate:d1]);
        SHOW("dates-same", [ti stringFromDate:d1 toDate:d1]);

        SHOW("nil-components", [ti stringFromDateComponents:nil]);
        SHOW("objvalue-string", [ti stringForObjectValue:@"hello"]);
        SHOW("objvalue-number", [ti stringForObjectValue:@3661]);
        SHOW("objvalue-nil", [ti stringForObjectValue:nil]);
        printf("getObjectValue=%d\n", [ti getObjectValue:nil forString:@"1 hour" errorDescription:nil]);

        @try {
            NSDateComponentsFormatter *era = mkf(NSDateComponentsFormatterUnitsStyleFull);
            era.allowedUnits = NSCalendarUnitEra;
            showtry("era-allowed", [era stringFromDateComponents:hms]);
        } @catch (NSException *e) {
            printf("era-allowed EXC %s\n", [e.name UTF8String]);
        }

        NSDateComponentsFormatter *ref = mkf(NSDateComponentsFormatterUnitsStyleFull);
        ref.allowedUnits = NSCalendarUnitHour;
        ref.referenceDate = [NSDate dateWithTimeIntervalSince1970:951782400];
        SHOW("ref-leap-hours", [ref stringFromDateComponents:mk8(1, 1, U, U, 0, U, U)]);
        ref.referenceDate = nil;
        SHOW("ref-default-hours", [ref stringFromDateComponents:mk8(1, 1, U, U, 0, U, U)]);
    }
    return 0;
}
