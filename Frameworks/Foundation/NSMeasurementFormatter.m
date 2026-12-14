/* SPDX-License-Identifier: MPL-2.0 */
/* ravynOS NSMeasurementFormatter: clean-room from the public SDK header and
   en_US host behaviour probes (tools/tests/F42-probe/measfmt.m golden).
   Only the en locale is measured; other locales fall back to the en tables. */
#import <Foundation/NSMeasurementFormatter.h>
#import <Foundation/NSMeasurement.h>
#import <Foundation/NSUnit.h>
#import <Foundation/NSNumberFormatter.h>
#import <Foundation/NSNumber.h>
#import <Foundation/NSLocale.h>
#import <Foundation/NSString.h>
#import <objc/runtime.h>
#include <math.h>

typedef id (*F42Getter)(void);

typedef struct {
    const char *dimension;
    F42Getter getter;
    const char *longName;
    const char *displayName;
} F42MeasureUnit;

static id F42Meters(void) { return [NSUnitLength meters]; }
static id F42Kilometers(void) { return [NSUnitLength kilometers]; }
static id F42Miles(void) { return [NSUnitLength miles]; }
static id F42Yards(void) { return [NSUnitLength yards]; }
static id F42Feet(void) { return [NSUnitLength feet]; }
static id F42Inches(void) { return [NSUnitLength inches]; }
static id F42Kilograms(void) { return [NSUnitMass kilograms]; }
static id F42Grams(void) { return [NSUnitMass grams]; }
static id F42Pounds(void) { return [NSUnitMass poundsMass]; }
static id F42Ounces(void) { return [NSUnitMass ounces]; }
static id F42Stones(void) { return [NSUnitMass stones]; }
static id F42Joules(void) { return [NSUnitEnergy joules]; }
static id F42Kilojoules(void) { return [NSUnitEnergy kilojoules]; }
static id F42Calories(void) { return [NSUnitEnergy calories]; }
static id F42Kilocalories(void) { return [NSUnitEnergy kilocalories]; }
static id F42Celsius(void) { return [NSUnitTemperature celsius]; }
static id F42Fahrenheit(void) { return [NSUnitTemperature fahrenheit]; }
static id F42Kelvin(void) { return [NSUnitTemperature kelvin]; }
static id F42Liters(void) { return [NSUnitVolume liters]; }
static id F42Gallons(void) { return [NSUnitVolume gallons]; }
static id F42Quarts(void) { return [NSUnitVolume quarts]; }
static id F42MetersPerSecond(void) { return [NSUnitSpeed metersPerSecond]; }
static id F42MilesPerHour(void) { return [NSUnitSpeed milesPerHour]; }
static id F42KilometersPerHour(void) { return [NSUnitSpeed kilometersPerHour]; }
static id F42Seconds(void) { return [NSUnitDuration seconds]; }
static id F42Minutes(void) { return [NSUnitDuration minutes]; }
static id F42Hours(void) { return [NSUnitDuration hours]; }

static const F42MeasureUnit kMeasureUnits[] = {
    { "NSUnitLength", F42Meters, "meters", "meters" },
    { "NSUnitLength", F42Kilometers, "kilometers", NULL },
    { "NSUnitLength", F42Miles, "miles", "miles" },
    { "NSUnitLength", F42Yards, "yards", NULL },
    { "NSUnitLength", F42Feet, "feet", NULL },
    { "NSUnitLength", F42Inches, "inches", NULL },
    { "NSUnitMass", F42Kilograms, "kilograms", "kg" },
    { "NSUnitMass", F42Grams, "grams", NULL },
    { "NSUnitMass", F42Pounds, "pounds", NULL },
    { "NSUnitMass", F42Ounces, "ounces", NULL },
    { "NSUnitMass", F42Stones, "stones", NULL },
    { "NSUnitEnergy", F42Joules, "joules", NULL },
    { "NSUnitEnergy", F42Kilojoules, "kilojoules", "kilojoule" },
    { "NSUnitEnergy", F42Calories, "calories", NULL },
    { "NSUnitEnergy", F42Kilocalories, "Calories", NULL },
    { "NSUnitTemperature", F42Celsius, "degrees Celsius", "deg. C" },
    { "NSUnitTemperature", F42Fahrenheit, "degrees Fahrenheit", NULL },
    { "NSUnitTemperature", F42Kelvin, "kelvin", NULL },
    { "NSUnitVolume", F42Liters, "liters", NULL },
    { "NSUnitVolume", F42Gallons, "gallons", NULL },
    { "NSUnitVolume", F42Quarts, "quarts", NULL },
    { "NSUnitSpeed", F42MetersPerSecond, "meters per second", NULL },
    { "NSUnitSpeed", F42MilesPerHour, "miles per hour", NULL },
    { "NSUnitSpeed", F42KilometersPerHour, "kilometers per hour", NULL },
    { "NSUnitDuration", F42Seconds, "seconds", "secs" },
    { "NSUnitDuration", F42Minutes, "minutes", NULL },
    { "NSUnitDuration", F42Hours, "hours", NULL },
};
#define F42_UNIT_COUNT (sizeof(kMeasureUnits) / sizeof(kMeasureUnits[0]))

