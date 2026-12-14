/* SPDX-License-Identifier: MPL-2.0 */
/* ravynOS NSEnergyFormatter, NSLengthFormatter, NSMassFormatter: clean-room
   from the public SDK headers and en_US host behaviour probes
   (tools/tests/F42-probe/formatters.m and its committed golden). */
#import <Foundation/NSEnergyFormatter.h>
#import <Foundation/NSLengthFormatter.h>
#import <Foundation/NSMassFormatter.h>
#import <Foundation/NSNumberFormatter.h>
#import <Foundation/NSNumber.h>
#import <Foundation/NSString.h>
#import <Foundation/NSLocale.h>
#include <math.h>

static id F42CopyOrRetain(id object) {
    if (object == nil) return nil;
    if ([object respondsToSelector:@selector(copyWithZone:)]) return [object copy];
    return [object retain];
}

typedef struct {
    NSInteger unit;
    double toBase;
    double perBase;
    const char *shortSym;
    const char *mediumSym;
    const char *longSym;
    const char *shortValueSym;
} F42UnitInfo;

static NSNumberFormatter *F42DefaultNumberFormatter(void) {
    NSNumberFormatter *nf = [[NSNumberFormatter alloc] init];
    [nf setNumberStyle:NSNumberFormatterDecimalStyle];
    return nf;
}

static NSString *F42Number(NSNumberFormatter *nf, double v) {
    return [nf stringFromNumber:[NSNumber numberWithDouble:v]];
}

static const F42UnitInfo *F42Find(const F42UnitInfo *table, NSUInteger count, NSInteger unit) {
    for (NSUInteger i = 0; i < count; i++)
        if (table[i].unit == unit) return &table[i];
    return NULL;
}

static NSString *F42UnitString(const F42UnitInfo *info, NSFormattingUnitStyle style) {
    if (info == NULL) return @"";
    switch (style) {
        case NSFormattingUnitStyleShort: return [NSString stringWithUTF8String:info->shortSym];
        case NSFormattingUnitStyleLong: return [NSString stringWithUTF8String:info->longSym];
        default: return [NSString stringWithUTF8String:info->mediumSym];
    }
}

static NSString *F42PluralLong(const F42UnitInfo *info, double value) {
    NSString *name = [NSString stringWithUTF8String:info->longSym];
    if (fabs(value) == 1.0 && [name hasSuffix:@"s"])
        return [name substringToIndex:[name length] - 1];
    return name;
}

/* Composes "<number> <unit>" the way the three formatters do: short style
   glues the symbol to the number, medium and long separate with a space. */
static NSString *F42Compose(NSNumberFormatter *nf, double value, const F42UnitInfo *info,
                            NSFormattingUnitStyle style, BOOL foodCalories) {
    NSString *number = F42Number(nf, value);
    if (style == NSFormattingUnitStyleShort) {
        NSString *sym = foodCalories ? @"Cal" :
            [NSString stringWithUTF8String:(info->shortValueSym ? info->shortValueSym : info->shortSym)];
        return [number stringByAppendingString:sym];
    }
    if (style == NSFormattingUnitStyleLong) {
        NSString *sym = foodCalories ? @"Calories" : F42PluralLong(info, value);
        return [NSString stringWithFormat:@"%@ %@", number, sym];
    }
    NSString *sym = foodCalories ? @"Cal" : [NSString stringWithUTF8String:info->mediumSym];
    return [NSString stringWithFormat:@"%@ %@", number, sym];
}

/* ------------------------------------------------------------------ */
/* NSEnergyFormatter                                                  */
/* ------------------------------------------------------------------ */

static const F42UnitInfo kEnergyUnits[] = {
    { NSEnergyFormatterUnitJoule, 1.0, 1.0, "J", "J", "joules", NULL },
    { NSEnergyFormatterUnitKilojoule, 1000.0, 1.0 / 1000.0, "kJ", "kJ", "kilojoules", NULL },
    { NSEnergyFormatterUnitCalorie, 4.184, 1.0 / 4.184, "cal", "cal", "calories", NULL },
    { NSEnergyFormatterUnitKilocalorie, 4184.0, 1.0 / 4184.0, "kcal", "kcal", "kilocalories", NULL },
};

