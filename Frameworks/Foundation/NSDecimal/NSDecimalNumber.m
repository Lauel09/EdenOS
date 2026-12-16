/* Copyright (c) 2007 Christopher J. W. Lloyd
 *
 * Permission is hereby granted, free of charge, to any person obtaining a copy of this software and associated documentation files (the "Software"), to deal in the Software without restriction, including without limitation the rights to use, copy, modify, merge, publish, distribute, sublicense, and/or sell copies of the Software, and to permit persons to whom the Software is furnished to do so, subject to the following conditions:
 *
 * The above copyright notice and this permission notice shall be included in all copies or substantial portions of the Software.
 *
 * THE SOFTWARE IS PROVIDED "AS IS", WITHOUT WARRANTY OF ANY KIND, EXPRESS OR IMPLIED, INCLUDING BUT NOT LIMITED TO THE WARRANTIES OF MERCHANTABILITY, FITNESS FOR A PARTICULAR PURPOSE AND NONINFRINGEMENT. IN NO EVENT SHALL THE AUTHORS OR COPYRIGHT HOLDERS BE LIABLE FOR ANY CLAIM, DAMAGES OR OTHER LIABILITY, WHETHER IN AN ACTION OF CONTRACT, TORT OR OTHERWISE, ARISING FROM, OUT OF OR IN CONNECTION WITH THE SOFTWARE OR THE USE OR OTHER DEALINGS IN THE SOFTWARE. */

#import <Foundation/NSDecimalNumber.h>
#import <Foundation/NSString.h>
#import <Foundation/NSRaise.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <math.h>

NSString * const NSDecimalNumberDivideByZeroException=@"NSDecimalNumberDivideByZeroException";
NSString * const NSDecimalNumberUnderflowException=@"NSDecimalNumberUnderflowException";
NSString * const NSDecimalNumberOverflowException=@"NSDecimalNumberOverflowException";
NSString * const NSDecimalNumberExactnessException=@"NSDecimalNumberExactnessException";

/* Apple's NSDecimalNumber is an exact base-10 number.  The original ravyn
 * implementation was entirely NSUnimplementedMethod(), so even
 * decimalNumberWithString:@"1.1" returned nil.  Implement the common decimal
 * path with an unsigned mantissa, an int exponent and a sign.  Host probe:
 * X5-fprobe S3_dec_add (1.1 + 2.2 must be "3.3", not "3.3000000000000003").
 */
@implementation NSDecimalNumber

-initWithDecimal:(NSDecimal)decimal {
    uint64_t mantissa = 0;
    int i;
    for (i = (int)decimal._length - 1; i >= 0; i--)
        mantissa = (mantissa << 16) | decimal._mantissa[i];
    return [self initWithMantissa:mantissa exponent:decimal._exponent isNegative:decimal._isNegative ? YES : NO];
}

-initWithMantissa:(uint64_t)mantissa exponent:(int16_t)exponent isNegative:(BOOL)flag {
    _mantissa = mantissa;
    _exponent = exponent;
    _negative = flag;
    _nan = NO;
    return self;
}

-initWithString:(NSString *)string {
    return [self initWithString:string locale:nil];
}

-initWithString:(NSString *)string locale:(NSDictionary *)locale {
    const char *s = [string UTF8String];
    if (!s) { [self release]; return nil; }
    BOOL negative = NO;
    if (*s == '-' || *s == '+') { negative = (*s == '-'); s++; }
    uint64_t mantissa = 0;
    int16_t exponent = 0;
    BOOL fractional = NO;
    NSUInteger digits = 0;
    for (; *s; s++) {
        if (*s == '.') { fractional = YES; continue; }
        if (*s < '0' || *s > '9') continue;
        digits++;
        if (mantissa > (UINT64_MAX - 9) / 10) {
            /* truncate beyond uint64 mantissa (host keeps 38 digits) */
            if (!fractional) exponent++;
            continue;
        }
        mantissa = mantissa * 10 + (uint64_t)(*s - '0');
        if (fractional) exponent--;
    }
    if (digits == 0) { /* host: invalid string is the NaN singleton */
        NSDecimalNumber *nan = [NSDecimalNumber notANumber];
        [self release];
        return [nan retain]; /* balance the caller's autorelease of the factory result */
    }
    _mantissa = mantissa;
    _exponent = exponent;
    _negative = negative;
    _nan = NO;
    return self;
}

