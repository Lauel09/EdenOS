/* SPDX-License-Identifier: MPL-2.0 */
#ifndef HISERVICES_AXVALUE_H
#define HISERVICES_AXVALUE_H

#include <CoreFoundation/CoreFoundation.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

typedef uint32_t AXValueType;

enum {
    kAXValueIllegalType  = 0,
    kAXValueCGPointType  = 1,
    kAXValueCGSizeType   = 2,
    kAXValueCGRectType   = 3,
    kAXValueCFRangeType  = 4,
    kAXValueAXErrorType  = 5,

    /* Modern macOS SDK aliases */
    kAXValueTypeIllegal  = kAXValueIllegalType,
    kAXValueTypeCGPoint  = kAXValueCGPointType,
    kAXValueTypeCGSize   = kAXValueCGSizeType,
    kAXValueTypeCGRect   = kAXValueCGRectType,
    kAXValueTypeCFRange  = kAXValueCFRangeType,
    kAXValueTypeAXError  = kAXValueAXErrorType
};

typedef const struct __AXValue *AXValueRef;

extern CFTypeID AXValueGetTypeID(void);
extern AXValueRef AXValueCreate(AXValueType theType, const void *valuePtr);
extern AXValueType AXValueGetType(AXValueRef value);
extern Boolean AXValueGetValue(AXValueRef value, AXValueType theType, void *valuePtr);

#ifdef __cplusplus
}
#endif

#endif /* HISERVICES_AXVALUE_H */
