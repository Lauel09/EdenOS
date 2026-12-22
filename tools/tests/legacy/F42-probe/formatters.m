/* SPDX-License-Identifier: MPL-2.0 */
/* F42 host probe: Foundation quantity/list/relative formatters.
   Build: clang -fobjc-arc -framework Foundation formatters.m -o formatters
   Run with -AppleLocale en_US -AppleLanguages '(en)' so the host and the
   guest agree on the locale. Output is stable text; the guest run must match
   formatters.host.txt. */

#import <Foundation/Foundation.h>

static NSString *ascii(NSString *s) {
    if (s == nil) return @"<nil>";
    NSMutableString *r = [NSMutableString string];
    for (NSUInteger i = 0; i < [s length]; i++) {
        unichar c = [s characterAtIndex:i];
        if (c >= 32 && c < 127) [r appendFormat:@"%C", c];
        else [r appendFormat:@"\\u%04x", c];
    }
    return r;
}

static void line(NSString *tag, NSString *value) {
    printf("%s|%s\n", [tag UTF8String], [[ascii(value) description] UTF8String]);
}

static NSString *s(id o) { return o ? [o description] : @"<nil>"; }

static NSString *styleName(NSFormattingUnitStyle st) {
    switch (st) {
        case NSFormattingUnitStyleShort: return @"short";
        case NSFormattingUnitStyleMedium: return @"medium";
        case NSFormattingUnitStyleLong: return @"long";
    }
    return @"?";
}

