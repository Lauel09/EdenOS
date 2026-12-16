/* Copyright (c) 2007 Christopher J. W. Lloyd

Permission is hereby granted, free of charge, to any person obtaining a copy of this software and associated documentation files (the "Software"), to deal in the Software without restriction, including without limitation the rights to use, copy, modify, merge, publish, distribute, sublicense, and/or sell copies of the Software, and to permit persons to whom the Software is furnished to do so, subject to the following conditions:

The above copyright notice and this permission notice shall be included in all copies or substantial portions of the Software.

THE SOFTWARE IS PROVIDED "AS IS", WITHOUT WARRANTY OF ANY KIND, EXPRESS OR IMPLIED, INCLUDING BUT NOT LIMITED TO THE WARRANTIES OF MERCHANTABILITY, FITNESS FOR A PARTICULAR PURPOSE AND NONINFRINGEMENT. IN NO EVENT SHALL THE AUTHORS OR COPYRIGHT HOLDERS BE LIABLE FOR ANY CLAIM, DAMAGES OR OTHER LIABILITY, WHETHER IN AN ACTION OF CONTRACT, TORT OR OTHERWISE, ARISING FROM, OUT OF OR IN CONNECTION WITH THE SOFTWARE OR THE USE OR OTHER DEALINGS IN THE SOFTWARE. */

#import <Foundation/NSDecimalNumber.h>
#import <Foundation/NSLocale.h>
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

/* Mantissa capacity and exponent bounds follow the host: the 8x16-bit
   NSDecimal mantissa holds a 128-bit binary integer (maximumDecimalNumber
   prints 2^128-1 scaled by 10^127), parsed exponents are -128..127
   (host probe: 1e127 and 1e-128 valid, 1e128 and 1e-200 are NaN), and
   arithmetic that renormalises past exponent 127 raises overflow. */
static const unsigned __int128 DEC_MAX_MANTISSA = (unsigned __int128)-1;
#define DEC_EXP_MIN (-128)
#define DEC_EXP_MAX 127

static void decOverflow(void) {
    [NSException raise:NSDecimalNumberOverflowException format:@"NSDecimalNumber overflow exception"];
}

@interface NSDecimalNumber (EdenPrivate)
- (NSDecimalNumber *)edenFreshNaN;
- (NSDecimalNumber *)edenBehaviorResult:(id<NSDecimalNumberBehaviors>)behavior operation:(SEL)operation error:(NSCalculationError)error other:(NSDecimalNumber *)other;
- (NSDecimalNumber *)edenApplyBehavior:(id<NSDecimalNumberBehaviors>)behavior toResult:(NSDecimalNumber *)result;
@end

@implementation NSDecimalNumberHandler

+ (NSDecimalNumberHandler *)defaultDecimalNumberHandler {
    static NSDecimalNumberHandler *handler = nil;
    if (handler == nil)
        handler = [[NSDecimalNumberHandler alloc] initWithRoundingMode:NSRoundPlain
                                                                 scale:NSDecimalNoScale
                                                       raiseOnExactness:NO
                                                        raiseOnOverflow:YES
                                                      raiseOnUnderflow:YES
                                                     raiseOnDivideByZero:YES];
    return handler;
}

+ (NSDecimalNumberHandler *)decimalNumberHandlerWithRoundingMode:(NSRoundingMode)roundingMode scale:(short)scale raiseOnExactness:(BOOL)exact raiseOnOverflow:(BOOL)overflow raiseOnUnderflow:(BOOL)underflow raiseOnDivideByZero:(BOOL)divideByZero {
    return [[[NSDecimalNumberHandler alloc] initWithRoundingMode:roundingMode scale:scale
                                                   raiseOnExactness:exact raiseOnOverflow:overflow
                                                  raiseOnUnderflow:underflow raiseOnDivideByZero:divideByZero] autorelease];
}

