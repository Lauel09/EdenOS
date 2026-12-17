/* ravynOS NSByteCountFormatter, clean-room from the public
   Foundation/NSByteCountFormatter.h interface and host behaviour probes. */
#import <Foundation/NSByteCountFormatter.h>
#import <Foundation/NSNumber.h>
#import <Foundation/NSArray.h>
#import <objc/runtime.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static const char *kUnitNames[] = {"bytes", "KB", "MB", "GB", "TB", "PB", "EB", "ZB", "YB"};

static NSString *groupedIntegerString(unsigned long long v) {
    char raw[32];
    snprintf(raw, sizeof(raw), "%llu", v);
    NSUInteger n = strlen(raw);
    NSMutableString *out = [NSMutableString string];
    for (NSUInteger i = 0; i < n; i++) {
        if (i > 0 && (n - i) % 3 == 0) [out appendString:@","];
        [out appendFormat:@"%c", raw[i]];
    }
    return out;
}

static NSString *formatDouble(double d, int digits, BOOL zeroPad) {
    char buf[64];
    snprintf(buf, sizeof(buf), "%.*f", digits, d);
    if (!zeroPad) {
        char *dot = strchr(buf, '.');
        if (dot) {
            char *end = buf + strlen(buf);
            while (end > dot + 1 && end[-1] == '0') *--end = 0;
            if (end == dot + 1) *dot = 0;
        }
    }
    NSString *s = [NSString stringWithUTF8String:buf];
    NSRange dot = [s rangeOfString:@"."];
    if (dot.location == NSNotFound) return groupedIntegerString(strtoull(buf, NULL, 10));
    NSString *integer = [s substringToIndex:dot.location];
    NSString *fraction = [s substringFromIndex:dot.location + 1];
    return [NSString stringWithFormat:@"%@.%@",
        groupedIntegerString(strtoull([integer UTF8String], NULL, 10)), fraction];
}

@implementation NSByteCountFormatter

- (instancetype)init {
    self = [super init];
    if (self) {
        _allowsNonnumericFormatting = YES;
        _includesUnit = YES;
        _includesCount = YES;
        _adaptive = YES;
    }
    return self;
}

- (NSByteCountFormatterUnits)allowedUnits { return _allowedUnits; }
- (void)setAllowedUnits:(NSByteCountFormatterUnits)units { _allowedUnits = units; }
- (NSByteCountFormatterCountStyle)countStyle { return _countStyle; }
- (void)setCountStyle:(NSByteCountFormatterCountStyle)style { _countStyle = style; }
- (BOOL)allowsNonnumericFormatting { return _allowsNonnumericFormatting; }
- (void)setAllowsNonnumericFormatting:(BOOL)flag { _allowsNonnumericFormatting = flag; }
- (BOOL)includesUnit { return _includesUnit; }
- (void)setIncludesUnit:(BOOL)flag { _includesUnit = flag; }
- (BOOL)includesCount { return _includesCount; }
- (void)setIncludesCount:(BOOL)flag { _includesCount = flag; }
- (BOOL)includesActualByteCount { return _includesActualByteCount; }
- (void)setIncludesActualByteCount:(BOOL)flag { _includesActualByteCount = flag; }
- (BOOL)isAdaptive { return _adaptive; }
- (void)setAdaptive:(BOOL)flag { _adaptive = flag; }
- (BOOL)zeroPadsFractionDigits { return _zeroPadsFractionDigits; }
- (void)setZeroPadsFractionDigits:(BOOL)flag { _zeroPadsFractionDigits = flag; }

- (int)digitsForUnit:(int)unit value:(double)d {
    if (_adaptive) {
        if (unit <= 1) return 0;
        if (unit == 2) return 1;
        return 2;
    }
    if (d < 10.0) return 2;
    if (d < 100.0) return 1;
    return 0;
}

- (NSString *)stringFromByteCount:(long long)byteCount {
    BOOL binary = (_countStyle == NSByteCountFormatterCountStyleMemory ||
                   _countStyle == NSByteCountFormatterCountStyleBinary);
    unsigned long long base = binary ? 1024 : 1000;
    BOOL negative = byteCount < 0;
    unsigned long long v = negative ?
        (unsigned long long)(-(byteCount + 1)) + 1 : (unsigned long long)byteCount;
    NSUInteger mask = _allowedUnits ? _allowedUnits : NSByteCountFormatterUseAll;

    if (v == 0 && _allowsNonnumericFormatting) {
        int unit = 1;
        int bits = 0, only = 1;
        for (int i = 0; i <= 8; i++)
            if (mask & (1UL << i)) { bits++; only = i; }
        if (bits == 1) unit = only;
        return [NSString stringWithFormat:@"Zero %s", kUnitNames[unit]];
    }

    double d = (double)v;
    int unit = 0;
    for (;;) {
        BOOL higherAllowed = NO;
        for (int k = unit + 1; k <= 8; k++)
            if (mask & (1UL << k)) { higherAllowed = YES; break; }
        if (!higherAllowed || d < (double)base) break;
        d /= (double)base;
        unit++;
    }
    for (;;) {
        int digits = [self digitsForUnit:unit value:d];
        char buf[64];
        snprintf(buf, sizeof(buf), "%.*f", digits, d);
        double rounded = atof(buf);
        BOOL higherAllowed = NO;
        for (int k = unit + 1; k <= 8; k++)
            if (mask & (1UL << k)) { higherAllowed = YES; break; }
        if (higherAllowed && rounded >= (double)base) {
            d /= (double)base;
            unit++;
            continue;
        }
        break;
    }

    int digits = [self digitsForUnit:unit value:d];
    NSString *count = formatDouble(d, digits, _zeroPadsFractionDigits);
    if (negative) count = [@"-" stringByAppendingString:count];
    const char *unitName = kUnitNames[unit];
    if (unit == 0 && v == 1) unitName = "byte";

    /* The host includes count and unit when both are switched off. */
    BOOL incCount = _includesCount, incUnit = _includesUnit;
    if (!incCount && !incUnit) { incCount = YES; incUnit = YES; }

    NSMutableString *result = [NSMutableString string];
    if (incCount) [result appendString:count];
    if (incUnit) {
        if ([result length] > 0) [result appendString:@" "];
        [result appendString:[NSString stringWithUTF8String:unitName]];
    }
    if (_includesActualByteCount && incUnit && incCount && unit != 0) {
        [result appendFormat:@" (%@ %s)", groupedIntegerString(v), v == 1 ? "byte" : "bytes"];
    }
    return result;
}

+ (NSString *)stringFromByteCount:(long long)byteCount countStyle:(NSByteCountFormatterCountStyle)countStyle {
    NSByteCountFormatter *f = [[[self alloc] init] autorelease];
    [f setCountStyle:countStyle];
    return [f stringFromByteCount:byteCount];
}

- (NSString *)stringForObjectValue:(id)obj {
    if ([obj isKindOfClass:[NSNumber class]]) return [self stringFromByteCount:[obj longLongValue]];
    fprintf(stderr, "NSByteCountFormatter: unsupported object value %s\n", obj ? object_getClassName(obj) : "(nil)");
    return nil;
}

@end