static const F42MeasureUnit *F42EntryForUnit(NSUnit *unit) {
    if (unit == nil) return NULL;
    const char *dim = [NSStringFromClass([unit class]) UTF8String];
    if (dim == NULL) return NULL;
    for (NSUInteger i = 0; i < F42_UNIT_COUNT; i++) {
        if (strcmp(kMeasureUnits[i].dimension, dim) != 0) continue;
        id candidate = kMeasureUnits[i].getter();
        if (candidate != nil && ([candidate isEqual:unit] || candidate == unit))
            return &kMeasureUnits[i];
    }
    return NULL;
}

static NSUnit *F42PreferredUnit(const char *dimension) {
    if (dimension == NULL) return nil;
    if (strcmp(dimension, "NSUnitLength") == 0) return F42Miles();
    if (strcmp(dimension, "NSUnitMass") == 0) return F42Pounds();
    if (strcmp(dimension, "NSUnitEnergy") == 0) return F42Kilocalories();
    if (strcmp(dimension, "NSUnitTemperature") == 0) return F42Fahrenheit();
    if (strcmp(dimension, "NSUnitVolume") == 0) return F42Gallons();
    if (strcmp(dimension, "NSUnitSpeed") == 0) return F42MilesPerHour();
    if (strcmp(dimension, "NSUnitDuration") == 0) return F42Seconds();
    return nil;
}

static id F42CopyOrRetain(id object) {
    if (object == nil) return nil;
    if ([object respondsToSelector:@selector(copyWithZone:)]) return [object copy];
    return [object retain];
}

@implementation NSMeasurementFormatter

- (instancetype)init {
    self = [super init];
    if (self) {
        _unitStyle = NSFormattingUnitStyleMedium;
    }
    return self;
}

- (void)dealloc {
    [_locale release];
    [_numberFormatter release];
    [super dealloc];
}

- (NSMeasurementFormatterUnitOptions)unitOptions { return _unitOptions; }
- (void)setUnitOptions:(NSMeasurementFormatterUnitOptions)options { _unitOptions = options; }
- (NSFormattingUnitStyle)unitStyle { return _unitStyle; }
- (void)setUnitStyle:(NSFormattingUnitStyle)style { _unitStyle = style; }

- (NSLocale *)locale {
    if (_locale == nil) _locale = [[NSLocale currentLocale] copy];
    return _locale;
}

- (void)setLocale:(NSLocale *)locale {
    NSLocale *old = _locale;
    _locale = F42CopyOrRetain(locale);
    [old release];
}

- (NSNumberFormatter *)numberFormatter {
    if (_numberFormatter == nil) {
        _numberFormatter = [[NSNumberFormatter alloc] init];
        [_numberFormatter setNumberStyle:NSNumberFormatterDecimalStyle];
    }
    return _numberFormatter;
}

- (void)setNumberFormatter:(NSNumberFormatter *)formatter {
    NSNumberFormatter *old = _numberFormatter;
    _numberFormatter = F42CopyOrRetain(formatter);
    [old release];
}

- (NSMeasurement *)convertMeasurement:(NSMeasurement *)measurement toUnit:(NSUnit *)unit {
    if (unit == nil || [[measurement unit] isEqual:unit]) return measurement;
    if (![[measurement unit] isKindOfClass:[NSDimension class]] ||
        ![unit isKindOfClass:[NSDimension class]] ||
        ![[measurement unit] isKindOfClass:[unit class]])
        return nil;
    return [measurement measurementByConvertingToUnit:unit];
}

- (NSString *)longNameForUnit:(NSUnit *)unit kcal:(BOOL)kcal {
    if (kcal) return @"Calories";
    const F42MeasureUnit *entry = F42EntryForUnit(unit);
    if (entry != NULL) return [NSString stringWithUTF8String:entry->longName];
    return [unit symbol];
}