@implementation NSEnergyFormatter

- (instancetype)init {
    self = [super init];
    if (self) {
        _unitStyle = NSFormattingUnitStyleMedium;
    }
    return self;
}

- (void)dealloc {
    [_numberFormatter release];
    [super dealloc];
}

- (NSNumberFormatter *)numberFormatter {
    if (_numberFormatter == nil)
        _numberFormatter = F42DefaultNumberFormatter();
    return _numberFormatter;
}

- (void)setNumberFormatter:(NSNumberFormatter *)formatter {
    NSNumberFormatter *old = _numberFormatter;
    _numberFormatter = F42CopyOrRetain(formatter);
    [old release];
}

- (NSFormattingUnitStyle)unitStyle { return _unitStyle; }
- (void)setUnitStyle:(NSFormattingUnitStyle)style { _unitStyle = style; }
- (BOOL)isForFoodEnergyUse { return _forFoodEnergyUse; }
- (void)setForFoodEnergyUse:(BOOL)flag { _forFoodEnergyUse = flag; }

- (NSString *)stringFromValue:(double)value unit:(NSEnergyFormatterUnit)unit {
    const F42UnitInfo *info = F42Find(kEnergyUnits, 4, unit);
    if (info == NULL) return @"";
    return F42Compose([self numberFormatter], value, info, _unitStyle,
                      _forFoodEnergyUse && unit == NSEnergyFormatterUnitKilocalorie);
}

- (NSString *)unitStringFromValue:(double)value unit:(NSEnergyFormatterUnit)unit {
    const F42UnitInfo *info = F42Find(kEnergyUnits, 4, unit);
    if (info == NULL) return @"";
    if (_forFoodEnergyUse && unit == NSEnergyFormatterUnitKilocalorie && _unitStyle != NSFormattingUnitStyleLong)
        return @"Cal";
    return F42UnitString(info, _unitStyle);
}

- (NSEnergyFormatterUnit)usedUnitForJoules:(double)joules {
    return (joules > 0.0 && joules <= 4184.0) ? NSEnergyFormatterUnitCalorie
                                              : NSEnergyFormatterUnitKilocalorie;
}

- (NSString *)stringFromJoules:(double)numberInJoules {
    NSEnergyFormatterUnit unit = [self usedUnitForJoules:numberInJoules];
    const F42UnitInfo *info = F42Find(kEnergyUnits, 4, unit);
    if (info == NULL) return @"";
    return F42Compose([self numberFormatter], numberInJoules * info->perBase, info, _unitStyle,
                      _forFoodEnergyUse && unit == NSEnergyFormatterUnitKilocalorie);
}

- (NSString *)unitStringFromJoules:(double)numberInJoules usedUnit:(NSEnergyFormatterUnit *)unitp {
    NSEnergyFormatterUnit unit = [self usedUnitForJoules:numberInJoules];
    if (unitp != NULL) *unitp = unit;
    return [self unitStringFromValue:numberInJoules / 4184.0 unit:unit];
}

- (BOOL)getObjectValue:(id *)obj forString:(NSString *)string errorDescription:(NSString **)error {
    return NO;
}

@end

/* ------------------------------------------------------------------ */
/* NSLengthFormatter                                                  */
/* ------------------------------------------------------------------ */

static const F42UnitInfo kLengthUnits[] = {
    { NSLengthFormatterUnitMillimeter, 0.001, 1000.0, "mm", "mm", "millimeters", NULL },
    { NSLengthFormatterUnitCentimeter, 0.01, 100.0, "cm", "cm", "centimeters", NULL },
    { NSLengthFormatterUnitMeter, 1.0, 1.0, "m", "m", "meters", NULL },
    { NSLengthFormatterUnitKilometer, 1000.0, 1.0 / 1000.0, "km", "km", "kilometers", NULL },
    { NSLengthFormatterUnitInch, 0.0254, 1.0 / 0.0254, "″", "in", "inches", NULL },
    { NSLengthFormatterUnitFoot, 0.3048, 1.0 / 0.3048, "′", "ft", "feet", NULL },
    { NSLengthFormatterUnitYard, 0.9144, 1.0936, "yd", "yd", "yards", NULL },
    { NSLengthFormatterUnitMile, 1609.35, 1.0 / 1609.35, "mi", "mi", "miles", NULL },
};