+(NSDecimalNumber *)decimalNumberWithDecimal:(NSDecimal)decimal {
    return [[NSAllocateObject(self, 0, NULL) initWithDecimal:decimal] autorelease];
}

+(NSDecimalNumber *)decimalNumberWithMantissa:(uint64_t)mantissa exponent:(int16_t)exponent isNegative:(BOOL)negative {
    return [[NSAllocateObject(self, 0, NULL) initWithMantissa:mantissa exponent:exponent isNegative:negative] autorelease];
}

+(NSDecimalNumber *)decimalNumberWithString:(NSString *)string {
    return [[NSAllocateObject(self, 0, NULL) initWithString:string] autorelease];
}

+(NSDecimalNumber *)decimalNumberWithString:(NSString *)string locale:(NSDictionary *)locale {
    return [[NSAllocateObject(self, 0, NULL) initWithString:string locale:locale] autorelease];
}

+(NSDecimalNumber *)zero  { return [[NSAllocateObject(self, 0, NULL) initWithMantissa:0 exponent:0 isNegative:NO] autorelease]; }
+(NSDecimalNumber *)one   { return [[NSAllocateObject(self, 0, NULL) initWithMantissa:1 exponent:0 isNegative:NO] autorelease]; }

+(NSDecimalNumber *)minimumDecimalNumber {
    NSUnimplementedMethod();
    return nil;
}
+(NSDecimalNumber *)maximumDecimalNumber {
    NSUnimplementedMethod();
    return nil;
}
+(NSDecimalNumber *)notANumber {
    static NSDecimalNumber *nan = nil;
    if (nan == nil) {
        nan = [[NSDecimalNumber alloc] initWithMantissa:0 exponent:0 isNegative:NO];
        nan->_nan = YES;
    }
    return nan;
}

+(id <NSDecimalNumberBehaviors>)defaultBehavior {
    NSUnimplementedMethod();
    return nil;
}
+(void)setDefaultBehavior:(id <NSDecimalNumberBehaviors>)behavior {
    NSUnimplementedMethod();
}

-(NSComparisonResult)compare:(NSNumber *)other {
    if(![other isKindOfClass:[NSDecimalNumber class]])
        return [self doubleValue] < [other doubleValue] ? NSOrderedAscending :
               [self doubleValue] > [other doubleValue] ? NSOrderedDescending : NSOrderedSame;
    NSDecimalNumber *o = (NSDecimalNumber *)other;
    if (_nan || o->_nan) {
        if (_nan && o->_nan) return NSOrderedSame;
        return _nan ? NSOrderedAscending : NSOrderedDescending;
    }
    int16_t e = _exponent < o->_exponent ? _exponent : o->_exponent;
    __int128 a = (__int128)_mantissa, b = (__int128)o->_mantissa;
    int i;
    for(i = 0; i < _exponent - e; i++) a *= 10;
    for(i = 0; i < o->_exponent - e; i++) b *= 10;
    if(_negative) a = -a;
    if(o->_negative) b = -b;
    return a < b ? NSOrderedAscending : a > b ? NSOrderedDescending : NSOrderedSame;
}

-(BOOL)isEqual:(id)other {
    return [other isKindOfClass:[NSNumber class]] && [self compare:other] == NSOrderedSame;
}

-(NSUInteger)hash {
    uint64_t m = _mantissa;
    int16_t e = _exponent;
    if (_nan) return 0;
    while(m != 0 && m % 10 == 0) { m /= 10; e++; }
    return (NSUInteger)(m * 31 + (uint64_t)(e + 1000)) ^ (_negative ? 0x5bd1e995 : 0);
}

-(double)doubleValue {
    /* Host doubleValue accumulates digits least-significant first with
       pow(10, exponent+i) terms (host probe: 1/3 -> %.17g 0.33333333333333337,
       not the correctly-rounded strtod result ...331). */
    if (_nan) return NAN;
    double v = 0;
    uint64_t m = _mantissa;
    int i = 0;
    while (m != 0) {
        v += (double)(m % 10) * pow(10.0, (double)((int)_exponent + i));
        m /= 10;
        i++;
    }
    return _negative ? -v : v;
}