- initWithRoundingMode:(NSRoundingMode)roundingMode scale:(short)scale raiseOnExactness:(BOOL)exact raiseOnOverflow:(BOOL)overflow raiseOnUnderflow:(BOOL)underflow raiseOnDivideByZero:(BOOL)divideByZero {
    [super init];
    _roundingMode = roundingMode;
    _scale = scale;
    _raiseOnExactness = exact;
    _raiseOnOverflow = overflow;
    _raiseOnUnderflow = underflow;
    _raiseOnDivideByZero = divideByZero;
    return self;
}

- (NSRoundingMode)roundingMode { return _roundingMode; }
- (short)scale { return _scale; }
- (BOOL)raiseOnExactness { return _raiseOnExactness; }
- (BOOL)raiseOnOverflow { return _raiseOnOverflow; }
- (BOOL)raiseOnUnderflow { return _raiseOnUnderflow; }
- (BOOL)raiseOnDivideByZero { return _raiseOnDivideByZero; }

- (NSDecimalNumber *)exceptionDuringOperation:(SEL)operation error:(NSCalculationError)error leftOperand:(NSDecimalNumber *)leftOperand rightOperand:(NSDecimalNumber *)rightOperand {
    (void)operation; (void)leftOperand; (void)rightOperand;
    switch (error) {
        case NSCalculationDivideByZero:
            if (_raiseOnDivideByZero)
                [NSException raise:NSDecimalNumberDivideByZeroException format:@"NSDecimalNumber divide by zero exception"];
            break;
        case NSCalculationOverflow:
            if (_raiseOnOverflow) decOverflow();
            break;
        case NSCalculationUnderflow:
            if (_raiseOnUnderflow)
                [NSException raise:NSDecimalNumberUnderflowException format:@"NSDecimalNumber underflow exception"];
            break;
        case NSCalculationLossOfPrecision:
            if (_raiseOnExactness)
                [NSException raise:NSDecimalNumberExactnessException format:@"NSDecimalNumber exactness exception"];
            break;
        default:
            break;
    }
    return [NSDecimalNumber notANumber];
}

@end

static id<NSDecimalNumberBehaviors> edenDefaultBehavior = nil;
static NSDecimalNumberHandler *edenNilBehavior(void) {
    static NSDecimalNumberHandler *handler = nil;
    if (handler == nil)
        handler = [[NSDecimalNumberHandler alloc] initWithRoundingMode:NSRoundPlain scale:0
                                                       raiseOnExactness:NO raiseOnOverflow:YES
                                                      raiseOnUnderflow:YES raiseOnDivideByZero:YES];
    return handler;
}

static NSDecimalNumber *decApplyScale(unsigned __int128 mantissa, int exponent, BOOL negative, NSRoundingMode mode, short scale) {
    if (scale == NSDecimalNoScale)
        return [NSDecimalNumber makeWithMantissa128:mantissa exponent:exponent isNegative:negative];
    int targetE = -(int)scale;
    if (exponent < targetE) {
        int drop = targetE - exponent;
        unsigned __int128 q, r, divisor;
        if (drop > 38) {
            q = 0; r = mantissa; divisor = 0;
            BOOL roundAway = (mode == NSRoundUp && !negative) || (mode == NSRoundDown && negative);
            if (mantissa != 0 && roundAway) q = 1;
            return [NSDecimalNumber makeWithMantissa128:q exponent:targetE isNegative:negative && q != 0];
        }
        divisor = 1;
        int i;
        for (i = 0; i < drop; i++) divisor *= 10;
        q = mantissa / divisor;
        r = mantissa % divisor;
        switch (mode) {
            case NSRoundDown:
                if (negative && r != 0) q++;
                break;
            case NSRoundUp:
                if (!negative && r != 0) q++;
                break;
            case NSRoundBankers: {
                unsigned __int128 twice = r * 2;
                if (twice > divisor || (twice == divisor && (q % 2) == 1)) q++;
                break;
            }
            case NSRoundPlain:
            default:
                if (r * 2 >= divisor) q++;
                break;
        }
        return [NSDecimalNumber makeWithMantissa128:q exponent:targetE isNegative:negative && q != 0];
    }
    {
        int pad = exponent - targetE;
        unsigned __int128 m = mantissa;
        int i;
        for (i = 0; i < pad; i++) {
            if (m > DEC_MAX_MANTISSA / 10) decOverflow();
            m *= 10;
        }
        return [NSDecimalNumber makeWithMantissa128:m exponent:targetE isNegative:negative && m != 0];
    }
}