@implementation NSLengthFormatter

- (instancetype)init {
    self = [super init];
    if (self) {
        _unitStyle = NSFormattingUnitStyleMedium;
    }
    return self;
}

- (void)dealloc {
    [_numberFormatter release];
    [super dealloc];
}

- (NSNumberFormatter *)numberFormatter {
    if (_numberFormatter == nil)
        _numberFormatter = F42DefaultNumberFormatter();
    return _numberFormatter;
}

- (void)setNumberFormatter:(NSNumberFormatter *)formatter {
    NSNumberFormatter *old = _numberFormatter;
    _numberFormatter = F42CopyOrRetain(formatter);
    [old release];
}

- (NSFormattingUnitStyle)unitStyle { return _unitStyle; }
- (void)setUnitStyle:(NSFormattingUnitStyle)style { _unitStyle = style; }
- (BOOL)isForPersonHeightUse { return _forPersonHeightUse; }
- (void)setForPersonHeightUse:(BOOL)flag { _forPersonHeightUse = flag; }

- (NSString *)stringFromValue:(double)value unit:(NSLengthFormatterUnit)unit {
    const F42UnitInfo *info = F42Find(kLengthUnits, 8, unit);
    if (info == NULL) return @"";
    return F42Compose([self numberFormatter], value, info, _unitStyle, NO);
}

- (NSString *)unitStringFromValue:(double)value unit:(NSLengthFormatterUnit)unit {
    const F42UnitInfo *info = F42Find(kLengthUnits, 8, unit);
    if (info == NULL) return @"";
    return F42UnitString(info, _unitStyle);
}

- (NSLengthFormatterUnit)usedUnitForMeters:(double)meters {
    if (meters < 0.0) return NSLengthFormatterUnitMile;
    if (meters >= 1609.35) return NSLengthFormatterUnitMile;
    if (meters > 0.9144) return NSLengthFormatterUnitYard;
    if (meters >= 0.3048) return NSLengthFormatterUnitFoot;
    if (meters > 0.0) return NSLengthFormatterUnitInch;
    return NSLengthFormatterUnitYard;
}

- (NSString *)stringFromMeters:(double)numberInMeters {
    NSNumberFormatter *nf = [self numberFormatter];
    if (_forPersonHeightUse) {
        NSInteger feet = (NSInteger)floor(numberInMeters / 0.3048);
        double inches = (numberInMeters - ((double)feet * 0.3048)) / 0.0254;
        NSString *inchString = F42Number(nf, inches);
        NSString *feetString = [NSString stringWithFormat:@"%ld", (long)feet];
        switch (_unitStyle) {
            case NSFormattingUnitStyleShort:
                return [NSString stringWithFormat:@"%@′ %@″", feetString, inchString];
            case NSFormattingUnitStyleLong:
                return [NSString stringWithFormat:@"%@ feet, %@ inches", feetString, inchString];
            default:
                return [NSString stringWithFormat:@"%@ ft, %@ in", feetString, inchString];
        }
    }
    NSLengthFormatterUnit unit = [self usedUnitForMeters:numberInMeters];
    const F42UnitInfo *info = F42Find(kLengthUnits, 8, unit);
    if (info == NULL) return @"";
    return F42Compose(nf, numberInMeters * info->perBase, info, _unitStyle, NO);
}

- (NSString *)unitStringFromMeters:(double)numberInMeters usedUnit:(NSLengthFormatterUnit *)unitp {
    NSLengthFormatterUnit unit = [self usedUnitForMeters:numberInMeters];
    if (unitp != NULL) *unitp = unit;
    return [self unitStringFromValue:numberInMeters unit:unit];
}

- (BOOL)getObjectValue:(id *)obj forString:(NSString *)string errorDescription:(NSString **)error {
    return NO;
}

@end

/* ------------------------------------------------------------------ */
/* NSMassFormatter                                                    */
/* ------------------------------------------------------------------ */