-(const char *)objCType {
    return @encode(double);
}

-(NSDecimalNumber *)decimalNumberByRoundingAccordingToBehavior:(id <NSDecimalNumberBehaviors>)behavior {
    NSUnimplementedMethod();
    return nil;
}

-(NSDecimalNumber *)decimalNumberByAdding:(NSDecimalNumber *)other {
    return [self decimalNumberByAdding:other withBehavior:nil];
}

-(NSDecimalNumber *)decimalNumberByAdding:(NSDecimalNumber *)other withBehavior:(id <NSDecimalNumberBehaviors>)behavior {
    if (_nan || other->_nan)
        [NSException raise:NSDecimalNumberOverflowException format:@"NSDecimalNumber overflow exception"];
    int16_t e = _exponent < other->_exponent ? _exponent : other->_exponent;
    int64_t a = (int64_t)_mantissa;
    int64_t b = (int64_t)other->_mantissa;
    int i;
    for (i = 0; i < _exponent - e; i++) a *= 10;
    for (i = 0; i < other->_exponent - e; i++) b *= 10;
    if (_negative) a = -a;
    if (other->_negative) b = -b;
    int64_t sum = a + b;
    BOOL neg = (sum < 0);
    uint64_t mag = neg ? (uint64_t)(-sum) : (uint64_t)sum;
    // Normalise trailing zeros so 1.1 + 2.2 prints "3.3", not "3.30".
    while (mag % 10 == 0 && e < 0 && mag != 0) { mag /= 10; e++; }
    return [[NSAllocateObject([NSDecimalNumber class], 0, NULL) initWithMantissa:mag exponent:e isNegative:neg] autorelease];
}

