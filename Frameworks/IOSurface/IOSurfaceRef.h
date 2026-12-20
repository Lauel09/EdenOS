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
/* F43: remaining host .tbd property keys (golden values host-probed 2026-12-14) */
extern const CFStringRef kIOSurfaceAddressFormat;
extern const CFStringRef kIOSurfaceAllocateFromSuperbuffer;
extern const CFStringRef kIOSurfaceAlphaChannelIsOpaque;
extern const CFStringRef kIOSurfaceAlphaChannelMode;
extern const CFStringRef kIOSurfaceAlphaChannelMode_PremultipliedAlpha;
extern const CFStringRef kIOSurfaceAlphaChannelMode_StraightAlpha;
extern const CFStringRef kIOSurfaceBufferTileFormat;
extern const CFStringRef kIOSurfaceBufferTileMode;
extern const CFStringRef kIOSurfaceChromaLocationBottomField;
extern const CFStringRef kIOSurfaceChromaLocationTopField;
extern const CFStringRef kIOSurfaceChromaLocation_Bottom;
extern const CFStringRef kIOSurfaceChromaLocation_BottomLeft;
extern const CFStringRef kIOSurfaceChromaLocation_Center;
extern const CFStringRef kIOSurfaceChromaLocation_DV420;
extern const CFStringRef kIOSurfaceChromaLocation_Left;
extern const CFStringRef kIOSurfaceChromaLocation_Top;
extern const CFStringRef kIOSurfaceChromaLocation_TopLeft;
extern const CFStringRef kIOSurfaceChromaSubsampling;
extern const CFStringRef kIOSurfaceChromaSubsampling_411;
extern const CFStringRef kIOSurfaceChromaSubsampling_420;
extern const CFStringRef kIOSurfaceChromaSubsampling_422;
extern const CFStringRef kIOSurfaceClassName;
extern const CFStringRef kIOSurfaceCleanAperture;
extern const CFStringRef kIOSurfaceCleanApertureHeight;
extern const CFStringRef kIOSurfaceCleanApertureHorizontalOffset;
extern const CFStringRef kIOSurfaceCleanApertureVerticalOffset;
extern const CFStringRef kIOSurfaceCleanApertureWidth;
extern const CFStringRef kIOSurfaceClientAddress;
extern const CFStringRef kIOSurfaceClientAddressOffset;
extern const CFStringRef kIOSurfaceClientAddressRanges;
extern const CFStringRef kIOSurfaceClientDirection;
extern const CFStringRef kIOSurfaceColorPrimaries;
extern const CFStringRef kIOSurfaceColorPrimaries_DCI_P3;
extern const CFStringRef kIOSurfaceColorPrimaries_EBU_3213;
extern const CFStringRef kIOSurfaceColorPrimaries_ITU_R_2020;
extern const CFStringRef kIOSurfaceColorPrimaries_ITU_R_709_2;
extern const CFStringRef kIOSurfaceColorPrimaries_JEDEC_P22;
extern const CFStringRef kIOSurfaceColorPrimaries_P3_D65;
extern const CFStringRef kIOSurfaceColorPrimaries_SMPTE_C;
extern const CFStringRef kIOSurfaceColorSpaceID;
extern const CFStringRef kIOSurfaceContentLightLevelInfo;
extern const CFStringRef kIOSurfaceCreationProperties;
extern const CFStringRef kIOSurfaceDecoderTimes;
extern const CFStringRef kIOSurfaceDefaultAttachments;
extern const CFStringRef kIOSurfaceDefaultBulkAttachments;
extern const CFStringRef kIOSurfaceDisplayDitherCbThresholds;
extern const CFStringRef kIOSurfaceDisplayDitherCrThresholds;
extern const CFStringRef kIOSurfaceDisplayDitherThresholds;
extern const CFStringRef kIOSurfaceDisplayDitherYThresholds;
extern const CFStringRef kIOSurfaceDisplayMaskRectangle;
extern const CFStringRef kIOSurfaceDisplayMaskRectangle_RectangleHeight;
extern const CFStringRef kIOSurfaceDisplayMaskRectangle_RectangleLeft;
extern const CFStringRef kIOSurfaceDisplayMaskRectangle_RectangleTop;
extern const CFStringRef kIOSurfaceDisplayMaskRectangle_RectangleWidth;
extern const CFStringRef kIOSurfaceDisplayMaskRectangle_ReferenceRasterHeight;
extern const CFStringRef kIOSurfaceDisplayMaskRectangle_ReferenceRasterWidth;
extern const CFStringRef kIOSurfaceDisplayTimes;
extern const CFStringRef kIOSurfaceDolbyVisionRPUData;
extern const CFStringRef kIOSurfaceEDRFactor;
extern const CFStringRef kIOSurfaceEnableStatistics;
extern const CFStringRef kIOSurfaceEncoderTimes;
extern const CFStringRef kIOSurfaceFieldCount;
extern const CFStringRef kIOSurfaceFieldDetail;
extern const CFStringRef kIOSurfaceFieldDetail_SpatialFirstLineEarly;
extern const CFStringRef kIOSurfaceFieldDetail_SpatialFirstLineLate;
extern const CFStringRef kIOSurfaceFieldDetail_TemporalBottomFirst;
extern const CFStringRef kIOSurfaceFieldDetail_TemporalTopFirst;
extern const CFStringRef kIOSurfaceGPUGlobalRO;
extern const CFStringRef kIOSurfaceGPUTimes;
extern const CFStringRef kIOSurfaceGammaLevel;
extern const CFStringRef kIOSurfaceHDRImageStatisticsInfoFiltered;
extern const CFStringRef kIOSurfaceHDRImageStatisticsInfoRaw;
extern const CFStringRef kIOSurfaceHDRImageStatisticsInfoTransferFunction;
extern const CFStringRef kIOSurfaceHDRImageStatisticsInfo_Average;
extern const CFStringRef kIOSurfaceHDRImageStatisticsInfo_Maximum;
extern const CFStringRef kIOSurfaceHDRImageStatisticsInfo_Minimum;
extern const CFStringRef kIOSurfaceHorizontalDisparityAdjustment;
extern const CFStringRef kIOSurfaceHostOnly;
extern const CFStringRef kIOSurfaceIsDisplayable;
extern const CFStringRef kIOSurfaceIsPrivate;
extern const CFStringRef kIOSurfaceMapCacheAttribute;
extern const CFStringRef kIOSurfaceMasteringDisplayColorVolume;
extern const CFStringRef kIOSurfaceMemoryPoolCacheModeSwitchEnabled;
extern const CFStringRef kIOSurfaceMemoryPoolEntitlement;
extern const CFStringRef kIOSurfaceMemoryPoolSize;
extern const CFStringRef kIOSurfaceMemoryPoolZeroFillEnabled;
extern const CFStringRef kIOSurfaceMemoryRegion;
extern const CFStringRef kIOSurfaceMetalSharedTexture;
extern const CFStringRef kIOSurfaceNonPurgeable;
extern const CFStringRef kIOSurfacePixelAspectRatio;
extern const CFStringRef kIOSurfacePixelAspectRatioHorizontalSpacing;
extern const CFStringRef kIOSurfacePixelAspectRatioVerticalSpacing;
extern const CFStringRef kIOSurfacePixelCastingAllowed;
extern const CFStringRef kIOSurfacePlaneBytesPerCompressedTileHeader;
extern const CFStringRef kIOSurfacePlaneBytesPerRowOfCompressedTileHeaderGroups;
extern const CFStringRef kIOSurfacePlaneBytesPerRowOfTileData;
extern const CFStringRef kIOSurfacePlaneBytesPerTileData;
extern const CFStringRef kIOSurfacePlaneCompressedTileDataRegionOffset;
extern const CFStringRef kIOSurfacePlaneCompressedTileHeaderRegionOffset;
extern const CFStringRef kIOSurfacePlaneCompressedTileHeight;
extern const CFStringRef kIOSurfacePlaneCompressedTileWidth;
extern const CFStringRef kIOSurfacePlaneCompressionFootprint;
extern const CFStringRef kIOSurfacePlaneCompressionType;
extern const CFStringRef kIOSurfacePlaneDataRegionBytesPerSlice;
extern const CFStringRef kIOSurfacePlaneExtendedPixelsOnBottom;
extern const CFStringRef kIOSurfacePlaneExtendedPixelsOnLeft;
extern const CFStringRef kIOSurfacePlaneExtendedPixelsOnRight;
extern const CFStringRef kIOSurfacePlaneExtendedPixelsOnTop;
extern const CFStringRef kIOSurfacePlaneHTPCPredictionSelector;
extern const CFStringRef kIOSurfacePlaneHTPCVerticalHeaderGroupingMode;
extern const CFStringRef kIOSurfacePlaneHeaderRegionBytesPerSlice;
extern const CFStringRef kIOSurfacePlaneHeightInCompressedTiles;
extern const CFStringRef kIOSurfacePlaneHorizontalPixelOffsetWithinCompressedTileArray;
extern const CFStringRef kIOSurfacePlaneVerticalPixelOffsetWithinCompressedTileArray;
extern const CFStringRef kIOSurfacePlaneWidthInCompressedTiles;
extern const CFStringRef kIOSurfacePreallocPages;
extern const CFStringRef kIOSurfacePrefetchPages;
extern const CFStringRef kIOSurfacePrefixForUnrecognizedColorPrimariesCodePoint;
extern const CFStringRef kIOSurfacePrefixForUnrecognizedTransferFunctionCodePoint;
extern const CFStringRef kIOSurfacePrefixForUnrecognizedYCbCrMatrixCodePoint;
extern const CFStringRef kIOSurfaceProhibitUseCount;
extern const CFStringRef kIOSurfaceProtectionOptions;
extern const CFStringRef kIOSurfacePurgeWhenNotInUse;
extern const CFStringRef kIOSurfaceResetDefaultAttachmentsWhenNotInUse;
extern const CFStringRef kIOSurfaceScalerTimes;
extern const CFStringRef kIOSurfaceSceneIllumination;
extern const CFStringRef kIOSurfaceSliceCount;
extern const CFStringRef kIOSurfaceSuperbuffer;
extern const CFStringRef kIOSurfaceSysMemOnly;
extern const CFStringRef kIOSurfaceTimingInfo;
extern const CFStringRef kIOSurfaceTouchEventTimes;
extern const CFStringRef kIOSurfaceTransferFunction;
extern const CFStringRef kIOSurfaceTransferFunction_ARIB_STD_B67_HLG;
extern const CFStringRef kIOSurfaceTransferFunction_ITU_R_2020;
extern const CFStringRef kIOSurfaceTransferFunction_ITU_R_2100_HLG;
extern const CFStringRef kIOSurfaceTransferFunction_ITU_R_709_2;
extern const CFStringRef kIOSurfaceTransferFunction_Linear;
extern const CFStringRef kIOSurfaceTransferFunction_SMPTE_240M_1995;
extern const CFStringRef kIOSurfaceTransferFunction_SMPTE_ST_2084_PQ;
extern const CFStringRef kIOSurfaceTransferFunction_SMPTE_ST_428_1;
extern const CFStringRef kIOSurfaceTransferFunction_UseGamma;
extern const CFStringRef kIOSurfaceTransferFunction_aYCC;
extern const CFStringRef kIOSurfaceTransferFunction_sRGB;
extern const CFStringRef kIOSurfaceType;
extern const CFStringRef kIOSurfaceUseReserve;
extern const CFStringRef kIOSurfaceVersatileSenselArrayPattern;
extern const CFStringRef kIOSurfaceYCbCrMatrix;
extern const CFStringRef kIOSurfaceYCbCrMatrix_IPT_String;
extern const CFStringRef kIOSurfaceYCbCrMatrix_ITU_R_2020_String;
extern const CFStringRef kIOSurfaceYCbCrMatrix_ITU_R_2100_ICtCp_String;
extern const CFStringRef kIOSurfaceYCbCrMatrix_ITU_R_601_4_String;
extern const CFStringRef kIOSurfaceYCbCrMatrix_ITU_R_709_2_String;
extern const CFStringRef kIOSurfaceYCbCrMatrix_Identity_String;
extern const CFStringRef kIOSurfaceYCbCrMatrix_SMPTE_240M_1995_String;
extern const char *kIOSurfaceRemoteServiceName;