@implementation NSDecimalNumber

-initWithMantissa128:(unsigned __int128)mantissa exponent:(int)exponent isNegative:(BOOL)flag {
    _mantissa = mantissa;
    _exponent = (int16_t)exponent;
    _negative = flag;
    _nan = NO;
    return self;
}

+ (NSDecimalNumber *)makeWithMantissa128:(unsigned __int128)mantissa exponent:(int)exponent isNegative:(BOOL)negative {
    return [[NSAllocateObject(self, 0, NULL) initWithMantissa128:mantissa exponent:exponent isNegative:negative] autorelease];
}

-initWithDecimal:(NSDecimal)decimal {
    unsigned __int128 mantissa = 0;
    int i;
    for (i = (int)decimal._length - 1; i >= 0; i--)
        mantissa = (mantissa << 16) | decimal._mantissa[i];
    return [self initWithMantissa128:mantissa exponent:decimal._exponent isNegative:decimal._isNegative ? YES : NO];
}

-initWithMantissa:(uint64_t)mantissa exponent:(int16_t)exponent isNegative:(BOOL)flag {
    return [self initWithMantissa128:(unsigned __int128)mantissa exponent:exponent isNegative:flag];
}

-initWithString:(NSString *)string {
    return [self initWithString:string locale:nil];
}

