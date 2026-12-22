/* SPDX-License-Identifier: MPL-2.0 */
#import <Foundation/NSMeasurementFormatter.h>
#import <Foundation/NSMeasurement.h>
#import <Foundation/NSUnit.h>
#import <Foundation/NSLocale.h>
#import <Foundation/NSNumber.h>
#import <Foundation/NSNumberFormatter.h>
#import <Foundation/NSString.h>
#include <stdio.h>
#include <string.h>
#include <unicode/unumberformatter.h>
#include <unicode/ustring.h>

typedef struct {
    const char *symbol;
    const char *icuUnit; /* CLDR/ICU measure-unit identifier: "<type>-<subtype>" */
} EdenICUUnitMap;

static const EdenICUUnitMap kEdenICUUnits[] = {
    /* Length */
    {"km",  "length-kilometer"},
    {"m",   "length-meter"},
    {"cm",  "length-centimeter"},
    {"mm",  "length-millimeter"},
    {"\xC2\xB5m", "length-micrometer"},
    {"nm",  "length-nanometer"},
    {"pm",  "length-picometer"},
    {"in",  "length-inch"},
    {"ft",  "length-foot"},
    {"yd",  "length-yard"},
    {"mi",  "length-mile"},
    {"NM",  "length-nautical-mile"},
    {"ly",  "length-light-year"},
    {"au",  "length-astronomical-unit"},
    {"pc",  "length-parsec"},
    {"dm",  "length-decimeter"},
    {"Mm",  "length-megameter"},
    {"hm",  "length-hectometer"},
    {"dam", "length-decameter"},
    {"fur", "length-furlong"},
    {"ftm", "length-fathom"},
    /* Mass */
    {"kg",  "mass-kilogram"},
    {"g",   "mass-gram"},
    {"mg",  "mass-milligram"},
    {"\xC2\xB5g", "mass-microgram"},
    {"ng",  "mass-nanogram"},
    {"pg",  "mass-picogram"},
    {"oz",  "mass-ounce"},
    {"lb",  "mass-pound"},
    {"st",  "mass-stone"},
    {"t",   "mass-metric-ton"},
    {"ton", "mass-ton"},
    {"ct",  "mass-carat"},
    {"oz t","mass-ounce-troy"},
    /* Temperature */
    {"\xC2\xB0" "C", "temperature-celsius"},
    {"\xC2\xB0" "F", "temperature-fahrenheit"},
    {"K",   "temperature-kelvin"},
    /* Duration */
    {"hr",  "duration-hour"},
    {"h",   "duration-hour"},
    {"min", "duration-minute"},
    {"s",   "duration-second"},
    {"ms",  "duration-millisecond"},
    {"\xC2\xB5s", "duration-microsecond"},
    {"ns",  "duration-nanosecond"},
    /* Area */
    {"km\xC2\xB2", "area-square-kilometer"},
    {"m\xC2\xB2",  "area-square-meter"},
    {"cm\xC2\xB2", "area-square-centimeter"},
    {"ft\xC2\xB2", "area-square-foot"},
    {"in\xC2\xB2", "area-square-inch"},
    {"mi\xC2\xB2", "area-square-mile"},
    {"yd\xC2\xB2", "area-square-yard"},
    {"ac",  "area-acre"},
    {"ha",  "area-hectare"},
    /* Volume */
    {"L",   "volume-liter"},
    {"mL",  "volume-milliliter"},
    {"cL",  "volume-centiliter"},
    {"dL",  "volume-deciliter"},
    {"gal", "volume-gallon"},
    {"qt",  "volume-quart"},
    {"pt",  "volume-pint"},
    {"cup", "volume-cup"},
    {"fl oz", "volume-fluid-ounce"},
    {"tbsp", "volume-tablespoon"},
    {"tsp", "volume-teaspoon"},
    {"m\xC2\xB3",  "volume-cubic-meter"},
    {"cm\xC2\xB3", "volume-cubic-centimeter"},
    {"ft\xC2\xB3", "volume-cubic-foot"},
    {"in\xC2\xB3", "volume-cubic-inch"},
    /* Speed */
    {"m/s",  "speed-meter-per-second"},
    {"km/h", "speed-kilometer-per-hour"},
    {"mph",  "speed-mile-per-hour"},
    {"kn",   "speed-knot"},
    /* Pressure */
    {"Pa",   "pressure-pascal"},
    {"hPa",  "pressure-hectopascal"},
    {"kPa",  "pressure-kilopascal"},
    {"MPa",  "pressure-megapascal"},
    {"bar",  "pressure-bar"},
    {"mbar", "pressure-millibar"},
    {"mmHg", "pressure-millimeter-ofhg"},
    {"inHg", "pressure-inch-ofhg"},
    {"psi",  "pressure-pound-force-per-square-inch"},
    /* Energy & Power */
    {"J",    "energy-joule"},
    {"kJ",   "energy-kilojoule"},
    {"cal",  "energy-calorie"},
    {"kcal", "energy-kilocalorie"},
    {"kWh",  "energy-kilowatt-hour"},
    {"W",    "power-watt"},
    {"kW",   "power-kilowatt"},
    {"MW",   "power-megawatt"},
    {"mW",   "power-milliwatt"},
    {"hp",   "power-horsepower"},
    /* Frequency */
    {"Hz",   "frequency-hertz"},
    {"kHz",  "frequency-kilohertz"},
    {"MHz",  "frequency-megahertz"},
    {"GHz",  "frequency-gigahertz"},
    /* Angle */
    {"\xC2\xB0", "angle-degree"},
    {"rad",  "angle-radian"},
    {"arcmin", "angle-arc-minute"},
    {"arcsec", "angle-arc-second"},
    /* Information Storage */
    {"B",    "digital-byte"},
    {"kB",   "digital-kilobyte"},
    {"MB",   "digital-megabyte"},
    {"GB",   "digital-gigabyte"},
    {"TB",   "digital-terabyte"},
    {"PB",   "digital-petabyte"},
    {"b",    "digital-bit"},
    {"kb",   "digital-kilobit"},
    {"Mb",   "digital-megabit"},
    {"Gb",   "digital-gigabit"},
    {"Tb",   "digital-terabit"},
    {NULL, NULL}
};

