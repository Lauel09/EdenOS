#import "NSConstantIntegerNumber.h"
#import <Foundation/NSZone.h>
#import <Foundation/NSStringFormatter.h>
#import <string.h>
#import <Foundation/NSException.h>
#import <Foundation/NSDecimalNumber.h>

static NSUInteger encSize(char e) {
    switch (e) {
        case 'c': case 'C': case 'B': return 1;
        case 's': case 'S': return 2;
        case 'i': case 'I': case 'l': case 'L': return 4;
        case 'q': case 'Q': return 8;
    }
    return 8;
}
static BOOL encUnsigned(char e) { return e == 'C' || e == 'S' || e == 'I' || e == 'L' || e == 'Q'; }

@implementation NSConstantIntegerNumber

- (void)getValue:(void *)value {
    memcpy(value, &_value, encSize(_encoding[0]));
}
- (void)getValue:(void *)value size:(NSUInteger)size {
    NSUInteger want = encSize(_encoding[0]);
    if (size != want) {
        [NSException raise:NSInvalidArgumentException
            format:@"Cannot get value with size %lu. The type encoded as %c is expected to be %lu bytes",
            (unsigned long)size, _encoding[0], (unsigned long)want];
    }
    memcpy(value, &_value, want);
}
- (const char *)objCType { return _encoding; }
- (char)charValue { return (char)_value; }
- (unsigned char)unsignedCharValue { return (unsigned char)_value; }
- (short)shortValue { return (short)_value; }
- (unsigned short)unsignedShortValue { return (unsigned short)_value; }
- (int)intValue { return (int)_value; }
- (unsigned int)unsignedIntValue { return (unsigned int)_value; }
- (long)longValue { return (long)_value; }
- (unsigned long)unsignedLongValue { return (unsigned long)_value; }
- (long long)longLongValue { return _value; }
- (unsigned long long)unsignedLongLongValue { return (unsigned long long)_value; }
- (float)floatValue { return (float)_value; }
- (double)doubleValue { return (double)_value; }
- (BOOL)boolValue { return (BOOL)_value; }
- (NSInteger)integerValue { return (NSInteger)_value; }
- (NSUInteger)unsignedIntegerValue { return (NSUInteger)_value; }
- (NSString *)stringValue {
    if (encUnsigned(_encoding[0])) {
        return [NSString stringWithFormat:@"%llu", (unsigned long long)_value];
    }
    return [NSString stringWithFormat:@"%lld", _value];
}
- (NSString *)descriptionWithLocale:(NSDictionary *)locale { (void)locale; return [self stringValue]; }
- (NSDecimal)decimalValue { return [[NSDecimalNumber decimalNumberWithString:[self stringValue]] decimalValue]; }
- (NSComparisonResult)compare:(NSNumber *)other {
    if (encUnsigned(_encoding[0]) && !encUnsigned([other objCType][0])) {
        double d = [other doubleValue];
        if (d < 0) return NSOrderedDescending;
    }
    return [super compare:other];
}
- (id)copyWithZone:(NSZone *)zone { (void)zone; return self; }
- (id)retain { return self; }
- (oneway void)release {}
- (id)autorelease { return self; }
- (NSUInteger)retainCount { return UINT_MAX; }
- (BOOL)_tryRetain { return YES; }
- (BOOL)_isDeallocating { return NO; }
- (void)dealloc {}
- (id)init { [NSException raise:NSInternalInconsistencyException format:@"NSConstantIntegerNumber is not intended to be initialized"]; return nil; }

@end
