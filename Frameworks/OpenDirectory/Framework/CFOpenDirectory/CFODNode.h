/*
 * SPDX-License-Identifier: MPL-2.0
 * Contributor name: Siddharth Upadhyay
 * Contributor email: siddharthu333@gmail.com
 * Year: 2026
 */
#ifndef _EDEN_CFODNODE_H
#define _EDEN_CFODNODE_H

#include <CoreFoundation/CoreFoundation.h>
#include "CFOpenDirectoryConstants.h"

#ifdef __cplusplus
extern "C" {
#endif

extern ODNodeRef ODNodeCreateWithNodeType(CFAllocatorRef allocator, ODSessionRef session,
                                          ODNodeType nodeType, CFErrorRef *error);
extern ODNodeRef ODNodeCreateWithName(CFAllocatorRef allocator, ODSessionRef session,
                                      CFStringRef nodeName, CFErrorRef *error);
extern ODRecordRef ODNodeCopyRecord(ODNodeRef node, ODRecordType recordType,
                                    CFStringRef recordName, CFTypeRef attributes,
                                    CFErrorRef *error);

#ifdef __cplusplus
}
#endif

#endif