static const char *EdenLookupICUUnit(NSString *symbol) {
    if (symbol == nil) return NULL;
    const char *s = [symbol UTF8String];
    if (s == NULL) return NULL;
    for (size_t i = 0; kEdenICUUnits[i].symbol != NULL; i++) {
        if (strcmp(kEdenICUUnits[i].symbol, s) == 0) {
            return kEdenICUUnits[i].icuUnit;
        }
    }
    return NULL;
}

static const char *EdenUnitWidthToken(NSFormattingUnitStyle style) {
    switch (style) {
        case NSFormattingUnitStyleShort:  return "unit-width-narrow";
        case NSFormattingUnitStyleLong:   return "unit-width-full-name";
        case NSFormattingUnitStyleMedium:
        default:                          return "unit-width-short";
    }
}

@implementation NSMeasurementFormatter

@synthesize unitOptions = _unitOptions;
@synthesize unitStyle = _unitStyle;

- (instancetype)init {
    self = [super init];
    if (self) {
        _unitOptions = 0;
        _unitStyle = NSFormattingUnitStyleMedium;
        _locale = [[NSLocale currentLocale] copy];
        _numberFormatter = [[NSNumberFormatter alloc] init];
        [_numberFormatter setNumberStyle:NSNumberFormatterDecimalStyle];
        [_numberFormatter setLocale:_locale];
    }
    return self;
}

- (void)dealloc {
    [_locale release];
    [_numberFormatter release];
    [super dealloc];
}

- (NSLocale *)locale {
    return _locale ? _locale : [NSLocale currentLocale];
}

- (void)setLocale:(NSLocale *)locale {
    NSLocale *resolved = locale ? [locale copy] : [[NSLocale currentLocale] copy];
    [_locale release];
    _locale = resolved;
    [_numberFormatter setLocale:_locale];
}

- (NSNumberFormatter *)numberFormatter {
    return _numberFormatter;
}

- (void)setNumberFormatter:(NSNumberFormatter *)nf {
    NSNumberFormatter *next = nf ? [nf copy] : [[NSNumberFormatter alloc] init];
    if (!nf) {
        [next setNumberStyle:NSNumberFormatterDecimalStyle];
        [next setLocale:[self locale]];
    }
    [_numberFormatter release];
    _numberFormatter = next;
}