-initWithString:(NSString *)string locale:(NSDictionary *)locale {
    const char *s = [string UTF8String];
    if (!s) { [self release]; return nil; }
    BOOL negative = NO;
    if (*s == '-' || *s == '+') { negative = (*s == '-'); s++; }
    unsigned __int128 mantissa = 0;
    int exponent = 0;
    BOOL fractional = NO;
    NSUInteger digits = 0;
    BOOL inExp = NO, expNegative = NO, expOverflow = NO;
    long expValue = 0;
    NSUInteger expDigits = 0;
    /* Host locale parsing stops at the first character that is not a digit,
       the locale decimal separator, or an exponent marker (grouping
       separators are not skipped). */
    char decSep = '.';
    id decSepObj = locale ? [locale objectForKey:NSLocaleDecimalSeparator] : nil;
    if ([decSepObj isKindOfClass:[NSString class]] && [decSepObj length] > 0) {
        unichar d0 = [decSepObj characterAtIndex:0];
        if (d0 < 128) decSep = (char)d0;
    }
    for (; *s; s++) {
        if (inExp) {
            if ((*s == '-' || *s == '+') && expDigits == 0) { expNegative = (*s == '-'); continue; }
            if (*s >= '0' && *s <= '9') {
                expDigits++;
                if (expValue > 100000) expOverflow = YES;
                else expValue = expValue * 10 + (*s - '0');
                continue;
            }
            break;
        }
        if (*s == 'e' || *s == 'E') { inExp = YES; continue; }
        if (*s == decSep) { if (fractional) break; fractional = YES; continue; }
        if (*s < '0' || *s > '9') break;
        digits++;
        if (mantissa > (DEC_MAX_MANTISSA - 9) / 10) {
            /* truncate beyond the 128-bit mantissa (host keeps 2^128-1) */
            if (!fractional) exponent++;
            continue;
        }
        mantissa = mantissa * 10 + (unsigned __int128)(*s - '0');
        if (fractional) exponent--;
    }
    if (digits == 0) { /* host: invalid string is the NaN singleton */
        NSDecimalNumber *nan = [NSDecimalNumber notANumber];
        [self release];
        return [nan retain]; /* balance the caller's autorelease of the factory result */
    }
    if (inExp) exponent += expNegative ? -(int)expValue : (int)expValue;
    if (expOverflow || exponent > DEC_EXP_MAX || exponent < DEC_EXP_MIN) {
        NSDecimalNumber *nan = [NSDecimalNumber notANumber];
        [self release];
        return [nan retain];
    }
    _mantissa = mantissa;
    _exponent = (int16_t)exponent;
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
+(NSDecimalNumber *)one   {
    NSDecimalNumber *r = [[NSAllocateObject(self, 0, NULL) initWithMantissa:1 exponent:0 isNegative:NO] autorelease];
    r->_uncompacted = YES;
    return r;
}

+(NSDecimalNumber *)minimumDecimalNumber {
    NSDecimalNumber *r = [[NSAllocateObject(self, 0, NULL) initWithMantissa128:DEC_MAX_MANTISSA exponent:DEC_EXP_MAX isNegative:YES] autorelease];
    return r;
}
+(NSDecimalNumber *)maximumDecimalNumber {
    NSDecimalNumber *r = [[NSAllocateObject(self, 0, NULL) initWithMantissa128:DEC_MAX_MANTISSA exponent:DEC_EXP_MAX isNegative:NO] autorelease];
    return r;
}
+(NSDecimalNumber *)notANumber {
    static NSDecimalNumber *nan = nil;
    if (nan == nil) {
        nan = [[NSDecimalNumber alloc] initWithMantissa:0 exponent:0 isNegative:NO];
        nan->_nan = YES;
    }
    return nan;
}

- (NSDecimalNumber *)edenFreshNaN {
    NSDecimalNumber *n = [NSDecimalNumber makeWithMantissa128:0 exponent:0 isNegative:NO];
    n->_nan = YES;
    return n;
}

+(id <NSDecimalNumberBehaviors>)defaultBehavior {
    if (edenDefaultBehavior == nil)
        edenDefaultBehavior = [[NSDecimalNumberHandler defaultDecimalNumberHandler] retain];
    return edenDefaultBehavior;
}
+(void)setDefaultBehavior:(id <NSDecimalNumberBehaviors>)behavior {
    if (edenDefaultBehavior != behavior) {
        [edenDefaultBehavior release];
        edenDefaultBehavior = [behavior retain];
    }
}

static void decDigits(unsigned __int128 m, char *buf, size_t bufsize) {
    char rev[48];
    size_t n = 0;
    if (m == 0) { snprintf(buf, bufsize, "0"); return; }
    while (m != 0 && n < sizeof(rev)) { rev[n++] = (char)('0' + (int)(m % 10)); m /= 10; }
    size_t i;
    for (i = 0; i < n && i + 1 < bufsize; i++) buf[i] = rev[n - 1 - i];
    buf[i] = 0;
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
    if (_mantissa == 0 && o->_mantissa == 0) return NSOrderedSame;
    BOOL aNeg = _negative && _mantissa != 0, bNeg = o->_negative && o->_mantissa != 0;
    if (aNeg != bNeg) return aNeg ? NSOrderedAscending : NSOrderedDescending;
    char da[48], db[48];
    decDigits(_mantissa, da, sizeof(da));
    decDigits(o->_mantissa, db, sizeof(db));
    long magA = (long)strlen(da) + _exponent, magB = (long)strlen(db) + o->_exponent;
    NSComparisonResult r;
    if (magA != magB) {
        r = magA < magB ? NSOrderedAscending : NSOrderedDescending;
    } else {
        size_t la = strlen(da), lb = strlen(db), i, maxl = la > lb ? la : lb;
        r = NSOrderedSame;
        for (i = 0; i < maxl; i++) {
            char ca = i < la ? da[i] : '0', cb = i < lb ? db[i] : '0';
            if (ca != cb) { r = ca < cb ? NSOrderedAscending : NSOrderedDescending; break; }
        }
    }
    return aNeg ? (r == NSOrderedAscending ? NSOrderedDescending : r == NSOrderedDescending ? NSOrderedAscending : r) : r;
}

-(BOOL)isEqual:(id)other {
    return [other isKindOfClass:[NSNumber class]] && [self compare:other] == NSOrderedSame;
}

-(NSUInteger)hash {
    unsigned __int128 m = _mantissa;
    int e = _exponent;
    if (_nan) return 0;
    while(m != 0 && m % 10 == 0) { m /= 10; e++; }
    return (NSUInteger)((uint64_t)m * 31 + (uint64_t)(e + 1000)) ^ (_negative && _mantissa != 0 ? 0x5bd1e995 : 0);
}

-(unsigned long long)unsignedLongLongValue {
    if (_nan) return 0;
    unsigned __int128 m = _mantissa;
    int e = _exponent;
    while (e > 0) { if (m > DEC_MAX_MANTISSA / 10) { m = DEC_MAX_MANTISSA; break; } m *= 10; e--; }
    while (e < 0) { m /= 10; e++; }
    return (unsigned long long)m;
}

-(long long)longLongValue {
    unsigned long long u = [self unsignedLongLongValue];
    return _negative ? -(long long)u : (long long)u;
}

-(double)doubleValue {
    /* Host doubleValue (host probe decprobe, F152): accumulate the
       base-10000 mantissa limbs most-significant first, then scale by
       10^exponent one multiply/divide by 10 at a time.  This matches the
       host bit-for-bit on probed values where LSB-first accumulation and
       strtod differ by 1 ulp (0.333...x21 vs x38, 1/9, pi digits).
       Zero is +0 on the host even for "-0.00". */
    if (_nan) return NAN;
    if (_mantissa == 0) return 0.0;
    unsigned limbs[16];
    unsigned count = 0;
    unsigned __int128 m = _mantissa;
    while (m != 0) {
        limbs[count++] = (unsigned)(m % 10000);
        m /= 10000;
    }
    double v = 0;
    unsigned i;
    for (i = count; i-- > 0;)
        v = v * 10000.0 + (double)limbs[i];
    int e = _exponent;
    while (e > 0) { v *= 10.0; e--; }
    while (e < 0) { v /= 10.0; e++; }
    return _negative ? -v : v;
}

-(NSDecimal)decimalValue {
    NSDecimal result;
    memset(&result, 0, sizeof(result));
    if (_nan) { result._length = 0; result._isNegative = 1; result._isCompact = 0; return result; }
    result._exponent = _exponent;
    result._isNegative = (_negative && _mantissa != 0) ? 1 : 0;
    unsigned __int128 m = _mantissa;
    unsigned length = 0;
    int i;
    for (i = 0; i < 8; i++) {
        result._mantissa[i] = (unsigned short)(m & 0xffff);
        if (result._mantissa[i] != 0) length = (unsigned)(i + 1);
        m >>= 16;
    }
    result._length = length;
    result._isCompact = (length == 0 || _uncompacted) ? 0 : 1;
    return result;
}

-(const char *)objCType {
    return @encode(double);
}

-(NSDecimalNumber *)decimalNumberByRoundingAccordingToBehavior:(id <NSDecimalNumberBehaviors>)behavior {
    if (_nan) decOverflow();
    id<NSDecimalNumberBehaviors> eff = behavior ? behavior : (id<NSDecimalNumberBehaviors>)edenNilBehavior();
    return decApplyScale(_mantissa, _exponent, _negative, [eff roundingMode], [eff scale]);
}

- (NSDecimalNumber *)edenBehaviorResult:(id<NSDecimalNumberBehaviors>)behavior operation:(SEL)operation error:(NSCalculationError)error other:(NSDecimalNumber *)other {
    NSDecimalNumber *r = [behavior exceptionDuringOperation:operation error:error leftOperand:self rightOperand:other];
    if (r == [NSDecimalNumber notANumber]) return [self edenFreshNaN];
    return r;
}

- (NSDecimalNumber *)edenApplyBehavior:(id<NSDecimalNumberBehaviors>)behavior toResult:(NSDecimalNumber *)result {
    if (result->_nan) return result;
    return decApplyScale(result->_mantissa, result->_exponent, result->_negative, [behavior roundingMode], [behavior scale]);
}

static unsigned __int128 decAlign(unsigned __int128 m, int shift) {
    int i;
    for (i = 0; i < shift; i++) {
        if (m > DEC_MAX_MANTISSA / 10) decOverflow();
        m *= 10;
    }
    return m;
}

-(NSDecimalNumber *)decAddOther:(NSDecimalNumber *)other flipOther:(BOOL)flip {
    if (_nan || other->_nan) decOverflow();
    int e = _exponent < other->_exponent ? _exponent : other->_exponent;
    unsigned __int128 a = decAlign(_mantissa, _exponent - e);
    unsigned __int128 b = decAlign(other->_mantissa, other->_exponent - e);
    BOOL aNeg = _negative, bNeg = other->_negative != flip;
    unsigned __int128 mag;
    BOOL neg;
    if (aNeg == bNeg) {
        if (a > DEC_MAX_MANTISSA - b) decOverflow();
        mag = a + b; neg = aNeg;
    } else if (a >= b) { mag = a - b; neg = aNeg; }
    else { mag = b - a; neg = bNeg; }
    while (mag % 10 == 0 && e < 0 && mag != 0) { mag /= 10; e++; }
    if (e > DEC_EXP_MAX || e < DEC_EXP_MIN) decOverflow();
    return [NSDecimalNumber makeWithMantissa128:mag exponent:e isNegative:neg && mag != 0];
}

-(NSDecimalNumber *)decimalNumberByAdding:(NSDecimalNumber *)other {
    return [self decimalNumberByAdding:other withBehavior:[NSDecimalNumber defaultBehavior]];
}

-(NSDecimalNumber *)decimalNumberByAdding:(NSDecimalNumber *)other withBehavior:(id <NSDecimalNumberBehaviors>)behavior {
    id<NSDecimalNumberBehaviors> eff = behavior ? behavior : (id<NSDecimalNumberBehaviors>)edenNilBehavior();
    NSDecimalNumber *raw = nil;
    @try { raw = [self decAddOther:other flipOther:NO]; }
    @catch (NSException *e) {
        if ([[e name] isEqualToString:NSDecimalNumberOverflowException])
            return [self edenBehaviorResult:eff operation:_cmd error:NSCalculationOverflow other:other];
        @throw;
    }
    return [self edenApplyBehavior:eff toResult:raw];
}

-(NSDecimalNumber *)decimalNumberBySubtracting:(NSDecimalNumber *)other {
    return [self decimalNumberBySubtracting:other withBehavior:[NSDecimalNumber defaultBehavior]];
}
-(NSDecimalNumber *)decimalNumberBySubtracting:(NSDecimalNumber *)other withBehavior:(id <NSDecimalNumberBehaviors>)behavior {
    id<NSDecimalNumberBehaviors> eff = behavior ? behavior : (id<NSDecimalNumberBehaviors>)edenNilBehavior();
    NSDecimalNumber *raw = nil;
    @try { raw = [self decAddOther:other flipOther:YES]; }
    @catch (NSException *e) {
        if ([[e name] isEqualToString:NSDecimalNumberOverflowException])
            return [self edenBehaviorResult:eff operation:_cmd error:NSCalculationOverflow other:other];
        @throw;
    }
    return [self edenApplyBehavior:eff toResult:raw];
}
-(NSDecimalNumber *)decimalNumberByMultiplyingBy:(NSDecimalNumber *)other {
    return [self decimalNumberByMultiplyingBy:other withBehavior:[NSDecimalNumber defaultBehavior]];
}
-(NSDecimalNumber *)decimalNumberByMultiplyingBy:(NSDecimalNumber *)other withBehavior:(id <NSDecimalNumberBehaviors>)behavior {
    id<NSDecimalNumberBehaviors> eff = behavior ? behavior : (id<NSDecimalNumberBehaviors>)edenNilBehavior();
    NSDecimalNumber *raw = nil;
    @try {
        if (_nan || other->_nan) decOverflow();
        if (_mantissa != 0 && other->_mantissa > DEC_MAX_MANTISSA / _mantissa) decOverflow();
        unsigned __int128 product = _mantissa * other->_mantissa;
        int exponent = (int)_exponent + (int)other->_exponent;
        BOOL negative = (_negative != other->_negative);
        while (product != 0 && product % 10 == 0) { product /= 10; exponent++; }
        if (exponent > DEC_EXP_MAX || exponent < DEC_EXP_MIN) decOverflow();
        raw = [NSDecimalNumber makeWithMantissa128:product exponent:exponent isNegative:negative && product != 0];
    } @catch (NSException *e) {
        if ([[e name] isEqualToString:NSDecimalNumberOverflowException])
            return [self edenBehaviorResult:eff operation:_cmd error:NSCalculationOverflow other:other];
        @throw;
    }
    return [self edenApplyBehavior:eff toResult:raw];
}
-(NSDecimalNumber *)decimalNumberByDividingBy:(NSDecimalNumber *)other {
    return [self decimalNumberByDividingBy:other withBehavior:[NSDecimalNumber defaultBehavior]];
}
-(NSDecimalNumber *)decimalNumberByDividingBy:(NSDecimalNumber *)other withBehavior:(id <NSDecimalNumberBehaviors>)behavior {
    id<NSDecimalNumberBehaviors> eff = behavior ? behavior : (id<NSDecimalNumberBehaviors>)edenNilBehavior();
    if (_nan || other->_nan) decOverflow();
    if (other->_mantissa == 0)
        return [self edenBehaviorResult:eff operation:_cmd error:NSCalculationDivideByZero other:other];
    int e = _exponent - other->_exponent;
    BOOL neg = (_negative != other->_negative);
    if (_mantissa == 0) {
        NSDecimalNumber *rawZero = [NSDecimalNumber makeWithMantissa128:0 exponent:e isNegative:NO];
        return [self edenApplyBehavior:eff toResult:rawZero];
    }
    /* Long division to a 128-bit mantissa, rounded by the next digit
       (host keeps the full 2^128-1 mantissa; 1/9 prints %.17g ...109). */
    NSDecimalNumber *raw = nil;
    @try {
        unsigned __int128 n = _mantissa, d = other->_mantissa;
        int E = e;
        unsigned __int128 q = 0;
        int digits = 0, nextDigit = 0;
        BOOL exact = NO;
        while (n < d) { n *= 10; E--; }
        for (;;) {
            /* Host division precision: 38 significant digits. */
            if (digits == 38) { nextDigit = (int)(n / d); break; }
            unsigned digit = (unsigned)(n / d);
            unsigned __int128 r = n % d;
            if (q > (DEC_MAX_MANTISSA - digit) / 10) { nextDigit = (int)digit; break; }
            q = q * 10 + digit;
            digits++;
            if (r == 0) { exact = YES; break; }
            n = r * 10;
        }
        E = E - digits + 1;
        if (!exact && nextDigit >= 5) q++;
        if (q > DEC_MAX_MANTISSA) decOverflow();
        if (E > DEC_EXP_MAX || E < DEC_EXP_MIN) decOverflow();
        raw = [NSDecimalNumber makeWithMantissa128:q exponent:E isNegative:neg && q != 0];
    } @catch (NSException *e) {
        if ([[e name] isEqualToString:NSDecimalNumberOverflowException])
            return [self edenBehaviorResult:eff operation:_cmd error:NSCalculationOverflow other:other];
        @throw;
    }
    return [self edenApplyBehavior:eff toResult:raw];
}
-(NSDecimalNumber *)decimalNumberByMultiplyingByPowerOf10:(int16_t)power {
    if (_nan) decOverflow();
    int exponent = (int)_exponent + (int)power;
    if (exponent > DEC_EXP_MAX || exponent < DEC_EXP_MIN) decOverflow();
    return [NSDecimalNumber makeWithMantissa128:_mantissa exponent:exponent isNegative:_negative];
}
-(NSDecimalNumber *)decimalNumberByMultiplyingByPowerOf10:(int16_t)power withBehavior:(id <NSDecimalNumberBehaviors>)behavior {
    id<NSDecimalNumberBehaviors> eff = behavior ? behavior : (id<NSDecimalNumberBehaviors>)edenNilBehavior();
    NSDecimalNumber *raw = nil;
    @try { raw = [self decimalNumberByMultiplyingByPowerOf10:power]; }
    @catch (NSException *e) {
        if ([[e name] isEqualToString:NSDecimalNumberOverflowException])
            return [self edenBehaviorResult:eff operation:_cmd error:NSCalculationOverflow other:nil];
        @throw;
    }
    return [self edenApplyBehavior:eff toResult:raw];
}
-(NSDecimalNumber *)decimalNumberByRaisingToPower:(NSUInteger)power {
    return [self decimalNumberByRaisingToPower:power withBehavior:[NSDecimalNumber defaultBehavior]];
}
-(NSDecimalNumber *)decimalNumberByRaisingToPower:(NSUInteger)power withBehavior:(id <NSDecimalNumberBehaviors>)behavior {
    id<NSDecimalNumberBehaviors> eff = behavior ? behavior : (id<NSDecimalNumberBehaviors>)edenNilBehavior();
    if (_nan) decOverflow();
    int32_t p = (int32_t)power;
    if (p == 0) {
        NSDecimalNumber *one = [NSDecimalNumber one];
        return [self edenApplyBehavior:eff toResult:one];
    }
    BOOL invert = p < 0;
    uint32_t count = invert ? (uint32_t)(-(int64_t)p) : (uint32_t)p;
    NSDecimalNumber *result = [NSDecimalNumber one];
    uint32_t i;
    @try {
        for (i = 0; i < count; i++)
            result = [result decimalNumberByMultiplyingBy:self];
        if (invert)
            result = [[NSDecimalNumber one] decimalNumberByDividingBy:result];
    } @catch (NSException *e) {
        if ([[e name] isEqualToString:NSDecimalNumberOverflowException])
            return [self edenBehaviorResult:eff operation:_cmd error:NSCalculationOverflow other:nil];
        @throw;
    }
    return [self edenApplyBehavior:eff toResult:result];
}

-(NSString *)descriptionWithLocale:(NSDictionary *)locale {
    char digits[48], result[512];
    if (_nan) return @"NaN";
    decDigits(_mantissa, digits, sizeof(digits));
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
    id decSepObj = locale ? [locale objectForKey:NSLocaleDecimalSeparator] : nil;
    if (decSepObj == nil && locale != nil)
        decSepObj = [locale objectForKey:@"NSDecimalSeparator"];
    if ([decSepObj isKindOfClass:[NSString class]] && [decSepObj length] > 0) {
        unichar d0 = [decSepObj characterAtIndex:0];
        if (d0 < 128 && d0 != '.') {
            size_t i;
            for (i = 0; i < k; i++)
                if (result[i] == '.') result[i] = (char)d0;
        }
    }
    return [NSString stringWithUTF8String:result];
}

@end