extern const CFStringRef IOSurfacePropertyKeyAllocSize;
extern const CFStringRef IOSurfacePropertyKeyWidth;
extern const CFStringRef IOSurfacePropertyKeyHeight;
extern const CFStringRef IOSurfacePropertyKeyBytesPerRow;
extern const CFStringRef IOSurfacePropertyKeyBytesPerElement;
extern const CFStringRef IOSurfacePropertyKeyElementWidth;
extern const CFStringRef IOSurfacePropertyKeyElementHeight;
extern const CFStringRef IOSurfacePropertyKeyOffset;
extern const CFStringRef IOSurfacePropertyKeyPlaneInfo;
extern const CFStringRef IOSurfacePropertyKeyPlaneWidth;
extern const CFStringRef IOSurfacePropertyKeyPlaneHeight;
extern const CFStringRef IOSurfacePropertyKeyPlaneBytesPerRow;
extern const CFStringRef IOSurfacePropertyKeyPlaneBytesPerElement;
extern const CFStringRef IOSurfacePropertyKeyPlaneElementWidth;
extern const CFStringRef IOSurfacePropertyKeyPlaneElementHeight;
extern const CFStringRef IOSurfacePropertyKeyPlaneOffset;
extern const CFStringRef IOSurfacePropertyKeyPlaneSize;
extern const CFStringRef IOSurfacePropertyKeyPlaneBase;
extern const CFStringRef IOSurfacePropertyKeyPixelFormat;
extern const CFStringRef IOSurfacePropertyKeyCacheMode;
extern const CFStringRef IOSurfacePropertyKeyName;
extern const CFStringRef IOSurfacePropertyKeyPixelSizeCastingAllowed;
extern const CFStringRef IOSurfacePropertyKeyProtectionOptions;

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