- (NSString *)stringFromUnit:(NSUnit *)unit {
    if (unit == nil) return @"";
    NSString *sym = [unit symbol];
    const char *icuUnit = EdenLookupICUUnit(sym);
    if (icuUnit == NULL) {
        return sym ? sym : @"";
    }
    NSString *locId = [[self locale] localeIdentifier];
    const char *locC = [locId UTF8String];
    if (locC == NULL || locC[0] == '\0') locC = "en_US";

    char skelUTF8[128];
    snprintf(skelUTF8, sizeof(skelUTF8), "measure-unit/%s %s", icuUnit, EdenUnitWidthToken(_unitStyle));

    UErrorCode status = U_ZERO_ERROR;
    UChar skel[128];
    int32_t skelLen = 0;
    u_strFromUTF8(skel, 128, &skelLen, skelUTF8, -1, &status);
    if (U_FAILURE(status)) return sym ? sym : @"";

    UNumberFormatter *uf = unumf_openForSkeletonAndLocale(skel, skelLen, locC, &status);
    if (U_FAILURE(status) || uf == NULL) return sym ? sym : @"";

    UFormattedNumber *fnum = unumf_openResult(&status);
    NSString *out = nil;
    if (U_SUCCESS(status) && fnum != NULL) {
        unumf_formatInt(uf, 2, fnum, &status);
        if (U_SUCCESS(status)) {
            UChar buf[128];
            int32_t n = unumf_resultToString(fnum, buf, 128, &status);
            if (U_SUCCESS(status) && n > 0) {
                NSString *full = [NSString stringWithCharacters:buf length:(NSUInteger)n];
                /* Strip leading digit + whitespace to isolate the localized unit text */
                NSUInteger idx = 0;
                while (idx < [full length]) {
                    unichar c = [full characterAtIndex:idx];
                    if ((c >= '0' && c <= '9') || (c >= 0x0660 && c <= 0x0669) ||
                        c == ' ' || c == 0x00A0 || c == 0x202F) {
                        idx++;
                    } else {
                        break;
                    }
                }
                if (idx < [full length]) {
                    out = [full substringFromIndex:idx];
                }
            }
        }
        unumf_closeResult(fnum);
    }
    unumf_close(uf);
    return out ? out : (sym ? sym : @"");
}

static const char *EdenRoundingModeToken(NSNumberFormatterRoundingMode mode) {
    switch (mode) {
        case NSNumberFormatterRoundCeiling:  return "rounding-mode-ceiling";
        case NSNumberFormatterRoundFloor:    return "rounding-mode-floor";
        case NSNumberFormatterRoundDown:     return "rounding-mode-down";
        case NSNumberFormatterRoundUp:       return "rounding-mode-up";
        case NSNumberFormatterRoundHalfDown: return "rounding-mode-half-down";
        case NSNumberFormatterRoundHalfUp:   return "rounding-mode-half-up";
        case NSNumberFormatterRoundHalfEven:
        default:                             return "rounding-mode-half-even";
    }
}

static BOOL EdenLocaleUsesImperial(NSLocale *locale, NSString *locId) {
    if (locale != nil) {
        NSNumber *metric = [locale objectForKey:NSLocaleUsesMetricSystem];
        if (metric != nil) {
            return ![metric boolValue];
        }
    }
    if (locId != nil && ([locId hasSuffix:@"_US"] || [locId hasSuffix:@"-US"] ||
                         [locId hasSuffix:@"_LR"] || [locId hasSuffix:@"_MM"])) {
        return YES;
    }
    return NO;
}

