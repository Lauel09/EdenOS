/*
 * Copyright (c) 2007 Christopher J. W. Lloyd
 * Copyright (c) 2026 EdenOS Contributors
 * SPDX-License-Identifier: MPL-2.0
 */

#import <Foundation/NSDecimal.h>
#import <Foundation/NSDecimalNumber.h>
#import <Foundation/NSLocale.h>
#import <Foundation/NSObject.h>
#import <Foundation/NSString.h>
#include <stdio.h>
#include <string.h>

static const int kDecExpMax = 127;

static BOOL decIsNaN(const NSDecimal *d) {
    return (d == NULL) || (d->_length == 0 && d->_isNegative != 0);
}

static unsigned __int128 decMantissa(const NSDecimal *d) {
    unsigned __int128 m = 0;
    unsigned int len = d->_length;
    if (len > 8) {
        len = 8;
    }
    for (int i = (int)len - 1; i >= 0; i--) {
        m = (m << 16) | (unsigned __int128)d->_mantissa[i];
    }
    return m;
}

static void decSetNaN(NSDecimal *out) {
    memset(out, 0, sizeof(*out));
    out->_length = 0;
    out->_isNegative = 1;
    out->_isCompact = 0;
    out->_exponent = 0;
}

static void decStore(NSDecimal *out, unsigned __int128 mantissa, int exponent, BOOL negative,
                     BOOL compact) {
    memset(out, 0, sizeof(*out));
    if (mantissa == 0) {
        return;
    }
    if (compact) {
        while (mantissa % 10 == 0 && exponent < kDecExpMax) {
            mantissa /= 10;
            exponent++;
        }
    }
    unsigned int length = 0;
    unsigned __int128 m = mantissa;
    for (unsigned int i = 0; i < 8; i++) {
        out->_mantissa[i] = (unsigned short)(m & 0xffffU);
        if (out->_mantissa[i] != 0) {
            length = i + 1;
        }
        m >>= 16;
    }
    out->_exponent = exponent;
    out->_length = length;
    out->_isNegative = negative ? 1 : 0;
    out->_isCompact = compact ? 1 : 0;
}

static size_t decFormatDigits(unsigned __int128 m, char *buf, size_t bufsize) {
    char rev[48];
    size_t n = 0;
    if (m == 0) {
        if (bufsize >= 2) {
            buf[0] = '0';
            buf[1] = '\0';
        }
        return 1;
    }
    while (m != 0 && n < sizeof(rev)) {
        rev[n++] = (char)('0' + (int)(m % 10));
        m /= 10;
    }
    size_t i = 0;
    for (; i < n && i + 1 < bufsize; i++) {
        buf[i] = rev[n - 1 - i];
    }
    if (bufsize > 0) {
        buf[i] = '\0';
    }
    return i;
}

void NSDecimalCopy(NSDecimal *destination, const NSDecimal *source) {
    if (destination == NULL || source == NULL) {
        return;
    }
    memcpy(destination, source, sizeof(NSDecimal));
}

void NSDecimalCompact(NSDecimal *number) {
    if (number == NULL || decIsNaN(number)) {
        return;
    }
    unsigned __int128 m = decMantissa(number);
    if (m == 0) {
        memset(number, 0, sizeof(*number));
        return;
    }
    decStore(number, m, number->_exponent, number->_isNegative != 0, YES);
}

