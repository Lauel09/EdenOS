#ifndef IOSURFACE_REF_H
#define IOSURFACE_REF_H 1
#import <IOSurface/IOSurfaceBase.h>
#import <IOSurface/IOSurfaceTypes.h>

typedef struct __IOSurface *IOSurfaceRef;
typedef int32_t IOSurfaceComponentName;
typedef int32_t IOSurfaceComponentType;
typedef int32_t IOSurfaceComponentRange;
typedef int32_t IOSurfaceSubsampling;
enum {
    kIOSurfaceComponentNameUnknown = 0, kIOSurfaceComponentNameAlpha = 1,
    kIOSurfaceComponentNameRed = 2, kIOSurfaceComponentNameGreen = 3,
    kIOSurfaceComponentNameBlue = 4, kIOSurfaceComponentNameLuma = 5,
    kIOSurfaceComponentNameChromaRed = 6, kIOSurfaceComponentNameChromaBlue = 7,
};
enum {
    kIOSurfaceComponentTypeUnknown = 0, kIOSurfaceComponentTypeUnsignedInteger = 1,
    kIOSurfaceComponentTypeSignedInteger = 2, kIOSurfaceComponentTypeFloat = 3,
    kIOSurfaceComponentTypeSignedNormalized = 4,
};
enum {
    kIOSurfaceComponentRangeUnknown = 0, kIOSurfaceComponentRangeFullRange = 1,
    kIOSurfaceComponentRangeVideoRange = 2, kIOSurfaceComponentRangeWideRange = 3,
};
enum {
    kIOSurfaceSubsamplingUnknown = 0, kIOSurfaceSubsamplingNone = 1,
    kIOSurfaceSubsampling422 = 2, kIOSurfaceSubsampling420 = 3, kIOSurfaceSubsampling411 = 4,
};

extern const CFStringRef kIOSurfaceAllocSize;
extern const CFStringRef kIOSurfaceWidth;
extern const CFStringRef kIOSurfaceHeight;
extern const CFStringRef kIOSurfaceBytesPerRow;
extern const CFStringRef kIOSurfaceBytesPerElement;
extern const CFStringRef kIOSurfaceElementWidth;
extern const CFStringRef kIOSurfaceElementHeight;
extern const CFStringRef kIOSurfaceOffset;
extern const CFStringRef kIOSurfacePlaneInfo;
extern const CFStringRef kIOSurfacePlaneWidth;
extern const CFStringRef kIOSurfacePlaneHeight;
extern const CFStringRef kIOSurfacePlaneBytesPerRow;
extern const CFStringRef kIOSurfacePlaneOffset;
extern const CFStringRef kIOSurfacePlaneSize;
extern const CFStringRef kIOSurfacePlaneBase;
extern const CFStringRef kIOSurfacePlaneBitsPerElement;
extern const CFStringRef kIOSurfacePlaneBytesPerElement;
extern const CFStringRef kIOSurfacePlaneElementWidth;
extern const CFStringRef kIOSurfacePlaneElementHeight;
extern const CFStringRef kIOSurfaceCacheMode;
extern const CFStringRef kIOSurfaceIsGlobal;
extern const CFStringRef kIOSurfacePixelFormat;
extern const CFStringRef kIOSurfacePixelSizeCastingAllowed;
extern const CFStringRef kIOSurfacePlaneComponentBitDepths;
extern const CFStringRef kIOSurfacePlaneComponentBitOffsets;
extern const CFStringRef kIOSurfaceName;
extern const CFStringRef kIOSurfacePlaneComponentNames;
extern const CFStringRef kIOSurfacePlaneComponentTypes;
extern const CFStringRef kIOSurfacePlaneComponentRanges;
extern const CFStringRef kIOSurfaceSubsampling;
extern const CFStringRef kIOSurfaceColorSpace;
extern const CFStringRef kIOSurfaceICCProfile;
extern const CFStringRef kIOSurfaceContentHeadroom;

typedef CF_ENUM(int, IOSurfaceMemoryLedgerTags) {
    kIOSurfaceMemoryLedgerTagDefault = 0x00000001,
    kIOSurfaceMemoryLedgerTagNetwork = 0x00000002,
    kIOSurfaceMemoryLedgerTagMedia = 0x00000003,
    kIOSurfaceMemoryLedgerTagGraphics = 0x00000004,
    kIOSurfaceMemoryLedgerTagNeural = 0x00000005,
};
typedef CF_OPTIONS(uint32_t, IOSurfaceMemoryLedgerFlags) {
    kIOSurfaceMemoryLedgerFlagNoFootprint = (1 << 0),
};