static const F42UnitInfo kMassUnits[] = {
    { NSMassFormatterUnitGram, 0.001, 1000.0, "g", "g", "grams", NULL },
    { NSMassFormatterUnitKilogram, 1.0, 1.0, "kg", "kg", "kilograms", NULL },
    { NSMassFormatterUnitOunce, 0.028349523125, 1.0 / 0.028349523125, "oz", "oz", "ounces", NULL },
    { NSMassFormatterUnitPound, 0.45359237, 1.0 / 0.45359237, "lb", "lb", "pounds", "#" },
    { NSMassFormatterUnitStone, 6.35029318, 1.0 / 6.35029318, "st", "st", "stone", NULL },
};

@implementation NSMassFormatter

- (instancetype)init {
    self = [super init];
    if (self) {
        _unitStyle = NSFormattingUnitStyleMedium;
    }
    return self;
}

- (void)dealloc {
    [_numberFormatter release];
    [super dealloc];
}

- (NSNumberFormatter *)numberFormatter {
    if (_numberFormatter == nil)
        _numberFormatter = F42DefaultNumberFormatter();
    return _numberFormatter;
}

- (void)setNumberFormatter:(NSNumberFormatter *)formatter {
    NSNumberFormatter *old = _numberFormatter;
    _numberFormatter = F42CopyOrRetain(formatter);
    [old release];
}

- (NSFormattingUnitStyle)unitStyle { return _unitStyle; }
- (void)setUnitStyle:(NSFormattingUnitStyle)style { _unitStyle = style; }
- (BOOL)isForPersonMassUse { return _forPersonMassUse; }
- (void)setForPersonMassUse:(BOOL)flag { _forPersonMassUse = flag; }

- (NSString *)stoneValueString:(double)stones {
    NSNumberFormatter *nf = [self numberFormatter];
    double whole = trunc(stones);
    double pounds = (stones - whole) * 14.0;
    NSString *stoneString = F42Number(nf, whole);
    NSString *poundString = F42Number(nf, pounds);
    switch (_unitStyle) {
        case NSFormattingUnitStyleShort:
            return [NSString stringWithFormat:@"%@st %@#", stoneString, poundString];
        case NSFormattingUnitStyleLong:
            return [NSString stringWithFormat:@"%@ stones, %@ pounds", stoneString, poundString];
        default:
            return [NSString stringWithFormat:@"%@ st, %@ lb", stoneString, poundString];
    }
}

- (NSString *)stringFromValue:(double)value unit:(NSMassFormatterUnit)unit {
    const F42UnitInfo *info = F42Find(kMassUnits, 5, unit);
    if (info == NULL) return @"";
    if (unit == NSMassFormatterUnitStone)
        return [self stoneValueString:value];
    return F42Compose([self numberFormatter], value, info, _unitStyle, NO);
}

- (NSString *)unitStringFromValue:(double)value unit:(NSMassFormatterUnit)unit {
    const F42UnitInfo *info = F42Find(kMassUnits, 5, unit);
    if (info == NULL) return @"";
    return F42UnitString(info, _unitStyle);
}

- (NSMassFormatterUnit)usedUnitForKilograms:(double)kilograms {
    if (kilograms > 0.0 && kilograms / 0.45359237 <= 1.0)
        return NSMassFormatterUnitOunce;
    return NSMassFormatterUnitPound;
}

- (NSString *)stringFromKilograms:(double)numberInKilograms {
    NSMassFormatterUnit unit = [self usedUnitForKilograms:numberInKilograms];
    const F42UnitInfo *info = F42Find(kMassUnits, 5, unit);
    if (info == NULL) return @"";
    return F42Compose([self numberFormatter], numberInKilograms * info->perBase, info, _unitStyle, NO);
}

- (NSString *)unitStringFromKilograms:(double)numberInKilograms usedUnit:(NSMassFormatterUnit *)unitp {
    NSMassFormatterUnit unit = [self usedUnitForKilograms:numberInKilograms];
    if (unitp != NULL) *unitp = unit;
    return [self unitStringFromValue:numberInKilograms unit:unit];
}

- (BOOL)getObjectValue:(id *)obj forString:(NSString *)string errorDescription:(NSString **)error {
    return NO;
}

@end
