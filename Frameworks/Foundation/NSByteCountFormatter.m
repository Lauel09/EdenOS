/* SPDX-License-Identifier: MPL-2.0 */
#import <Foundation/NSByteCountFormatter.h>
#import <Foundation/NSLocale.h>
#import <Foundation/NSNumber.h>
#import <Foundation/NSString.h>
#include <math.h>
#include <stdio.h>
#include <string.h>
#include <strings.h>
#include <unicode/unumberformatter.h>
#include <unicode/ustring.h>

static const char *EdenBCFNormalizeLocale(const char *localeId) {
    if (localeId == NULL || localeId[0] == '\0' ||
        strcasecmp(localeId, "c") == 0 || strncasecmp(localeId, "c.", 2) == 0 ||
        strncasecmp(localeId, "posix", 5) == 0 ||
        strcasecmp(localeId, "en_us_posix") == 0) {
        return "en_US";
    }
    return localeId;
}

static NSString *EdenBCFUnitToken(int idx, BOOL singular, const char *localeId) {
    /* ICU skeleton unit identifier for each magnitude */
    static const char *const kICUSkeletons[8] = {
        "measure-unit/digital-byte unit-width-full-name",
        "measure-unit/digital-kilobyte unit-width-short",
        "measure-unit/digital-megabyte unit-width-short",
        "measure-unit/digital-gigabyte unit-width-short",
        "measure-unit/digital-terabyte unit-width-short",
        "measure-unit/digital-petabyte unit-width-short",
        "measure-unit/digital-petabyte unit-width-short",
        "measure-unit/digital-petabyte unit-width-short"
    };
    if (idx < 0) idx = 0;
    if (idx > 7) idx = 7;
    if (idx == 6) return @"EB";
    if (idx == 7) return @"ZB";
    const char *loc = EdenBCFNormalizeLocale(localeId);

    UErrorCode status = U_ZERO_ERROR;
    UChar skel[64];
    int32_t skelLen = 0;
    u_strFromUTF8(skel, 64, &skelLen, kICUSkeletons[idx], -1, &status);
    if (U_FAILURE(status)) return @"bytes";

    UNumberFormatter *uf = unumf_openForSkeletonAndLocale(skel, skelLen, loc, &status);
    if (U_FAILURE(status) || uf == NULL) return @"bytes";

    UFormattedNumber *fnum = unumf_openResult(&status);
    NSString *unitOut = @"bytes";
    if (U_SUCCESS(status) && fnum != NULL) {
        unumf_formatInt(uf, singular ? 1 : 2, fnum, &status);
        if (U_SUCCESS(status)) {
            UChar buf[64];
            int32_t n = unumf_resultToString(fnum, buf, 64, &status);
            if (U_SUCCESS(status) && n > 0) {
                NSString *full = [NSString stringWithCharacters:buf length:(NSUInteger)n];
                NSUInteger pos = 0;
                while (pos < [full length]) {
                    unichar c = [full characterAtIndex:pos];
                    if ((c >= '0' && c <= '9') || (c >= 0x0660 && c <= 0x0669) ||
                        c == ' ' || c == 0x00A0 || c == 0x202F) {
                        pos++;
                    } else {
                        break;
                    }
                }
                if (pos < [full length]) {
                    unitOut = [full substringFromIndex:pos];
                }
            }
        }
        unumf_closeResult(fnum);
    }
    unumf_close(uf);

    /* Apple NSByteCountFormatter uses uppercase KB (ICU CLDR uses kB). */
    if ([unitOut isEqualToString:@"kB"]) {
        unitOut = @"KB";
    }
    return unitOut;
}

static NSString *EdenBCFFormatNumber(double val, int maxFrac, BOOL zeroPad, const char *localeId) {
    char skelUTF8[96];
    if (maxFrac <= 0) {
        snprintf(skelUTF8, sizeof(skelUTF8), "precision-integer rounding-mode-half-up");
    } else if (zeroPad) {
        char zeros[16];
        int k = maxFrac > 6 ? 6 : maxFrac;
        memset(zeros, '0', (size_t)k);
        zeros[k] = '\0';
        snprintf(skelUTF8, sizeof(skelUTF8), ".%s rounding-mode-half-up", zeros);
    } else {
        char hashes[16];
        int k = maxFrac > 6 ? 6 : maxFrac;
        memset(hashes, '#', (size_t)k);
        hashes[k] = '\0';
        snprintf(skelUTF8, sizeof(skelUTF8), ".%s rounding-mode-half-up", hashes);
    }

    UErrorCode status = U_ZERO_ERROR;
    UChar skel[96];
    int32_t skelLen = 0;
    u_strFromUTF8(skel, 96, &skelLen, skelUTF8, -1, &status);
    if (U_FAILURE(status)) return [NSString stringWithFormat:@"%.0f", val];

    const char *loc = EdenBCFNormalizeLocale(localeId);
    UNumberFormatter *uf = unumf_openForSkeletonAndLocale(skel, skelLen, loc, &status);
    if (U_FAILURE(status) || uf == NULL) {
        return [NSString stringWithFormat:@"%.0f", val];
    }

    UFormattedNumber *fnum = unumf_openResult(&status);
    NSString *result = nil;
    if (U_SUCCESS(status) && fnum != NULL) {
        unumf_formatDouble(uf, val, fnum, &status);
        if (U_SUCCESS(status)) {
            UChar buf[128];
            int32_t n = unumf_resultToString(fnum, buf, 128, &status);
            if (U_SUCCESS(status) && n > 0) {
                result = [NSString stringWithCharacters:buf length:(NSUInteger)n];
            }
        }
        unumf_closeResult(fnum);
    }
    unumf_close(uf);
    return result ? result : [NSString stringWithFormat:@"%.0f", val];
}