NSComparisonResult NSDecimalCompare(const NSDecimal *leftOperand, const NSDecimal *rightOperand) {
    BOOL leftNaN = decIsNaN(leftOperand);
    BOOL rightNaN = decIsNaN(rightOperand);
    if (leftNaN || rightNaN) {
        if (leftNaN && rightNaN) {
            return NSOrderedSame;
        }
        return leftNaN ? NSOrderedAscending : NSOrderedDescending;
    }

    unsigned __int128 ma = decMantissa(leftOperand);
    unsigned __int128 mb = decMantissa(rightOperand);
    if (ma == 0 && mb == 0) {
        return NSOrderedSame;
    }

    BOOL aNeg = (leftOperand->_isNegative != 0) && (ma != 0);
    BOOL bNeg = (rightOperand->_isNegative != 0) && (mb != 0);
    if (aNeg != bNeg) {
        return aNeg ? NSOrderedAscending : NSOrderedDescending;
    }
    if (ma == 0) {
        return bNeg ? NSOrderedDescending : NSOrderedAscending;
    }
    if (mb == 0) {
        return aNeg ? NSOrderedAscending : NSOrderedDescending;
    }

    char da[48];
    char db[48];
    size_t la = decFormatDigits(ma, da, sizeof(da));
    size_t lb = decFormatDigits(mb, db, sizeof(db));
    long magA = (long)la + (long)leftOperand->_exponent;
    long magB = (long)lb + (long)rightOperand->_exponent;

    NSComparisonResult r = NSOrderedSame;
    if (magA != magB) {
        r = (magA < magB) ? NSOrderedAscending : NSOrderedDescending;
    } else {
        size_t maxl = (la > lb) ? la : lb;
        for (size_t i = 0; i < maxl; i++) {
            char ca = (i < la) ? da[i] : '0';
            char cb = (i < lb) ? db[i] : '0';
            if (ca != cb) {
                r = (ca < cb) ? NSOrderedAscending : NSOrderedDescending;
                break;
            }
        }
    }

    if (aNeg) {
        if (r == NSOrderedAscending) {
            return NSOrderedDescending;
        }
        if (r == NSOrderedDescending) {
            return NSOrderedAscending;
        }
    }
    return r;
}

void NSDecimalRound(NSDecimal *result, const NSDecimal *number, NSInteger scale,
                    NSRoundingMode roundingMode) {
    if (result == NULL || number == NULL) {
        return;
    }
    NSDecimal in = *number;
    if (decIsNaN(&in)) {
        decSetNaN(result);
        return;
    }
    if (scale == NSDecimalNoScale) {
        *result = in;
        return;
    }

    unsigned __int128 m = decMantissa(&in);
    if (m == 0) {
        memset(result, 0, sizeof(*result));
        return;
    }

    int exp = in._exponent;
    BOOL neg = (in._isNegative != 0);
    long targetE = -(long)scale;
    if ((long)exp >= targetE) {
        decStore(result, m, exp, neg, YES);
        return;
    }

    long drop = targetE - (long)exp;
    unsigned __int128 q = m;
    unsigned int lastDigit = 0;
    BOOL sticky = NO;
    for (long i = 0; i < drop; i++) {
        if (lastDigit != 0) {
            sticky = YES;
        }
        lastDigit = (unsigned int)(q % 10);
        q /= 10;
        if (q == 0 && lastDigit == 0) {
            break;
        }
    }

    BOOL remZero = (lastDigit == 0 && !sticky);
    BOOL remHalf = (lastDigit == 5 && !sticky);
    BOOL remGtHalf = (lastDigit > 5) || (lastDigit == 5 && sticky);

    BOOL inc = NO;
    switch (roundingMode) {
    case NSRoundDown:
        inc = neg && !remZero;
        break;
    case NSRoundUp:
        inc = !neg && !remZero;
        break;
    case NSRoundBankers:
        inc = remGtHalf || (remHalf && ((q & 1U) != 0));
        break;
    case NSRoundPlain:
    default:
        inc = remGtHalf || remHalf;
        break;
    }

    if (inc) {
        if (q == (unsigned __int128)-1) {
            decSetNaN(result);
            return;
        }
        q++;
    }

    if (q == 0) {
        memset(result, 0, sizeof(*result));
        return;
    }

    long outExp = targetE;
    while (q % 10 == 0 && outExp < kDecExpMax) {
        q /= 10;
        outExp++;
    }
    if (outExp > kDecExpMax || outExp < -128) {
        decSetNaN(result);
        return;
    }
    decStore(result, q, (int)outExp, neg, YES);
}

NSString *NSDecimalString(const NSDecimal *dcm, id locale) {
    if (decIsNaN(dcm)) {
        return @"NaN";
    }
    NSDecimalNumber *num = [NSDecimalNumber decimalNumberWithDecimal:*dcm];
    return [num descriptionWithLocale:locale];
}