- (NSString *)symbolForUnit:(NSUnit *)unit kcal:(BOOL)kcal {
    if (kcal) return @"Cal";
    return [unit symbol];
}

- (NSString *)stringForValue:(double)value unit:(NSUnit *)unit withoutTemperatureUnit:(BOOL)withoutTemp {
    NSString *number = [[self numberFormatter] stringFromNumber:[NSNumber numberWithDouble:value]];
    BOOL isTemperature = [unit isKindOfClass:objc_getClass("NSUnitTemperature")];
    BOOL kcal = [unit isEqual:F42Kilocalories()];
    if (isTemperature && withoutTemp) {
        return [number stringByAppendingString:@"°"];
    }
    if (isTemperature) {
        NSString *suffix;
        if (_unitStyle == NSFormattingUnitStyleLong)
            suffix = [NSString stringWithFormat:@" %@", [self longNameForUnit:unit kcal:NO]];
        else
            suffix = [unit symbol];
        return [number stringByAppendingString:suffix];
    }
    switch (_unitStyle) {
        case NSFormattingUnitStyleShort:
            return [number stringByAppendingString:[self symbolForUnit:unit kcal:kcal]];
        case NSFormattingUnitStyleLong:
            return [NSString stringWithFormat:@"%@ %@", number, [self longNameForUnit:unit kcal:kcal]];
        default:
            return [NSString stringWithFormat:@"%@ %@", number, [self symbolForUnit:unit kcal:kcal]];
    }
}

- (NSString *)stringFromUnit:(NSUnit *)unit {
    if (unit == nil) return nil;
    const F42MeasureUnit *entry = F42EntryForUnit(unit);
    if (entry != NULL && entry->displayName != NULL)
        return [NSString stringWithUTF8String:entry->displayName];
    return [unit symbol];
}

- (NSString *)stringFromMeasurement:(NSMeasurement *)measurement {
    if (measurement == nil) return nil;
    NSUnit *provided = [measurement unit];
    NSUnit *unit = provided;
    BOOL withoutTemperatureUnit = NO;

    if ((_unitOptions & NSMeasurementFormatterUnitOptionsProvidedUnit) == 0) {
        const char *dim = [NSStringFromClass([provided class]) UTF8String];
        BOOL isTemperature = dim != NULL && strcmp(dim, "NSUnitTemperature") == 0;
        BOOL hideTemperatureUnit = (_unitOptions & NSMeasurementFormatterUnitOptionsTemperatureWithoutUnit) != 0;
        if (!(isTemperature && hideTemperatureUnit)) {
            NSUnit *target = F42PreferredUnit(dim);
            if (target != nil) unit = target;
        }
    }

    if (_unitOptions & NSMeasurementFormatterUnitOptionsNaturalScale) {
        if (_unitOptions & NSMeasurementFormatterUnitOptionsProvidedUnit) {
            const char *dim = [NSStringFromClass([unit class]) UTF8String];
            if (strcmp(dim, "NSUnitLength") == 0) {
                NSUnit *meters = F42Meters();
                NSUnit *kilometers = F42Kilometers();
                NSMeasurement *inMeters = [self convertMeasurement:measurement toUnit:meters];
                if (inMeters != nil)
                    unit = (fabs([inMeters doubleValue]) >= 1000.0) ? kilometers : meters;
            } else if (strcmp(dim, "NSUnitMass") == 0) {
                unit = F42Kilograms();
            }
        } else {
            const char *dim = [NSStringFromClass([unit class]) UTF8String];
            NSMeasurement *converted = [self convertMeasurement:measurement toUnit:unit];
            double v = converted ? [converted doubleValue] : 0.0;
            if (strcmp(dim, "NSUnitEnergy") == 0 && fabs(v) < 1.0) {
                unit = F42Calories();
            } else if (strcmp(dim, "NSUnitVolume") == 0 && fabs(v) < 1.0) {
                unit = F42Quarts();
            }
        }
    }

    if (_unitOptions & NSMeasurementFormatterUnitOptionsTemperatureWithoutUnit)
        withoutTemperatureUnit = YES;

    NSMeasurement *converted = [self convertMeasurement:measurement toUnit:unit];
    if (converted == nil) {
        converted = [[[NSMeasurement alloc] initWithDoubleValue:[measurement doubleValue]
                                                          unit:provided] autorelease];
        unit = provided;
        withoutTemperatureUnit = NO;
    }
    return [self stringForValue:[converted doubleValue] unit:unit
        withoutTemperatureUnit:withoutTemperatureUnit];
}

@end