IOSurfaceID IOSurfaceGetParentID(IOSurfaceRef buffer);
IOSurfaceRef IOSurfaceCreateChildSurface(IOSurfaceRef parent, CFDictionaryRef properties);
uint64_t IOSurfaceGetRegistryID(IOSurfaceRef buffer);
uint64_t IOSurfaceGetTraceID(IOSurfaceRef buffer);
uint64_t IOSurfaceGetProtectionOptions(IOSurfaceRef buffer);
Boolean IOSurfaceSupportsProtectionOptions(IOSurfaceRef buffer, uint64_t options);
int IOSurfaceGetCacheMode(IOSurfaceRef buffer);
Boolean IOSurfaceIsTiled(IOSurfaceRef buffer);
Boolean IOSurfaceIsSysMemOnly(IOSurfaceRef buffer);
Boolean IOSurfaceIsDisplayable(IOSurfaceRef buffer);
Boolean IOSurfaceIsMetalSharedTexture(IOSurfaceRef buffer);
size_t IOSurfaceGetSliceCount(IOSurfaceRef buffer);
uint32_t IOSurfaceGetProhibitUseCount(IOSurfaceRef buffer);
uint32_t IOSurfaceGetWiringAssertionCount(IOSurfaceRef buffer);
uint32_t IOSurfaceGetTileFormat(IOSurfaceRef buffer);
uint32_t IOSurfaceGetAddressFormatOfPlane(IOSurfaceRef buffer, size_t planeIndex);
uintptr_t IOSurfaceGetGraphicsCommPageAddress(IOSurfaceRef buffer);
size_t IOSurfaceGetCompressedTileWidthOfPlane(IOSurfaceRef buffer, size_t planeIndex);
size_t IOSurfaceGetCompressedTileHeightOfPlane(IOSurfaceRef buffer, size_t planeIndex);
size_t IOSurfaceGetBytesPerCompressedTileHeaderOfPlane(IOSurfaceRef buffer, size_t planeIndex);
size_t IOSurfaceGetBytesPerRowOfTileDataOfPlane(IOSurfaceRef buffer, size_t planeIndex);
size_t IOSurfaceGetBytesPerTileDataOfPlane(IOSurfaceRef buffer, size_t planeIndex);
size_t IOSurfaceGetBytesPerRowOfCompressedTileHeaderGroupsOfPlane(IOSurfaceRef buffer, size_t planeIndex);
size_t IOSurfaceGetCompressedTileDataRegionMemoryUsedOfPlane(IOSurfaceRef buffer, size_t planeIndex);
size_t IOSurfaceGetCompressionFootprintOfPlane(IOSurfaceRef buffer, size_t planeIndex);
uint32_t IOSurfaceGetCompressionTypeOfPlane(IOSurfaceRef buffer, size_t planeIndex);
size_t IOSurfaceGetWidthInCompressedTilesOfPlane(IOSurfaceRef buffer, size_t planeIndex);
size_t IOSurfaceGetHeightInCompressedTilesOfPlane(IOSurfaceRef buffer, size_t planeIndex);
size_t IOSurfaceGetHorizontalPixelOffsetWithinCompressedTileArrayOfPlane(IOSurfaceRef buffer, size_t planeIndex);
size_t IOSurfaceGetVerticalPixelOffsetWithinCompressedTileArrayOfPlane(IOSurfaceRef buffer, size_t planeIndex);
void *IOSurfaceGetBaseAddressOfCompressedTileDataRegionOfPlane(IOSurfaceRef buffer, size_t planeIndex);
void *IOSurfaceGetBaseAddressOfCompressedTileHeaderRegionOfPlane(IOSurfaceRef buffer, size_t planeIndex);
void *IOSurfaceGetBaseAddressOfCompressedTileDataRegionOfSliceAndPlane(IOSurfaceRef buffer, size_t slice, size_t planeIndex);
void *IOSurfaceGetBaseAddressOfCompressedTileHeaderRegionOfSliceAndPlane(IOSurfaceRef buffer, size_t slice, size_t planeIndex);
size_t IOSurfaceGetNumberOfUseCountCategories(void);
void IOSurfaceIncrementUseCountForCategory(IOSurfaceRef buffer, uint32_t category);
void IOSurfaceDecrementUseCountForCategory(IOSurfaceRef buffer, uint32_t category);
Boolean IOSurfaceIsInUseForCategory(IOSurfaceRef buffer, uint32_t category);
Boolean IOSurfaceIsInUseForAnyOtherCategory(IOSurfaceRef buffer, uint32_t category);
size_t IOSurfaceGetOffsetOfPlane(IOSurfaceRef buffer, size_t planeIndex);
size_t IOSurfaceGetSizeOfPlane(IOSurfaceRef buffer, size_t planeIndex);
size_t IOSurfaceGetHTPCPredictionSelectorOfPlane(IOSurfaceRef buffer, size_t planeIndex);
size_t IOSurfaceGetHTPCVerticalHeaderGroupingModeOfPlane(IOSurfaceRef buffer, size_t planeIndex);
CFTypeRef IOSurfaceCopyGPUPolicies(IOSurfaceRef buffer);
/* F44: host-probed SPI (machOS 26, fork-isolated probes 2026-12-14) */
kern_return_t IOSurfaceLockPlane(IOSurfaceRef buffer, size_t planeIndex, IOSurfaceLockOptions options, uint32_t *seed);
kern_return_t IOSurfaceUnlockPlane(IOSurfaceRef buffer, size_t planeIndex, IOSurfaceLockOptions options, uint32_t *seed);
uint32_t IOSurfaceGetSeedOfPlane(IOSurfaceRef buffer, size_t planeIndex);
uint64_t IOSurfaceGetIndexedTimestamp(IOSurfaceRef buffer, uint64_t index);
kern_return_t IOSurfaceSetIndexedTimestamp(IOSurfaceRef buffer, uint64_t index, uint64_t timestamp);
void IOSurfaceGetExtendedPixelsOfPlane(IOSurfaceRef buffer, size_t planeIndex, uint32_t *left, uint32_t *right, uint32_t *top, uint32_t *bottom);
kern_return_t IOSurfaceGetYCbCrMatrix(IOSurfaceRef buffer, uint64_t *outMatrix);
kern_return_t IOSurfaceSetYCbCrMatrix(IOSurfaceRef buffer, uint64_t matrix);
/* F89: host-probed GetTypeID entry points (zero-arg, nonzero/stable). */
CFTypeID IOSurfaceNotifierGetTypeID(void);
CFTypeID IOSurfaceSharedEventGetTypeID(void);
CFTypeID IOSurfaceWiringAssertionGetTypeID(void);

