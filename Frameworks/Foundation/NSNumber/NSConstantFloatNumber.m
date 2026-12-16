#import "NSConstantFloatNumber.h"
#import <Foundation/NSZone.h>
#import <string.h>
#import <Foundation/NSException.h>
#import <Foundation/NSString.h>
#import <Foundation/NSStringFormatter.h>
#import <Foundation/NSDecimalNumber.h>

@implementation NSConstantFloatNumber

- (void)getValue:(void *)value { memcpy(value, &_value, sizeof(float)); }
- (void)getValue:(void *)value size:(NSUInteger)size {
    if (size != sizeof(float)) {
        [NSException raise:NSInvalidArgumentException
            format:@"Cannot get value with size %lu. The type encoded as f is expected to be %lu bytes",
            (unsigned long)size, (unsigned long)sizeof(float)];
    }
    memcpy(value, &_value, sizeof(float));
}
- (const char *)objCType { return @encode(float); }
- (char)charValue { return (char)_value; }
- (unsigned char)unsignedCharValue { return (unsigned char)_value; }
- (short)shortValue { return (short)_value; }
- (unsigned short)unsignedShortValue { return (unsigned short)_value; }
- (int)intValue { return (int)_value; }
- (unsigned int)unsignedIntValue { return (unsigned int)_value; }
- (long)longValue { return (long)_value; }
- (unsigned long)unsignedLongValue { return (unsigned long)_value; }
- (long long)longLongValue { return (long long)_value; }
- (unsigned long long)unsignedLongLongValue { return (unsigned long long)_value; }
- (float)floatValue { return _value; }
- (double)doubleValue { return (double)_value; }
- (BOOL)boolValue { return (BOOL)_value; }
- (NSInteger)integerValue { return (NSInteger)_value; }
- (NSUInteger)unsignedIntegerValue { return (NSUInteger)_value; }
- (NSString *)stringValue { return [NSString stringWithFormat:@"%.7g", (double)_value]; }
- (NSString *)descriptionWithLocale:(NSDictionary *)locale { return NSStringWithFormatAndLocale(@"%0.7g", locale, (double)_value); }
- (NSDecimal)decimalValue { return [[NSDecimalNumber decimalNumberWithString:[self stringValue]] decimalValue]; }
- (id)copyWithZone:(NSZone *)zone { (void)zone; return self; }
- (id)retain { return self; }
- (oneway void)release {}
- (id)autorelease { return self; }
- (NSUInteger)retainCount { return UINT_MAX; }
- (BOOL)_tryRetain { return YES; }
- (BOOL)_isDeallocating { return NO; }
- (void)dealloc {}
- (id)init { [NSException raise:NSInternalInconsistencyException format:@"NSConstantFloatNumber is not intended to be initialized"]; return nil; }

@end