int main(void) {
    @autoreleasepool {
        line(@"locale.current", [[NSLocale currentLocale] localeIdentifier]);
        NSLocale *enUS = [NSLocale localeWithLocaleIdentifier:@"en_US"];
        line(@"locale.en_US.decimal", [enUS objectForKey:NSLocaleDecimalSeparator]);
        line(@"locale.en_US.grouping", [enUS objectForKey:NSLocaleGroupingSeparator]);
        line(@"locale.en_US.currency", [enUS objectForKey:NSLocaleCurrencySymbol]);
        line(@"locale.en_US.metric", [[enUS objectForKey:NSLocaleUsesMetricSystem] description]);

        /* ---- NSEnergyFormatter ---- */
        NSEnergyFormatter *ef = [NSEnergyFormatter new];
        line(@"energy.default.numberStyle", s(@([ef.numberFormatter numberStyle])));
        line(@"energy.default.unitStyle", styleName(ef.unitStyle));
        line(@"energy.default.food", ef.isForFoodEnergyUse ? @"YES" : @"NO");
        NSEnergyFormatterUnit eunits[] = { NSEnergyFormatterUnitJoule, NSEnergyFormatterUnitKilojoule,
                                           NSEnergyFormatterUnitCalorie, NSEnergyFormatterUnitKilocalorie };
        const char *enames[] = { "J", "kJ", "cal", "kcal" };
        for (int u = 0; u < 4; u++) {
            for (NSFormattingUnitStyle st = NSFormattingUnitStyleShort; st <= NSFormattingUnitStyleLong; st++) {
                ef.unitStyle = st;
                line([NSString stringWithFormat:@"energy.%s.%s.value", enames[u], [styleName(st) UTF8String]],
                     [ef stringFromValue:1234.5 unit:eunits[u]]);
                line([NSString stringWithFormat:@"energy.%s.%s.unit", enames[u], [styleName(st) UTF8String]],
                     [ef unitStringFromValue:1234.5 unit:eunits[u]]);
            }
        }
        ef.unitStyle = NSFormattingUnitStyleMedium;
        ef.forFoodEnergyUse = YES;
        line(@"energy.food.kcal", [ef stringFromValue:250 unit:NSEnergyFormatterUnitKilocalorie]);
        ef.unitStyle = NSFormattingUnitStyleShort;
        line(@"energy.food.kcal.short", [ef stringFromValue:250 unit:NSEnergyFormatterUnitKilocalorie]);
        ef.unitStyle = NSFormattingUnitStyleLong;
        line(@"energy.food.kcal.long", [ef stringFromValue:250 unit:NSEnergyFormatterUnitKilocalorie]);
        ef.unitStyle = NSFormattingUnitStyleMedium;
        ef.forFoodEnergyUse = NO;
        double joules[] = { 0, 1, 1.5, 1000, 4184, 12345.6, -3, 0.1, 0.5, 4183, 4185, 8367, 8368, 20000, 100000, -1, -4184, -4185, 0.999, 4184.5 };
        for (int i = 0; i < 20; i++)
            line([NSString stringWithFormat:@"energy.joules.%g", joules[i]], [ef stringFromJoules:joules[i]]);
        NSEnergyFormatterUnit used = 0;
        line(@"energy.joules.usedUnit", [ef unitStringFromJoules:4184 usedUnit:&used]);
        line(@"energy.joules.usedUnit.value", s(@(used)));
        id obj = nil; NSString *err = nil;
        BOOL ok = [ef getObjectValue:&obj forString:@"1,000 J" errorDescription:&err];
        line(@"energy.parse.ok", ok ? @"YES" : @"NO");
        line(@"energy.parse.obj", ok ? [NSString stringWithFormat:@"%@/%@", NSStringFromClass([obj class]), s(obj)] : s(err));
        obj = nil; err = nil;
        ok = [ef getObjectValue:&obj forString:@"nine volts" errorDescription:&err];
        line(@"energy.parse.bad.ok", ok ? @"YES" : @"NO");
        line(@"energy.parse.bad.err", s(err));

        /* ---- NSLengthFormatter ---- */
        NSLengthFormatter *lf = [NSLengthFormatter new];
        line(@"length.default.numberStyle", s(@([lf.numberFormatter numberStyle])));
        line(@"length.default.unitStyle", styleName(lf.unitStyle));
        line(@"length.default.height", lf.isForPersonHeightUse ? @"YES" : @"NO");
        NSLengthFormatterUnit lunits[] = { NSLengthFormatterUnitMillimeter, NSLengthFormatterUnitCentimeter,
                                           NSLengthFormatterUnitMeter, NSLengthFormatterUnitKilometer,
                                           NSLengthFormatterUnitInch, NSLengthFormatterUnitFoot,
                                           NSLengthFormatterUnitYard, NSLengthFormatterUnitMile };
        const char *lnames[] = { "mm", "cm", "m", "km", "in", "ft", "yd", "mi" };
        for (int u = 0; u < 8; u++) {
            for (NSFormattingUnitStyle st = NSFormattingUnitStyleShort; st <= NSFormattingUnitStyleLong; st++) {
                lf.unitStyle = st;
                line([NSString stringWithFormat:@"length.%s.%s.value", lnames[u], [styleName(st) UTF8String]],
                     [lf stringFromValue:1234.5 unit:lunits[u]]);
                line([NSString stringWithFormat:@"length.%s.%s.unit", lnames[u], [styleName(st) UTF8String]],
                     [lf unitStringFromValue:1234.5 unit:lunits[u]]);
            }
        }
        lf.forPersonHeightUse = YES;
        for (NSFormattingUnitStyle st = NSFormattingUnitStyleShort; st <= NSFormattingUnitStyleLong; st++) {
            lf.unitStyle = st;
            line([NSString stringWithFormat:@"length.height.%s", [styleName(st) UTF8String]], [lf stringFromMeters:1.83]);
        }
        lf.unitStyle = NSFormattingUnitStyleMedium;
        line(@"length.height.meters15", [lf stringFromMeters:1.5]);
        line(@"length.height.meters20", [lf stringFromMeters:2.0]);
        lf.forPersonHeightUse = NO;
        double meters[] = { 0, 0.001, 1, 1.5, 1000, 12345.678, -3, 0.01, 0.1, 0.3, 0.9, 0.9144, 0.9145, 100, 1609, 1609.344, 1609.4, 5000, 0.3047, 0.3048, 0.3049, 0.9143, 1609.343, 1609.345, 0.0001, -0.001, -0.1, -1, -0.9, -1609, -1609.4, -5000, 1609.35, 1609.36, 1609.37, 1609.38, 1609.39, 914.4, 1600 };
        for (int i = 0; i < 39; i++)
            line([NSString stringWithFormat:@"length.meters.%g", meters[i]], [lf stringFromMeters:meters[i]]);
        NSLengthFormatterUnit lused = 0;
        line(@"length.meters.usedUnit", [lf unitStringFromMeters:12345.678 usedUnit:&lused]);
        line(@"length.meters.usedUnit.value", s(@(lused)));
        obj = nil; err = nil;
        ok = [lf getObjectValue:&obj forString:@"1,000 m" errorDescription:&err];
        line(@"length.parse.ok", ok ? @"YES" : @"NO");
        line(@"length.parse.obj", ok ? [NSString stringWithFormat:@"%@/%@", NSStringFromClass([obj class]), s(obj)] : s(err));

        /* ---- NSMassFormatter ---- */
        NSMassFormatter *mf = [NSMassFormatter new];
        line(@"mass.default.numberStyle", s(@([mf.numberFormatter numberStyle])));
        line(@"mass.default.unitStyle", styleName(mf.unitStyle));
        line(@"mass.default.person", mf.isForPersonMassUse ? @"YES" : @"NO");
        NSMassFormatterUnit munits[] = { NSMassFormatterUnitGram, NSMassFormatterUnitKilogram,
                                         NSMassFormatterUnitOunce, NSMassFormatterUnitPound,
                                         NSMassFormatterUnitStone };
        const char *mnames[] = { "g", "kg", "oz", "lb", "st" };
        for (int u = 0; u < 5; u++) {
            for (NSFormattingUnitStyle st = NSFormattingUnitStyleShort; st <= NSFormattingUnitStyleLong; st++) {
                mf.unitStyle = st;
                line([NSString stringWithFormat:@"mass.%s.%s.value", mnames[u], [styleName(st) UTF8String]],
                     [mf stringFromValue:1234.5 unit:munits[u]]);
                line([NSString stringWithFormat:@"mass.%s.%s.unit", mnames[u], [styleName(st) UTF8String]],
                     [mf unitStringFromValue:1234.5 unit:munits[u]]);
            }
        }
        mf.forPersonMassUse = YES;
        for (NSFormattingUnitStyle st = NSFormattingUnitStyleShort; st <= NSFormattingUnitStyleLong; st++) {
            mf.unitStyle = st;
            line([NSString stringWithFormat:@"mass.person.%s", [styleName(st) UTF8String]], [mf stringFromKilograms:72.5]);
        }
        mf.unitStyle = NSFormattingUnitStyleMedium;
        line(@"mass.person.kg50", [mf stringFromKilograms:50]);
        mf.forPersonMassUse = NO;
        double kgs[] = { 0, 0.001, 1, 1.5, 72.5, 12345.678, -3, 0.01, 0.1, 0.2, 0.28, 0.283, 0.3, 1000, 0.4535, 0.45359237, 0.4536, 0.5, -0.1, -0.001, 0.0001 };
        for (int i = 0; i < 21; i++)
            line([NSString stringWithFormat:@"mass.kg.%g", kgs[i]], [mf stringFromKilograms:kgs[i]]);
        NSMassFormatterUnit mused = 0;
        line(@"mass.kg.usedUnit", [mf unitStringFromKilograms:72.5 usedUnit:&mused]);
        line(@"mass.kg.usedUnit.value", s(@(mused)));

        /* ---- NSListFormatter ---- */
        NSListFormatter *list = [NSListFormatter new];
        line(@"list.default.locale", [list.locale localeIdentifier]);
        list.locale = enUS;
        NSArray *lists[] = { @[], @[@"a"], @[@"a", @"b"], @[@"a", @"b", @"c"], @[@"a", @"b", @"c", @"d"] };
        for (int i = 0; i < 5; i++)
            line([NSString stringWithFormat:@"list.join.%d", i],
                 [NSListFormatter localizedStringByJoiningStrings:lists[i]]);
        for (int i = 0; i < 5; i++)
            line([NSString stringWithFormat:@"list.items.%d", i], [list stringFromItems:lists[i]]);
        line(@"list.obj.array", [list stringForObjectValue:@[@"x", @"y"]]);
        line(@"list.obj.string", s([list stringForObjectValue:@"not an array"]));
        NSNumberFormatter *numf = [NSNumberFormatter new];
        numf.numberStyle = NSNumberFormatterDecimalStyle;
        list.itemFormatter = numf;
        line(@"list.items.numbers", [list stringFromItems:@[@1, @2, @3.5]]);

        /* ---- NSRelativeDateTimeFormatter ---- */
        NSRelativeDateTimeFormatter *rel = [NSRelativeDateTimeFormatter new];
        line(@"rel.default.dateTimeStyle", s(@(rel.dateTimeStyle)));
        line(@"rel.default.unitsStyle", s(@(rel.unitsStyle)));
        line(@"rel.default.locale", [rel.locale localeIdentifier]);
        rel.locale = enUS;
        NSDateComponents *(^dc)(NSInteger y, NSInteger mo, NSInteger w, NSInteger d, NSInteger h, NSInteger mi, NSInteger se) =
            ^NSDateComponents *(NSInteger y, NSInteger mo, NSInteger w, NSInteger d, NSInteger h, NSInteger mi, NSInteger se) {
                NSDateComponents *c = [NSDateComponents new];
                c.year = y; c.month = mo; c.weekOfMonth = w; c.day = d;
                c.hour = h; c.minute = mi; c.second = se;
                return c;
            };
        NSDateComponents *comps[] = { dc(0,0,0,-1,0,0,0), dc(0,0,0,-2,0,0,0), dc(0,0,0,1,0,0,0),
                                      dc(0,0,2,0,0,0,0), dc(0,0,0,0,-3,0,0), dc(0,0,0,0,0,5,0),
                                      dc(0,-1,0,0,0,0,0), dc(1,0,0,0,0,0,0), dc(0,0,0,0,0,0,30) };
        for (NSRelativeDateTimeFormatterStyle ds = NSRelativeDateTimeFormatterStyleNumeric;
             ds <= NSRelativeDateTimeFormatterStyleNamed; ds++) {
            rel.dateTimeStyle = ds;
            for (int i = 0; i < 9; i++)
                line([NSString stringWithFormat:@"rel.ds%d.c%d", ds, i],
                     [rel localizedStringFromDateComponents:comps[i]]);
        }
        rel.dateTimeStyle = NSRelativeDateTimeFormatterStyleNumeric;
        for (NSRelativeDateTimeFormatterUnitsStyle us = NSRelativeDateTimeFormatterUnitsStyleFull;
             us <= NSRelativeDateTimeFormatterUnitsStyleAbbreviated; us++) {
            rel.unitsStyle = us;
            line([NSString stringWithFormat:@"rel.us%d.day", us], [rel localizedStringFromDateComponents:comps[1]]);
            line([NSString stringWithFormat:@"rel.us%d.hour", us], [rel localizedStringFromDateComponents:comps[4]]);
        }
        NSDateComponents *unitComps[7];
        unitComps[0] = dc(-1,0,0,0,0,0,0); unitComps[1] = dc(0,-1,0,0,0,0,0);
        unitComps[2] = dc(0,0,-1,0,0,0,0); unitComps[3] = dc(0,0,0,-1,0,0,0);
        unitComps[4] = dc(0,0,0,0,-1,0,0); unitComps[5] = dc(0,0,0,0,0,-1,0);
        unitComps[6] = dc(0,0,0,0,0,0,-1);
        const char *unames[7] = { "year", "month", "week", "day", "hour", "minute", "second" };
        for (int us = NSRelativeDateTimeFormatterUnitsStyleFull; us <= NSRelativeDateTimeFormatterUnitsStyleAbbreviated; us++) {
            rel.unitsStyle = us;
            for (int u = 0; u < 7; u++) {
                line([NSString stringWithFormat:@"rel.us%d.%s.1", us, unames[u]],
                     [rel localizedStringFromDateComponents:unitComps[u]]);
                unitComps[u].year *= 2; unitComps[u].month *= 2; unitComps[u].weekOfMonth *= 2;
                unitComps[u].day *= 2; unitComps[u].hour *= 2; unitComps[u].minute *= 2; unitComps[u].second *= 2;
                line([NSString stringWithFormat:@"rel.us%d.%s.2", us, unames[u]],
                     [rel localizedStringFromDateComponents:unitComps[u]]);
                unitComps[u].year /= 2; unitComps[u].month /= 2; unitComps[u].weekOfMonth /= 2;
                unitComps[u].day /= 2; unitComps[u].hour /= 2; unitComps[u].minute /= 2; unitComps[u].second /= 2;
            }
        }
        rel.unitsStyle = NSRelativeDateTimeFormatterUnitsStyleFull;
        rel.dateTimeStyle = NSRelativeDateTimeFormatterStyleNamed;
        for (int u = 0; u < 7; u++) {
            line([NSString stringWithFormat:@"rel.named.%s.-1", unames[u]],
                 [rel localizedStringFromDateComponents:unitComps[u]]);
            unitComps[u].year *= -1; unitComps[u].month *= -1; unitComps[u].weekOfMonth *= -1;
            unitComps[u].day *= -1; unitComps[u].hour *= -1; unitComps[u].minute *= -1; unitComps[u].second *= -1;
            line([NSString stringWithFormat:@"rel.named.%s.1", unames[u]],
                 [rel localizedStringFromDateComponents:unitComps[u]]);
            unitComps[u].year *= -1; unitComps[u].month *= -1; unitComps[u].weekOfMonth *= -1;
            unitComps[u].day *= -1; unitComps[u].hour *= -1; unitComps[u].minute *= -1; unitComps[u].second *= -1;
        }
        rel.dateTimeStyle = NSRelativeDateTimeFormatterStyleNumeric;
        rel.unitsStyle = NSRelativeDateTimeFormatterUnitsStyleFull;
        double intervals[] = { -3600, 7200, -86400 * 8, 0, 90 };
        for (int i = 0; i < 5; i++)
            line([NSString stringWithFormat:@"rel.interval.%g", intervals[i]],
                 [rel localizedStringFromTimeInterval:intervals[i]]);
    }
    return 0;
}