@implementation NSByteCountFormatter

@synthesize allowedUnits = _allowedUnits;
@synthesize countStyle = _countStyle;
@synthesize allowsNonnumericFormatting = _allowsNonnumericFormatting;
@synthesize includesUnit = _includesUnit;
@synthesize includesCount = _includesCount;
@synthesize includesActualByteCount = _includesActualByteCount;
@synthesize adaptive = _adaptive;
@synthesize zeroPadsFractionDigits = _zeroPadsFractionDigits;

- (instancetype)init {
    self = [super init];
    if (self) {
        _allowedUnits = NSByteCountFormatterUseDefault;
        _countStyle = NSByteCountFormatterCountStyleFile;
        _allowsNonnumericFormatting = YES;
        _includesUnit = YES;
        _includesCount = YES;
        _includesActualByteCount = NO;
        _adaptive = YES;
        _zeroPadsFractionDigits = NO;
    }
    return self;
}

+ (NSString *)stringFromByteCount:(long long)byteCount countStyle:(NSByteCountFormatterCountStyle)countStyle {
    NSByteCountFormatter *f = [[[self alloc] init] autorelease];
    [f setCountStyle:countStyle];
    return [f stringFromByteCount:byteCount];
}

- (NSString *)stringForObjectValue:(id)obj {
    if ([obj isKindOfClass:[NSNumber class]]) {
        return [self stringFromByteCount:[obj longLongValue]];
    }
    return nil;
}

- (NSString *)stringFromByteCount:(long long)byteCount {
    NSString *locStr = [[NSLocale currentLocale] localeIdentifier];
    const char *locC = EdenBCFNormalizeLocale([locStr UTF8String]);

    if (byteCount == 0 && _allowsNonnumericFormatting && _includesCount && _includesUnit) {
        return [NSString stringWithFormat:@"Zero %@", EdenBCFUnitToken(1, NO, locC)];
    }

    double base = (_countStyle == NSByteCountFormatterCountStyleMemory ||
                   _countStyle == NSByteCountFormatterCountStyleBinary) ? 1024.0 : 1000.0;
    BOOL neg = byteCount < 0;
    unsigned long long mag = neg ? (unsigned long long)(-(byteCount + 1)) + 1ULL : (unsigned long long)byteCount;

    NSByteCountFormatterUnits allowed = _allowedUnits;
    if (allowed == NSByteCountFormatterUseDefault) allowed = NSByteCountFormatterUseAll;

    double scaled = (double)mag;
    int unitIdx = 0;
    double step = 1.0;

    if (allowed != NSByteCountFormatterUseAll) {
        for (int i = 0; i < 7; i++) {
            NSByteCountFormatterUnits bit = (1UL << i);
            if (allowed & bit) {
                if (i == 0 || (double)mag >= step) {
                    unitIdx = i;
                    scaled = (double)mag / step;
                }
            }
            step *= base;
        }
    } else {
        while (scaled >= base && unitIdx < 6) {
            scaled /= base;
            unitIdx++;
        }
    }

    int maxFrac = 0;
    if (_adaptive) {
        if (unitIdx == 0) maxFrac = 0;
        else if (unitIdx == 1) maxFrac = 0;
        else if (unitIdx == 2) maxFrac = 1;
        else maxFrac = 2;
    } else {
        maxFrac = (unitIdx == 0) ? 0 : 1;
    }

    double signedVal = neg ? -scaled : scaled;
    NSString *numStr = EdenBCFFormatNumber(signedVal, maxFrac, _zeroPadsFractionDigits, locC);
    NSString *unitStr = EdenBCFUnitToken(unitIdx, (mag == 1 && unitIdx == 0), locC);

    NSMutableString *out = [NSMutableString string];
    if (_includesCount) [out appendString:numStr];
    if (_includesUnit) {
        if (_includesCount) [out appendString:@" "];
        [out appendString:unitStr];
    }
    if (_includesActualByteCount && unitIdx > 0) {
        NSString *exactNum = EdenBCFFormatNumber((double)byteCount, 0, NO, locC);
        NSString *exactUnit = EdenBCFUnitToken(0, mag == 1, locC);
        [out appendFormat:@" (%@ %@)", exactNum, exactUnit];
    }
    return out;
}

@end