-(NSDecimalNumber *)decimalNumberBySubtracting:(NSDecimalNumber *)other {
    NSUnimplementedMethod();
    return nil;
}
-(NSDecimalNumber *)decimalNumberBySubtracting:(NSDecimalNumber *)other withBehavior:(id <NSDecimalNumberBehaviors>)behavior {
    NSUnimplementedMethod();
    return nil;
}
-(NSDecimalNumber *)decimalNumberByMultiplyingBy:(NSDecimalNumber *)other {
    return [self decimalNumberByMultiplyingBy:other withBehavior:nil];
}
-(NSDecimalNumber *)decimalNumberByMultiplyingBy:(NSDecimalNumber *)other withBehavior:(id <NSDecimalNumberBehaviors>)behavior {
    if (_nan || other->_nan)
        [NSException raise:NSDecimalNumberOverflowException format:@"NSDecimalNumber overflow exception"];
    __int128 product = (__int128)_mantissa * (__int128)other->_mantissa;
    int exponent = (int)_exponent + (int)other->_exponent;
    BOOL negative = (_negative != other->_negative);
    while (product != 0 && product % 10 == 0) { product /= 10; exponent++; }
    if (product > UINT64_MAX)
        [NSException raise:NSDecimalNumberOverflowException format:@"NSDecimalNumber overflow exception"];
    if (exponent > INT16_MAX || exponent < INT16_MIN)
        [NSException raise:NSDecimalNumberOverflowException format:@"NSDecimalNumber overflow exception"];
    return [NSDecimalNumber decimalNumberWithMantissa:(uint64_t)product
                                             exponent:(int16_t)exponent
                                           isNegative:negative];
}
-(NSDecimalNumber *)decimalNumberByDividingBy:(NSDecimalNumber *)other {
    return [self decimalNumberByDividingBy:other withBehavior:nil];
}
-(NSDecimalNumber *)decimalNumberByDividingBy:(NSDecimalNumber *)other withBehavior:(id <NSDecimalNumberBehaviors>)behavior {
    if (_nan || other->_nan)
        [NSException raise:NSDecimalNumberOverflowException format:@"NSDecimalNumber overflow exception"];
    if(other->_mantissa == 0)
        [NSException raise:NSDecimalNumberDivideByZeroException format:@"NSDecimalNumber divide by zero exception"];
    uint64_t m1 = _mantissa, m2 = other->_mantissa;
    int16_t e = _exponent - other->_exponent;
    BOOL neg = (_negative != other->_negative);
    int k;
    for(k = 0; k <= 18; k++) {
        if(m1 % m2 == 0)
            return [NSDecimalNumber decimalNumberWithMantissa:m1 / m2 exponent:e - k isNegative:neg];
        if(m1 > UINT64_MAX / 10) break;
        m1 *= 10;
    }
    /* Non-terminating: long division to a uint64 mantissa, rounded by the
       next digit (host keeps 38 digits; our mantissa holds 19). */
    if (_mantissa == 0)
        return [NSDecimalNumber decimalNumberWithMantissa:0 exponent:e isNegative:neg];
    {
        unsigned __int128 n = _mantissa, d = other->_mantissa;
        int E = e;
        uint64_t q = 0;
        int digits = 0, nextDigit = 0;
        BOOL exact = NO;
        while (n < d) { n *= 10; E--; }
        for (;;) {
            unsigned digit = (unsigned)(n / d);
            unsigned __int128 r = n % d;
            if (q > (UINT64_MAX - digit) / 10) { nextDigit = (int)digit; break; }
            q = q * 10 + digit;
            digits++;
            if (r == 0) { exact = YES; break; }
            n = r * 10;
        }
        E = E - digits + 1;
        if (!exact && nextDigit >= 5) q++;
        if (E > INT16_MAX || E < INT16_MIN)
            [NSException raise:NSDecimalNumberOverflowException format:@"NSDecimalNumber overflow exception"];
        return [NSDecimalNumber decimalNumberWithMantissa:q exponent:(int16_t)E isNegative:neg];
    }
}
-(NSDecimalNumber *)decimalNumberByMultiplyingByPowerOf10:(int16_t)power {
    NSUnimplementedMethod();
    return nil;
}
-(NSDecimalNumber *)decimalNumberByMultiplyingByPowerOf10:(int16_t)power withBehavior:(id <NSDecimalNumberBehaviors>)behavior {
    NSUnimplementedMethod();
    return nil;
}
-(NSDecimalNumber *)decimalNumberByRaisingToPower:(NSUInteger)power {
    NSUnimplementedMethod();
    return nil;
}
-(NSDecimalNumber *)decimalNumberByRaisingToPower:(NSUInteger)power withBehavior:(id <NSDecimalNumberBehaviors>)behavior {
    NSUnimplementedMethod();
    return nil;
}

-(NSString *)descriptionWithLocale:(NSDictionary *)locale {
    char digits[32], result[256];
    if (_nan) return @"NaN";
    snprintf(digits, sizeof(digits), "%llu", (unsigned long long)_mantissa);
    size_t n = strlen(digits);
    size_t k = 0;
    if (_negative && _mantissa != 0) result[k++] = '-';
    if (_exponent >= 0) {
        if (k + n + (size_t)_exponent + 1 > sizeof(result)) return [NSString stringWithUTF8String:digits];
        memcpy(result + k, digits, n); k += n;
        int i; for (i = 0; i < _exponent; i++) result[k++] = '0';
    } else {
        size_t frac = (size_t)(-(int)_exponent);
        if (frac < n) {
            size_t point = n - frac;
            memcpy(result + k, digits, point); k += point;
            result[k++] = '.';
            memcpy(result + k, digits + point, n - point); k += n - point;
        } else {
            if (k + 2 + (frac - n) + n + 1 > sizeof(result)) return [NSString stringWithUTF8String:digits];
            result[k++] = '0'; result[k++] = '.';
            size_t z; for (z = 0; z < frac - n; z++) result[k++] = '0';
            memcpy(result + k, digits, n); k += n;
        }
    }
    /* The host trims fraction trailing zeros (1.00 -> 1, 10.50 -> 10.5,
       0e-5 -> 0); the integer part is never trimmed (100 stays 100). */
    if (memchr(result, '.', k) != NULL) {
        while (k > 0 && result[k - 1] == '0') k--;
        if (k > 0 && result[k - 1] == '.') k--;
    }
    result[k] = 0;
    return [NSString stringWithUTF8String:result];
}

@end
