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
    printf("%s|%s\n", [tag UTF8String], [ascii(value) UTF8String]);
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

        /* ---- NSMeasurementFormatter ---- */
        NSMeasurementFormatter *nf = [NSMeasurementFormatter new];
        line(@"measfmt.default.locale", [nf.locale localeIdentifier]);
        line(@"measfmt.default.unitStyle", styleName(nf.unitStyle));
        line(@"measfmt.default.options", s(@(nf.unitOptions)));
        line(@"measfmt.default.numberStyle", s(@([nf.numberFormatter numberStyle])));
        nf.locale = enUS;
        line(@"measfmt.enUS.locale", [nf.locale localeIdentifier]);
        NSMeasurement *ms[] = {
            [[NSMeasurement alloc] initWithDoubleValue:1000 unit:[NSUnitLength meters]],
            [[NSMeasurement alloc] initWithDoubleValue:1.5 unit:[NSUnitLength kilometers]],
            [[NSMeasurement alloc] initWithDoubleValue:2 unit:[NSUnitMass kilograms]],
            [[NSMeasurement alloc] initWithDoubleValue:500 unit:[NSUnitMass grams]],
            [[NSMeasurement alloc] initWithDoubleValue:250 unit:[NSUnitEnergy joules]],
            [[NSMeasurement alloc] initWithDoubleValue:25 unit:[NSUnitTemperature celsius]],
            [[NSMeasurement alloc] initWithDoubleValue:3 unit:[NSUnitVolume liters]],
            [[NSMeasurement alloc] initWithDoubleValue:10 unit:[NSUnitSpeed metersPerSecond]],
            [[NSMeasurement alloc] initWithDoubleValue:5 unit:[NSUnitSpeed milesPerHour]],
            [[NSMeasurement alloc] initWithDoubleValue:1234.5678 unit:[NSUnitLength meters]],
            [[NSMeasurement alloc] initWithDoubleValue:-40 unit:[NSUnitTemperature celsius]],
            [[NSMeasurement alloc] initWithDoubleValue:37.5 unit:[NSUnitTemperature celsius]],
            [[NSMeasurement alloc] initWithDoubleValue:0 unit:[NSUnitTemperature celsius]],
        };
        NSMeasurementFormatterUnitOptions optsets[] = { 0,
            NSMeasurementFormatterUnitOptionsProvidedUnit,
            NSMeasurementFormatterUnitOptionsNaturalScale,
            NSMeasurementFormatterUnitOptionsProvidedUnit | NSMeasurementFormatterUnitOptionsNaturalScale,
            NSMeasurementFormatterUnitOptionsTemperatureWithoutUnit };
        for (int o = 0; o < 5; o++) {
            nf.unitOptions = optsets[o];
            for (int i = 0; i < 13; i++)
                line([NSString stringWithFormat:@"measfmt.opt%lu.m%d", (unsigned long)optsets[o], i],
                     [nf stringFromMeasurement:ms[i]]);
        }
        nf.unitOptions = NSMeasurementFormatterUnitOptionsProvidedUnit;
        for (NSFormattingUnitStyle st = NSFormattingUnitStyleShort; st <= NSFormattingUnitStyleLong; st++) {
            nf.unitStyle = st;
            line([NSString stringWithFormat:@"measfmt.style.%s.length", [styleName(st) UTF8String]],
                 [nf stringFromMeasurement:ms[0]]);
            line([NSString stringWithFormat:@"measfmt.style.%s.mass", [styleName(st) UTF8String]],
                 [nf stringFromMeasurement:ms[2]]);
            line([NSString stringWithFormat:@"measfmt.style.%s.temp", [styleName(st) UTF8String]],
                 [nf stringFromMeasurement:ms[5]]);
        }
        nf.unitStyle = NSFormattingUnitStyleMedium;
        NSUnit *units[] = { [NSUnitLength meters], [NSUnitLength miles], [NSUnitMass kilograms],
                            [NSUnitEnergy kilojoules], [NSUnitTemperature celsius], [NSUnitDuration seconds] };
        for (int i = 0; i < 6; i++)
            line([NSString stringWithFormat:@"measfmt.unit.%d", i], [nf stringFromUnit:units[i]]);

    }
    return 0;
}
