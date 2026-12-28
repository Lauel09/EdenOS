/*
 * SPDX-License-Identifier: MPL-2.0
 * Contributor name: Siddharth Upadhyay
 * Contributor email: siddharthu333@gmail.com
 * Year: 2026
 */
#ifndef _EDEN_CFODQUERY_H
#define _EDEN_CFODQUERY_H

#include <CoreFoundation/CoreFoundation.h>
#include <stdbool.h>
#include "CFOpenDirectoryConstants.h"

#ifdef __cplusplus
extern "C" {
#endif

extern ODQueryRef ODQueryCreateWithNode(CFAllocatorRef allocator, ODNodeRef node,
                                        CFTypeRef recordTypeOrList, ODAttributeType attribute,
                                        ODMatchType matchType, CFTypeRef queryValueOrList,
                                        CFTypeRef returnAttributeOrList, CFIndex maxResults,
                                        CFErrorRef *error);
extern CFArrayRef ODQueryCopyResults(ODQueryRef query, bool allowPartialResults,
                                     CFErrorRef *error);

#ifdef __cplusplus
}
#endif

#endif