CFTypeID IOSurfaceGetTypeID(void);
IOSurfaceRef IOSurfaceCreate(CFDictionaryRef properties);
IOSurfaceRef IOSurfaceLookup(IOSurfaceID csid);
IOSurfaceID IOSurfaceGetID(IOSurfaceRef buffer);
kern_return_t IOSurfaceLock(IOSurfaceRef buffer, IOSurfaceLockOptions options, uint32_t *seed);
kern_return_t IOSurfaceUnlock(IOSurfaceRef buffer, IOSurfaceLockOptions options, uint32_t *seed);
kern_return_t IOSurfaceSetPurgeable(IOSurfaceRef buffer, uint32_t newState, uint32_t *oldState);
kern_return_t IOSurfaceSetOwnershipIdentity(IOSurfaceRef buffer, task_id_token_t task_id_token, int newLedgerTag, uint32_t newLedgerOptions);
size_t IOSurfaceGetAllocSize(IOSurfaceRef buffer);
size_t IOSurfaceGetWidth(IOSurfaceRef buffer);
size_t IOSurfaceGetHeight(IOSurfaceRef buffer);
size_t IOSurfaceGetBytesPerElement(IOSurfaceRef buffer);
size_t IOSurfaceGetBytesPerRow(IOSurfaceRef buffer);
void *IOSurfaceGetBaseAddress(IOSurfaceRef buffer);
size_t IOSurfaceGetElementWidth(IOSurfaceRef buffer);
size_t IOSurfaceGetElementHeight(IOSurfaceRef buffer);
OSType IOSurfaceGetPixelFormat(IOSurfaceRef buffer);
uint32_t IOSurfaceGetSeed(IOSurfaceRef buffer);
size_t IOSurfaceGetPlaneCount(IOSurfaceRef buffer);
size_t IOSurfaceGetWidthOfPlane(IOSurfaceRef buffer, size_t planeIndex);
size_t IOSurfaceGetHeightOfPlane(IOSurfaceRef buffer, size_t planeIndex);
size_t IOSurfaceGetBytesPerElementOfPlane(IOSurfaceRef buffer, size_t planeIndex);
size_t IOSurfaceGetBytesPerRowOfPlane(IOSurfaceRef buffer, size_t planeIndex);
void *IOSurfaceGetBaseAddressOfPlane(IOSurfaceRef buffer, size_t planeIndex);
size_t IOSurfaceGetElementWidthOfPlane(IOSurfaceRef buffer, size_t planeIndex);
size_t IOSurfaceGetElementHeightOfPlane(IOSurfaceRef buffer, size_t planeIndex);
size_t IOSurfaceGetNumberOfComponentsOfPlane(IOSurfaceRef buffer, size_t planeIndex);
IOSurfaceComponentName IOSurfaceGetNameOfComponentOfPlane(IOSurfaceRef buffer, size_t planeIndex, size_t componentIndex);
IOSurfaceComponentType IOSurfaceGetTypeOfComponentOfPlane(IOSurfaceRef buffer, size_t planeIndex, size_t componentIndex);
IOSurfaceComponentRange IOSurfaceGetRangeOfComponentOfPlane(IOSurfaceRef buffer, size_t planeIndex, size_t componentIndex);
size_t IOSurfaceGetBitDepthOfComponentOfPlane(IOSurfaceRef buffer, size_t planeIndex, size_t componentIndex);
size_t IOSurfaceGetBitOffsetOfComponentOfPlane(IOSurfaceRef buffer, size_t planeIndex, size_t componentIndex);
IOSurfaceSubsampling IOSurfaceGetSubsampling(IOSurfaceRef buffer);
void IOSurfaceSetValue(IOSurfaceRef buffer, CFStringRef key, CFTypeRef value);
CFTypeRef IOSurfaceCopyValue(IOSurfaceRef buffer, CFStringRef key);
void IOSurfaceRemoveValue(IOSurfaceRef buffer, CFStringRef key);
void IOSurfaceSetValues(IOSurfaceRef buffer, CFDictionaryRef keysAndValues);
CFDictionaryRef IOSurfaceCopyAllValues(IOSurfaceRef buffer);
void IOSurfaceRemoveAllValues(IOSurfaceRef buffer);
mach_port_t IOSurfaceCreateMachPort(IOSurfaceRef buffer);
IOSurfaceRef IOSurfaceLookupFromMachPort(mach_port_t port);
size_t IOSurfaceGetPropertyMaximum(CFStringRef property);
size_t IOSurfaceGetPropertyAlignment(CFStringRef property);
size_t IOSurfaceAlignProperty(CFStringRef property, size_t value);
void IOSurfaceIncrementUseCount(IOSurfaceRef buffer);
void IOSurfaceDecrementUseCount(IOSurfaceRef buffer);
int32_t IOSurfaceGetUseCount(IOSurfaceRef buffer);
Boolean IOSurfaceIsInUse(IOSurfaceRef buffer);
Boolean IOSurfaceAllowsPixelSizeCasting(IOSurfaceRef buffer);
#endif
