/*
 * SPDX-License-Identifier: MPL-2.0
 * Contributor name: Siddharth Upadhyay
 * Contributor email: siddharthu333@gmail.com
 * Year: 2026
 */
#ifndef _EDEN_CFODRECORD_H
#define _EDEN_CFODRECORD_H

#include <CoreFoundation/CoreFoundation.h>
#include <stdbool.h>
#include "CFOpenDirectoryConstants.h"

#ifdef __cplusplus
extern "C" {
#endif

extern CFStringRef ODRecordGetRecordType(ODRecordRef record);
extern CFStringRef ODRecordGetRecordName(ODRecordRef record);
extern CFArrayRef ODRecordCopyValues(ODRecordRef record, ODAttributeType attribute,
                                     CFErrorRef *error);
extern CFDictionaryRef ODRecordCopyDetails(ODRecordRef record, CFArrayRef attributes,
                                           CFErrorRef *error);
extern bool ODRecordVerifyPassword(ODRecordRef record, CFStringRef password, CFErrorRef *error);

#ifdef __cplusplus
}
#endif

#endif