/* P8-GPU-1: VirtIO-GPU zero-copy blob bridge metadata APIs */
typedef struct IOSurfaceVirtIOBlobInfo {
    uint32_t virtio_res_id;
    uint32_t flags;
    uint64_t blob_id;
    uint64_t host_shm_offset;
    uint64_t last_fence_seq;
} IOSurfaceVirtIOBlobInfo;

kern_return_t IOSurfaceSetVirtIOBlobInfo(IOSurfaceRef buffer, const IOSurfaceVirtIOBlobInfo *info);
kern_return_t IOSurfaceGetVirtIOBlobInfo(IOSurfaceRef buffer, IOSurfaceVirtIOBlobInfo *outInfo);
uint32_t      IOSurfaceGetVirtIOResourceID(IOSurfaceRef buffer);
uint64_t      IOSurfaceGetVirtIOBlobID(IOSurfaceRef buffer);
uint64_t      IOSurfaceGetVirtIOHostShmOffset(IOSurfaceRef buffer);
uint64_t      IOSurfaceGetVirtIOFenceSeq(IOSurfaceRef buffer);
kern_return_t IOSurfaceSetVirtIOFenceSeq(IOSurfaceRef buffer, uint64_t fenceSeq);
kern_return_t IOSurfaceGetKernelStats(uint64_t *outLiveSurfaces, uint64_t *outCreated, uint64_t *outDestroyed);
#endif