- (NSString *)stringFromMeasurement:(NSMeasurement *)measurement {
    if (measurement == nil) return @"";

    NSLocale *loc = [self locale];
    NSString *locId = [loc localeIdentifier];
    const char *locC = [locId UTF8String];
    if (locC == NULL || locC[0] == '\0') locC = "en_US";

    NSMeasurement *effective = measurement;
    if ((_unitOptions & NSMeasurementFormatterUnitOptionsProvidedUnit) == 0) {
        NSUnit *origUnit = [measurement unit];
        BOOL imperial = EdenLocaleUsesImperial(loc, locId);
        if (imperial) {
            if ([origUnit isKindOfClass:[NSUnitTemperature class]]) {
                effective = [measurement measurementByConvertingToUnit:[NSUnitTemperature fahrenheit]];
            } else if ([origUnit isKindOfClass:[NSUnitLength class]]) {
                NSString *origSym = [origUnit symbol];
                if ([origSym isEqualToString:@"km"]) {
                    effective = [measurement measurementByConvertingToUnit:[NSUnitLength miles]];
                } else if ([origSym isEqualToString:@"m"]) {
                    double mVal = [measurement doubleValue];
                    effective = [measurement measurementByConvertingToUnit:
                        (mVal >= 1000.0 || mVal <= -1000.0) ? [NSUnitLength miles] : [NSUnitLength feet]];
                } else if ([origSym isEqualToString:@"cm"] || [origSym isEqualToString:@"mm"]) {
                    effective = [measurement measurementByConvertingToUnit:[NSUnitLength inches]];
                }
            } else if ([origUnit isKindOfClass:[NSUnitMass class]]) {
                NSString *origSym = [origUnit symbol];
                if ([origSym isEqualToString:@"kg"]) {
                    effective = [measurement measurementByConvertingToUnit:[NSUnitMass pounds]];
                } else if ([origSym isEqualToString:@"g"]) {
                    effective = [measurement measurementByConvertingToUnit:[NSUnitMass ounces]];
                }
            } else if ([origUnit isKindOfClass:[NSUnitSpeed class]]) {
                NSString *origSym = [origUnit symbol];
                if ([origSym isEqualToString:@"km/h"] || [origSym isEqualToString:@"m/s"]) {
                    effective = [measurement measurementByConvertingToUnit:[NSUnitSpeed milesPerHour]];
                }
            }
        }
    }

    double val = [effective doubleValue];
    NSUnit *unit = [effective unit];
    NSString *sym = [unit symbol];
    const char *icuUnit = EdenLookupICUUnit(sym);

    if ((_unitOptions & NSMeasurementFormatterUnitOptionsTemperatureWithoutUnit) &&
        [unit isKindOfClass:[NSUnitTemperature class]]) {
        icuUnit = "temperature-generic";
    }

    if (icuUnit != NULL) {
        char skelUTF8[192];
        NSUInteger minF = [_numberFormatter minimumFractionDigits];
        NSUInteger maxF = [_numberFormatter maximumFractionDigits];
        if (maxF > 6) maxF = 6;
        if (minF > maxF) minF = maxF;
        char prec[32];
        if (maxF == 0) {
            snprintf(prec, sizeof(prec), "precision-integer");
        } else {
            size_t p = 0;
            prec[p++] = '.';
            for (NSUInteger i = 0; i < minF && p < sizeof(prec) - 1; i++) prec[p++] = '0';
            for (NSUInteger i = minF; i < maxF && p < sizeof(prec) - 1; i++) prec[p++] = '#';
            prec[p] = '\0';
        }

        const char *widthTok = EdenUnitWidthToken(_unitStyle);
        if (_unitStyle == NSFormattingUnitStyleShort &&
            [locId hasPrefix:@"fr"] &&
            strncmp(icuUnit, "temperature-", 12) != 0) {
            widthTok = "unit-width-short";
        }
        const char *roundTok = EdenRoundingModeToken([_numberFormatter roundingMode]);
        snprintf(skelUTF8, sizeof(skelUTF8), "measure-unit/%s %s %s %s",
                 icuUnit, widthTok, prec, roundTok);

        UErrorCode status = U_ZERO_ERROR;
        UChar skel[192];
        int32_t skelLen = 0;
        u_strFromUTF8(skel, 192, &skelLen, skelUTF8, -1, &status);
        if (U_SUCCESS(status)) {
            UNumberFormatter *uf = unumf_openForSkeletonAndLocale(skel, skelLen, locC, &status);
            if (U_SUCCESS(status) && uf != NULL) {
                UFormattedNumber *fnum = unumf_openResult(&status);
                NSString *out = nil;
                if (U_SUCCESS(status) && fnum != NULL) {
                    unumf_formatDouble(uf, val, fnum, &status);
                    if (U_SUCCESS(status)) {
                        UChar buf[128];
                        int32_t n = unumf_resultToString(fnum, buf, 128, &status);
                        if (U_SUCCESS(status) && n > 0) {
                            out = [NSString stringWithCharacters:buf length:(NSUInteger)n];
                            if (_unitStyle == NSFormattingUnitStyleLong && [locId hasPrefix:@"ja"]) {
                                out = [out stringByReplacingOccurrencesOfString:@" " withString:@""];
                            } else if ([locId hasPrefix:@"ar"]) {
                                out = [out stringByReplacingOccurrencesOfString:@"\u00b0\u0645"
                                                                     withString:@"\u00b0\u200f\u0645"];
                            }
                        }
                    }
                    unumf_closeResult(fnum);
                }
                unumf_close(uf);
                if (out != nil) return out;
            }
        }
    }

    NSString *numStr = [_numberFormatter stringFromNumber:[NSNumber numberWithDouble:val]];
    if (numStr == nil) numStr = [NSString stringWithFormat:@"%g", val];
    if ([sym length] == 0) return numStr;
    return [NSString stringWithFormat:@"%@ %@", numStr, sym];
}

- (NSString *)stringForObjectValue:(id)obj {
    if ([obj isKindOfClass:[NSMeasurement class]]) {
        return [self stringFromMeasurement:obj];
    }
    if ([obj isKindOfClass:[NSUnit class]]) {
        return [self stringFromUnit:obj];
    }
    return nil;
}

@end
