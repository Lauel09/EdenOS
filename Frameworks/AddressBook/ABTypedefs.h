/* SPDX-License-Identifier: MPL-2.0 */
#ifndef __ABTYPEDEFS__
#define __ABTYPEDEFS__

#include <CoreFoundation/CoreFoundation.h>

#define kABMultiValueMask 0x100

enum _ABPropertyType {
    kABErrorInProperty = 0x0,
    kABStringProperty = 0x1,
    kABIntegerProperty = 0x2,
    kABRealProperty = 0x3,
    kABDateProperty = 0x4,
    kABArrayProperty = 0x5,
    kABDictionaryProperty = 0x6,
    kABDataProperty = 0x7,
    kABDateComponentsProperty = 0x8,
    kABMultiStringProperty = kABMultiValueMask | kABStringProperty,
    kABMultiIntegerProperty = kABMultiValueMask | kABIntegerProperty,
    kABMultiRealProperty = kABMultiValueMask | kABRealProperty,
    kABMultiDateProperty = kABMultiValueMask | kABDateProperty,
    kABMultiArrayProperty = kABMultiValueMask | kABArrayProperty,
    kABMultiDictionaryProperty = kABMultiValueMask | kABDictionaryProperty,
    kABMultiDataProperty = kABMultiValueMask | kABDataProperty,
    kABMultiDateComponentsProperty = kABMultiValueMask | kABDateComponentsProperty
};
typedef CFIndex ABPropertyType;

enum _ABSearchComparison {
    kABEqual,
    kABNotEqual,
    kABLessThan,
    kABLessThanOrEqual,
    kABGreaterThan,
    kABGreaterThanOrEqual,
    kABEqualCaseInsensitive,
    kABContainsSubString,
    kABContainsSubStringCaseInsensitive,
    kABPrefixMatch,
    kABPrefixMatchCaseInsensitive,
    kABBitsInBitFieldMatch,
    kABDoesNotContainSubString,
    kABDoesNotContainSubStringCaseInsensitive,
    kABNotEqualCaseInsensitive,
    kABSuffixMatch,
    kABSuffixMatchCaseInsensitive,
    kABWithinIntervalAroundToday,
    kABWithinIntervalAroundTodayYearless,
    kABNotWithinIntervalAroundToday,
    kABNotWithinIntervalAroundTodayYearless,
    kABWithinIntervalFromToday,
    kABWithinIntervalFromTodayYearless,
    kABNotWithinIntervalFromToday,
    kABNotWithinIntervalFromTodayYearless
};
typedef CFIndex ABSearchComparison;

enum _ABSearchConjunction { kABSearchAnd, kABSearchOr };
typedef CFIndex ABSearchConjunction;

#endif /* __ABTYPEDEFS__ */
