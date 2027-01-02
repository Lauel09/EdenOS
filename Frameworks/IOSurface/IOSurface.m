/* SPDX-License-Identifier: MPL-2.0 */
/* IOSurface user-side framework (CANON Phase 3).
   IOSurfaceRef is a real CoreFoundation type (CFRuntime class "IOSurface"),
   as on Apple: CFRetain/CFRelease/CFEqual/CFGetTypeID work, and no Objective-C
   runtime is involved.
   Layout rules measured on the macOS host (host probe, 2026-12-12, same
   probe as tools/tests/diff-cg/iosurfprobe.c):
     bytesPerRow default = align_up(ceil(width/elementWidth)*bytesPerElement, 128)
     allocSize default    = align_up(bytesPerRow*height, 16384)
     explicit allocSize is reported verbatim
     dimensionless (allocSize only) surfaces: width/height 0, bytesPerElement 1
     seed starts 0; a write lock increments and returns it, unlock returns
     the current seed, read-only lock/unlock do not change it; NULL surface
     lock/unlock returns 0xE00002C2; unknown lookups return NULL.
   Mach ports: with the kernel port selectors the kext hands out a send
   right to a kernel-owned port (IOSurfacePortToken), so CreateMachPort ->
   LookupFromMachPort resolves through the kernel and the port can be
   transferred between processes; when the kext predates those selectors a
   framework watcher thread on a receive+send port answers ID queries, and
   without the kext a per-process registry is used.  Cross-process (W8):
   surfaces live in the kernel (shared IOBufferMemoryDescriptor, global
   registry by ID, kernel seed/use counts); XPC objects are dictionaries
   carrying the surface ID. */
#import <IOSurface/IOSurface.h>
#import <CoreFoundation/CFRuntime.h>
#include <mach/mach.h>
#include <pthread.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <math.h>
#include <unistd.h>
#include <IOKit/IOKitLib.h>
#include "W8IOSurfaceABI.h"
#if __has_include(<xpc/xpc.h>)
#import <xpc/xpc.h>
#endif
#if (defined(__EDENOS__) || defined(__RAVYNOS__)) && __has_include(<Foundation/Foundation.h>)
/* Targeted Foundation headers: the umbrella currently pulls headers whose
   AE dependencies are absent from the SDK (Foundation is another lane's). */
#import <Foundation/NSObject.h>
#import <Foundation/NSZone.h>
#import <Foundation/NSString.h>
#import <Foundation/NSDictionary.h>
#import <Foundation/NSArray.h>
#import <Foundation/NSNumber.h>
#import <Foundation/NSData.h>
#import <Foundation/NSException.h>
#import <Foundation/NSCoder.h>
#import <IOSurface/IOSurfaceObjC.h>
#import <objc/runtime.h>
#endif
#include <dlfcn.h>
#if __has_include(<objc/runtime.h>)
#import <objc/runtime.h>
#endif
#if __has_include(<objc/message.h>)
#import <objc/message.h>
#endif

const CFStringRef kIOSurfaceAllocSize = (CFStringRef)@"IOSurfaceAllocSize";
const CFStringRef kIOSurfaceWidth = (CFStringRef)@"IOSurfaceWidth";
const CFStringRef kIOSurfaceHeight = (CFStringRef)@"IOSurfaceHeight";
const CFStringRef kIOSurfaceBytesPerRow = (CFStringRef)@"IOSurfaceBytesPerRow";
const CFStringRef kIOSurfaceBytesPerElement = (CFStringRef)@"IOSurfaceBytesPerElement";
const CFStringRef kIOSurfaceElementWidth = (CFStringRef)@"IOSurfaceElementWidth";
const CFStringRef kIOSurfaceElementHeight = (CFStringRef)@"IOSurfaceElementHeight";
const CFStringRef kIOSurfaceOffset = (CFStringRef)@"IOSurfaceOffset";
const CFStringRef kIOSurfacePlaneInfo = (CFStringRef)@"IOSurfacePlaneInfo";
const CFStringRef kIOSurfacePlaneWidth = (CFStringRef)@"IOSurfacePlaneWidth";
const CFStringRef kIOSurfacePlaneHeight = (CFStringRef)@"IOSurfacePlaneHeight";
const CFStringRef kIOSurfacePlaneBytesPerRow = (CFStringRef)@"IOSurfacePlaneBytesPerRow";
const CFStringRef kIOSurfacePlaneOffset = (CFStringRef)@"IOSurfacePlaneOffset";
const CFStringRef kIOSurfacePlaneSize = (CFStringRef)@"IOSurfacePlaneSize";
const CFStringRef kIOSurfacePlaneBase = (CFStringRef)@"IOSurfacePlaneBase";
const CFStringRef kIOSurfacePlaneBitsPerElement = (CFStringRef)@"IOSurfacePlaneBitsPerElement";
const CFStringRef kIOSurfacePlaneBytesPerElement = (CFStringRef)@"IOSurfacePlaneBytesPerElement";
const CFStringRef kIOSurfacePlaneElementWidth = (CFStringRef)@"IOSurfacePlaneElementWidth";
const CFStringRef kIOSurfacePlaneElementHeight = (CFStringRef)@"IOSurfacePlaneElementHeight";
const CFStringRef kIOSurfaceCacheMode = (CFStringRef)@"IOSurfaceCacheMode";
const CFStringRef kIOSurfaceIsGlobal = (CFStringRef)@"IOSurfaceIsGlobal";
const CFStringRef kIOSurfacePixelFormat = (CFStringRef)@"IOSurfacePixelFormat";
const CFStringRef kIOSurfacePixelSizeCastingAllowed = (CFStringRef)@"IOSurfacePixelSizeCastingAllowed";
const CFStringRef kIOSurfacePlaneComponentBitDepths = (CFStringRef)@"IOSurfacePlaneComponentBitDepths";
const CFStringRef kIOSurfacePlaneComponentBitOffsets = (CFStringRef)@"IOSurfacePlaneComponentBitOffsets";
const CFStringRef kIOSurfaceName = (CFStringRef)@"IOSurfaceName";
const CFStringRef kIOSurfacePlaneComponentNames = (CFStringRef)@"IOSurfacePlaneComponentNames";
const CFStringRef kIOSurfacePlaneComponentTypes = (CFStringRef)@"IOSurfacePlaneComponentTypes";
const CFStringRef kIOSurfacePlaneComponentRanges = (CFStringRef)@"IOSurfacePlaneComponentRanges";
const CFStringRef kIOSurfaceSubsampling = (CFStringRef)@"IOSurfaceSubsampling";
const CFStringRef kIOSurfaceColorSpace = (CFStringRef)@"IOSurfaceColorSpace";
const CFStringRef kIOSurfaceICCProfile = (CFStringRef)@"IOSurfaceICCProfile";
const CFStringRef kIOSurfaceContentHeadroom = (CFStringRef)@"IOSurfaceContentHeadroom";
/* F43 keys: host-probed string values (tools/tests/F38-probe group y) */
const CFStringRef kIOSurfaceAddressFormat = (CFStringRef)@"IOSurfaceAddressFormat";
const CFStringRef kIOSurfaceAllocateFromSuperbuffer = (CFStringRef)@"IOSurfaceAllocateFromSuperbuffer";
const CFStringRef kIOSurfaceAlphaChannelIsOpaque = (CFStringRef)@"AlphaChannelIsOpaque";
const CFStringRef kIOSurfaceAlphaChannelMode = (CFStringRef)@"AlphaChannelMode";
const CFStringRef kIOSurfaceAlphaChannelMode_PremultipliedAlpha = (CFStringRef)@"PremultipliedAlpha";
const CFStringRef kIOSurfaceAlphaChannelMode_StraightAlpha = (CFStringRef)@"StraightAlpha";
const CFStringRef kIOSurfaceBufferTileFormat = (CFStringRef)@"IOSurfaceBufferTileFormat";
const CFStringRef kIOSurfaceBufferTileMode = (CFStringRef)@"IOSurfaceBufferTileMode";
const CFStringRef kIOSurfaceChromaLocationBottomField = (CFStringRef)@"IOSurfaceChromaLocationBottomField";
const CFStringRef kIOSurfaceChromaLocationTopField = (CFStringRef)@"IOSurfaceChromaLocationTopField";
const CFStringRef kIOSurfaceChromaLocation_Bottom = (CFStringRef)@"Bottom";
const CFStringRef kIOSurfaceChromaLocation_BottomLeft = (CFStringRef)@"BottomLeft";
const CFStringRef kIOSurfaceChromaLocation_Center = (CFStringRef)@"Center";
const CFStringRef kIOSurfaceChromaLocation_DV420 = (CFStringRef)@"DV 4:2:0";
const CFStringRef kIOSurfaceChromaLocation_Left = (CFStringRef)@"Left";
const CFStringRef kIOSurfaceChromaLocation_Top = (CFStringRef)@"Top";
const CFStringRef kIOSurfaceChromaLocation_TopLeft = (CFStringRef)@"TopLeft";
const CFStringRef kIOSurfaceChromaSubsampling = (CFStringRef)@"IOSurfaceChromaSubsampling";
const CFStringRef kIOSurfaceChromaSubsampling_411 = (CFStringRef)@"4:1:1";
const CFStringRef kIOSurfaceChromaSubsampling_420 = (CFStringRef)@"4:2:0";
const CFStringRef kIOSurfaceChromaSubsampling_422 = (CFStringRef)@"4:2:2";
const CFStringRef kIOSurfaceClassName = (CFStringRef)@"IOSurfaceClass";
const CFStringRef kIOSurfaceCleanAperture = (CFStringRef)@"IOSurfaceCleanAperture";
const CFStringRef kIOSurfaceCleanApertureHeight = (CFStringRef)@"Height";
const CFStringRef kIOSurfaceCleanApertureHorizontalOffset = (CFStringRef)@"HorizontalOffset";
const CFStringRef kIOSurfaceCleanApertureVerticalOffset = (CFStringRef)@"VerticalOffset";
const CFStringRef kIOSurfaceCleanApertureWidth = (CFStringRef)@"Width";
const CFStringRef kIOSurfaceClientAddress = (CFStringRef)@"IOSurfaceAddress";
const CFStringRef kIOSurfaceClientAddressOffset = (CFStringRef)@"IOSurfaceAddressOffset";
const CFStringRef kIOSurfaceClientAddressRanges = (CFStringRef)@"IOSurfaceAddressRanges";
const CFStringRef kIOSurfaceClientDirection = (CFStringRef)@"IOSurfaceDirection";
const CFStringRef kIOSurfaceColorPrimaries = (CFStringRef)@"IOSurfaceColorPrimaries";
const CFStringRef kIOSurfaceColorPrimaries_DCI_P3 = (CFStringRef)@"DCI_P3";
const CFStringRef kIOSurfaceColorPrimaries_EBU_3213 = (CFStringRef)@"EBU_3213";
const CFStringRef kIOSurfaceColorPrimaries_ITU_R_2020 = (CFStringRef)@"ITU_R_2020";
const CFStringRef kIOSurfaceColorPrimaries_ITU_R_709_2 = (CFStringRef)@"ITU_R_709_2";
const CFStringRef kIOSurfaceColorPrimaries_JEDEC_P22 = (CFStringRef)@"JEDEC_P22";
const CFStringRef kIOSurfaceColorPrimaries_P3_D65 = (CFStringRef)@"P3_D65";
const CFStringRef kIOSurfaceColorPrimaries_SMPTE_C = (CFStringRef)@"SMPTE_C";
const CFStringRef kIOSurfaceColorSpaceID = (CFStringRef)@"IOSurfaceColorSpaceID";
const CFStringRef kIOSurfaceContentLightLevelInfo = (CFStringRef)@"ContentLightLevelInfo";
const CFStringRef kIOSurfaceCreationProperties = (CFStringRef)@"CreationProperties";
const CFStringRef kIOSurfaceDecoderTimes = (CFStringRef)@"IOSurfaceDecoderTimes";
const CFStringRef kIOSurfaceDefaultAttachments = (CFStringRef)@"IOSurfaceDefaultAttachments";
const CFStringRef kIOSurfaceDefaultBulkAttachments = (CFStringRef)@"IOSurfaceDefaultBulkAttachments";
const CFStringRef kIOSurfaceDisplayDitherCbThresholds = (CFStringRef)@"IOSurfaceDisplayDitherCbThresholds";
const CFStringRef kIOSurfaceDisplayDitherCrThresholds = (CFStringRef)@"IOSurfaceDisplayDitherCrThresholds";
const CFStringRef kIOSurfaceDisplayDitherThresholds = (CFStringRef)@"IOSurfaceDisplayDitherThresholds";
const CFStringRef kIOSurfaceDisplayDitherYThresholds = (CFStringRef)@"IOSurfaceDisplayDitherYThresholds";
const CFStringRef kIOSurfaceDisplayMaskRectangle = (CFStringRef)@"DisplayMaskRectangle";
const CFStringRef kIOSurfaceDisplayMaskRectangle_RectangleHeight = (CFStringRef)@"RectangleHeight";
const CFStringRef kIOSurfaceDisplayMaskRectangle_RectangleLeft = (CFStringRef)@"RectangleLeft";
const CFStringRef kIOSurfaceDisplayMaskRectangle_RectangleTop = (CFStringRef)@"RectangleTop";
const CFStringRef kIOSurfaceDisplayMaskRectangle_RectangleWidth = (CFStringRef)@"RectangleWidth";
const CFStringRef kIOSurfaceDisplayMaskRectangle_ReferenceRasterHeight = (CFStringRef)@"ReferenceRasterHeight";
const CFStringRef kIOSurfaceDisplayMaskRectangle_ReferenceRasterWidth = (CFStringRef)@"ReferenceRasterWidth";
const CFStringRef kIOSurfaceDisplayTimes = (CFStringRef)@"IOSurfaceDisplayTimes";
const CFStringRef kIOSurfaceDolbyVisionRPUData = (CFStringRef)@"DolbyVisionRPUData";
const CFStringRef kIOSurfaceEDRFactor = (CFStringRef)@"IOSurfaceEDRFactor";
const CFStringRef kIOSurfaceEnableStatistics = (CFStringRef)@"IOSurfaceEnableStatistics";
const CFStringRef kIOSurfaceEncoderTimes = (CFStringRef)@"IOSurfaceEncoderTimes";
const CFStringRef kIOSurfaceFieldCount = (CFStringRef)@"IOSurfaceFieldCount";
const CFStringRef kIOSurfaceFieldDetail = (CFStringRef)@"IOSurfaceFieldDetail";
const CFStringRef kIOSurfaceFieldDetail_SpatialFirstLineEarly = (CFStringRef)@"SpatialFirstLineEarly";
const CFStringRef kIOSurfaceFieldDetail_SpatialFirstLineLate = (CFStringRef)@"SpatialFirstLineLate";
const CFStringRef kIOSurfaceFieldDetail_TemporalBottomFirst = (CFStringRef)@"TemporalBottomFirst";
const CFStringRef kIOSurfaceFieldDetail_TemporalTopFirst = (CFStringRef)@"TemporalTopFirst";
const CFStringRef kIOSurfaceGPUGlobalRO = (CFStringRef)@"IOSurfaceGPUGlobalRO";
const CFStringRef kIOSurfaceGPUTimes = (CFStringRef)@"IOSurfaceGPUTimes";
const CFStringRef kIOSurfaceGammaLevel = (CFStringRef)@"IOSurfaceGammaLevel";
const CFStringRef kIOSurfaceHDRImageStatisticsInfoFiltered = (CFStringRef)@"HDRImageStatisticsInfoFiltered";
const CFStringRef kIOSurfaceHDRImageStatisticsInfoRaw = (CFStringRef)@"HDRImageStatisticsInfoRaw";
const CFStringRef kIOSurfaceHDRImageStatisticsInfoTransferFunction = (CFStringRef)@"TransferFunction";
const CFStringRef kIOSurfaceHDRImageStatisticsInfo_Average = (CFStringRef)@"Average";
const CFStringRef kIOSurfaceHDRImageStatisticsInfo_Maximum = (CFStringRef)@"Maximum";
const CFStringRef kIOSurfaceHDRImageStatisticsInfo_Minimum = (CFStringRef)@"Minimum";
const CFStringRef kIOSurfaceHorizontalDisparityAdjustment = (CFStringRef)@"HorizontalDisparityAdjustment";
const CFStringRef kIOSurfaceHostOnly = (CFStringRef)@"IOSurfaceHostOnly";
const CFStringRef kIOSurfaceIsDisplayable = (CFStringRef)@"IsDisplayable";
const CFStringRef kIOSurfaceIsPrivate = (CFStringRef)@"IOSurfaceIsPrivate";
const CFStringRef kIOSurfaceMapCacheAttribute = (CFStringRef)@"IOSurfaceMapCacheAttribute";
const CFStringRef kIOSurfaceMasteringDisplayColorVolume = (CFStringRef)@"MasteringDisplayColorVolume";
const CFStringRef kIOSurfaceMemoryPoolCacheModeSwitchEnabled = (CFStringRef)@"IOSurfaceMemoryPoolCacheModeSwitchEnabled";
const CFStringRef kIOSurfaceMemoryPoolEntitlement = (CFStringRef)@"IOSurfaceMemoryPoolEntitlement";
const CFStringRef kIOSurfaceMemoryPoolSize = (CFStringRef)@"IOSurfaceMemoryPoolSize";
const CFStringRef kIOSurfaceMemoryPoolZeroFillEnabled = (CFStringRef)@"IOSurfaceMemoryPoolZerofillEnabled";
const CFStringRef kIOSurfaceMemoryRegion = (CFStringRef)@"IOSurfaceMemoryRegion";
const CFStringRef kIOSurfaceMetalSharedTexture = (CFStringRef)@"MetalSharedTexture";
const CFStringRef kIOSurfaceNonPurgeable = (CFStringRef)@"IOSurfaceNonPurgeable";
const CFStringRef kIOSurfacePixelAspectRatio = (CFStringRef)@"IOSurfacePixelAspectRatio";
const CFStringRef kIOSurfacePixelAspectRatioHorizontalSpacing = (CFStringRef)@"HorizontalSpacing";
const CFStringRef kIOSurfacePixelAspectRatioVerticalSpacing = (CFStringRef)@"VerticalSpacing";
const CFStringRef kIOSurfacePixelCastingAllowed = (CFStringRef)@"IOSurfacePixelSizeCastingAllowed";
const CFStringRef kIOSurfacePlaneBytesPerCompressedTileHeader = (CFStringRef)@"IOSurfacePlaneBytesPerCompressedTileHeader";
const CFStringRef kIOSurfacePlaneBytesPerRowOfCompressedTileHeaderGroups = (CFStringRef)@"IOSurfacePlaneBytesPerRowOfCompressedTileHeaderGroups";
const CFStringRef kIOSurfacePlaneBytesPerRowOfTileData = (CFStringRef)@"IOSurfacePlaneBytesPerRowOfTileData";
const CFStringRef kIOSurfacePlaneBytesPerTileData = (CFStringRef)@"IOSurfacePlaneBytesPerTileData";
const CFStringRef kIOSurfacePlaneCompressedTileDataRegionOffset = (CFStringRef)@"IOSurfacePlaneCompressedTileDataRegionOffset";
const CFStringRef kIOSurfacePlaneCompressedTileHeaderRegionOffset = (CFStringRef)@"IOSurfacePlaneCompressedTileHeaderRegionOffset";
const CFStringRef kIOSurfacePlaneCompressedTileHeight = (CFStringRef)@"IOSurfacePlaneCompressedTileHeight";
const CFStringRef kIOSurfacePlaneCompressedTileWidth = (CFStringRef)@"IOSurfacePlaneCompressedTileWidth";
const CFStringRef kIOSurfacePlaneCompressionFootprint = (CFStringRef)@"IOSurfacePlaneCompressionFootprint";
const CFStringRef kIOSurfacePlaneCompressionType = (CFStringRef)@"IOSurfacePlaneCompressionType";
const CFStringRef kIOSurfacePlaneDataRegionBytesPerSlice = (CFStringRef)@"IOSurfacePlaneDataRegionBytesPerSlice";
const CFStringRef kIOSurfacePlaneExtendedPixelsOnBottom = (CFStringRef)@"IOSurfacePlaneExtendedPixelsOnBottom";
const CFStringRef kIOSurfacePlaneExtendedPixelsOnLeft = (CFStringRef)@"IOSurfacePlaneExtendedPixelsOnLeft";
const CFStringRef kIOSurfacePlaneExtendedPixelsOnRight = (CFStringRef)@"IOSurfacePlaneExtendedPixelsOnRight";
const CFStringRef kIOSurfacePlaneExtendedPixelsOnTop = (CFStringRef)@"IOSurfacePlaneExtendedPixelsOnTop";
const CFStringRef kIOSurfacePlaneHTPCPredictionSelector = (CFStringRef)@"IOSurfacePlaneHTPCPredictionSelector";
const CFStringRef kIOSurfacePlaneHTPCVerticalHeaderGroupingMode = (CFStringRef)@"IOSurfacePlaneHTPCVerticalHeaderGroupingMode";
const CFStringRef kIOSurfacePlaneHeaderRegionBytesPerSlice = (CFStringRef)@"IOSurfacePlaneHeaderRegionBytesPerSlice";
const CFStringRef kIOSurfacePlaneHeightInCompressedTiles = (CFStringRef)@"IOSurfacePlaneHeightInCompressedTiles";
const CFStringRef kIOSurfacePlaneHorizontalPixelOffsetWithinCompressedTileArray = (CFStringRef)@"IOSurfacePlaneHorizontalPixelOffsetWithinCompressedTileArray";
const CFStringRef kIOSurfacePlaneVerticalPixelOffsetWithinCompressedTileArray = (CFStringRef)@"IOSurfacePlaneVerticalPixelOffsetWithinCompressedTileArray";
const CFStringRef kIOSurfacePlaneWidthInCompressedTiles = (CFStringRef)@"IOSurfacePlaneWidthInCompressedTiles";
const CFStringRef kIOSurfacePreallocPages = (CFStringRef)@"IOSurfacePreallocPages";
const CFStringRef kIOSurfacePrefetchPages = (CFStringRef)@"IOSurfacePrefetchPages";
const CFStringRef kIOSurfacePrefixForUnrecognizedColorPrimariesCodePoint = (CFStringRef)@"ColorPrimaries#";
const CFStringRef kIOSurfacePrefixForUnrecognizedTransferFunctionCodePoint = (CFStringRef)@"TransferFunction#";
const CFStringRef kIOSurfacePrefixForUnrecognizedYCbCrMatrixCodePoint = (CFStringRef)@"YCbCrMatrix#";
const CFStringRef kIOSurfaceProhibitUseCount = (CFStringRef)@"IOSurfaceProhibitUseCount";
const CFStringRef kIOSurfaceProtectionOptions = (CFStringRef)@"IOSurfaceProtectionOptions";
const CFStringRef kIOSurfacePurgeWhenNotInUse = (CFStringRef)@"IOSurfacePurgeWhenNotInUse";
const CFStringRef kIOSurfaceResetDefaultAttachmentsWhenNotInUse = (CFStringRef)@"IOSurfaceResetDefaultAttachmentsWhenNotInUse";
const CFStringRef kIOSurfaceScalerTimes = (CFStringRef)@"IOSurfaceScalerTimes";
const CFStringRef kIOSurfaceSceneIllumination = (CFStringRef)@"SceneIllumination";
const CFStringRef kIOSurfaceSliceCount = (CFStringRef)@"IOSurfaceSliceCount";
const CFStringRef kIOSurfaceSuperbuffer = (CFStringRef)@"IOSurfaceSuperbuffer";
const CFStringRef kIOSurfaceSysMemOnly = (CFStringRef)@"IOSurfaceSysMemOnly";
const CFStringRef kIOSurfaceTimingInfo = (CFStringRef)@"IOSurfaceTimingInfo";
const CFStringRef kIOSurfaceTouchEventTimes = (CFStringRef)@"kIOSurfaceTouchEventTimes";
const CFStringRef kIOSurfaceTransferFunction = (CFStringRef)@"IOSurfaceTransferFunction";
const CFStringRef kIOSurfaceTransferFunction_ARIB_STD_B67_HLG = (CFStringRef)@"ITU_R_2100_HLG";
const CFStringRef kIOSurfaceTransferFunction_ITU_R_2020 = (CFStringRef)@"ITU_R_2020";
const CFStringRef kIOSurfaceTransferFunction_ITU_R_2100_HLG = (CFStringRef)@"ITU_R_2100_HLG";
const CFStringRef kIOSurfaceTransferFunction_ITU_R_709_2 = (CFStringRef)@"ITU_R_709_2";
const CFStringRef kIOSurfaceTransferFunction_Linear = (CFStringRef)@"Linear";
const CFStringRef kIOSurfaceTransferFunction_SMPTE_240M_1995 = (CFStringRef)@"SMPTE_240M_1995";
const CFStringRef kIOSurfaceTransferFunction_SMPTE_ST_2084_PQ = (CFStringRef)@"SMPTE_ST_2084_PQ";
const CFStringRef kIOSurfaceTransferFunction_SMPTE_ST_428_1 = (CFStringRef)@"SMPTE_ST_428_1";
const CFStringRef kIOSurfaceTransferFunction_UseGamma = (CFStringRef)@"UseGamma";
const CFStringRef kIOSurfaceTransferFunction_aYCC = (CFStringRef)@"aYCC";
const CFStringRef kIOSurfaceTransferFunction_sRGB = (CFStringRef)@"IEC_sRGB";
const CFStringRef kIOSurfaceType = (CFStringRef)@"IOSurfaceType";
const CFStringRef kIOSurfaceUseReserve = (CFStringRef)@"IOSurfaceUseReserve";
const CFStringRef kIOSurfaceVersatileSenselArrayPattern = (CFStringRef)@"VersatileSenselArrayPattern";
const CFStringRef kIOSurfaceYCbCrMatrix = (CFStringRef)@"IOSurfaceYCbCrMatrix";
const CFStringRef kIOSurfaceYCbCrMatrix_IPT_String = (CFStringRef)@"IPT";
const CFStringRef kIOSurfaceYCbCrMatrix_ITU_R_2020_String = (CFStringRef)@"ITU_R_2020";
const CFStringRef kIOSurfaceYCbCrMatrix_ITU_R_2100_ICtCp_String = (CFStringRef)@"ITU_R_2100_ICtCp";
const CFStringRef kIOSurfaceYCbCrMatrix_ITU_R_601_4_String = (CFStringRef)@"ITU_R_601_4";
const CFStringRef kIOSurfaceYCbCrMatrix_ITU_R_709_2_String = (CFStringRef)@"ITU_R_709_2";
const CFStringRef kIOSurfaceYCbCrMatrix_Identity_String = (CFStringRef)@"Identity";
const CFStringRef kIOSurfaceYCbCrMatrix_SMPTE_240M_1995_String = (CFStringRef)@"SMPTE_240M_1995";
const char *kIOSurfaceRemoteServiceName = "com.apple.IOSurface.Remote";

/* On the macOS host these are data symbols in __DATA_CONST, not functions
   (dlsym + dladdr: all in one data cluster; calling them traps). */
const CFStringRef IOSurfacePropertyKeyAllocSize = (CFStringRef)@"IOSurfaceAllocSize";
const CFStringRef IOSurfacePropertyKeyWidth = (CFStringRef)@"IOSurfaceWidth";
const CFStringRef IOSurfacePropertyKeyHeight = (CFStringRef)@"IOSurfaceHeight";
const CFStringRef IOSurfacePropertyKeyBytesPerRow = (CFStringRef)@"IOSurfaceBytesPerRow";
const CFStringRef IOSurfacePropertyKeyBytesPerElement = (CFStringRef)@"IOSurfaceBytesPerElement";
const CFStringRef IOSurfacePropertyKeyElementWidth = (CFStringRef)@"IOSurfaceElementWidth";
const CFStringRef IOSurfacePropertyKeyElementHeight = (CFStringRef)@"IOSurfaceElementHeight";
const CFStringRef IOSurfacePropertyKeyOffset = (CFStringRef)@"IOSurfaceOffset";
const CFStringRef IOSurfacePropertyKeyPlaneInfo = (CFStringRef)@"IOSurfacePlaneInfo";
const CFStringRef IOSurfacePropertyKeyPlaneWidth = (CFStringRef)@"IOSurfacePlaneWidth";
const CFStringRef IOSurfacePropertyKeyPlaneHeight = (CFStringRef)@"IOSurfacePlaneHeight";
const CFStringRef IOSurfacePropertyKeyPlaneBytesPerRow = (CFStringRef)@"IOSurfacePlaneBytesPerRow";
const CFStringRef IOSurfacePropertyKeyPlaneBytesPerElement = (CFStringRef)@"IOSurfacePlaneBytesPerElement";
const CFStringRef IOSurfacePropertyKeyPlaneElementWidth = (CFStringRef)@"IOSurfacePlaneElementWidth";
const CFStringRef IOSurfacePropertyKeyPlaneElementHeight = (CFStringRef)@"IOSurfacePlaneElementHeight";
const CFStringRef IOSurfacePropertyKeyPlaneOffset = (CFStringRef)@"IOSurfacePlaneOffset";
const CFStringRef IOSurfacePropertyKeyPlaneSize = (CFStringRef)@"IOSurfacePlaneSize";
const CFStringRef IOSurfacePropertyKeyPlaneBase = (CFStringRef)@"IOSurfacePlaneBase";
const CFStringRef IOSurfacePropertyKeyPixelFormat = (CFStringRef)@"IOSurfacePixelFormat";
const CFStringRef IOSurfacePropertyKeyCacheMode = (CFStringRef)@"IOSurfaceCacheMode";
const CFStringRef IOSurfacePropertyKeyName = (CFStringRef)@"IOSurfaceName";
const CFStringRef IOSurfacePropertyKeyPixelSizeCastingAllowed = (CFStringRef)@"IOSurfacePixelSizeCastingAllowed";
const CFStringRef IOSurfacePropertyKeyProtectionOptions = (CFStringRef)@"IOSurfaceProtectionOptions";
const CFStringRef IOSurfacePropertyAllocSizeKey = (CFStringRef)@"IOSurfaceAllocSize";

#define Z2_ALIGN(v, a) (((size_t)(v) + (a) - 1) & ~((size_t)(a) - 1))
#define Z2_ERR_INVALID ((kern_return_t)0xE00002C2)
#define Z2_PAGE 16384

/* Fallback surfaces can be looked up by ID into a second wrapper sharing the
   same backing bytes, as on Apple where Lookup returns a new IOSurfaceRef
   for the same kernel object. */
typedef struct { unsigned char *buf; size_t size; int refs; uint32_t seed; int32_t useCount; uint32_t readLocks, writeLocks; uint32_t purge; int32_t catUse[2]; } Z2Store;
/* Per-surface state shared by every wrapper of one surface (host-measured:
   timestamps, YCbCr matrix, and a child's seed/locks/category counts are
   visible through all refs of that surface, never through its parent). */
typedef struct Z2Shared {
    int refs;
    uint64_t ts[5];
    uint64_t ycbcr;
    uint32_t cseed, cread, cwrite;
    int32_t ccat[2];
    int mat;
    W8SurfaceVirtIOInfo virtio;
} Z2Shared;
/* Per-allocation state shared by a surface, its wrappers and its children
   (the host global use-count token behind IOSurfaceIsInUse). */
typedef struct Z2Backing {
    int refs;
    int32_t globalUse;
} Z2Backing;

typedef struct __IOSurface {
    CFRuntimeBase _base;
    IOSurfaceID _id;
    size_t _width, _height, _bpe, _bpr, _elemW, _elemH, _offset, _alloc;
    uint32_t _pixfmt;
    uint32_t _seed;
    uint32_t _purge;
    uint32_t _readLocks, _writeLocks;
    uint32_t _subsampling;
    int _cast;
    int32_t _useCount;
    unsigned char *_buf;
    Z2Store *_store;
    CFMutableArrayRef _planeDicts;
    CFMutableDictionaryRef _values;
    uint64_t _kid;
    int _kernel;
    void *_map;
    size_t _mapSize;
    unsigned char *_meta;
    size_t _metaCap;
    uint32_t _metaSeq;
    uint32_t _kplanes;
    int _portCount;
    mach_port_t _ports[4];
    IOSurfaceID _parentID;
    uint32_t _cacheMode;
    uint64_t _prot;
    int _sysMem;
    int _disp;
    int32_t _catUse[2];
    Z2Shared *_shared;
    Z2Backing *_backing;
    int _isChild;
    int _metal;
    uint32_t _tilefmt;
    uint64_t _trace;
    uint32_t _extL, _extR, _extB;
} __IOSurface;

static CFTypeID Z2TypeID(void);
static CFMutableArrayRef Z2Registry(void);
static CFMutableDictionaryRef Z2PortRegistry(void);
static int Z2Valid(IOSurfaceRef s);

static void Z2RegistryRemove(__IOSurface *s);
static void Z2KernelReleaseRef(__IOSurface *s);

static Z2Shared *Z2SharedNew(void) {
    Z2Shared *sh = (Z2Shared *)calloc(1, sizeof(Z2Shared));
    if (sh) sh->refs = 1;
    return sh;
}
static Z2Backing *Z2BackingNew(void) {
    Z2Backing *b = (Z2Backing *)calloc(1, sizeof(Z2Backing));
    if (b) b->refs = 1;
    return b;
}
static void Z2SharedRetain(Z2Shared *sh) { if (sh) __atomic_add_fetch(&sh->refs, 1, __ATOMIC_RELAXED); }
static void Z2BackingRetain(Z2Backing *b) { if (b) __atomic_add_fetch(&b->refs, 1, __ATOMIC_RELAXED); }
static void Z2SharedReleaseOne(Z2Shared *sh) {
    if (sh && __atomic_sub_fetch(&sh->refs, 1, __ATOMIC_ACQ_REL) <= 0) free(sh);
}
static void Z2BackingReleaseOne(Z2Backing *b) {
    if (b && __atomic_sub_fetch(&b->refs, 1, __ATOMIC_ACQ_REL) <= 0) free(b);
}
static void Z2Finalize(CFTypeRef cf) {
    __IOSurface *s = (__IOSurface *)cf;
    Z2RegistryRemove(s);
    if (s->_kernel) Z2KernelReleaseRef(s);
    else if (s->_isChild && s->_kid) Z2KernelReleaseRef(s);
    else if (s->_store) {
        if (__atomic_sub_fetch(&s->_store->refs, 1, __ATOMIC_ACQ_REL) <= 0) { free(s->_store->buf); free(s->_store); }
    } else if (s->_buf && !s->_isChild) free(s->_buf);
    if (s->_planeDicts) CFRelease(s->_planeDicts);
    if (s->_values) CFRelease(s->_values);
    Z2SharedReleaseOne(s->_shared);
    Z2BackingReleaseOne(s->_backing);
}

/* Host: two refs of the same surface are CFEqual and hash alike. */
static Boolean Z2Equal(CFTypeRef a, CFTypeRef b) {
    if (a == b) return true;
    return a && b && ((__IOSurface *)a)->_id == ((__IOSurface *)b)->_id;
}
static CFHashCode Z2Hash(CFTypeRef cf) { return (CFHashCode)((__IOSurface *)cf)->_id; }
/* Host-measured (macOS 26): CFCopyDescription and the ObjC -description both
   print this one format; the address and id are process values, the rest is
   the surface's. */
static CFStringRef Z2CreateDescriptionFlags(IOSurfaceRef ref, uint64_t flags) {
    int valid = Z2Valid(ref);
    __IOSurface *s = valid ? (__IOSurface *)ref : NULL;
    uint32_t pf = s ? s->_pixfmt : 0;
    char pfbuf[16];
    if ((pf >> 24 & 0xff) >= 0x20 && (pf >> 24 & 0xff) < 0x7f &&
        (pf >> 16 & 0xff) >= 0x20 && (pf >> 16 & 0xff) < 0x7f &&
        (pf >> 8 & 0xff) >= 0x20 && (pf >> 8 & 0xff) < 0x7f &&
        (pf & 0xff) >= 0x20 && (pf & 0xff) < 0x7f)
        snprintf(pfbuf, sizeof(pfbuf), "%c%c%c%c", (pf >> 24) & 0xff, (pf >> 16) & 0xff, (pf >> 8) & 0xff, pf & 0xff);
    else
        snprintf(pfbuf, sizeof(pfbuf), "%u", (unsigned)pf);
    const char *name = "";
    char namebuf[128] = "";
    CFTypeRef nv = (s && s->_values) ? CFDictionaryGetValue(s->_values, kIOSurfaceName) : NULL;
    if (nv && CFGetTypeID(nv) == CFStringGetTypeID() &&
        CFStringGetCString((CFStringRef)nv, namebuf, sizeof(namebuf), kCFStringEncodingUTF8)) name = namebuf;
    /* Host-measured (macOS 26): formattedDescription: indents every body
       line by 3 + flags spaces (plus the format's own leading space);
       absurd flags hang the host (excluded). */
    size_t ind = 3 + (size_t)flags;
    if (ind > 4096) ind = 4096;
    char *indent = (char *)malloc(ind + 1);
    if (!indent) return CFSTR("<IOSurface>");
    memset(indent, ' ', ind);
    indent[ind] = 0;
    CFStringRef out = CFStringCreateWithFormat(kCFAllocatorDefault, NULL,
        CFSTR("<IOSurface: %p>\n%s id =  0x%08x \n%s width =  %lu \n%s height =  %lu \n%s pixelFormat =  %4.4s \n%s name =  %s"),
        ref, indent, s ? (unsigned)s->_id : 0, indent, (unsigned long)(s ? s->_width : 0),
        indent, (unsigned long)(s ? s->_height : 0), indent, pfbuf, indent, name);
    free(indent);
    return out;
}
static CFStringRef Z2CreateDescription(IOSurfaceRef ref) { return Z2CreateDescriptionFlags(ref, 0); }
static CFStringRef Z2CopyFormattingDesc(CFTypeRef cf, CFDictionaryRef formatOptions) {
    (void)formatOptions;
    return Z2CreateDescription((IOSurfaceRef)cf);
}
static CFStringRef Z2CopyDebugDesc(CFTypeRef cf) { return Z2CreateDescription((IOSurfaceRef)cf); }
static const CFRuntimeClass Z2SurfaceClass = {
    0, "IOSurface", NULL, NULL, Z2Finalize, Z2Equal, Z2Hash, Z2CopyFormattingDesc, Z2CopyDebugDesc
};

static CFTypeID z2TypeID = _kCFRuntimeNotATypeID;
static pthread_once_t z2Once = PTHREAD_ONCE_INIT;
static void Z2InitType(void) { z2TypeID = _CFRuntimeRegisterClass(&Z2SurfaceClass); }
extern int _CFRuntimeRegisterObjCClass(CFTypeID typeID, uintptr_t cls) __attribute__((weak));
static void Z2RegisterFace(void) {
#if (defined(__EDENOS__) || defined(__RAVYNOS__))
    if (&_CFRuntimeRegisterObjCClass && z2TypeID != _kCFRuntimeNotATypeID) {
        Class cls = objc_getClass("IOSurface");
        if (cls) _CFRuntimeRegisterObjCClass(z2TypeID, (uintptr_t)cls);
    }
#endif
}
static CFTypeID Z2TypeID(void) { pthread_once(&z2Once, Z2InitType); Z2RegisterFace(); return z2TypeID; }

/* Host-proven callable signature (void -> CFTypeID, nonzero, stable,
   distinct from the surface type ID).  NotifierCreate/SetDispatchQueue
   signatures are not exposed by the SDK headers (INFO_NEEDED, F83.md). */
static const CFRuntimeClass Z2NotifierClass = {
    0, "IOSurfaceNotifier", NULL, NULL, NULL, NULL, NULL, NULL, NULL
};
static CFTypeID z2NotifierTypeID = _kCFRuntimeNotATypeID;
static pthread_once_t z2NotifierOnce = PTHREAD_ONCE_INIT;
static void Z2InitNotifierType(void) { z2NotifierTypeID = _CFRuntimeRegisterClass(&Z2NotifierClass); }
CFTypeID IOSurfaceNotifierGetTypeID(void) {
    pthread_once(&z2NotifierOnce, Z2InitNotifierType);
    return z2NotifierTypeID;
}
/* Host-probed (macOS 26): both GetTypeID entry points are callable with
   no arguments, returning nonzero, stable, mutually distinct type IDs. */
static const CFRuntimeClass Z2SharedEventClass = {
    0, "IOSurfaceSharedEvent", NULL, NULL, NULL, NULL, NULL, NULL, NULL
};
static CFTypeID z2SharedEventTypeID = _kCFRuntimeNotATypeID;
static pthread_once_t z2SharedEventOnce = PTHREAD_ONCE_INIT;
static void Z2InitSharedEventType(void) { z2SharedEventTypeID = _CFRuntimeRegisterClass(&Z2SharedEventClass); }
CFTypeID IOSurfaceSharedEventGetTypeID(void) {
    pthread_once(&z2SharedEventOnce, Z2InitSharedEventType);
    return z2SharedEventTypeID;
}
static const CFRuntimeClass Z2WiringAssertionClass = {
    0, "IOSurfaceWiringAssertion", NULL, NULL, NULL, NULL, NULL, NULL, NULL
};
static CFTypeID z2WiringAssertionTypeID = _kCFRuntimeNotATypeID;
static pthread_once_t z2WiringAssertionOnce = PTHREAD_ONCE_INIT;
static void Z2InitWiringAssertionType(void) { z2WiringAssertionTypeID = _CFRuntimeRegisterClass(&Z2WiringAssertionClass); }
CFTypeID IOSurfaceWiringAssertionGetTypeID(void) {
    pthread_once(&z2WiringAssertionOnce, Z2InitWiringAssertionType);
    return z2WiringAssertionTypeID;
}

static pthread_mutex_t z2RegLock = PTHREAD_MUTEX_INITIALIZER;
static CFMutableArrayRef Z2Registry(void) {
    static CFMutableArrayRef a = NULL;
    if (!a) {
        static const CFArrayCallBacks kNoRetain = {0, NULL, NULL, NULL, NULL};
        a = CFArrayCreateMutable(kCFAllocatorDefault, 0, &kNoRetain);
    }
    return a;
}
/* Host: create, lookup and release are safe from several threads at once;
   the registry array is not, so every access holds z2RegLock. */
static void Z2RegistryAdd(__IOSurface *s) {
    pthread_mutex_lock(&z2RegLock);
    CFArrayAppendValue(Z2Registry(), s);
    pthread_mutex_unlock(&z2RegLock);
}
static int Z2RegistryHas(__IOSurface *s) {
    pthread_mutex_lock(&z2RegLock);
    CFIndex n = CFArrayGetCount(Z2Registry());
    int found = 0;
    for (CFIndex i = 0; i < n; i++)
        if ((IOSurfaceRef)CFArrayGetValueAtIndex(Z2Registry(), i) == s) { found = 1; break; }
    pthread_mutex_unlock(&z2RegLock);
    return found;
}
static __IOSurface *Z2RegistryFind(IOSurfaceID id) {
    pthread_mutex_lock(&z2RegLock);
    __IOSurface *found = NULL;
    CFIndex n = CFArrayGetCount(Z2Registry());
    for (CFIndex i = 0; i < n; i++) {
        __IOSurface *s = (__IOSurface *)CFArrayGetValueAtIndex(Z2Registry(), i);
        if (s->_id == id) { found = (__IOSurface *)CFRetain(s); break; }
    }
    pthread_mutex_unlock(&z2RegLock);
    return found;
}
static CFMutableDictionaryRef Z2PortRegistry(void) {
    static CFMutableDictionaryRef d = NULL;
    if (!d) d = CFDictionaryCreateMutable(kCFAllocatorDefault, 0, &kCFTypeDictionaryKeyCallBacks, &kCFTypeDictionaryValueCallBacks);
    return d;
}
/* Host: IDs are unique even when several threads create at once. */
static IOSurfaceID Z2NextID(void) {
    static IOSurfaceID next = 1;
    return __atomic_fetch_add(&next, 1, __ATOMIC_RELAXED);
}
/* Host-measured: the trace ID is nonzero, stable per surface, distinct
   between surfaces, shared by every ref of one surface, and never equal
   to the surface ID. */
static uint64_t Z2NextTraceFor(IOSurfaceID id) {
    static uint64_t next = 1;
    uint64_t t;
    do { t = __atomic_fetch_add(&next, 1, __ATOMIC_RELAXED); } while (t == 0 || t == (uint64_t)id);
    return t;
}
static long long Z2Num(CFDictionaryRef d, CFStringRef k, long long def) {
    CFTypeRef v = d ? CFDictionaryGetValue(d, k) : NULL;
    long long out = def;
    if (v && CFGetTypeID(v) == CFNumberGetTypeID()) CFNumberGetValue(v, kCFNumberLongLongType, &out);
    return out;
}
/* Host-measured: boolean creation keys count only CFBoolean values;
   numbers and strings are ignored (the default applies). */
static int Z2Bool(CFDictionaryRef d, CFStringRef k, int def) {
    CFTypeRef v = d ? CFDictionaryGetValue(d, k) : NULL;
    if (v && CFGetTypeID(v) == CFBooleanGetTypeID()) return CFBooleanGetValue(v);
    return def;
}
/* Host-measured: before the first CopyValue/CopyAllValues read, set values
   pass through a serializer; non-serializable CF types (null, date, uuid,
   url, a surface itself) become a placeholder string naming the CF typeID.
   Containers are converted element-wise; sets pass through untouched. */
static CFTypeRef Z2SerVal(CFTypeRef v) {
    if (!v) return NULL;
    CFTypeID t = CFGetTypeID(v);
    if (t == CFStringGetTypeID() || t == CFNumberGetTypeID() || t == CFBooleanGetTypeID() ||
        t == CFDataGetTypeID() || t == CFSetGetTypeID()) return (CFTypeRef)CFRetain(v);
    if (t == CFArrayGetTypeID()) {
        CFMutableArrayRef a = CFArrayCreateMutable(kCFAllocatorDefault, 0, &kCFTypeArrayCallBacks);
        if (!a) return (CFTypeRef)CFRetain(v);
        for (CFIndex i = 0; i < CFArrayGetCount((CFArrayRef)v); i++) {
            CFTypeRef e = Z2SerVal(CFArrayGetValueAtIndex((CFArrayRef)v, i));
            if (e) { CFArrayAppendValue(a, e); CFRelease(e); }
        }
        return (CFTypeRef)a;
    }
    if (t == CFDictionaryGetTypeID()) {
        /* Host-measured (F97): keys serialize like values, so a date/uuid/
           url/null key becomes the placeholder string, not the raw key. */
        CFMutableDictionaryRef d = CFDictionaryCreateMutable(kCFAllocatorDefault, 0, &kCFTypeDictionaryKeyCallBacks, &kCFTypeDictionaryValueCallBacks);
        if (!d) return (CFTypeRef)CFRetain(v);
        CFIndex cnt = CFDictionaryGetCount((CFDictionaryRef)v);
        const void **keys = (const void **)malloc(sizeof(void *) * (cnt ? cnt : 1));
        const void **vals = (const void **)malloc(sizeof(void *) * (cnt ? cnt : 1));
        if (keys && vals) {
            CFDictionaryGetKeysAndValues((CFDictionaryRef)v, keys, vals);
            for (CFIndex i = 0; i < cnt; i++) {
                CFTypeRef sk = Z2SerVal((CFTypeRef)keys[i]);
                CFTypeRef e = Z2SerVal((CFTypeRef)vals[i]);
                if (sk && e) CFDictionarySetValue(d, sk, e);
                if (sk) CFRelease(sk);
                if (e) CFRelease(e);
            }
        }
        free(keys); free(vals);
        return (CFTypeRef)d;
    }
    return (CFTypeRef)CFStringCreateWithFormat(NULL, NULL,
        CFSTR("<string>typeID 0x%lx not serializable</string>"), (unsigned long)t);
}
/* Host-measured (F97): a stored value is dropped (creation fails) when any
   nested dictionary key is not string/null/date/uuid/url/surface, or when
   container nesting exceeds the limit (62 from a value root, 63 from the
   creation dictionary root).  Scalars never fail on depth. */
static int Z2ValOKD(CFTypeRef v, int depth, int maxDepth) {
    if (!v) return 1;
    CFTypeID t = CFGetTypeID(v);
    if (t == CFArrayGetTypeID()) {
        if (depth > maxDepth) return 0;
        for (CFIndex i = 0; i < CFArrayGetCount((CFArrayRef)v); i++)
            if (!Z2ValOKD(CFArrayGetValueAtIndex((CFArrayRef)v, i), depth + 1, maxDepth)) return 0;
        return 1;
    }
    if (t == CFSetGetTypeID()) {
        if (depth > maxDepth) return 0;
        CFIndex cnt = CFSetGetCount((CFSetRef)v);
        const void **vals = (const void **)malloc(sizeof(void *) * (cnt ? cnt : 1));
        int ok = 1;
        if (vals) {
            CFSetGetValues((CFSetRef)v, vals);
            for (CFIndex i = 0; i < cnt && ok; i++) ok = Z2ValOKD((CFTypeRef)vals[i], depth + 1, maxDepth);
        }
        free(vals);
        return ok;
    }
    if (t == CFDictionaryGetTypeID()) {
        if (depth > maxDepth) return 0;
        CFIndex cnt = CFDictionaryGetCount((CFDictionaryRef)v);
        const void **keys = (const void **)malloc(sizeof(void *) * (cnt ? cnt : 1));
        const void **vals = (const void **)malloc(sizeof(void *) * (cnt ? cnt : 1));
        int ok = 1;
        if (keys && vals) {
            CFDictionaryGetKeysAndValues((CFDictionaryRef)v, keys, vals);
            for (CFIndex i = 0; i < cnt && ok; i++) {
                CFTypeID kt = keys[i] ? CFGetTypeID((CFTypeRef)keys[i]) : 0;
                ok = kt == CFStringGetTypeID() || kt == CFNullGetTypeID() || kt == CFDateGetTypeID() ||
                    kt == CFUUIDGetTypeID() || kt == CFURLGetTypeID() || kt == Z2TypeID();
                if (ok) ok = Z2ValOKD((CFTypeRef)vals[i], depth + 1, maxDepth);
            }
        }
        free(keys); free(vals);
        return ok;
    }
    return 1;
}
static int Z2ValOK(CFTypeRef v) { return Z2ValOKD(v, 1, 62); }
/* Host-measured: HorizontalDisparityAdjustment stores an SInt32 number of
   the (int16_t) truncation of the numeric value.  The double conversion
   saturates like arm64 fcvtzs: positive overflow and +inf give INT64_MAX
   (int16 -1), negative overflow and -inf give INT64_MIN (int16 0), and NaN
   gives 0. */
static CFNumberRef Z2HDANumber(CFTypeRef v) {
    long long ll = -1;
    if (!v || CFGetTypeID(v) != CFNumberGetTypeID()) return NULL;
    CFNumberType nt = CFNumberGetType(v);
    if (nt == kCFNumberFloatType || nt == kCFNumberFloat64Type || nt == kCFNumberFloat32Type) {
        double d = 0;
        if (CFNumberGetValue(v, kCFNumberDoubleType, &d)) {
            if (d != d) ll = 0;
            else if (d >= 9223372036854775808.0) ll = 9223372036854775807LL;
            else if (d <= -9223372036854775808.0) ll = (-9223372036854775807LL - 1);
            else ll = (long long)d;
        }
    } else {
        CFNumberGetValue(v, kCFNumberLongLongType, &ll);
    }
    int32_t t = (int32_t)(int16_t)ll;
    return CFNumberCreate(kCFAllocatorDefault, kCFNumberSInt32Type, &t);
}
static int Z2HasNumber(CFDictionaryRef d, CFStringRef k, long long *out) {
    CFTypeRef v = d ? CFDictionaryGetValue(d, k) : NULL;
    if (!v || CFGetTypeID(v) != CFNumberGetTypeID()) return 0;
    if (out) CFNumberGetValue(v, kCFNumberLongLongType, out);
    return 1;
}
static int Z2Valid(IOSurfaceRef s) {
    if (s == NULL) return 0;
    return Z2RegistryHas((__IOSurface *)s);
}
/* Fallback wrappers of the same surface share state through Z2Store, like
   the kernel object behind several IOSurfaceRefs on Apple. */
static uint32_t *Z2SeedP(__IOSurface *s) {
    if (s->_isChild && s->_shared) return &s->_shared->cseed;
    return s->_store ? &s->_store->seed : &s->_seed;
}
static uint32_t *Z2ReadP(__IOSurface *s) {
    if (s->_isChild && s->_shared) return &s->_shared->cread;
    return s->_store ? &s->_store->readLocks : &s->_readLocks;
}
static uint32_t *Z2WriteP(__IOSurface *s) {
    if (s->_isChild && s->_shared) return &s->_shared->cwrite;
    return s->_store ? &s->_store->writeLocks : &s->_writeLocks;
}
/* Purgeability belongs to the shared allocation: a child shares its
   parent's purge state (host-measured), unlike seed and locks. */
static uint32_t *Z2PurgeP(__IOSurface *s) { return s->_store ? &s->_store->purge : &s->_purge; }

static io_connect_t z2Conn = 0;
static pid_t z2ConnPid = 0;
#ifndef kIOMainPortDefault
#define kIOMainPortDefault kIOMasterPortDefault
#endif
static io_connect_t Z2Conn(void) {
    pid_t pid = getpid();
    if (z2Conn && pid == z2ConnPid) return z2Conn;
    if (z2Conn) { mach_port_deallocate(mach_task_self(), z2Conn); z2Conn = 0; z2ConnPid = 0; }
    io_service_t svc = IOServiceGetMatchingService(kIOMainPortDefault, IOServiceMatching("IOSurfaceRoot"));
    if (!svc) svc = IORegistryEntryFromPath(kIOMainPortDefault, "IOService:/IOResources/IOSurfaceRoot");
    if (!svc) return 0;
    kern_return_t kr = IOServiceOpen(svc, mach_task_self(), 0, &z2Conn);
    IOObjectRelease(svc);
    if (kr != KERN_SUCCESS) { z2Conn = 0; return 0; }
    z2ConnPid = pid;
    return z2Conn;
}
static void Z2RegistryRemove(__IOSurface *s) {
    pthread_mutex_lock(&z2RegLock);
    CFMutableArrayRef reg = Z2Registry();
    CFIndex n = CFArrayGetCount(reg);
    for (CFIndex i = 0; i < n; i++) {
        if ((__IOSurface *)CFArrayGetValueAtIndex(reg, i) == s) { CFArrayRemoveValueAtIndex(reg, i); break; }
    }
    pthread_mutex_unlock(&z2RegLock);
}
struct Z2MapEnt { uint64_t kid; void *addr; size_t size; int refs; };
static struct Z2MapEnt z2Maps[64];
static int z2MapCount = 0;
static struct Z2MapEnt *Z2MapFind(uint64_t kid) {
    for (int i = 0; i < z2MapCount; i++) if (z2Maps[i].kid == kid) return &z2Maps[i];
    return NULL;
}
static int Z2KernelMap(__IOSurface *s) {
    if (!s->_kid) return 0;
    pthread_mutex_lock(&z2RegLock);
    struct Z2MapEnt *e = Z2MapFind(s->_kid);
    if (e) {
        e->refs++;
        s->_map = e->addr;
        s->_mapSize = e->size;
        s->_buf = (unsigned char *)e->addr;
        pthread_mutex_unlock(&z2RegLock);
        return 1;
    }
    pthread_mutex_unlock(&z2RegLock);
    io_connect_t c = Z2Conn();
    if (!c) return 0;
    mach_vm_address_t addr = 0;
    mach_vm_size_t sz = 0;
    if (IOConnectMapMemory64(c, (uint32_t)s->_kid, mach_task_self(), &addr, &sz, kIOMapAnywhere) != KERN_SUCCESS) return 0;
    s->_map = (void *)addr;
    s->_mapSize = (size_t)sz;
    s->_buf = (unsigned char *)addr;
    pthread_mutex_lock(&z2RegLock);
    if (z2MapCount < 64) {
        e = &z2Maps[z2MapCount++];
        e->kid = s->_kid; e->addr = (void *)addr; e->size = (size_t)sz; e->refs = 1;
    }
    pthread_mutex_unlock(&z2RegLock);
    return 1;
}
static void Z2KernelReleaseRef(__IOSurface *s) {
    io_connect_t c = (z2Conn && z2ConnPid == getpid()) ? z2Conn : 0;
    int lastMap = 0;
    void *mapAddr = s->_map;
    pthread_mutex_lock(&z2RegLock);
    struct Z2MapEnt *e = Z2MapFind(s->_kid);
    if (e) {
        if (--e->refs <= 0) {
            lastMap = 1;
            mapAddr = e->addr;
            *e = z2Maps[--z2MapCount];
        }
    }
    pthread_mutex_unlock(&z2RegLock);
    if (c) {
        if (lastMap && mapAddr) IOConnectUnmapMemory64(c, (uint32_t)s->_kid, mach_task_self(), (mach_vm_address_t)mapAddr);
        uint64_t in = s->_kid;
        IOConnectCallScalarMethod(c, kW8SelRelease, &in, 1, NULL, NULL);
    }
    s->_map = NULL;
    s->_buf = NULL;
}
/* Cross-process metadata.  The W8 kernel surface (W8IOSurfaceABI.h) carries
   only scalar top-level info, so the plane dictionaries, attachments and
   purge state are mirrored in one page appended to the shared allocation.
   Any mapped process reads and writes it; an atomic word serializes
   writers.  This is Eden-private, like the W8 ABI itself. */
#define Z2_META_MAGIC 0x4636324Du
#define Z2_META_VERSION 1u
typedef struct {
    uint32_t magic, version;
    volatile uint32_t lock, seq;
    uint32_t planesLen, valuesLen;
    uint32_t purge, reserved;
} Z2MetaHdr;
static size_t Z2MetaRoom(__IOSurface *s) { return s->_metaCap - sizeof(Z2MetaHdr); }
static unsigned char *Z2MetaPayload(Z2MetaHdr *h) { return (unsigned char *)(h + 1); }
static Z2MetaHdr *Z2MetaAt(__IOSurface *s) {
    if (!s->_meta || s->_metaCap < sizeof(Z2MetaHdr)) return NULL;
    Z2MetaHdr *h = (Z2MetaHdr *)s->_meta;
    if (h->magic != Z2_META_MAGIC || h->version != Z2_META_VERSION) return NULL;
    return h;
}
static int Z2MetaLock(Z2MetaHdr *h) {
    for (int i = 0; i < 1000000; i++) {
        uint32_t z = 0;
        if (__atomic_compare_exchange_n(&h->lock, &z, 1, 0, __ATOMIC_ACQUIRE, __ATOMIC_RELAXED)) return 1;
    }
    return 0;
}
static void Z2MetaUnlock(Z2MetaHdr *h) { __atomic_store_n(&h->lock, 0, __ATOMIC_RELEASE); }
/* The meta payload is a binary plist, which cannot hold CFNull, sets,
   dates, uuids, urls or non-string dict keys.  Values are re-encoded into
   plist-safe tagged containers (and decoded on read) so a stored CFNull
   neither warns in CFPropertyListCreateData nor aborts the whole sync,
   and readers in other processes see the stored types exactly. */
static CFMutableDictionaryRef Z2MetaTag(const char *tag, CFTypeRef val) {
    CFMutableDictionaryRef d = CFDictionaryCreateMutable(kCFAllocatorDefault, 0, &kCFTypeDictionaryKeyCallBacks, &kCFTypeDictionaryValueCallBacks);
    if (!d) return NULL;
    CFStringRef tk = CFStringCreateWithCString(kCFAllocatorDefault, "__EdenMetaType__", kCFStringEncodingUTF8);
    CFStringRef tv = CFStringCreateWithCString(kCFAllocatorDefault, tag, kCFStringEncodingUTF8);
    CFStringRef vk = CFStringCreateWithCString(kCFAllocatorDefault, "v", kCFStringEncodingUTF8);
    if (tk && tv) CFDictionarySetValue(d, tk, tv);
    if (vk && val) CFDictionarySetValue(d, vk, val);
    if (tk) CFRelease(tk); if (tv) CFRelease(tv); if (vk) CFRelease(vk);
    return d;
}
static CFTypeRef Z2MetaEnc(CFTypeRef v, int depth) {
    if (!v) return NULL;
    if (v == kCFNull) { CFMutableDictionaryRef d = Z2MetaTag("null", NULL); return d ? (CFTypeRef)d : (CFTypeRef)CFRetain(v); }
    CFTypeID t = CFGetTypeID(v);
    if (t == CFStringGetTypeID() || t == CFBooleanGetTypeID() || t == CFDataGetTypeID())
        return (CFTypeRef)CFRetain(v);
    if (t == CFNumberGetTypeID()) {
        /* Host-measured (F97): NaN/inf/-0.0 round-trip the meta sync, so
           encode them bit-exact instead of relying on the plist writer. */
        double dv = 0;
        if (CFNumberGetValue((CFNumberRef)v, kCFNumberDoubleType, &dv) &&
            (isnan(dv) || isinf(dv) || (dv == 0 && signbit(dv)))) {
            uint64_t bits = 0;
            memcpy(&bits, &dv, sizeof(bits));
            CFDataRef data = CFDataCreate(kCFAllocatorDefault, (const UInt8 *)&bits, sizeof(bits));
            CFMutableDictionaryRef d = data ? Z2MetaTag("numd", data) : NULL;
            if (data) CFRelease(data);
            if (d) return (CFTypeRef)d;
        }
        return (CFTypeRef)CFRetain(v);
    }
    if (depth > 128) return Z2SerVal(v);
    if (t == CFArrayGetTypeID()) {
        CFMutableArrayRef a = CFArrayCreateMutable(kCFAllocatorDefault, 0, &kCFTypeArrayCallBacks);
        if (!a) return (CFTypeRef)CFRetain(v);
        for (CFIndex i = 0; i < CFArrayGetCount((CFArrayRef)v); i++) {
            CFTypeRef e = Z2MetaEnc(CFArrayGetValueAtIndex((CFArrayRef)v, i), depth + 1);
            if (e) { CFArrayAppendValue(a, e); CFRelease(e); }
        }
        return (CFTypeRef)a;
    }
    if (t == CFDictionaryGetTypeID()) {
        CFMutableArrayRef pairs = CFArrayCreateMutable(kCFAllocatorDefault, 0, &kCFTypeArrayCallBacks);
        CFMutableDictionaryRef d = Z2MetaTag("dict", pairs);
        if (pairs) CFRelease(pairs);
        if (!d) return (CFTypeRef)CFRetain(v);
        CFIndex cnt = CFDictionaryGetCount((CFDictionaryRef)v);
        const void **keys = (const void **)malloc(sizeof(void *) * (cnt ? cnt : 1));
        const void **vals = (const void **)malloc(sizeof(void *) * (cnt ? cnt : 1));
        if (keys && vals) {
            CFMutableArrayRef rp = (CFMutableArrayRef)CFDictionaryGetValue(d, CFSTR("v"));
            CFDictionaryGetKeysAndValues((CFDictionaryRef)v, keys, vals);
            for (CFIndex i = 0; i < cnt; i++) {
                CFTypeRef ek = Z2MetaEnc((CFTypeRef)keys[i], depth + 1);
                CFTypeRef ev = Z2MetaEnc((CFTypeRef)vals[i], depth + 1);
                if (ek && ev) {
                    CFMutableArrayRef pair = CFArrayCreateMutable(kCFAllocatorDefault, 0, &kCFTypeArrayCallBacks);
                    if (pair) { CFArrayAppendValue(pair, ek); CFArrayAppendValue(pair, ev); CFArrayAppendValue(rp, pair); CFRelease(pair); }
                }
                if (ek) CFRelease(ek); if (ev) CFRelease(ev);
            }
        }
        free(keys); free(vals);
        return (CFTypeRef)d;
    }
    if (t == CFSetGetTypeID()) {
        CFMutableArrayRef a = CFArrayCreateMutable(kCFAllocatorDefault, 0, &kCFTypeArrayCallBacks);
        CFMutableDictionaryRef d = Z2MetaTag("set", a);
        if (a) CFRelease(a);
        if (!d) return Z2SerVal(v);
        CFMutableArrayRef ra = (CFMutableArrayRef)CFDictionaryGetValue(d, CFSTR("v"));
        CFIndex cnt = CFSetGetCount((CFSetRef)v);
        const void **vals = (const void **)malloc(sizeof(void *) * (cnt ? cnt : 1));
        if (vals) {
            CFSetGetValues((CFSetRef)v, vals);
            for (CFIndex i = 0; i < cnt; i++) {
                CFTypeRef e = Z2MetaEnc((CFTypeRef)vals[i], depth + 1);
                if (e) { CFArrayAppendValue(ra, e); CFRelease(e); }
            }
        }
        free(vals);
        return (CFTypeRef)d;
    }
    if (t == CFDateGetTypeID()) {
        double dv = CFDateGetAbsoluteTime((CFDateRef)v);
        CFNumberRef n = CFNumberCreate(kCFAllocatorDefault, kCFNumberDoubleType, &dv);
        CFMutableDictionaryRef d = Z2MetaTag("date", n);
        if (n) CFRelease(n);
        return d ? (CFTypeRef)d : Z2SerVal(v);
    }
    if (t == CFUUIDGetTypeID()) {
        CFUUIDBytes b = CFUUIDGetUUIDBytes((CFUUIDRef)v);
        CFDataRef data = CFDataCreate(kCFAllocatorDefault, (const UInt8 *)&b, 16);
        CFMutableDictionaryRef d = Z2MetaTag("uuid", data);
        if (data) CFRelease(data);
        return d ? (CFTypeRef)d : Z2SerVal(v);
    }
    if (t == CFURLGetTypeID()) {
        CFMutableDictionaryRef d = Z2MetaTag("url", CFURLGetString((CFURLRef)v));
        return d ? (CFTypeRef)d : Z2SerVal(v);
    }
    return Z2SerVal(v);
}
static CFTypeRef Z2MetaDec(CFTypeRef v, int depth) {
    if (!v || depth > 128) return v ? (CFTypeRef)CFRetain(v) : NULL;
    CFTypeID t = CFGetTypeID(v);
    if (t == CFArrayGetTypeID()) {
        CFMutableArrayRef a = CFArrayCreateMutable(kCFAllocatorDefault, 0, &kCFTypeArrayCallBacks);
        if (!a) return (CFTypeRef)CFRetain(v);
        for (CFIndex i = 0; i < CFArrayGetCount((CFArrayRef)v); i++) {
            CFTypeRef e = Z2MetaDec(CFArrayGetValueAtIndex((CFArrayRef)v, i), depth + 1);
            if (e) { CFArrayAppendValue(a, e); CFRelease(e); }
        }
        return (CFTypeRef)a;
    }
    if (t != CFDictionaryGetTypeID()) return (CFTypeRef)CFRetain(v);
    CFTypeRef tv = CFDictionaryGetValue((CFDictionaryRef)v, CFSTR("__EdenMetaType__"));
    CFTypeRef val = CFDictionaryGetValue((CFDictionaryRef)v, CFSTR("v"));
    if (!tv || CFGetTypeID(tv) != CFStringGetTypeID()) return (CFTypeRef)CFRetain(v);
    char tag[16] = "";
    if (!CFStringGetCString((CFStringRef)tv, tag, sizeof(tag), kCFStringEncodingUTF8)) return (CFTypeRef)CFRetain(v);
    if (!strcmp(tag, "null")) return (CFTypeRef)CFRetain(kCFNull);
    if (!strcmp(tag, "numd") && val && CFGetTypeID(val) == CFDataGetTypeID() && CFDataGetLength((CFDataRef)val) == (CFIndex)sizeof(uint64_t)) {
        uint64_t bits = 0; double dv = 0;
        memcpy(&bits, CFDataGetBytePtr((CFDataRef)val), sizeof(bits));
        memcpy(&dv, &bits, sizeof(dv));
        CFNumberRef n = CFNumberCreate(kCFAllocatorDefault, kCFNumberDoubleType, &dv);
        return n ? (CFTypeRef)n : (CFTypeRef)CFRetain(v);
    }
    if (!strcmp(tag, "dict") && val && CFGetTypeID(val) == CFArrayGetTypeID()) {
        CFMutableDictionaryRef d = CFDictionaryCreateMutable(kCFAllocatorDefault, 0, &kCFTypeDictionaryKeyCallBacks, &kCFTypeDictionaryValueCallBacks);
        if (!d) return (CFTypeRef)CFRetain(v);
        for (CFIndex i = 0; i < CFArrayGetCount((CFArrayRef)val); i++) {
            CFTypeRef pair = CFArrayGetValueAtIndex((CFArrayRef)val, i);
            if (!pair || CFGetTypeID(pair) != CFArrayGetTypeID() || CFArrayGetCount((CFArrayRef)pair) != 2) continue;
            CFTypeRef k = Z2MetaDec(CFArrayGetValueAtIndex((CFArrayRef)pair, 0), depth + 1);
            CFTypeRef e = Z2MetaDec(CFArrayGetValueAtIndex((CFArrayRef)pair, 1), depth + 1);
            if (k && e) CFDictionarySetValue(d, k, e);
            if (k) CFRelease(k); if (e) CFRelease(e);
        }
        return (CFTypeRef)d;
    }
    if (!strcmp(tag, "set") && val && CFGetTypeID(val) == CFArrayGetTypeID()) {
        CFMutableSetRef sset = CFSetCreateMutable(kCFAllocatorDefault, 0, &kCFTypeSetCallBacks);
        if (!sset) return (CFTypeRef)CFRetain(v);
        for (CFIndex i = 0; i < CFArrayGetCount((CFArrayRef)val); i++) {
            CFTypeRef e = Z2MetaDec(CFArrayGetValueAtIndex((CFArrayRef)val, i), depth + 1);
            if (e) { CFSetAddValue(sset, e); CFRelease(e); }
        }
        return (CFTypeRef)sset;
    }
    if (!strcmp(tag, "date") && val && CFGetTypeID(val) == CFNumberGetTypeID()) {
        double dv = 0; CFNumberGetValue(val, kCFNumberDoubleType, &dv);
        CFDateRef dr = CFDateCreate(kCFAllocatorDefault, dv);
        return dr ? (CFTypeRef)dr : (CFTypeRef)CFRetain(v);
    }
    if (!strcmp(tag, "uuid") && val && CFGetTypeID(val) == CFDataGetTypeID() && CFDataGetLength((CFDataRef)val) == 16) {
        CFUUIDBytes b; memset(&b, 0, sizeof(b)); memcpy(&b, CFDataGetBytePtr((CFDataRef)val), 16);
        CFUUIDRef u = CFUUIDCreateFromUUIDBytes(kCFAllocatorDefault, b);
        return u ? (CFTypeRef)u : (CFTypeRef)CFRetain(v);
    }
    if (!strcmp(tag, "url") && val && CFGetTypeID(val) == CFStringGetTypeID()) {
        CFURLRef u = CFURLCreateWithString(kCFAllocatorDefault, (CFStringRef)val, NULL);
        return u ? (CFTypeRef)u : (CFTypeRef)CFRetain(v);
    }
    return (CFTypeRef)CFRetain(v);
}
static void Z2MetaWrite(__IOSurface *s) {
    Z2MetaHdr *h = Z2MetaAt(s);
    if (!h) return;
    CFTypeRef encP = s->_planeDicts ? Z2MetaEnc((CFTypeRef)s->_planeDicts, 0) : NULL;
    CFTypeRef encV = s->_values ? Z2MetaEnc((CFTypeRef)s->_values, 0) : NULL;
    CFDataRef pd = encP ? CFPropertyListCreateData(kCFAllocatorDefault, encP, kCFPropertyListBinaryFormat_v1_0, 0, NULL) : NULL;
    CFDataRef vd = encV ? CFPropertyListCreateData(kCFAllocatorDefault, encV, kCFPropertyListBinaryFormat_v1_0, 0, NULL) : NULL;
    if (encP) CFRelease(encP);
    if (encV) CFRelease(encV);
    if (!vd) { if (pd) CFRelease(pd); return; }
    size_t pl = pd ? (size_t)CFDataGetLength(pd) : 0;
    size_t vl = (size_t)CFDataGetLength(vd);
    if (pl + vl > Z2MetaRoom(s) || !Z2MetaLock(h)) { CFRelease(vd); if (pd) CFRelease(pd); return; }
    h->planesLen = (uint32_t)pl;
    h->valuesLen = (uint32_t)vl;
    if (pl) memcpy(Z2MetaPayload(h), CFDataGetBytePtr(pd), pl);
    memcpy(Z2MetaPayload(h) + pl, CFDataGetBytePtr(vd), vl);
    __atomic_add_fetch(&h->seq, 1, __ATOMIC_RELEASE);
    s->_metaSeq = h->seq;
    Z2MetaUnlock(h);
    CFRelease(vd);
    if (pd) CFRelease(pd);
}
static void Z2MetaSetPurge(__IOSurface *s, uint32_t p) {
    Z2MetaHdr *h = Z2MetaAt(s);
    if (!h || !Z2MetaLock(h)) return;
    h->purge = p;
    __atomic_add_fetch(&h->seq, 1, __ATOMIC_RELEASE);
    s->_metaSeq = h->seq;
    Z2MetaUnlock(h);
}
static void Z2MetaCopyDict(const void *key, const void *value, void *ctx) {
    CFDictionarySetValue((CFMutableDictionaryRef)ctx, key, value);
}
static void Z2MetaRead(__IOSurface *s) {
    Z2MetaHdr *h = Z2MetaAt(s);
    if (!h || __atomic_load_n(&h->seq, __ATOMIC_ACQUIRE) == s->_metaSeq) return;
    if (!Z2MetaLock(h)) return;
    uint32_t seq = h->seq, pl = h->planesLen, vl = h->valuesLen, purge = h->purge;
    if ((size_t)pl + vl > Z2MetaRoom(s)) { Z2MetaUnlock(h); return; }
    unsigned char *tmp = malloc((size_t)pl + vl + 1);
    if (!tmp) { Z2MetaUnlock(h); return; }
    memcpy(tmp, Z2MetaPayload(h), (size_t)pl + vl);
    Z2MetaUnlock(h);
    if (seq != s->_metaSeq) {
        if (pl) {
            CFDataRef d = CFDataCreate(kCFAllocatorDefault, tmp, pl);
            CFPropertyListRef list = d ? CFPropertyListCreateWithData(kCFAllocatorDefault, d, kCFPropertyListMutableContainers, NULL, NULL) : NULL;
            CFTypeRef decoded = list ? Z2MetaDec(list, 0) : NULL;
            if (decoded && CFGetTypeID(decoded) == CFArrayGetTypeID() && s->_planeDicts) {
                CFArrayRef a = (CFArrayRef)decoded;
                CFArrayRemoveAllValues(s->_planeDicts);
                for (CFIndex i = 0; i < CFArrayGetCount(a); i++) CFArrayAppendValue(s->_planeDicts, CFArrayGetValueAtIndex(a, i));
            }
            if (decoded) CFRelease(decoded);
            if (list) CFRelease(list);
            if (d) CFRelease(d);
        }
        if (vl) {
            CFDataRef d = CFDataCreate(kCFAllocatorDefault, tmp + pl, vl);
            CFPropertyListRef list = d ? CFPropertyListCreateWithData(kCFAllocatorDefault, d, kCFPropertyListMutableContainers, NULL, NULL) : NULL;
            CFTypeRef decoded = list ? Z2MetaDec(list, 0) : NULL;
            if (decoded && CFGetTypeID(decoded) == CFDictionaryGetTypeID() && s->_values) {
                CFDictionaryRemoveAllValues(s->_values);
                CFDictionaryApplyFunction((CFDictionaryRef)decoded, Z2MetaCopyDict, s->_values);
                /* The plist round-trip loses the SInt32 type of the
                   HorizontalDisparityAdjustment number; restore it. */
                CFTypeRef hv = CFDictionaryGetValue(s->_values, CFSTR("HorizontalDisparityAdjustment"));
                CFNumberRef hn = Z2HDANumber(hv);
                if (hn) { CFDictionarySetValue(s->_values, CFSTR("HorizontalDisparityAdjustment"), hn); CFRelease(hn); }
            }
            if (decoded) CFRelease(decoded);
            if (list) CFRelease(list);
            if (d) CFRelease(d);
        }
        s->_purge = purge;
        s->_metaSeq = seq;
    }
    free(tmp);
}
static void Z2MetaInit(__IOSurface *s) {
    if (!s->_kernel || !s->_map || s->_mapSize <= s->_alloc) return;
    s->_meta = (unsigned char *)s->_map + s->_alloc;
    s->_metaCap = s->_mapSize - s->_alloc;
    if (s->_metaCap < sizeof(Z2MetaHdr) + 64) { s->_meta = NULL; s->_metaCap = 0; return; }
    memset(s->_meta, 0, s->_metaCap);
    Z2MetaHdr *h = (Z2MetaHdr *)s->_meta;
    h->magic = Z2_META_MAGIC;
    h->version = Z2_META_VERSION;
    h->purge = *Z2PurgeP(s);
    s->_metaSeq = 0;
    Z2MetaWrite(s);
}

static IOSurfaceRef Z2NewKernel(const W8SurfaceInfo *info, uint64_t kid) {
    __IOSurface *s = (__IOSurface *)_CFRuntimeCreateInstance(kCFAllocatorDefault, Z2TypeID(),
        sizeof(__IOSurface) - sizeof(CFRuntimeBase), 0);
    if (s == NULL) return NULL;
    s->_values = CFDictionaryCreateMutable(kCFAllocatorDefault, 0, &kCFTypeDictionaryKeyCallBacks, &kCFTypeDictionaryValueCallBacks);
    s->_planeDicts = CFArrayCreateMutable(kCFAllocatorDefault, 0, &kCFTypeArrayCallBacks);
    s->_kid = kid;
    s->_id = (IOSurfaceID)kid;
    s->_kernel = 1;
    s->_cast = 1;
    s->_width = (size_t)info->width; s->_height = (size_t)info->height;
    s->_bpe = (size_t)info->bytesPerElement; s->_bpr = (size_t)info->bytesPerRow;
    s->_elemW = (size_t)info->elementWidth; s->_elemH = (size_t)info->elementHeight;
    s->_offset = (size_t)info->offset; s->_alloc = (size_t)info->allocSize;
    s->_pixfmt = info->pixelFormat; s->_seed = info->seed; s->_kplanes = info->planeCount;
    int hadHeld = 0;
    { __IOSurface *held = Z2RegistryFind((IOSurfaceID)kid);
      if (held) {
          hadHeld = 1;
          s->_cast = held->_cast;
          s->_subsampling = held->_subsampling;
          s->_cacheMode = held->_cacheMode;
          s->_prot = held->_prot;
          s->_sysMem = held->_sysMem;
          s->_disp = held->_disp;
          s->_metal = held->_metal;
          s->_tilefmt = held->_tilefmt;
          s->_trace = held->_trace; s->_extL = held->_extL; s->_extR = held->_extR; s->_extB = held->_extB;
          if (held->_shared) { s->_shared = held->_shared; Z2SharedRetain(s->_shared); }
          if (held->_backing) { s->_backing = held->_backing; Z2BackingRetain(s->_backing); }
          CFRelease(held);
      } else s->_trace = Z2NextTraceFor((IOSurfaceID)kid); }
    if (!s->_shared) s->_shared = Z2SharedNew();
    if (!s->_backing) s->_backing = Z2BackingNew();
    if (!Z2KernelMap(s)) { CFRelease(s); return NULL; }
    size_t full = (size_t)info->allocSize;
    if (full > Z2_PAGE && s->_mapSize >= full) {
        unsigned char *m = (unsigned char *)s->_map + (full - Z2_PAGE);
        Z2MetaHdr *h = (Z2MetaHdr *)m;
        if (h->magic == Z2_META_MAGIC && h->version == Z2_META_VERSION) {
            s->_alloc = full - Z2_PAGE;
            s->_meta = m;
            s->_metaCap = s->_mapSize - s->_alloc;
            s->_metaSeq = 0;
            Z2MetaRead(s);
            if (!hadHeld && s->_values) {
                CFTypeRef cpv = CFDictionaryGetValue(s->_values, CFSTR("CreationProperties"));
                if (cpv && CFGetTypeID(cpv) == CFDictionaryGetTypeID()) {
                    CFDictionaryRef cp = (CFDictionaryRef)cpv;
                    s->_cast = Z2Bool(cp, kIOSurfacePixelSizeCastingAllowed, 1);
                    s->_sysMem = Z2Bool(cp, kIOSurfaceSysMemOnly, 0);
                    s->_disp = Z2Bool(cp, kIOSurfaceIsDisplayable, 0);
                    s->_metal = Z2Bool(cp, kIOSurfaceMetalSharedTexture, 0);
                    s->_cacheMode = (uint32_t)Z2Num(cp, kIOSurfaceCacheMode, 0) & 0xF00u;
                    long long sv = 0;
                    if (Z2HasNumber(cp, CFSTR("IOSurfaceSubsampling"), &sv) && sv >= 0 && sv <= 4294967295LL)
                        s->_subsampling = (uint32_t)(sv & 0xFF);
                    long long tv = 0;
                    if (Z2HasNumber(cp, kIOSurfaceBufferTileFormat, &tv) && tv >= 0 && tv <= 4294967295LL)
                        s->_tilefmt = (uint32_t)tv;
                    long long pv = Z2Num(cp, kIOSurfaceProtectionOptions, 0);
                    if (pv >= 0 && pv <= 15) {
                        uint64_t lo = (uint64_t)pv & 7u;
                        uint64_t filled = (lo & 4) ? 7 : (lo & 2) ? 3 : (lo & 1) ? 1 : 0;
                        s->_prot = ((uint64_t)pv & 8u) | filled;
                    }
                    s->_extL = (uint32_t)Z2Num(cp, kIOSurfacePlaneExtendedPixelsOnLeft, 0);
                    s->_extR = (uint32_t)Z2Num(cp, kIOSurfacePlaneExtendedPixelsOnRight, 0);
                    s->_extB = (uint32_t)Z2Num(cp, kIOSurfacePlaneExtendedPixelsOnBottom, 0);
                }
            }
        }
    }
    Z2RegistryAdd(s);
    return (IOSurfaceRef)s;
}
static CFMutableDictionaryRef Z2UseCounts(void) {
    static CFMutableDictionaryRef d = NULL;
    if (!d) d = CFDictionaryCreateMutable(kCFAllocatorDefault, 0, &kCFTypeDictionaryKeyCallBacks, &kCFTypeDictionaryValueCallBacks);
    return d;
}
/* Use and category counts are surface state on Apple, shared by every ref
   of the surface and atomic under concurrent increments.  Kernel surfaces
   key them by surface ID in one process-wide table; fallback surfaces share
   them through Z2Store. */
static pthread_mutex_t z2CountLock = PTHREAD_MUTEX_INITIALIZER;
static int32_t Z2CountGet(CFMutableDictionaryRef d, uint64_t key) {
    CFNumberRef kn = CFNumberCreate(kCFAllocatorDefault, kCFNumberLongLongType, &key);
    int32_t out = 0;
    pthread_mutex_lock(&z2CountLock);
    CFTypeRef v = kn ? CFDictionaryGetValue(d, kn) : NULL;
    if (v && CFGetTypeID(v) == CFNumberGetTypeID()) { long long t = 0; CFNumberGetValue(v, kCFNumberLongLongType, &t); out = (int32_t)t; }
    pthread_mutex_unlock(&z2CountLock);
    if (kn) CFRelease(kn);
    return out;
}
static int32_t Z2CountAdd(CFMutableDictionaryRef d, uint64_t key, int32_t delta, int32_t *oldp) {
    long long k = (long long)key;
    CFNumberRef kn = CFNumberCreate(kCFAllocatorDefault, kCFNumberLongLongType, &k);
    int32_t old = 0, out = 0;
    pthread_mutex_lock(&z2CountLock);
    CFTypeRef v = kn ? CFDictionaryGetValue(d, kn) : NULL;
    if (v && CFGetTypeID(v) == CFNumberGetTypeID()) { long long t = 0; CFNumberGetValue(v, kCFNumberLongLongType, &t); old = (int32_t)t; }
    out = old + delta;
    if (out < 0) out = 0;
    long long tv = out;
    CFNumberRef vn = CFNumberCreate(kCFAllocatorDefault, kCFNumberLongLongType, &tv);
    if (kn && vn) CFDictionarySetValue(d, kn, vn);
    pthread_mutex_unlock(&z2CountLock);
    if (kn) CFRelease(kn);
    if (vn) CFRelease(vn);
    if (oldp) *oldp = old;
    return out;
}
/* Host-measured: lock state is surface state (an unlock without a matching
   lock fails with 0xE00002C2, from any ref).  The baseline kext does not
   track it (mUnlock always succeeds), so the framework keeps the per-ID
   read/write counts itself and only calls the kext for the seed. */
static CFMutableDictionaryRef Z2LockCounts(void) {
    static CFMutableDictionaryRef d = NULL;
    if (!d) d = CFDictionaryCreateMutable(kCFAllocatorDefault, 0, &kCFTypeDictionaryKeyCallBacks, &kCFTypeDictionaryValueCallBacks);
    return d;
}
static int32_t Z2LockGet(uint64_t kid, int ro) { return Z2CountGet(Z2LockCounts(), (kid << 2) | (uint64_t)ro); }
static int32_t Z2LockAdd(uint64_t kid, int ro, int32_t d, int32_t *oldp) { return Z2CountAdd(Z2LockCounts(), (kid << 2) | (uint64_t)ro, d, oldp); }
static CFMutableDictionaryRef Z2CatCounts(void) {
    static CFMutableDictionaryRef d = NULL;
    if (!d) d = CFDictionaryCreateMutable(kCFAllocatorDefault, 0, &kCFTypeDictionaryKeyCallBacks, &kCFTypeDictionaryValueCallBacks);
    return d;
}
static int32_t Z2CatGet(__IOSurface *s, uint32_t cat) {
    if (s->_isChild && s->_shared) return __atomic_load_n(&s->_shared->ccat[cat], __ATOMIC_RELAXED);
    if (s->_store) return __atomic_load_n(&s->_store->catUse[cat], __ATOMIC_RELAXED);
    if (s->_kernel) return Z2CountGet(Z2CatCounts(), (s->_kid << 2) | cat);
    return __atomic_load_n(&s->_catUse[cat], __ATOMIC_RELAXED);
}
static int32_t Z2CatAdd(__IOSurface *s, uint32_t cat, int32_t d, int32_t *oldp) {
    if (s->_isChild && s->_shared) {
        int32_t old = __atomic_load_n(&s->_shared->ccat[cat], __ATOMIC_RELAXED);
        int32_t n = old + d; if (n < 0) n = 0;
        __atomic_store_n(&s->_shared->ccat[cat], n, __ATOMIC_RELAXED);
        if (oldp) *oldp = old;
        return n;
    }
    if (s->_store) {
        int32_t old = __atomic_load_n(&s->_store->catUse[cat], __ATOMIC_RELAXED);
        int32_t n = old + d; if (n < 0) n = 0;
        __atomic_store_n(&s->_store->catUse[cat], n, __ATOMIC_RELAXED);
        if (oldp) *oldp = old;
        return n;
    }
    if (s->_kernel) return Z2CountAdd(Z2CatCounts(), (s->_kid << 2) | cat, d, oldp);
    int32_t old = __atomic_load_n(&s->_catUse[cat], __ATOMIC_RELAXED);
    int32_t n = old + d; if (n < 0) n = 0;
    __atomic_store_n(&s->_catUse[cat], n, __ATOMIC_RELAXED);
    if (oldp) *oldp = old;
    return n;
}
/* Live IOSurfaceWiringAssertion objects per surface ID, this process. */
static CFMutableDictionaryRef Z2WireCounts(void) {
    static CFMutableDictionaryRef d = NULL;
    if (!d) d = CFDictionaryCreateMutable(kCFAllocatorDefault, 0, &kCFTypeDictionaryKeyCallBacks, &kCFTypeDictionaryValueCallBacks);
    return d;
}
static kern_return_t Z2CallOut1(uint32_t sel, uint64_t in0, uint64_t *out0) {
    io_connect_t c = Z2Conn();
    if (!c) return KERN_FAILURE;
    uint64_t out = 0;
    uint32_t oc = out0 ? 1 : 0;
    kern_return_t kr = IOConnectCallScalarMethod(c, sel, &in0, 1, &out, &oc);
    if (out0) *out0 = out;
    return kr;
}

/* Cross-process mach-port identity (Eden-private): the creator framework
   runs a watcher thread on each port it created.
   A receiver holding a send right sends a simple query with a MAKE_SEND_ONCE
   reply right in msgh_local_port; the watcher answers on msgh_remote_port
   with the surface ID.  Only send-right operations are used, so this works
   for ports received via mach_msg or bootstrap. */
static int Z2DebugOn(void) {
    static int d = -1;
    if (d < 0) d = getenv("F71_DEBUG") ? 1 : 0;
    return d;
}
#define Z2DBG(...) do { if (Z2DebugOn()) fprintf(stderr, "[F71DBG] " __VA_ARGS__); } while (0)
struct Z2QueryMsg { mach_msg_header_t h; };
struct Z2ReplyMsg { mach_msg_header_t h; uint64_t surfaceID; uint32_t pad; };
#define Z2_QUERY_ID 0x57384151u
#define Z2_REPLY_ID 0x57384251u
static CFMutableDictionaryRef Z2PortTable(void) {
    static CFMutableDictionaryRef d = NULL;
    if (!d) d = CFDictionaryCreateMutable(kCFAllocatorDefault, 0, &kCFTypeDictionaryKeyCallBacks, &kCFTypeDictionaryValueCallBacks);
    return d;
}
static pthread_mutex_t z2PortTblLock = PTHREAD_MUTEX_INITIALIZER;
struct Z2WatchArg { mach_port_t port; uint64_t kid; };
static void Z2PortTableSet(mach_port_t port, uint64_t kid) {
    uint32_t pn = port;
    long long kv = (long long)kid;
    CFNumberRef kn = CFNumberCreate(kCFAllocatorDefault, kCFNumberIntType, &pn);
    CFNumberRef vn = CFNumberCreate(kCFAllocatorDefault, kCFNumberLongLongType, &kv);
    pthread_mutex_lock(&z2PortTblLock);
    if (kn && vn) CFDictionarySetValue(Z2PortTable(), kn, vn);
    pthread_mutex_unlock(&z2PortTblLock);
    if (kn) CFRelease(kn);
    if (vn) CFRelease(vn);
}
static uint64_t Z2PortTableGet(mach_port_t port) {
    uint32_t pn = port;
    CFNumberRef kn = CFNumberCreate(kCFAllocatorDefault, kCFNumberIntType, &pn);
    uint64_t out = 0;
    pthread_mutex_lock(&z2PortTblLock);
    CFTypeRef v = kn ? CFDictionaryGetValue(Z2PortTable(), kn) : NULL;
    if (v && CFGetTypeID(v) == CFNumberGetTypeID()) { long long t = 0; CFNumberGetValue(v, kCFNumberLongLongType, &t); out = (uint64_t)t; }
    pthread_mutex_unlock(&z2PortTblLock);
    if (kn) CFRelease(kn);
    return out;
}
static void *Z2PortWatcherThread(void *arg) {
    struct Z2WatchArg *wa = (struct Z2WatchArg *)arg;
    mach_port_t myport = wa->port;
    uint64_t kid = wa->kid;
    free(wa);
    for (;;) {
        union { struct Z2QueryMsg q; char raw[256]; } msg;
        memset(&msg, 0, sizeof(msg));
        msg.q.h.msgh_local_port = myport;
        msg.q.h.msgh_size = sizeof(msg);
        kern_return_t kr = mach_msg(&msg.q.h, MACH_RCV_MSG, 0, sizeof(msg), myport, 0, MACH_PORT_NULL);
        if (kr != KERN_SUCCESS) {
            if (kr == MACH_RCV_PORT_DIED || kr == MACH_RCV_INVALID_NAME || kr == MACH_RCV_PORT_CHANGED)
                break;
            continue;
        }
        if (msg.q.h.msgh_id != Z2_QUERY_ID || !MACH_PORT_VALID(msg.q.h.msgh_remote_port)) {
            mach_msg_destroy(&msg.q.h);
            continue;
        }
        struct Z2ReplyMsg rep;
        memset(&rep, 0, sizeof(rep));
        rep.h.msgh_bits = MACH_MSGH_BITS_REMOTE(MACH_MSG_TYPE_MOVE_SEND_ONCE);
        rep.h.msgh_remote_port = msg.q.h.msgh_remote_port;
        rep.h.msgh_local_port = MACH_PORT_NULL;
        rep.h.msgh_id = Z2_REPLY_ID;
        rep.h.msgh_size = sizeof(rep);
        rep.surfaceID = kid;
        kern_return_t srk = mach_msg(&rep.h, MACH_SEND_MSG | MACH_SEND_TIMEOUT, sizeof(rep), 0, MACH_PORT_NULL, 2000, MACH_PORT_NULL);
        Z2DBG("watcher reply id=%llu srk=%d\n", (unsigned long long)kid, srk);
        if (srk != KERN_SUCCESS) {
            mach_port_deallocate(mach_task_self(), rep.h.msgh_remote_port);
        }
    }
    return NULL;
}
static void Z2StartWatcher(mach_port_t port, uint64_t kid) {
    struct Z2WatchArg *wa = (struct Z2WatchArg *)malloc(sizeof(*wa));
    if (!wa) return;
    wa->port = port;
    wa->kid = kid;
    pthread_t th;
    int prc = pthread_create(&th, NULL, Z2PortWatcherThread, wa);
    Z2DBG("watcher start port=%u pid=%d rc=%d\n", (unsigned)port, (int)getpid(), prc);
    if (prc == 0) pthread_detach(th);
    else {
        static int wwarned = 0;
        if (!wwarned) { wwarned = 1; fprintf(stderr, "[W8] watcher pthread_create failed\n"); }
        free(wa);
    }
}
static uint64_t Z2QueryPortID(mach_port_t port) {
    mach_port_t reply = MACH_PORT_NULL;
    if (mach_port_allocate(mach_task_self(), MACH_PORT_RIGHT_RECEIVE, &reply) != KERN_SUCCESS) return 0;
    struct Z2QueryMsg q;
    memset(&q, 0, sizeof(q));
    q.h.msgh_bits = MACH_MSGH_BITS(MACH_MSG_TYPE_COPY_SEND, MACH_MSG_TYPE_MAKE_SEND_ONCE);
    q.h.msgh_remote_port = port;
    q.h.msgh_local_port = reply;
    q.h.msgh_id = Z2_QUERY_ID;
    q.h.msgh_size = sizeof(q);
    uint64_t out = 0;
    kern_return_t skr = mach_msg(&q.h, MACH_SEND_MSG | MACH_SEND_TIMEOUT, sizeof(q), 0, MACH_PORT_NULL, 2000, MACH_PORT_NULL);
    Z2DBG("query port=%u skr=%d\n", (unsigned)port, skr);
    if (skr == KERN_SUCCESS) {
        union { struct Z2ReplyMsg r; char raw[256]; } rep;
        memset(&rep, 0, sizeof(rep));
        rep.r.h.msgh_local_port = reply;
        rep.r.h.msgh_size = sizeof(rep);
        kern_return_t rkr2 = mach_msg(&rep.r.h, MACH_RCV_MSG | MACH_RCV_TIMEOUT, 0, sizeof(rep), reply, 2000, MACH_PORT_NULL);
        Z2DBG("query reply rkr=%d id=%x\n", rkr2, rep.r.h.msgh_id);
        if (rkr2 == KERN_SUCCESS && rep.r.h.msgh_id == Z2_REPLY_ID) {
            out = rep.r.surfaceID;
        }
    }
    mach_port_mod_refs(mach_task_self(), reply, MACH_PORT_RIGHT_RECEIVE, -1);
    return out;
}

/* Overflow-checked size arithmetic: the host rejects geometry whose
   products wrap (macOS 26, 2026-12-15: plane bytesPerRow 2^62, plane
   width 2^63, surface width 2^61 and similar all fail creation). */
static int Z2MulSize(size_t a, size_t b, size_t *r) { return !__builtin_mul_overflow(a, b, r); }
static int Z2AddSize(size_t a, size_t b, size_t *r) { return !__builtin_add_overflow(a, b, r); }
static int Z2AlignSize(size_t v, size_t a, size_t *r) {
    size_t t;
    if (!Z2AddSize(v, a - 1, &t)) return 0;
    *r = t & ~(a - 1);
    return 1;
}
static int Z2DefaultBPR(size_t pixels, size_t elemW, size_t bpe, size_t *out) {
    if (elemW == 0) elemW = 1;
    size_t elems = (pixels + elemW - 1) / elemW;
    size_t bytes;
    if (!Z2MulSize(elems, bpe, &bytes)) return 0;
    return Z2AlignSize(bytes, 128, out);
}

static CFStringRef Z2ProcessName(void) {
    static CFStringRef cached = NULL;
    if (!cached) {
        const char *pn = getprogname();
        cached = CFStringCreateWithCString(kCFAllocatorDefault, pn ? pn : "IOSurface", kCFStringEncodingUTF8);
    }
    return cached;
}
/* Host-measured layout of the initial property dictionary (macOS, 2026-12-14):
   CopyAllValues returns exactly CreationProperties, HorizontalDisparityAdjustment
   and IOSurfaceName; the creation keys themselves are not echoed (CopyValue of
   IOSurfaceWidth is NULL).  CreationProperties holds width, height, name and
   pixel-size-casting-allowed. */
static CFMutableDictionaryRef Z2NewValues(CFDictionaryRef properties, size_t w, size_t h, int cast) {
    (void)w; (void)h;
    CFMutableDictionaryRef v = CFDictionaryCreateMutable(kCFAllocatorDefault, 0,
        &kCFTypeDictionaryKeyCallBacks, &kCFTypeDictionaryValueCallBacks);
    /* Host-measured: CreationProperties is a serialized copy of the whole
       creation dictionary, with Name (process name when absent) and the
       normalized PixelSizeCastingAllowed boolean filled in.  The top-level
       name is the serialized name only when it is a string after
       serialization; other non-string names stay only in CreationProperties. */
    CFMutableDictionaryRef cp = properties
        ? CFDictionaryCreateMutableCopy(kCFAllocatorDefault, 0, properties)
        : CFDictionaryCreateMutable(kCFAllocatorDefault, 0,
            &kCFTypeDictionaryKeyCallBacks, &kCFTypeDictionaryValueCallBacks);
    if (cp && properties) {
        CFIndex cnt = CFDictionaryGetCount(properties);
        const void **keys = (const void **)malloc(sizeof(void *) * (cnt ? cnt : 1));
        const void **vals = (const void **)malloc(sizeof(void *) * (cnt ? cnt : 1));
        if (keys && vals) {
            CFDictionaryGetKeysAndValues(properties, keys, vals);
            for (CFIndex i = 0; i < cnt; i++) {
                CFTypeRef sv = Z2SerVal((CFTypeRef)vals[i]);
                CFTypeRef sk = Z2SerVal((CFTypeRef)keys[i]);
                if (sv && sk) {
                    if (sk != (CFTypeRef)keys[i]) CFDictionaryRemoveValue(cp, keys[i]);
                    CFDictionarySetValue(cp, sk, sv);
                }
                if (sv) CFRelease(sv);
                if (sk) CFRelease(sk);
            }
        }
        free(keys); free(vals);
    }
    CFTypeRef nv = properties ? CFDictionaryGetValue(properties, kIOSurfaceName) : NULL;
    CFStringRef name = NULL;
    if (!nv) name = Z2ProcessName();
    if (cp) {
        if (!nv && name) CFDictionarySetValue(cp, kIOSurfaceName, name);
        CFTypeRef cpname = CFDictionaryGetValue(cp, kIOSurfaceName);
        if (cpname && CFGetTypeID(cpname) == CFStringGetTypeID()) name = (CFStringRef)cpname;
        else if (nv) name = NULL;
        CFDictionarySetValue(cp, kIOSurfacePixelSizeCastingAllowed, cast ? kCFBooleanTrue : kCFBooleanFalse);
    }
    if (name) CFDictionarySetValue(v, kIOSurfaceName, name);
    int32_t hda = 0;
    CFNumberRef hn = CFNumberCreate(kCFAllocatorDefault, kCFNumberSInt32Type, &hda);
    if (hn) { CFDictionarySetValue(v, CFSTR("HorizontalDisparityAdjustment"), hn); CFRelease(hn); }
    if (cp) { CFDictionarySetValue(v, CFSTR("CreationProperties"), cp); CFRelease(cp); }
    return v;
}

static BOOL Z2FillSurface(__IOSurface *s, CFDictionaryRef properties, __IOSurface *parent) {
    if (properties && !Z2ValOKD((CFTypeRef)properties, 1, 63)) return NO;
    if (!s->_shared) s->_shared = Z2SharedNew();
    if (!parent && !s->_backing) s->_backing = Z2BackingNew();
    long long wv = Z2Num(properties, kIOSurfaceWidth, 0);
    long long hv = Z2Num(properties, kIOSurfaceHeight, 0);
    long long bpev = Z2Num(properties, kIOSurfaceBytesPerElement, 1);
    long long ewv = Z2Num(properties, kIOSurfaceElementWidth, 1);
    long long ehv = Z2Num(properties, kIOSurfaceElementHeight, 1);
    long long offv = Z2Num(properties, kIOSurfaceOffset, 0);
    long long bprv = Z2Num(properties, kIOSurfaceBytesPerRow, -1);
    long long allocv = Z2Num(properties, kIOSurfaceAllocSize, -1);
    CFTypeRef planeInfo = properties ? CFDictionaryGetValue(properties, kIOSurfacePlaneInfo) : NULL;
    /* Host-measured validation (macOS, 2026-12-14): negative geometry,
       zero bytesPerElement, one zero dimension, a plane list without top
       dimensions, a plane without width/height or a nonzero plane base all
       yield NULL; explicit allocSize must cover the last row's pixels. */
    if (wv < 0 || hv < 0 || bpev <= 0 || bpev > 65535 || ewv <= 0 || ewv > 255 || ehv <= 0 || ehv > 255 || offv < 0) return NO;
    /* Host-measured: an explicit negative BytesPerRow or AllocSize
       fails creation (the -1 absent sentinel is not a valid value). */
    { long long tv = 0;
      if (Z2HasNumber(properties, kIOSurfaceBytesPerRow, &tv) && tv < 0) return NO;
      if (Z2HasNumber(properties, kIOSurfaceAllocSize, &tv) && tv < 0) return NO; }
    size_t w = (size_t)wv, h = (size_t)hv, bpe = (size_t)bpev, ew = (size_t)ewv, eh = (size_t)ehv, off = (size_t)offv;
    /* Host-measured asymmetric zero rule: height 0 with nonzero width
       always fails; width 0 needs an allocation (for a child, the
       parent's allocation counts and its AllocSize key is ignored). */
    if (h == 0 && w != 0) return NO;
    if (w == 0 && !parent && allocv < 0) return NO;
    if (planeInfo && CFGetTypeID(planeInfo) != CFArrayGetTypeID()) planeInfo = NULL;
    if (planeInfo && (CFArrayGetCount((CFArrayRef)planeInfo) == 0 || w == 0 || h == 0)) return NO;
    /* Host-measured (macOS 26): at most 20 planes; 21 or more fails. */
    if (planeInfo && CFArrayGetCount((CFArrayRef)planeInfo) > 20) return NO;
    if (!s->_planeDicts) s->_planeDicts = CFArrayCreateMutable(kCFAllocatorDefault, 0, &kCFTypeArrayCallBacks);
    s->_id = Z2NextID();
    s->_width = w; s->_height = h; s->_bpe = bpe;
    s->_elemW = ew; s->_elemH = eh; s->_offset = off;
    s->_extL = (uint32_t)Z2Num(properties, kIOSurfacePlaneExtendedPixelsOnLeft, 0);
    s->_extR = (uint32_t)Z2Num(properties, kIOSurfacePlaneExtendedPixelsOnRight, 0);
    s->_extB = (uint32_t)Z2Num(properties, kIOSurfacePlaneExtendedPixelsOnBottom, 0);
    s->_pixfmt = (uint32_t)Z2Num(properties, kIOSurfacePixelFormat, 0);
    s->_cast = Z2Bool(properties, kIOSurfacePixelSizeCastingAllowed, 1);
    /* Host-measured: subsampling must fit in u32 (else creation fails)
       and is stored truncated to a byte; non-numbers are ignored. */
    {
        long long sv = 0;
        if (Z2HasNumber(properties, CFSTR("IOSurfaceSubsampling"), &sv)) {
            if (sv < 0 || sv > 4294967295LL) return NO;
            s->_subsampling = (uint32_t)(sv & 0xFF);
        } else s->_subsampling = 0;
    }
    /* Host-measured: BufferTileFormat echoes when it fits in u32,
       otherwise it reads back as 0 without failing creation. */
    {
        long long tv = 0;
        s->_tilefmt = 0;
        if (Z2HasNumber(properties, kIOSurfaceBufferTileFormat, &tv) && tv >= 0 && tv <= 4294967295LL)
            s->_tilefmt = (uint32_t)tv;
    }
    s->_metal = Z2Bool(properties, kIOSurfaceMetalSharedTexture, 0);
    /* Host-measured (macOS 26, 2026-12-14): cache mode is value & 0xF00;
       0x000-0x900 are accepted (GetCacheMode returns the masked value) and
       0xA00-0xF00 make IOSurfaceCreate return NULL. */
    {
        long long cachev = Z2Num(properties, kIOSurfaceCacheMode, 0);
        uint32_t cm = (uint32_t)cachev & 0xF00u;
        if (cm > 0x900u) return NO;
        s->_cacheMode = cm;
    }
    /* Host-measured (macOS 26): protection options accept 0..15; the low
       three bits expand cumulatively (bit2 set fills 0b111, bit1 fills
       0b011) and bit3 passes through.  SysMemOnly/IsDisplayable echo the
       creation booleans. */
    if (parent) {
        /* Host-measured: a child's protection options are the parent
           allocation's (always 0, since a protected parent rejects child
           creation); a child ProtectionOptions key is ignored entirely. */
        s->_prot = 0;
    } else {
        long long pv = Z2Num(properties, kIOSurfaceProtectionOptions, 0);
        if (pv < 0 || pv > 15) return NO;
        uint64_t lo = (uint64_t)pv & 7u;
        uint64_t filled = (lo & 4) ? 7 : (lo & 2) ? 3 : (lo & 1) ? 1 : 0;
        s->_prot = ((uint64_t)pv & 8u) | filled;
    }
    s->_sysMem = Z2Bool(properties, kIOSurfaceSysMemOnly, 0);
    s->_disp = Z2Bool(properties, kIOSurfaceIsDisplayable, 0);
    {
        size_t defbpr = 0;
        if (w && !Z2DefaultBPR(w, ew, bpe, &defbpr)) return NO;
        s->_bpr = bprv >= 0 ? (size_t)bprv : defbpr;
    }
    {
        size_t wbpe;
        if (!Z2MulSize(w, bpe, &wbpe)) return NO;
        if (bprv >= 0 && s->_bpr < wbpe) return NO;
    }
    size_t total;
    {
        size_t rowbytes;
        if (!Z2MulSize(s->_bpr, h, &rowbytes)) return NO;
        if (!Z2AddSize(s->_offset, rowbytes, &total)) return NO;
    }
    if (planeInfo) {
        size_t off2 = s->_offset;
        size_t end = 0;
        for (CFIndex i = 0; i < CFArrayGetCount((CFArrayRef)planeInfo); i++) {
            CFDictionaryRef pd = CFArrayGetValueAtIndex((CFArrayRef)planeInfo, i);
            if (!pd || CFGetTypeID(pd) != CFDictionaryGetTypeID()) return NO;
            size_t pw = (size_t)Z2Num(pd, kIOSurfacePlaneWidth, 0);
            size_t ph = (size_t)Z2Num(pd, kIOSurfacePlaneHeight, 0);
            /* Host-measured: with no numeric BytesPerElement, the plane
               element size derives as BitsPerElement/8 (floor); a value
               under 8 bits therefore fails through the zero check. */
            size_t pbpe;
            {
                long long bitsv = 0;
                if (!Z2HasNumber(pd, kIOSurfacePlaneBytesPerElement, NULL) &&
                    Z2HasNumber(pd, kIOSurfacePlaneBitsPerElement, &bitsv)) {
                    long long derived = bitsv / 8;
                    pbpe = derived > 0 ? (size_t)derived : 0;
                } else pbpe = (size_t)Z2Num(pd, kIOSurfacePlaneBytesPerElement, 1);
            }
            /* Host-measured: a negative numeric plane AddressFormat
               fails creation; other values echo through the getter. */
            {
                long long addrV = 0;
                if (Z2HasNumber(pd, kIOSurfaceAddressFormat, &addrV) && addrV < 0) return NO;
            }
            /* Host-measured: present component arrays (non-arrays count
               as absent) must all have the same nonzero length. */
            {
                const long long counts[5] = {
                    (CFDictionaryGetValue(pd, kIOSurfacePlaneComponentBitDepths) && CFGetTypeID(CFDictionaryGetValue(pd, kIOSurfacePlaneComponentBitDepths)) == CFArrayGetTypeID()) ? (long long)CFArrayGetCount((CFArrayRef)CFDictionaryGetValue(pd, kIOSurfacePlaneComponentBitDepths)) : -1,
                    (CFDictionaryGetValue(pd, kIOSurfacePlaneComponentNames) && CFGetTypeID(CFDictionaryGetValue(pd, kIOSurfacePlaneComponentNames)) == CFArrayGetTypeID()) ? (long long)CFArrayGetCount((CFArrayRef)CFDictionaryGetValue(pd, kIOSurfacePlaneComponentNames)) : -1,
                    (CFDictionaryGetValue(pd, kIOSurfacePlaneComponentBitOffsets) && CFGetTypeID(CFDictionaryGetValue(pd, kIOSurfacePlaneComponentBitOffsets)) == CFArrayGetTypeID()) ? (long long)CFArrayGetCount((CFArrayRef)CFDictionaryGetValue(pd, kIOSurfacePlaneComponentBitOffsets)) : -1,
                    (CFDictionaryGetValue(pd, kIOSurfacePlaneComponentTypes) && CFGetTypeID(CFDictionaryGetValue(pd, kIOSurfacePlaneComponentTypes)) == CFArrayGetTypeID()) ? (long long)CFArrayGetCount((CFArrayRef)CFDictionaryGetValue(pd, kIOSurfacePlaneComponentTypes)) : -1,
                    (CFDictionaryGetValue(pd, kIOSurfacePlaneComponentRanges) && CFGetTypeID(CFDictionaryGetValue(pd, kIOSurfacePlaneComponentRanges)) == CFArrayGetTypeID()) ? (long long)CFArrayGetCount((CFArrayRef)CFDictionaryGetValue(pd, kIOSurfacePlaneComponentRanges)) : -1,
                };
                long long first = -1;
                for (int ci = 0; ci < 5; ci++) {
                    if (counts[ci] < 0) continue;
                    if (first < 0) first = counts[ci];
                    else if (counts[ci] != first) return NO;
                }
                if (first == 0) return NO;
                /* Host-measured: numeric component entries are bytes
                   (0..255 accepted); larger or negative values fail
                   creation.  Non-number entries pass (read back 0). */
                { const CFStringRef ckeys[5] = {kIOSurfacePlaneComponentBitDepths, kIOSurfacePlaneComponentBitOffsets, kIOSurfacePlaneComponentNames, kIOSurfacePlaneComponentTypes, kIOSurfacePlaneComponentRanges};
                  for (int ci = 0; ci < 5; ci++) {
                      CFTypeRef av = CFDictionaryGetValue(pd, ckeys[ci]);
                      if (!av || CFGetTypeID(av) != CFArrayGetTypeID()) continue;
                      for (CFIndex ei = 0; ei < CFArrayGetCount((CFArrayRef)av); ei++) {
                          CFTypeRef ev = CFArrayGetValueAtIndex((CFArrayRef)av, ei);
                          if (ev && CFGetTypeID(ev) == CFNumberGetTypeID()) {
                              long long evv = 0; CFNumberGetValue(ev, kCFNumberLongLongType, &evv);
                              if (evv < 0 || evv > 255) return NO;
                          }
                      }
                  } }
            }
            /* Host-measured: plane element dimensions are bytes too:
               1..255 accepted, 0 or above 255 rejected. */
            long long pewv = Z2Num(pd, kIOSurfacePlaneElementWidth, 1);
            if (pewv < 1 || pewv > 255) return NO;
            size_t pew = (size_t)pewv;
            long long pehv = Z2Num(pd, kIOSurfacePlaneElementHeight, 1);
            if (pehv <= 0 || pehv > 255) return NO;
            size_t peh = (size_t)pehv;
            long long pbprv = Z2Num(pd, kIOSurfacePlaneBytesPerRow, -1);
            size_t pbpr;
            {
                size_t defpbpr = 0;
                if (!Z2DefaultBPR(pw, pew, pbpe, &defpbpr)) return NO;
                pbpr = pbprv >= 0 ? (size_t)pbprv : defpbpr;
            }
            long long poffv = Z2Num(pd, kIOSurfacePlaneOffset, -1);
            size_t poff;
            if (poffv >= 0) poff = (size_t)poffv;
            else if (!Z2AlignSize(i ? end : off2, Z2_PAGE, &poff)) return NO;
            long long psizev = Z2Num(pd, kIOSurfacePlaneSize, -1);
            /* Host-measured: explicit negative plane BytesPerRow,
               Offset or Size fails creation. */
            { long long tv = 0;
              if (Z2HasNumber(pd, kIOSurfacePlaneBytesPerRow, &tv) && tv < 0) return NO;
              if (Z2HasNumber(pd, kIOSurfacePlaneOffset, &tv) && tv < 0) return NO;
              if (Z2HasNumber(pd, kIOSurfacePlaneSize, &tv) && tv < 0) return NO; }
            /* Host-measured: the default plane size covers the element
               rows, ceil(ph/peh) rows of bytesPerRow. */
            size_t psize = 0;
            if (psizev >= 0) psize = (size_t)psizev;
            else if (!Z2MulSize(pbpr, (ph + peh - 1) / peh, &psize)) return NO;
            long long pbasev = Z2Num(pd, kIOSurfacePlaneBase, -1);
            /* Host-measured (macOS 26, 2026-12-15): a nonzero plane
               compression type makes IOSurfaceCreate fail; tile geometry
               alone is accepted and ignored. */
            if (Z2Num(pd, kIOSurfacePlaneCompressionType, 0) != 0) return NO;
            if (pw == 0 || ph == 0 || pbpe == 0 || pbpe > 65535) return NO;
            {
                size_t pwbpe;
                if (!Z2MulSize(pw, pbpe, &pwbpe)) return NO;
                if (pbprv >= 0 && pbpr < pwbpe) return NO;
            }
            /* Host-measured: an explicit plane size must cover the last
               element row: pbpr*(ceil(ph/peh)-1) + ceil(pw/pew)*pbpe. */
            {
                size_t prows = (ph + peh - 1) / peh;
                size_t pelems = pew ? (pw + pew - 1) / pew : pw;
                size_t rows, elems, preq;
                if (!Z2MulSize(pbpr, prows - 1, &rows)) return NO;
                if (!Z2MulSize(pelems, pbpe, &elems)) return NO;
                if (!Z2AddSize(rows, elems, &preq)) return NO;
                if (psizev >= 0 && psize < preq) return NO;
            }
            if (poff < end) return NO;
            if (pbasev >= 0 && (size_t)pbasev != poff) return NO;
            if (!Z2AddSize(poff, psize, &off2)) return NO;
            if (off2 > end) end = off2;
            CFMutableDictionaryRef pdc = CFDictionaryCreateMutableCopy(kCFAllocatorDefault, 0, pd);
            long long lv = (long long)pbpe;
            CFNumberRef bn = CFNumberCreate(kCFAllocatorDefault, kCFNumberLongLongType, &lv);
            if (bn) { CFDictionarySetValue(pdc, kIOSurfacePlaneBytesPerElement, bn); CFRelease(bn); }
            lv = (long long)poff;
            CFNumberRef nn = CFNumberCreate(kCFAllocatorDefault, kCFNumberLongLongType, &lv);
            if (nn) { CFDictionarySetValue(pdc, kIOSurfacePlaneOffset, nn); CFRelease(nn); }
            lv = (long long)pbpr;
            nn = CFNumberCreate(kCFAllocatorDefault, kCFNumberLongLongType, &lv);
            if (nn) { CFDictionarySetValue(pdc, kIOSurfacePlaneBytesPerRow, nn); CFRelease(nn); }
            lv = (long long)psize;
            nn = CFNumberCreate(kCFAllocatorDefault, kCFNumberLongLongType, &lv);
            if (nn) { CFDictionarySetValue(pdc, kIOSurfacePlaneSize, nn); CFRelease(nn); }
            CFArrayAppendValue(s->_planeDicts, pdc);
            CFRelease(pdc);
        }
        total = end;
        if (!parent && allocv >= 0 && (size_t)allocv < total) return NO;
    }
    /* Host-measured: an explicit allocSize must cover the last element
       row, counting ceil(h/eh) element rows and ceil(w/ew) elements. */
    size_t required = 0;
    if (h > 0) {
        size_t prows = (h + eh - 1) / eh;
        size_t pelems = (w + ew - 1) / ew;
        size_t rows, elems;
        if (!Z2MulSize(s->_bpr, prows - 1, &rows)) return NO;
        if (!Z2MulSize(pelems, bpe, &elems)) return NO;
        if (!Z2AddSize(s->_offset, rows, &required)) return NO;
        if (!Z2AddSize(required, elems, &required)) return NO;
    }
    if (!planeInfo && !parent && allocv >= 0 && (size_t)allocv < required) return NO;
    if (parent) {
        /* Host-measured: a child shares the parent allocation; its size
           must fit there and its AllocSize key is ignored. */
        size_t fit = planeInfo ? total : (h > 0 ? required : s->_offset);
        if (fit > parent->_alloc) return NO;
        s->_alloc = parent->_alloc;
    } else if (allocv >= 0) s->_alloc = (size_t)allocv;
    else if (!Z2AlignSize(total ? total : 1, Z2_PAGE, &s->_alloc)) return NO;
    size_t bufSize = s->_alloc > total ? s->_alloc : total;
    if (bufSize == 0) bufSize = 1;
    if (parent) {
        s->_isChild = 1;
        s->_parentID = parent->_id;
        s->_backing = parent->_backing; Z2BackingRetain(s->_backing);
        if (parent->_kernel) {
            s->_kid = parent->_kid;
            s->_meta = parent->_meta; s->_metaCap = parent->_metaCap; s->_metaSeq = parent->_metaSeq;
            if (!Z2KernelMap(s)) return NO;
        } else {
            s->_store = parent->_store;
            if (s->_store) { __atomic_add_fetch(&s->_store->refs, 1, __ATOMIC_RELAXED); s->_buf = s->_store->buf; }
            else s->_buf = parent->_buf;
        }
        s->_values = Z2NewValues(properties, w, h, s->_cast);
        s->_trace = Z2NextTraceFor(s->_id);
        return YES;
    }
    int kernelOK = 0;
    {
        io_connect_t conn = Z2Conn();
        if (conn) {
            W8CreateArgs ca;
            memset(&ca, 0, sizeof(ca));
            ca.width = s->_width; ca.height = s->_height;
            ca.bytesPerElement = s->_bpe; ca.bytesPerRow = s->_bpr;
            ca.elementWidth = s->_elemW; ca.elementHeight = s->_elemH;
            ca.offset = s->_offset; ca.allocSize = bufSize + Z2_PAGE;
            ca.pixelFormat = s->_pixfmt;
            CFTypeRef gv = properties ? CFDictionaryGetValue(properties, kIOSurfaceIsGlobal) : NULL;
            ca.isGlobal = (gv && CFGetTypeID(gv) == CFBooleanGetTypeID() && CFBooleanGetValue(gv)) ? 1 : 0;
            uint64_t outID = 0;
            uint32_t oc = 1;
            kern_return_t kr = IOConnectCallMethod(conn, kW8SelCreate, NULL, 0, &ca, sizeof(ca), &outID, &oc, NULL, NULL);
            if (kr == KERN_SUCCESS && outID) {
                s->_kid = outID; s->_id = (IOSurfaceID)outID; s->_kernel = 1;
                s->_kplanes = (uint32_t)CFArrayGetCount(s->_planeDicts);
                kernelOK = Z2KernelMap(s);
                if (!kernelOK) { uint64_t in = outID; IOConnectCallScalarMethod(conn, kW8SelRelease, &in, 1, NULL, NULL); s->_kernel = 0; s->_kid = 0; }
            }
        }
    }
    if (!kernelOK) {
        static int warned = 0;
        if (!warned) { warned = 1; fprintf(stderr, "[W8] IOSurfaceRoot unavailable, per-process fallback\n"); }
        s->_store = (Z2Store *)calloc(1, sizeof(Z2Store));
        if (!s->_store) return NO;
        /* Host-measured: the base address is page aligned even for an
           explicit allocation smaller than a page (allocSize stays as
           given; only the backing mapping is rounded up). */
        size_t mapSize;
        if (!Z2AlignSize(bufSize, Z2_PAGE, &mapSize)) { free(s->_store); s->_store = NULL; return NO; }
        s->_store->buf = (unsigned char *)calloc(1, mapSize);
        s->_store->size = mapSize;
        s->_store->refs = 1;
        if (!s->_store->buf) { free(s->_store); s->_store = NULL; return NO; }
        s->_buf = s->_store->buf;
    }
    s->_values = Z2NewValues(properties, w, h, s->_cast);
    if (s->_kernel) Z2MetaInit(s);
    s->_trace = Z2NextTraceFor(s->_id);
    return YES;
}

IOSurfaceRef IOSurfaceCreate(CFDictionaryRef properties) {
    __IOSurface *s = (__IOSurface *)_CFRuntimeCreateInstance(kCFAllocatorDefault, Z2TypeID(),
        sizeof(__IOSurface) - sizeof(CFRuntimeBase), 0);
    if (s == NULL) return NULL;
    s->_planeDicts = CFArrayCreateMutable(kCFAllocatorDefault, 0, &kCFTypeArrayCallBacks);
    if (!Z2FillSurface(s, properties, NULL)) { CFRelease(s); return NULL; }
    Z2RegistryAdd(s);
    return (IOSurfaceRef)s;
}

CFTypeID IOSurfaceGetTypeID(void) { return Z2TypeID(); }

/* Host Lookup returns a new IOSurfaceRef for the same underlying surface,
   never the same object pointer; the wrapper shares the backing bytes. */
static IOSurfaceRef Z2Wrapper(__IOSurface *s) {
    __IOSurface *n = (__IOSurface *)_CFRuntimeCreateInstance(kCFAllocatorDefault, Z2TypeID(),
        sizeof(__IOSurface) - sizeof(CFRuntimeBase), 0);
    if (!n) return NULL;
    n->_id = s->_id;
    n->_width = s->_width; n->_height = s->_height; n->_bpe = s->_bpe; n->_bpr = s->_bpr;
    n->_elemW = s->_elemW; n->_elemH = s->_elemH; n->_offset = s->_offset; n->_alloc = s->_alloc;
    n->_pixfmt = s->_pixfmt; n->_seed = s->_seed; n->_purge = s->_purge;
    n->_subsampling = s->_subsampling; n->_cast = s->_cast; n->_useCount = s->_useCount;
    n->_kid = s->_kid; n->_kernel = s->_kernel; n->_kplanes = s->_kplanes;
    n->_meta = s->_meta; n->_metaCap = s->_metaCap; n->_metaSeq = s->_metaSeq;
    n->_parentID = s->_parentID; n->_cacheMode = s->_cacheMode;
    n->_prot = s->_prot; n->_sysMem = s->_sysMem; n->_disp = s->_disp;
    n->_catUse[0] = s->_catUse[0]; n->_catUse[1] = s->_catUse[1];
    n->_shared = s->_shared; Z2SharedRetain(n->_shared);
    n->_backing = s->_backing; Z2BackingRetain(n->_backing);
    n->_isChild = s->_isChild; n->_metal = s->_metal; n->_tilefmt = s->_tilefmt;
    n->_trace = s->_trace; n->_extL = s->_extL; n->_extR = s->_extR; n->_extB = s->_extB;
    /* Host: attachments/values live in the surface, so every lookup wrapper
       sees them (measured: value set on one ref is readable from another). */
    n->_values = s->_values ? (CFMutableDictionaryRef)CFRetain(s->_values) : NULL;
    n->_planeDicts = s->_planeDicts ? (CFMutableArrayRef)CFRetain(s->_planeDicts) : NULL;
    if (s->_kernel) {
        io_connect_t c = Z2Conn();
        W8SurfaceInfo info;
        size_t osz = sizeof(info);
        uint64_t kid = s->_kid;
        if (!c || IOConnectCallMethod(c, kW8SelLookupCapable, &kid, 1, NULL, 0, NULL, NULL, &info, &osz) != KERN_SUCCESS) {
            n->_kernel = 0;
            CFRelease(n);
            return NULL;
        }
        if (!Z2KernelMap(n)) { CFRelease(n); return NULL; }
    } else if (s->_store) {
        __atomic_add_fetch(&s->_store->refs, 1, __ATOMIC_RELAXED);
        n->_store = s->_store;
        n->_buf = s->_store->buf;
    } else if (s->_isChild) {
        n->_buf = s->_buf; n->_map = s->_map;
        if (s->_kid && !Z2KernelMap(n)) { CFRelease(n); return NULL; }
    }
    Z2RegistryAdd(n);
    return (IOSurfaceRef)n;
}

IOSurfaceRef IOSurfaceLookup(IOSurfaceID csid) {
    if (csid == 0) return NULL;
    /* Host: an in-process lookup returns a ref that sees the local
       surface's planes, attachments and bytes.  Only a surface this
       process does not hold needs the kernel registry (cross-process). */
    __IOSurface *held = Z2RegistryFind(csid);
    if (held) { IOSurfaceRef w = Z2Wrapper(held); CFRelease(held); return w; }
    {
        io_connect_t conn = Z2Conn();
        if (conn) {
            W8SurfaceInfo info;
            memset(&info, 0, sizeof(info));
            uint64_t in = csid;
            size_t osz = sizeof(info);
            kern_return_t kr = IOConnectCallMethod(conn, kW8SelLookup, &in, 1, NULL, 0, NULL, NULL, &info, &osz);
            if (kr == KERN_SUCCESS) return Z2NewKernel(&info, csid);
        }
    }
    return NULL;
}
IOSurfaceID IOSurfaceGetID(IOSurfaceRef buffer) { return Z2Valid(buffer) ? ((__IOSurface *)buffer)->_id : 0; }

kern_return_t IOSurfaceLock(IOSurfaceRef buffer, IOSurfaceLockOptions options, uint32_t *seed) {
    if (!Z2Valid(buffer)) return Z2_ERR_INVALID;
    __IOSurface *s = (__IOSurface *)buffer;
    int ro = (options & kIOSurfaceLockReadOnly) != 0;
    if (s->_kernel) {
        io_connect_t c = Z2Conn();
        if (c) {
            uint64_t in[2] = {s->_kid, ro ? 1 : 0};
            uint64_t out = 0; uint32_t oc = 1;
            if (IOConnectCallScalarMethod(c, kW8SelLock, in, 2, &out, &oc) == KERN_SUCCESS) {
                *Z2SeedP(s) = (uint32_t)out;
                Z2LockAdd(s->_kid, ro, 1, NULL);
                if (seed) *seed = *Z2SeedP(s);
                return KERN_SUCCESS;
            }
        }
    }
    if (!ro) __atomic_add_fetch(Z2SeedP(s), 1, __ATOMIC_RELAXED);
    if (ro) __atomic_add_fetch(Z2ReadP(s), 1, __ATOMIC_RELAXED);
    else __atomic_add_fetch(Z2WriteP(s), 1, __ATOMIC_RELAXED);
    if (seed) *seed = *Z2SeedP(s);
    return KERN_SUCCESS;
}
kern_return_t IOSurfaceUnlock(IOSurfaceRef buffer, IOSurfaceLockOptions options, uint32_t *seed) {
    if (!Z2Valid(buffer)) return Z2_ERR_INVALID;
    __IOSurface *s = (__IOSurface *)buffer;
    int ro = (options & kIOSurfaceLockReadOnly) != 0;
    /* Host-measured: the lock state belongs to the surface, so any ref of
       it may unlock.  On the kernel path the kext owns the counts and
       rejects an unlock without a matching lock. */
    if (s->_kernel) {
        if (Z2LockGet(s->_kid, ro) == 0) return Z2_ERR_INVALID;
        uint64_t out = 0;
        kern_return_t kr = Z2CallOut1(kW8SelUnlock, s->_kid, &out);
        if (kr != KERN_SUCCESS) return kr;
        Z2LockAdd(s->_kid, ro, -1, NULL);
        *Z2SeedP(s) = (uint32_t)out;
        if (seed) *seed = (uint32_t)out;
        return KERN_SUCCESS;
    }
    uint32_t *cnt = ro ? Z2ReadP(s) : Z2WriteP(s);
    uint32_t prev = __atomic_fetch_sub(cnt, 1, __ATOMIC_RELAXED);
    if (prev == 0) { __atomic_add_fetch(cnt, 1, __ATOMIC_RELAXED); return Z2_ERR_INVALID; }
    if (seed) *seed = *Z2SeedP(s);
    return KERN_SUCCESS;
}
/* A live mach port from IOSurfaceCreateMachPort keeps the surface in use on
   the host even at use count 0; dropping the last send right ends it. */
static int Z2PortHeld(__IOSurface *s) {
    for (int i = 0; i < s->_portCount; i++) {
        mach_port_urefs_t refs = 0;
        if (mach_port_get_refs(mach_task_self(), s->_ports[i], MACH_PORT_RIGHT_SEND, &refs) == KERN_SUCCESS && refs > 0)
            return 1;
        s->_ports[i] = s->_ports[--s->_portCount];
        i--;
    }
    return 0;
}
static void Z2PortAdd(__IOSurface *s, mach_port_t port) {
    if (s->_portCount < (int)(sizeof(s->_ports) / sizeof(s->_ports[0]))) s->_ports[s->_portCount++] = port;
}

/* Host-measured state machine (macOS, 2026-12-14): states 0 non-volatile,
   1 volatile, 2 empty (contents discarded), 3 keep current; *oldState receives
   the current state even when the new state is rejected; invalid state and
   invalid surface return 0xE00002C2. */
kern_return_t IOSurfaceSetPurgeable(IOSurfaceRef buffer, uint32_t newState, uint32_t *oldState) {
    if (!Z2Valid(buffer)) return Z2_ERR_INVALID;
    __IOSurface *s = (__IOSurface *)buffer;
    if (s->_kernel) Z2MetaRead(s);
    else if (s->_isChild && s->_meta) {
        /* A kernel child's purge state is the parent's: sync only the
           header word, never the parent's values/planes payload. */
        Z2MetaHdr *mh = Z2MetaAt(s);
        if (mh) s->_purge = mh->purge;
    }
    uint32_t cur = *Z2PurgeP(s);
    /* Host-measured: an invalid new state reports oldState 0, not the
       current state; every valid state (including KeepCurrent) reports it. */
    if (newState > kIOSurfacePurgeableKeepCurrent) {
        if (oldState) *oldState = 0;
        return Z2_ERR_INVALID;
    }
    if (oldState) *oldState = cur;
    if (newState == kIOSurfacePurgeableKeepCurrent) return KERN_SUCCESS;
    /* Host-measured (macOS 26, 2026-12-15): requesting Empty discards the
       contents (zeroed) even while the surface is in use or locked; Volatile
       keeps them.  Empty stays current when Volatile is requested. */
    if (newState == kIOSurfacePurgeableVolatile && cur == kIOSurfacePurgeableEmpty) {
        /* Host-measured: Empty -> Volatile discards the contents again
           (writes made while Empty do not survive it); state stays Empty. */
        if (s->_buf) memset(s->_buf, 0, s->_alloc);
        return KERN_SUCCESS;
    }
    if (newState == kIOSurfacePurgeableEmpty && s->_buf) memset(s->_buf, 0, s->_alloc);
    *Z2PurgeP(s) = newState;
    if (s->_kernel || (s->_isChild && s->_meta)) Z2MetaSetPurge(s, newState);
    return KERN_SUCCESS;
}

/* Host-measured (macOS 26): an invalid surface or token (null, bogus
   name, a task port, or a plain port) returns 0xE00002C2 first.  Unknown
   option bits return KERN_INVALID_ARGUMENT; ledger tag 2 (Network) and
   option bits 0-1 return KERN_NO_ACCESS; unknown tags return
   KERN_INVALID_ARGUMENT.  Accepted tags are -1,0,1,3,4,5 with bit 2 the
   only accepted option bit.  The tagging itself is memory accounting
   only and has no observable effect here (logged once). */
kern_return_t IOSurfaceSetOwnershipIdentity(IOSurfaceRef buffer, task_id_token_t task_id_token, int newLedgerTag, uint32_t newLedgerOptions) {
    if (!Z2Valid(buffer) || task_id_token == MACH_PORT_NULL) return Z2_ERR_INVALID;
    {
        mach_port_type_t tt = 0, st = 0;
        if (mach_port_type(mach_task_self(), task_id_token, &tt) != KERN_SUCCESS ||
            mach_port_type(mach_task_self(), mach_task_self(), &st) != KERN_SUCCESS ||
            tt != st || task_id_token == mach_task_self()) return Z2_ERR_INVALID;
    }
    if (newLedgerOptions & ~7u) return KERN_INVALID_ARGUMENT;
    if (newLedgerTag == 2 || (newLedgerOptions & 3u)) return KERN_NO_ACCESS;
    if (newLedgerTag != -1 && newLedgerTag != 0 && newLedgerTag != 1 &&
        newLedgerTag != 3 && newLedgerTag != 4 && newLedgerTag != 5) return KERN_INVALID_ARGUMENT;
    static int warned = 0;
    if (!warned) { warned = 1; fprintf(stderr, "[EDEN-UNIMPL] IOSurfaceSetOwnershipIdentity ledger tagging ignored\n"); }
    return KERN_SUCCESS;
}

uint32_t IOSurfaceGetSeed(IOSurfaceRef buffer) {
    if (!Z2Valid(buffer)) return 0;
    __IOSurface *s = (__IOSurface *)buffer;
    if (s->_kernel) {
        uint64_t out = 0;
        if (Z2CallOut1(kW8SelGetSeed, s->_kid, &out) == KERN_SUCCESS) *Z2SeedP(s) = (uint32_t)out;
    }
    return *Z2SeedP(s);
}
size_t IOSurfaceGetAllocSize(IOSurfaceRef b) { return Z2Valid(b) ? ((__IOSurface *)b)->_alloc : 0; }
size_t IOSurfaceGetWidth(IOSurfaceRef b) { return Z2Valid(b) ? ((__IOSurface *)b)->_width : 0; }
size_t IOSurfaceGetHeight(IOSurfaceRef b) { return Z2Valid(b) ? ((__IOSurface *)b)->_height : 0; }
size_t IOSurfaceGetBytesPerElement(IOSurfaceRef b) { return Z2Valid(b) ? ((__IOSurface *)b)->_bpe : 0; }
size_t IOSurfaceGetBytesPerRow(IOSurfaceRef b) { return Z2Valid(b) ? ((__IOSurface *)b)->_bpr : 0; }
size_t IOSurfaceGetElementWidth(IOSurfaceRef b) { return Z2Valid(b) ? ((__IOSurface *)b)->_elemW : 0; }
size_t IOSurfaceGetElementHeight(IOSurfaceRef b) { return Z2Valid(b) ? ((__IOSurface *)b)->_elemH : 0; }
OSType IOSurfaceGetPixelFormat(IOSurfaceRef b) { return Z2Valid(b) ? ((__IOSurface *)b)->_pixfmt : 0; }
void *IOSurfaceGetBaseAddress(IOSurfaceRef b) {
    if (!Z2Valid(b)) return NULL;
    __IOSurface *s = (__IOSurface *)b;
    return s->_buf ? s->_buf + s->_offset : NULL;
}
size_t IOSurfaceGetPlaneCount(IOSurfaceRef b) {
    if (!Z2Valid(b)) return 0;
    __IOSurface *s = (__IOSurface *)b;
    size_t n = CFArrayGetCount(s->_planeDicts);
    return (s->_kernel && s->_kplanes > n) ? s->_kplanes : n;
}

static CFDictionaryRef Z2Plane(IOSurfaceRef b, size_t i) {
    if (!Z2Valid(b)) return NULL;
    __IOSurface *s = (__IOSurface *)b;
    if (CFArrayGetCount(s->_planeDicts) == 0 || i >= (size_t)CFArrayGetCount(s->_planeDicts)) return NULL;
    return CFArrayGetValueAtIndex(s->_planeDicts, i);
}
size_t IOSurfaceGetWidthOfPlane(IOSurfaceRef b, size_t i) { CFDictionaryRef p = Z2Plane(b, i); return p ? (size_t)Z2Num(p, kIOSurfacePlaneWidth, 0) : (i == 0 ? IOSurfaceGetWidth(b) : 0); }
size_t IOSurfaceGetHeightOfPlane(IOSurfaceRef b, size_t i) { CFDictionaryRef p = Z2Plane(b, i); return p ? (size_t)Z2Num(p, kIOSurfacePlaneHeight, 0) : (i == 0 ? IOSurfaceGetHeight(b) : 0); }
size_t IOSurfaceGetBytesPerElementOfPlane(IOSurfaceRef b, size_t i) { CFDictionaryRef p = Z2Plane(b, i); return p ? (size_t)Z2Num(p, kIOSurfacePlaneBytesPerElement, 1) : (i == 0 ? IOSurfaceGetBytesPerElement(b) : 0); }
size_t IOSurfaceGetBytesPerRowOfPlane(IOSurfaceRef b, size_t i) {
    CFDictionaryRef p = Z2Plane(b, i);
    if (p) { long long v = Z2Num(p, kIOSurfacePlaneBytesPerRow, -1); size_t r = 0;
             if (v >= 0) return (size_t)v;
             return Z2DefaultBPR((size_t)Z2Num(p, kIOSurfacePlaneWidth, 0), (size_t)Z2Num(p, kIOSurfacePlaneElementWidth, 1), (size_t)Z2Num(p, kIOSurfacePlaneBytesPerElement, 1), &r) ? r : 0; }
    return i == 0 ? IOSurfaceGetBytesPerRow(b) : 0;
}
size_t IOSurfaceGetElementWidthOfPlane(IOSurfaceRef b, size_t i) { CFDictionaryRef p = Z2Plane(b, i); return p ? (size_t)Z2Num(p, kIOSurfacePlaneElementWidth, 1) : (i == 0 ? IOSurfaceGetElementWidth(b) : 0); }
size_t IOSurfaceGetElementHeightOfPlane(IOSurfaceRef b, size_t i) { CFDictionaryRef p = Z2Plane(b, i); return p ? (size_t)Z2Num(p, kIOSurfacePlaneElementHeight, 1) : (i == 0 ? IOSurfaceGetElementHeight(b) : 0); }
void *IOSurfaceGetBaseAddressOfPlane(IOSurfaceRef b, size_t i) {
    CFDictionaryRef p = Z2Plane(b, i);
    if (p) {
        __IOSurface *s = (__IOSurface *)b;
        long long basev = Z2Num(p, kIOSurfacePlaneBase, -1);
        size_t base = basev >= 0 ? (size_t)basev : (size_t)Z2Num(p, kIOSurfacePlaneOffset, 0);
        return s->_buf ? s->_buf + base : NULL;
    }
    return i == 0 ? IOSurfaceGetBaseAddress(b) : NULL;
}
size_t IOSurfaceGetOffsetOfPlane(IOSurfaceRef b, size_t i) {
    CFDictionaryRef p = Z2Plane(b, i);
    if (p) return (size_t)Z2Num(p, kIOSurfacePlaneOffset, 0);
    if (i == 0 && Z2Valid(b)) return ((__IOSurface *)b)->_offset;
    return 0;
}
size_t IOSurfaceGetSizeOfPlane(IOSurfaceRef b, size_t i) {
    CFDictionaryRef p = Z2Plane(b, i);
    if (p) return (size_t)Z2Num(p, kIOSurfacePlaneSize, 0);
    if (i == 0) return IOSurfaceGetAllocSize(b);
    return 0;
}
/* Host returns 0 for both on plain (non-tiled) surfaces, including when the
   creation properties are set (measured, group y). */
size_t IOSurfaceGetHTPCPredictionSelectorOfPlane(IOSurfaceRef b, size_t i) { (void)b; (void)i; return 0; }
size_t IOSurfaceGetHTPCVerticalHeaderGroupingModeOfPlane(IOSurfaceRef b, size_t i) { (void)b; (void)i; return 0; }
CFTypeRef IOSurfaceCopyGPUPolicies(IOSurfaceRef b) { (void)b; return NULL; }
size_t IOSurfaceGetNumberOfComponentsOfPlane(IOSurfaceRef b, size_t i) {
    /* Host-measured: the count comes from the first present component
       array (creation rejects mismatched present lengths). */
    CFDictionaryRef p = Z2Plane(b, i);
    if (!p) return 0;
    const CFStringRef keys[5] = {
        kIOSurfacePlaneComponentBitDepths, kIOSurfacePlaneComponentNames,
        kIOSurfacePlaneComponentBitOffsets, kIOSurfacePlaneComponentTypes,
        kIOSurfacePlaneComponentRanges,
    };
    for (int ci = 0; ci < 5; ci++) {
        CFTypeRef v = CFDictionaryGetValue(p, keys[ci]);
        if (v && CFGetTypeID(v) == CFArrayGetTypeID()) return CFArrayGetCount((CFArrayRef)v);
    }
    return 0;
}
static long long Z2CompVal(CFArrayRef a, size_t i) {
    if (!a || i >= (size_t)CFArrayGetCount(a)) return 0;
    CFTypeRef v = CFArrayGetValueAtIndex(a, i);
    long long out = 0;
    if (v && CFGetTypeID(v) == CFNumberGetTypeID()) CFNumberGetValue(v, kCFNumberLongLongType, &out);
    return out;
}
static CFArrayRef Z2CompArray(IOSurfaceRef b, size_t pi, CFStringRef key) {
    CFDictionaryRef p = Z2Plane(b, pi);
    if (!p) return NULL;
    CFTypeRef v = CFDictionaryGetValue(p, key);
    return (v && CFGetTypeID(v) == CFArrayGetTypeID()) ? (CFArrayRef)v : NULL;
}
IOSurfaceComponentName IOSurfaceGetNameOfComponentOfPlane(IOSurfaceRef b, size_t pi, size_t ci) { return (IOSurfaceComponentName)Z2CompVal(Z2CompArray(b, pi, kIOSurfacePlaneComponentNames), ci); }
IOSurfaceComponentType IOSurfaceGetTypeOfComponentOfPlane(IOSurfaceRef b, size_t pi, size_t ci) { return (IOSurfaceComponentType)Z2CompVal(Z2CompArray(b, pi, kIOSurfacePlaneComponentTypes), ci); }
IOSurfaceComponentRange IOSurfaceGetRangeOfComponentOfPlane(IOSurfaceRef b, size_t pi, size_t ci) { return (IOSurfaceComponentRange)Z2CompVal(Z2CompArray(b, pi, kIOSurfacePlaneComponentRanges), ci); }
size_t IOSurfaceGetBitDepthOfComponentOfPlane(IOSurfaceRef b, size_t pi, size_t ci) { return (size_t)Z2CompVal(Z2CompArray(b, pi, kIOSurfacePlaneComponentBitDepths), ci); }
size_t IOSurfaceGetBitOffsetOfComponentOfPlane(IOSurfaceRef b, size_t pi, size_t ci) { return (size_t)Z2CompVal(Z2CompArray(b, pi, kIOSurfacePlaneComponentBitOffsets), ci); }
IOSurfaceSubsampling IOSurfaceGetSubsampling(IOSurfaceRef b) {
    /* Host-measured: only the creation value counts; a later
       IOSurfaceSetValue of the same key has no effect. */
    if (!Z2Valid(b)) return 0;
    return (IOSurfaceSubsampling)((__IOSurface *)b)->_subsampling;
}

/* Host-measured: CreationProperties cannot be overwritten through the
   value APIs, and the three base keys cannot be removed individually. */
static int Z2KeyIs(CFStringRef key, CFStringRef other) { return key && CFEqual(key, other); }
/* Host-measured: HorizontalDisparityAdjustment is typed numeric; a
   string or boolean value is ignored (the previous value stays).
   Other keys, including IOSurfaceName, accept any value type. */
static int Z2StrInList(CFTypeRef v, const char *const *list) {
    if (!v || CFGetTypeID(v) != CFStringGetTypeID()) return 0;
    char buf[64];
    if (!CFStringGetCString((CFStringRef)v, buf, sizeof(buf), kCFStringEncodingUTF8)) return 0;
    for (int i = 0; list[i]; i++) if (!strcmp(buf, list[i])) return 1;
    return 0;
}
static void Z2RaiseInvalidArg(CFStringRef reason) {
#if defined(__OBJC__) && __has_include(<objc/runtime.h>)
    {
        typedef id (*Z2Send3)(id, SEL, id, id, id);
        typedef void (*Z2Send0)(id, SEL);
        Class cls = objc_getClass("NSException");
        if (cls) {
            id e = ((Z2Send3)(void *)objc_msgSend)((id)cls, sel_registerName("exceptionWithName:reason:userInfo:"),
                                                   (id)@"NSInvalidArgumentException", (id)reason, nil);
            if (e) ((Z2Send0)(void *)objc_msgSend)(e, sel_registerName("raise"));
            return;
        }
    }
#endif
    fprintf(stderr, "[EDEN-UNIMPL] sniff value rejected\n");
    abort();
}
/* Host-measured (F95/F97): the ColorPrimaries/TransferFunction setters
   send length to non-string values; known CF types without length raise
   NSInvalidArgumentException, CFData and other objects drop silently when
   (int64)length is below the prefix length (15 ColorPrimaries, 17
   TransferFunction) and raise at or above it. */
static void Z2SniffLength(CFStringRef key, CFTypeRef value) {
    if (!value) return;
    int isCP = Z2KeyIs(key, CFSTR("IOSurfaceColorPrimaries"));
    if (!isCP && !Z2KeyIs(key, CFSTR("IOSurfaceTransferFunction"))) return;
    long long limit = isCP ? 15 : 17;
    CFTypeID t = CFGetTypeID(value);
    if (t == CFStringGetTypeID()) return;
    if (t == CFDataGetTypeID()) {
        if ((long long)CFDataGetLength((CFDataRef)value) >= limit)
            Z2RaiseInvalidArg((CFStringRef)@"value does not respond to length");
        return;
    }
    if (value == kCFNull || t == CFNumberGetTypeID() || t == CFBooleanGetTypeID() ||
        t == CFArrayGetTypeID() || t == CFDictionaryGetTypeID() || t == CFSetGetTypeID() ||
        t == CFDateGetTypeID() || t == CFUUIDGetTypeID() || t == CFURLGetTypeID()) {
        Z2RaiseInvalidArg((CFStringRef)@"value does not respond to length");
        return;
    }
#if defined(__OBJC__) && __has_include(<objc/runtime.h>)
    {
        typedef unsigned long (*Z2LenFn)(id, SEL);
        unsigned long len = ((Z2LenFn)(void *)objc_msgSend)((id)value, sel_registerName("length"));
        if ((long long)len >= limit)
            Z2RaiseInvalidArg((CFStringRef)@"value does not respond to length");
    }
#else
    (void)value;
#endif
}
/* Host-measured: codepoint keys accept only recognized string values;
   anything else is dropped (except the ColorPrimaries/TransferFunction
   length send in Z2SniffLength, which raises for most non-strings). */
static int Z2SniffOK(CFStringRef key, CFTypeRef value) {
    static const char *const cpList[] = {"DCI_P3", "EBU_3213", "ITU_R_2020", "ITU_R_709_2", "JEDEC_P22", "P3_D65", "SMPTE_C", NULL};
    static const char *const tfList[] = {"ITU_R_2100_HLG", "ITU_R_2020", "ITU_R_709_2", "Linear", "SMPTE_240M_1995", "SMPTE_ST_2084_PQ", "SMPTE_ST_428_1", "UseGamma", "aYCC", "IEC_sRGB", "sRGB", NULL};
    static const char *const csList[] = {"4:1:1", "4:2:0", "4:2:2", NULL};
    static const char *const fdList[] = {"SpatialFirstLineEarly", "SpatialFirstLineLate", "TemporalBottomFirst", "TemporalTopFirst", NULL};
    if (Z2KeyIs(key, CFSTR("IOSurfaceColorPrimaries"))) return Z2StrInList(value, cpList);
    if (Z2KeyIs(key, CFSTR("IOSurfaceTransferFunction"))) return Z2StrInList(value, tfList);
    if (Z2KeyIs(key, CFSTR("IOSurfaceChromaSubsampling"))) return Z2StrInList(value, csList);
    if (Z2KeyIs(key, CFSTR("IOSurfaceFieldDetail"))) return Z2StrInList(value, fdList);
    return 1;
}
static int Z2ValueTypeOK(CFStringRef key, CFTypeRef value) {
    Z2SniffLength(key, value);
    /* Host-measured: the YCbCrMatrix key cannot be set through the
       value APIs at all; the matrix lives behind its own accessors. */
    if (Z2KeyIs(key, kIOSurfaceYCbCrMatrix)) return 0;
    if (!Z2SniffOK(key, value)) return 0;
    if (Z2KeyIs(key, CFSTR("HorizontalDisparityAdjustment")) ||
        Z2KeyIs(key, CFSTR("IOSurfaceFieldCount")))
        return value && CFGetTypeID(value) == CFNumberGetTypeID();
    return 1;
}
/* Host-measured: IOSurfaceColorSpaceID accepts numbers and any
   non-number set clears the stored value. */
static int Z2CSIDClear(CFStringRef key, CFTypeRef value) {
    return Z2KeyIs(key, CFSTR("IOSurfaceColorSpaceID")) &&
        (!value || CFGetTypeID(value) != CFNumberGetTypeID());
}
/* Converts a value for storage (HDA int16 coercion, pre-read serialization);
   returns a retained object, or NULL to skip storing. */
static CFTypeRef Z2StoredValue(__IOSurface *s, CFStringRef key, CFTypeRef value) {
    if (!value) return NULL;
    CFTypeRef v = value;
    CFNumberRef hn = NULL;
    CFStringRef canon = NULL;
    if (Z2KeyIs(key, CFSTR("HorizontalDisparityAdjustment"))) {
        hn = Z2HDANumber(value);
        if (!hn) return NULL;
        v = (CFTypeRef)hn;
    }
    /* Host-measured: two TransferFunction aliases store under their
       canonical codepoint names. */
    if (Z2KeyIs(key, CFSTR("IOSurfaceTransferFunction")) && CFGetTypeID(value) == CFStringGetTypeID()) {
        char buf[32];
        if (CFStringGetCString((CFStringRef)value, buf, sizeof(buf), kCFStringEncodingUTF8)) {
            const char *cn = NULL;
            if (!strcmp(buf, "sRGB")) cn = "IEC_sRGB";
            else if (!strcmp(buf, "ITU_R_2020")) cn = "ITU_R_709_2";
            if (cn) { canon = CFStringCreateWithCString(kCFAllocatorDefault, cn, kCFStringEncodingUTF8); v = (CFTypeRef)canon; }
        }
    }
    CFTypeRef out;
    if (s->_shared && !s->_shared->mat) out = Z2SerVal(v);
    else out = (CFTypeRef)CFRetain(v);
    if (hn) CFRelease(hn);
    if (canon) CFRelease(canon);
    return out;
}
void IOSurfaceSetValue(IOSurfaceRef b, CFStringRef key, CFTypeRef value) {
    if (!Z2Valid(b) || !key) return;
    if (Z2KeyIs(key, CFSTR("CreationProperties"))) return;
    if (!Z2ValueTypeOK(key, value)) return;
    if (!Z2ValOK(value)) return;
    __IOSurface *s = (__IOSurface *)b;
    if (s->_kernel) Z2MetaRead(s);
    if (Z2CSIDClear(key, value)) {
        CFDictionaryRemoveValue(s->_values, key);
        if (s->_kernel) Z2MetaWrite(s);
        return;
    }
    CFTypeRef stored = Z2StoredValue(s, key, value);
    if (stored) { CFDictionarySetValue(s->_values, key, stored); CFRelease(stored); }
    if (s->_kernel) Z2MetaWrite(s);
}
CFTypeRef IOSurfaceCopyValue(IOSurfaceRef b, CFStringRef key) {
    if (!Z2Valid(b) || !key) return NULL;
    __IOSurface *s = (__IOSurface *)b;
    if (s->_shared) s->_shared->mat = 1;
    if (s->_kernel) Z2MetaRead(s);
    CFTypeRef v = CFDictionaryGetValue(s->_values, key);
    return v ? CFRetain(v) : NULL;
}
void IOSurfaceRemoveValue(IOSurfaceRef b, CFStringRef key) {
    if (!Z2Valid(b) || !key) return;
    if (Z2KeyIs(key, kIOSurfaceName) || Z2KeyIs(key, CFSTR("HorizontalDisparityAdjustment")) ||
        Z2KeyIs(key, CFSTR("CreationProperties"))) return;
    __IOSurface *s = (__IOSurface *)b;
    if (s->_kernel) Z2MetaRead(s);
    CFDictionaryRemoveValue(s->_values, key);
    /* Host-measured: removing the YCbCrMatrix key clears the matrix. */
    if (Z2KeyIs(key, kIOSurfaceYCbCrMatrix) && s->_shared) s->_shared->ycbcr = 0;
    if (s->_kernel) Z2MetaWrite(s);
}
static void Z2SetOne(const void *key, const void *value, void *ctx) {
    __IOSurface *s = (__IOSurface *)ctx;
    if (Z2KeyIs((CFStringRef)key, CFSTR("CreationProperties"))) return;
    if (!Z2ValueTypeOK((CFStringRef)key, (CFTypeRef)value)) return;
    if (!Z2ValOK((CFTypeRef)value)) return;
    if (Z2CSIDClear((CFStringRef)key, (CFTypeRef)value)) {
        CFDictionaryRemoveValue(s->_values, key);
        return;
    }
    CFTypeRef stored = Z2StoredValue(s, (CFStringRef)key, (CFTypeRef)value);
    if (stored) { CFDictionarySetValue(s->_values, key, stored); CFRelease(stored); }
}
/* Host-measured (F97): typed keys apply first (a sniff raise propagates
   with no arbitrary keys stored); arbitrary keys store only when every
   value in the dictionary passes the value gate. */
static int Z2IsTypedKey(CFStringRef key) {
    return Z2KeyIs(key, CFSTR("IOSurfaceColorPrimaries")) || Z2KeyIs(key, CFSTR("IOSurfaceTransferFunction")) ||
        Z2KeyIs(key, CFSTR("IOSurfaceChromaSubsampling")) || Z2KeyIs(key, CFSTR("IOSurfaceFieldDetail")) ||
        Z2KeyIs(key, CFSTR("HorizontalDisparityAdjustment")) || Z2KeyIs(key, CFSTR("IOSurfaceFieldCount")) ||
        Z2KeyIs(key, CFSTR("IOSurfaceColorSpaceID")) || Z2KeyIs(key, kIOSurfaceName) ||
        Z2KeyIs(key, kIOSurfaceYCbCrMatrix) || Z2KeyIs(key, CFSTR("CreationProperties"));
}
static void Z2SetOneTyped(const void *key, const void *value, void *ctx) {
    if (Z2IsTypedKey((CFStringRef)key)) Z2SetOne(key, value, ctx);
}
static void Z2SetOneArb(const void *key, const void *value, void *ctx) {
    if (!Z2IsTypedKey((CFStringRef)key)) Z2SetOne(key, value, ctx);
}
static void Z2CheckArb(const void *key, const void *value, void *ctx) {
    (void)key;
    if (!Z2ValOK((CFTypeRef)value)) *(int *)ctx = 1;
}
void IOSurfaceSetValues(IOSurfaceRef b, CFDictionaryRef kv) {
    if (!Z2Valid(b) || !kv) return;
    __IOSurface *s = (__IOSurface *)b;
    if (s->_kernel) Z2MetaRead(s);
    CFDictionaryApplyFunction(kv, Z2SetOneTyped, s);
    int arbBad = 0;
    CFDictionaryApplyFunction(kv, Z2CheckArb, &arbBad);
    if (!arbBad) CFDictionaryApplyFunction(kv, Z2SetOneArb, s);
    if (s->_kernel) Z2MetaWrite(s);
}
CFDictionaryRef IOSurfaceCopyAllValues(IOSurfaceRef b) {
    if (!Z2Valid(b)) return NULL;
    __IOSurface *s = (__IOSurface *)b;
    if (s->_shared) s->_shared->mat = 1;
    if (s->_kernel) Z2MetaRead(s);
    return CFDictionaryCreateCopy(kCFAllocatorDefault, s->_values);
}
void IOSurfaceRemoveAllValues(IOSurfaceRef b) {
    if (!Z2Valid(b)) return;
    __IOSurface *s = (__IOSurface *)b;
    if (s->_kernel) Z2MetaRead(s);
    /* Host keeps the three base keys after a remove-all.  Mutate in place:
       every ref of the surface shares the dictionary. */
    CFTypeRef name = CFDictionaryGetValue(s->_values, kIOSurfaceName);
    CFTypeRef hda = CFDictionaryGetValue(s->_values, CFSTR("HorizontalDisparityAdjustment"));
    CFTypeRef cp = CFDictionaryGetValue(s->_values, CFSTR("CreationProperties"));
    if (name) CFRetain(name);
    if (hda) CFRetain(hda);
    if (cp) CFRetain(cp);
    CFDictionaryRemoveAllValues(s->_values);
    if (name) { CFDictionarySetValue(s->_values, kIOSurfaceName, name); CFRelease(name); }
    if (hda) { CFDictionarySetValue(s->_values, CFSTR("HorizontalDisparityAdjustment"), hda); CFRelease(hda); }
    if (cp) { CFDictionarySetValue(s->_values, CFSTR("CreationProperties"), cp); CFRelease(cp); }
    if (s->_kernel) Z2MetaWrite(s);
}

/* Host-measured: IOSurfaceCreateMachPort hands out a send-only right; the
   watcher keeps the receive name so it can answer ID queries.
   mach_port_extract_right(MAKE_SEND) on a receive right installs the send
   right under the poly name (the receive name) and leaves the returned
   port name invalid, so use whichever name is live. */
static int Z2PortLive(mach_port_t port) {
    mach_port_urefs_t refs = 0;
    return mach_port_get_refs(mach_task_self(), port, MACH_PORT_RIGHT_SEND, &refs) == KERN_SUCCESS && refs > 0;
}
static mach_port_t Z2WatcherPort(uint64_t kid) {
    mach_port_t rcv = MACH_PORT_NULL, snd = MACH_PORT_NULL;
    if (mach_port_allocate(mach_task_self(), MACH_PORT_RIGHT_RECEIVE, &rcv) != KERN_SUCCESS) return MACH_PORT_NULL;
    mach_port_t tmp = rcv;
    if (mach_port_extract_right(mach_task_self(), rcv, MACH_MSG_TYPE_MAKE_SEND, &tmp, &snd) != KERN_SUCCESS) {
        mach_port_destroy(mach_task_self(), rcv);
        return MACH_PORT_NULL;
    }
    mach_port_t port = Z2PortLive(snd) ? snd : (Z2PortLive(tmp) ? tmp : MACH_PORT_NULL);
    if (port == MACH_PORT_NULL) {
        mach_port_destroy(mach_task_self(), rcv);
        return MACH_PORT_NULL;
    }
    Z2PortTableSet(port, kid);
    Z2StartWatcher(rcv, kid);
    return port;
}
mach_port_t IOSurfaceCreateMachPort(IOSurfaceRef b) {
    if (!Z2Valid(b)) return MACH_PORT_NULL;
    __IOSurface *s = (__IOSurface *)b;
    if (s->_kernel) {
        io_connect_t c = Z2Conn();
        if (c) {
            uint64_t in = s->_kid, outPort = 0;
            uint32_t oc = 1;
            kern_return_t kr = IOConnectCallScalarMethod(c, kW8SelCreateMachPort, &in, 1, &outPort, &oc);
            Z2DBG("createMachPort kid=%llu kr=%x outPort=%u\n", (unsigned long long)s->_kid, kr, (unsigned)outPort);
            if (kr == KERN_SUCCESS && outPort) {
                Z2PortTableSet((mach_port_t)outPort, s->_kid);
                Z2PortAdd(s, (mach_port_t)outPort);
                return (mach_port_t)outPort;
            }
            /* Older kext without kW8SelCreateMachPort: watcher-thread identity.
               It rejects unknown selectors with kIOReturnBadArgument (its
               externalMethod bound), newer IOUserClient returns Unsupported. */
            if ((kr == (kern_return_t)0xE00002C7 || kr == (kern_return_t)0xE00002C2) &&
                IOConnectCallScalarMethod(c, kW8SelMachPortRef, &in, 1, NULL, NULL) == KERN_SUCCESS) {
                mach_port_t port = Z2WatcherPort(s->_kid);
                if (port != MACH_PORT_NULL) { Z2PortAdd(s, port); return port; }
            }
        }
    }
    mach_port_t port = Z2WatcherPort(s->_kid);
    if (port == MACH_PORT_NULL) {
        static mach_port_t synth = 0x10000;
        port = synth++;
        fprintf(stderr, "[EDEN-UNIMPL] IOSurfaceCreateMachPort real port unavailable, synthetic %u\n", port);
    }
    /* Host-measured: the port keeps the surface alive, so a lookup from the
       port works after every IOSurfaceRef is released.  The registry entry
       holds a ref until the last send right is gone. */
    CFNumberRef pn = CFNumberCreate(kCFAllocatorDefault, kCFNumberIntType, &port);
    if (pn) { CFDictionarySetValue(Z2PortRegistry(), pn, s); CFRelease(pn); }
    Z2PortAdd(s, port);
    return port;
}
static IOSurfaceRef Z2LookupFromMachPort(mach_port_t port, int checkRefs) {
    if (port == MACH_PORT_NULL) return NULL;
    /* Ports registered by IOSurfaceCreateMachPort in this process resolve
       locally: Eden libxpc mach-send objects store the name without
       retaining a send right, so the extracted port can have zero send
       urefs while its xpc object is alive (the XPC path passes
       checkRefs=0).  Direct lookups follow the host: a port whose send
       rights are all deallocated no longer resolves.  The send-rights
       gate below still rejects unregistered names (host-measured). */
    {
        CFNumberRef pn = CFNumberCreate(kCFAllocatorDefault, kCFNumberIntType, &port);
        IOSurfaceRef held = NULL;
        if (pn) {
            CFTypeRef v = CFDictionaryGetValue(Z2PortRegistry(), pn);
            if (v && CFGetTypeID(v) == Z2TypeID()) held = (IOSurfaceRef)v;
        }
        if (held) {
            if (checkRefs && !Z2PortLive(port)) {
                if (pn) CFDictionaryRemoveValue(Z2PortRegistry(), pn);
                if (pn) CFRelease(pn);
                return NULL;
            }
            if (pn) CFRelease(pn);
            return Z2Wrapper((__IOSurface *)held);
        }
        if (pn) CFRelease(pn);
    }
    /* Host-measured: the task, host and thread ports are never surface
       ports.  Passing a special port to the kext lookup trips a kernel port
       guard and kills the process, so reject them first. */
    if (port == mach_task_self()) return NULL;
    {
        mach_port_t hp = mach_host_self();
        mach_port_t tp = mach_thread_self();
        int special = (port == hp || port == tp);
        mach_port_deallocate(mach_task_self(), hp);
        mach_port_deallocate(mach_task_self(), tp);
        if (special) return NULL;
    }
    Z2DBG("lookup port=%u checkRefs=%d\n", (unsigned)port, checkRefs);
    int portLive = Z2PortLive(port);
    if (checkRefs && !portLive) return NULL;
    if (portLive) {
        io_connect_t c = Z2Conn();
        if (c) {
            W8SurfaceInfo info;
            memset(&info, 0, sizeof(info));
            uint64_t outID = 0;
            uint32_t oc = 1;
            size_t osz = sizeof(info);
            uint64_t inPort = (uint64_t)port;
            kern_return_t kr = IOConnectCallMethod(c, kW8SelLookupMachPort, &inPort, 1, NULL, 0,
                &outID, &oc, &info, &osz);
            Z2DBG("lookupport port=%u kr=%x id=%llu\n", (unsigned)port, kr, (unsigned long long)outID);
            if (kr == KERN_SUCCESS && outID) return Z2NewKernel(&info, outID);
            /* kIOReturnNotFound (0xE00002F0): kernel confirmed this live port is
               not an IOSurfacePortToken. Return NULL immediately so reused port
               names never alias stale Z2PortTable entries or block on Z2QueryPortID. */
            if (kr == (kern_return_t)0xE00002F0) return NULL;
            /* Older kext without kW8SelLookupMachPort: watcher-thread port.
               Unknown selectors come back as BadArgument from its
               externalMethod bound, Unsupported from newer IOUserClient. */
            if (kr == (kern_return_t)0xE00002C7 || kr == (kern_return_t)0xE00002C2) {
                uint64_t id = Z2PortTableGet(port);
                if (!id) id = Z2QueryPortID(port);
                if (id) {
                    size_t osz2 = sizeof(info);
                    kern_return_t k2 = IOConnectCallMethod(c, kW8SelLookupCapable, &id, 1, NULL, 0, NULL, NULL, &info, &osz2);
                    Z2DBG("lookupcapable id=%llu kr=%x\n", (unsigned long long)id, k2);
                    if (k2 == KERN_SUCCESS) return Z2NewKernel(&info, id);
                    return NULL;
                }
            }
        }
    } else if (!checkRefs) {
        uint64_t kid = Z2PortTableGet(port);
        if (kid) {
            io_connect_t c = Z2Conn();
            if (c) {
                W8SurfaceInfo info;
                memset(&info, 0, sizeof(info));
                size_t osz = sizeof(info);
                if (IOConnectCallMethod(c, kW8SelLookupCapable, &kid, 1, NULL, 0, NULL, NULL, &info, &osz) == KERN_SUCCESS)
                    return Z2NewKernel(&info, kid);
            }
        }
    }
    CFNumberRef pn = CFNumberCreate(kCFAllocatorDefault, kCFNumberIntType, &port);
    IOSurfaceRef held = NULL;
    if (pn) {
        CFTypeRef v = CFDictionaryGetValue(Z2PortRegistry(), pn);
        if (v && CFGetTypeID(v) == Z2TypeID()) held = (IOSurfaceRef)v;
        CFRelease(pn);
    }
    return held ? Z2Wrapper((__IOSurface *)held) : NULL;
}
IOSurfaceRef IOSurfaceLookupFromMachPort(mach_port_t port) {
    return Z2LookupFromMachPort(port, 1);
}

/* Alignment/maximum values measured on the macOS host (2026-12-12):
   rows align 128 with max 32768; offsets/bases align 16384; width/height
   (incl. planes) max 16384; everything else aligns 1 with no maximum. */
size_t IOSurfaceGetPropertyAlignment(CFStringRef p) {
    /* Host-measured (F95): a NULL property traps (SIGTRAP) in all three
       property accessors. */
    if (!p) __builtin_trap();
    if (CFEqual(p, kIOSurfaceBytesPerRow) || CFEqual(p, kIOSurfacePlaneBytesPerRow)) return 128;
    if (CFEqual(p, kIOSurfaceOffset) || CFEqual(p, kIOSurfacePlaneOffset) || CFEqual(p, kIOSurfacePlaneBase)) return 16384;
    return 1;
}
size_t IOSurfaceAlignProperty(CFStringRef property, size_t value) {
    size_t a = IOSurfaceGetPropertyAlignment(property);
    if (a <= 1) return value;
    /* Host-measured: the alignment is computed on the low 32 bits of
       the value, wrapping at 2^32 (0xFFFFFFFF aligns to 0). */
    uint32_t v = (uint32_t)value;
    uint32_t r = (v + (uint32_t)(a - 1)) & ~(uint32_t)(a - 1);
    return (size_t)r;
}
size_t IOSurfaceGetPropertyMaximum(CFStringRef p) {
    if (!p) __builtin_trap();
    if (CFEqual(p, kIOSurfaceBytesPerRow) || CFEqual(p, kIOSurfacePlaneBytesPerRow)) return 32768;
    if (CFEqual(p, kIOSurfaceWidth) || CFEqual(p, kIOSurfaceHeight) ||
        CFEqual(p, kIOSurfacePlaneWidth) || CFEqual(p, kIOSurfacePlaneHeight)) return 16384;
    return 0;
}
/* Host-measured (macOS 26, 2026-12-15): the per-process use count is the
   sum of the category counts, a plain increment/decrement is category 0,
   and a 0->1 or 1->0 total transition moves the global in-use count. */
static int32_t Z2LocalUseTotal(__IOSurface *s) {
    return Z2CatGet(s, 0) + Z2CatGet(s, 1);
}
static void Z2UseAdd(__IOSurface *s, uint32_t cat, int32_t d) {
    int32_t before = Z2LocalUseTotal(s);
    Z2CatAdd(s, cat, d, NULL);
    int32_t after = Z2LocalUseTotal(s);
    /* The allocation-wide token moves on each surface's own 0<->positive
       local transition, so a child's use keeps its parent in use. */
    if (s->_backing) {
        if (before == 0 && after > 0) __atomic_add_fetch(&s->_backing->globalUse, 1, __ATOMIC_RELAXED);
        else if (before > 0 && after == 0) {
            int32_t gv = __atomic_sub_fetch(&s->_backing->globalUse, 1, __ATOMIC_RELAXED);
            if (gv < 0) __atomic_store_n(&s->_backing->globalUse, 0, __ATOMIC_RELAXED);
        }
    }
    if (s->_kernel) {
        if (before == 0 && after > 0) Z2CallOut1(kW8SelIncUse, s->_kid, NULL);
        else if (before > 0 && after == 0) Z2CallOut1(kW8SelDecUse, s->_kid, NULL);
    }
}
void IOSurfaceIncrementUseCount(IOSurfaceRef b) {
    if (!Z2Valid(b)) return;
    Z2UseAdd((__IOSurface *)b, 0, 1);
}
void IOSurfaceDecrementUseCount(IOSurfaceRef b) {
    if (!Z2Valid(b)) return;
    Z2UseAdd((__IOSurface *)b, 0, -1);
}
int32_t IOSurfaceGetUseCount(IOSurfaceRef b) {
    if (!Z2Valid(b)) return 0;
    return Z2LocalUseTotal((__IOSurface *)b);
}
Boolean IOSurfaceIsInUse(IOSurfaceRef b) {
    if (!Z2Valid(b)) return FALSE;
    __IOSurface *s = (__IOSurface *)b;
    /* Prune dead mach ports first: on the kernel path this also balances the
       use held by IOSurfaceCreateMachPort. */
    int portHeld = Z2PortHeld(s);
    if (s->_kernel) {
        uint64_t out = 0;
        if (Z2CallOut1(kW8SelGetGlobalUse, s->_kid, &out) == KERN_SUCCESS && out > 0) return TRUE;
    }
    if (Z2LocalUseTotal(s) > 0) return TRUE;
    if (s->_backing && __atomic_load_n(&s->_backing->globalUse, __ATOMIC_RELAXED) > 0) return TRUE;
    return portHeld ? TRUE : FALSE;
}
Boolean IOSurfaceAllowsPixelSizeCasting(IOSurfaceRef b) {
    if (!Z2Valid(b)) return FALSE;
    return ((__IOSurface *)b)->_cast ? TRUE : FALSE;
}
#if __has_include(<xpc/xpc.h>)
/* Host-measured: CreateXPCObject returns a mach-send-right xpc object
   (not a dictionary); it keeps the surface in use until released, and
   LookupFromXPCObject recovers the surface from the enclosed port.
   libxpc exports the mach-send constructors without SDK declarations,
   so they are resolved at runtime. */
typedef xpc_object_t (*Z2XpcSendCreateFn)(mach_port_t);
typedef mach_port_t (*Z2XpcSendGetRightFn)(xpc_object_t);
static Z2XpcSendCreateFn Z2XpcCreateFn(void) {
    static Z2XpcSendCreateFn fn = NULL;
    static int tried = 0;
    if (!tried) { tried = 1; fn = (Z2XpcSendCreateFn)dlsym(RTLD_DEFAULT, "xpc_mach_send_create"); }
    return fn;
}
static Z2XpcSendGetRightFn Z2XpcGetRightFn(void) {
    static Z2XpcSendGetRightFn fn = NULL;
    static int tried = 0;
    if (!tried) { tried = 1; fn = (Z2XpcSendGetRightFn)dlsym(RTLD_DEFAULT, "xpc_mach_send_get_right"); }
    return fn;
}
static CFMutableDictionaryRef Z2XpcPtrMap(void) {
    static CFMutableDictionaryRef d = NULL;
    if (!d) d = CFDictionaryCreateMutable(kCFAllocatorDefault, 0, &kCFTypeDictionaryKeyCallBacks, &kCFTypeDictionaryValueCallBacks);
    return d;
}
static pthread_mutex_t z2XpcMapLock = PTHREAD_MUTEX_INITIALIZER;
static void Z2XpcPtrMapSet(xpc_object_t o, mach_port_t port) {
    long long k = (long long)(uintptr_t)o, v = (long long)port;
    CFNumberRef kn = CFNumberCreate(kCFAllocatorDefault, kCFNumberLongLongType, &k);
    CFNumberRef vn = CFNumberCreate(kCFAllocatorDefault, kCFNumberLongLongType, &v);
    pthread_mutex_lock(&z2XpcMapLock);
    if (kn && vn) CFDictionarySetValue(Z2XpcPtrMap(), kn, vn);
    pthread_mutex_unlock(&z2XpcMapLock);
    if (kn) CFRelease(kn);
    if (vn) CFRelease(vn);
}
static mach_port_t Z2XpcPtrMapGet(xpc_object_t o) {
    long long k = (long long)(uintptr_t)o, v = 0;
    CFNumberRef kn = CFNumberCreate(kCFAllocatorDefault, kCFNumberLongLongType, &k);
    pthread_mutex_lock(&z2XpcMapLock);
    CFTypeRef val = kn ? CFDictionaryGetValue(Z2XpcPtrMap(), kn) : NULL;
    if (val && CFGetTypeID(val) == CFNumberGetTypeID()) CFNumberGetValue(val, kCFNumberLongLongType, &v);
    pthread_mutex_unlock(&z2XpcMapLock);
    if (kn) CFRelease(kn);
    return (mach_port_t)v;
}
#endif
xpc_object_t IOSurfaceCreateXPCObject(IOSurfaceRef b) {
    if (!Z2Valid(b)) return NULL;
#if __has_include(<xpc/xpc.h>)
    Z2XpcSendCreateFn createFn = Z2XpcCreateFn();
    if (createFn) {
        mach_port_t port = IOSurfaceCreateMachPort(b);
        if (port == MACH_PORT_NULL) return NULL;
        xpc_object_t o = createFn(port);
        mach_port_deallocate(mach_task_self(), port);
        if (o) Z2XpcPtrMapSet(o, port);
        return o;
    }
    static int warned = 0;
    if (!warned) { warned = 1; fprintf(stderr, "[EDEN-UNIMPL] IOSurfaceCreateXPCObject mach-send objects unavailable, dictionary fallback\n"); }
    {
        __IOSurface *s = (__IOSurface *)b;
        xpc_object_t d = xpc_dictionary_create(NULL, NULL, 0);
        if (!d) return NULL;
        xpc_dictionary_set_uint64(d, "w8.surfaceID", s->_kernel ? s->_kid : (uint64_t)s->_id);
        xpc_dictionary_set_int64(d, "w8.kernel", s->_kernel ? 1 : 0);
        return d;
    }
#else
    static int warned = 0;
    if (!warned) { warned = 1; fprintf(stderr, "[EDEN-UNIMPL] IOSurfaceCreateXPCObject (no xpc headers)\n"); }
    return NULL;
#endif
}
IOSurfaceRef IOSurfaceLookupFromXPCObject(xpc_object_t xobj) {
    if (!xobj) return NULL;
#if __has_include(<xpc/xpc.h>)
    Z2XpcSendGetRightFn getFn = Z2XpcGetRightFn();
    if (getFn) {
        /* xpc_mach_send_get_right returns a borrowed name (the object
           keeps its reference); do not deallocate it.  A NULL name means
           the object is not a mach-send object: the pointer-keyed map
           below must not be consulted for it (a freed mach-send object's
           address can be reused by an unrelated xpc object). */
        mach_port_t port = getFn(xobj);
        if (port != MACH_PORT_NULL) {
            IOSurfaceRef r = Z2LookupFromMachPort(port, 0);
            if (r) return r;
            mach_port_t mp = Z2XpcPtrMapGet(xobj);
            if (mp != MACH_PORT_NULL && mp != port) return Z2LookupFromMachPort(mp, 0);
            return NULL;
        }
    }
    if (Z2XpcCreateFn()) return NULL;
    if (xpc_get_type(xobj) != XPC_TYPE_DICTIONARY) return NULL;
    uint64_t id = xpc_dictionary_get_uint64(xobj, "w8.surfaceID");
    if (!id) return NULL;
    if (xpc_dictionary_get_int64(xobj, "w8.kernel")) {
        io_connect_t c = Z2Conn();
        if (!c) return NULL;
        W8SurfaceInfo info;
        memset(&info, 0, sizeof(info));
        size_t osz = sizeof(info);
        kern_return_t kr = IOConnectCallMethod(c, kW8SelLookupCapable, &id, 1, NULL, 0, NULL, NULL, &info, &osz);
        if (kr == KERN_SUCCESS) return Z2NewKernel(&info, id);
        return NULL;
    }
    {
        __IOSurface *held = Z2RegistryFind((IOSurfaceID)id);
        if (!held) return NULL;
        IOSurfaceRef w = Z2Wrapper(held);
        CFRelease(held);
        return w;
    }
#else
    (void)xobj;
    return NULL;
#endif
}

/* ---- SPI breadth, host-measured on macOS 26 (2026-12-14) ----
   Every value here was printed by a host probe; see Docs/compat/F39.md
   for what was measured and what is still a gap. */

IOSurfaceID IOSurfaceGetParentID(IOSurfaceRef b) {
    return Z2Valid(b) ? ((__IOSurface *)b)->_parentID : 0;
}
/* Host-measured: a child shares the parent's allocation (and purge
   state) with its own seed, locks, use counts and attachments; a child
   of a child fails.  NULL or empty properties give a dimensionless
   child of the parent's allocation size. */
IOSurfaceRef IOSurfaceCreateChildSurface(IOSurfaceRef parent, CFDictionaryRef properties) {
    if (!Z2Valid(parent)) return NULL;
    __IOSurface *p = (__IOSurface *)parent;
    if (p->_isChild) return NULL;
    /* Host-measured: any nonzero protection options on the parent make
       child creation fail. */
    if (p->_prot != 0) return NULL;
    __IOSurface *s = (__IOSurface *)_CFRuntimeCreateInstance(kCFAllocatorDefault, Z2TypeID(),
        sizeof(__IOSurface) - sizeof(CFRuntimeBase), 0);
    if (s == NULL) return NULL;
    s->_planeDicts = CFArrayCreateMutable(kCFAllocatorDefault, 0, &kCFTypeArrayCallBacks);
    if (!Z2FillSurface(s, properties, p)) { CFRelease(s); return NULL; }
    Z2RegistryAdd(s);
    return (IOSurfaceRef)s;
}
/* Host: 0 for a plain surface; nonzero, stable per surface and different
   between surfaces for the trace id. */
uint64_t IOSurfaceGetRegistryID(IOSurfaceRef b) {
    (void)b;
    return 0;
}
uint64_t IOSurfaceGetTraceID(IOSurfaceRef b) {
    return Z2Valid(b) ? ((__IOSurface *)b)->_trace : 0;
}
uint64_t IOSurfaceGetProtectionOptions(IOSurfaceRef b) {
    return Z2Valid(b) ? ((__IOSurface *)b)->_prot : 0;
}
/* Host: TRUE iff every requested bit is in the surface's expanded options. */
Boolean IOSurfaceSupportsProtectionOptions(IOSurfaceRef b, uint64_t options) {
    if (!Z2Valid(b)) return FALSE;
    return (options & ~((__IOSurface *)b)->_prot) == 0 ? TRUE : FALSE;
}
int IOSurfaceGetCacheMode(IOSurfaceRef b) {
    return Z2Valid(b) ? (int)((__IOSurface *)b)->_cacheMode : 0;
}
Boolean IOSurfaceIsTiled(IOSurfaceRef b) {
    (void)b;
    return FALSE;
}
Boolean IOSurfaceIsSysMemOnly(IOSurfaceRef b) {
    return Z2Valid(b) ? (Boolean)((__IOSurface *)b)->_sysMem : FALSE;
}
Boolean IOSurfaceIsDisplayable(IOSurfaceRef b) {
    return Z2Valid(b) ? (Boolean)((__IOSurface *)b)->_disp : FALSE;
}
Boolean IOSurfaceIsMetalSharedTexture(IOSurfaceRef b) {
    return Z2Valid(b) ? (Boolean)((__IOSurface *)b)->_metal : FALSE;
}
size_t IOSurfaceGetSliceCount(IOSurfaceRef b) {
    return Z2Valid(b) ? 1 : 0;
}
uint32_t IOSurfaceGetProhibitUseCount(IOSurfaceRef b) {
    (void)b;
    return 0;
}
uint32_t IOSurfaceGetWiringAssertionCount(IOSurfaceRef b) {
    if (!Z2Valid(b)) return 0;
    return (uint32_t)Z2CountGet(Z2WireCounts(), ((__IOSurface *)b)->_id);
}
uint32_t IOSurfaceGetTileFormat(IOSurfaceRef b) {
    return Z2Valid(b) ? ((__IOSurface *)b)->_tilefmt : 0;
}
uint32_t IOSurfaceGetAddressFormatOfPlane(IOSurfaceRef b, size_t planeIndex) {
    CFDictionaryRef p = Z2Plane(b, planeIndex);
    if (!p) return 0;
    long long v = 0;
    return Z2HasNumber(p, kIOSurfaceAddressFormat, &v) && v > 0 ? (uint32_t)v : 0;
}
/* Host returns a pointer into a readable graphics comm page; we hand out
   the address of a static page-shaped object (readable, arch-neutral). */
static struct { uint32_t version; uint32_t flags; uint64_t reserved[6]; } z2CommPage;
uintptr_t IOSurfaceGetGraphicsCommPageAddress(IOSurfaceRef b) {
    /* Host-measured: the same page is returned for every surface and
       for a NULL surface. */
    (void)b;
    return (uintptr_t)&z2CommPage;
}

/* Compressed-tile accessors: for a non-tiled surface the host returns 0
   for every size and the surface base address for the data and header
   regions of any valid plane (measured on 1- and 2-plane surfaces);
   invalid planes and slices >= slice count return NULL. */
static int Z2PlaneValid(IOSurfaceRef b, size_t i) {
    if (!Z2Valid(b)) return 0;
    return i == 0 || i < IOSurfaceGetPlaneCount(b);
}
#define Z2_TILE_SIZE(fn) size_t fn(IOSurfaceRef b, size_t i) { (void)b; (void)i; return 0; }
Z2_TILE_SIZE(IOSurfaceGetCompressedTileWidthOfPlane)
Z2_TILE_SIZE(IOSurfaceGetCompressedTileHeightOfPlane)
Z2_TILE_SIZE(IOSurfaceGetBytesPerCompressedTileHeaderOfPlane)
Z2_TILE_SIZE(IOSurfaceGetBytesPerRowOfTileDataOfPlane)
Z2_TILE_SIZE(IOSurfaceGetBytesPerTileDataOfPlane)
Z2_TILE_SIZE(IOSurfaceGetBytesPerRowOfCompressedTileHeaderGroupsOfPlane)
Z2_TILE_SIZE(IOSurfaceGetCompressedTileDataRegionMemoryUsedOfPlane)
Z2_TILE_SIZE(IOSurfaceGetCompressionFootprintOfPlane)
Z2_TILE_SIZE(IOSurfaceGetWidthInCompressedTilesOfPlane)
Z2_TILE_SIZE(IOSurfaceGetHeightInCompressedTilesOfPlane)
Z2_TILE_SIZE(IOSurfaceGetHorizontalPixelOffsetWithinCompressedTileArrayOfPlane)
Z2_TILE_SIZE(IOSurfaceGetVerticalPixelOffsetWithinCompressedTileArrayOfPlane)
#undef Z2_TILE_SIZE
uint32_t IOSurfaceGetCompressionTypeOfPlane(IOSurfaceRef b, size_t i) { (void)b; (void)i; return 0; }
void *IOSurfaceGetBaseAddressOfCompressedTileDataRegionOfPlane(IOSurfaceRef b, size_t i) {
    return Z2PlaneValid(b, i) ? IOSurfaceGetBaseAddress(b) : NULL;
}
void *IOSurfaceGetBaseAddressOfCompressedTileHeaderRegionOfPlane(IOSurfaceRef b, size_t i) {
    return Z2PlaneValid(b, i) ? IOSurfaceGetBaseAddress(b) : NULL;
}
void *IOSurfaceGetBaseAddressOfCompressedTileDataRegionOfSliceAndPlane(IOSurfaceRef b, size_t slice, size_t i) {
    return (slice == 0 && Z2PlaneValid(b, i)) ? IOSurfaceGetBaseAddress(b) : NULL;
}
void *IOSurfaceGetBaseAddressOfCompressedTileHeaderRegionOfSliceAndPlane(IOSurfaceRef b, size_t slice, size_t i) {
    return (slice == 0 && Z2PlaneValid(b, i)) ? IOSurfaceGetBaseAddress(b) : NULL;
}

/* Host-measured: there are 2 categories; a category >= 2 on a valid
   surface raises NSInvalidArgumentException ("category out of range"),
   while a NULL surface is ignored first.  Category increments also move
   the global use count. */
static void Z2CategoryCheck(IOSurfaceRef b, uint32_t category) {
    if (!Z2Valid(b) || category <= 1) return;
#if defined(__OBJC__) && __has_include(<objc/runtime.h>)
    {
        typedef id (*Z2Send3)(id, SEL, id, id, id);
        typedef void (*Z2Send0)(id, SEL);
        Class cls = objc_getClass("NSException");
        if (cls) {
            id e = ((Z2Send3)(void *)objc_msgSend)((id)cls, sel_registerName("exceptionWithName:reason:userInfo:"),
                                                   (id)@"NSInvalidArgumentException", (id)@"category out of range", nil);
            if (e) ((Z2Send0)(void *)objc_msgSend)(e, sel_registerName("raise"));
        }
    }
#endif
    fprintf(stderr, "[EDEN-UNIMPL] use count category %u out of range\n", (unsigned)category);
    abort();
}
size_t IOSurfaceGetNumberOfUseCountCategories(void) { return 2; }
void IOSurfaceIncrementUseCountForCategory(IOSurfaceRef b, uint32_t category) {
    Z2CategoryCheck(b, category);
    if (!Z2Valid(b)) return;
    Z2UseAdd((__IOSurface *)b, category, 1);
}
void IOSurfaceDecrementUseCountForCategory(IOSurfaceRef b, uint32_t category) {
    Z2CategoryCheck(b, category);
    if (!Z2Valid(b)) return;
    Z2UseAdd((__IOSurface *)b, category, -1);
}
Boolean IOSurfaceIsInUseForCategory(IOSurfaceRef b, uint32_t category) {
    Z2CategoryCheck(b, category);
    if (!Z2Valid(b)) return FALSE;
    return Z2CatGet((__IOSurface *)b, category) > 0 ? TRUE : FALSE;
}
Boolean IOSurfaceIsInUseForAnyOtherCategory(IOSurfaceRef b, uint32_t category) {
    Z2CategoryCheck(b, category);
    if (!Z2Valid(b)) return FALSE;
    return Z2CatGet((__IOSurface *)b, category == 0 ? 1 : 0) > 0 ? TRUE : FALSE;
}

/* ---- F44 SPI, host-probed on macOS 26 (2026-12-14, fork-isolated) ----
   Plane lock ignores the plane index (global lock counts, any index
   accepted); seed-of-plane is the global seed; indexed timestamps have
   5 slots (0..4) and Get returns the value directly; extended pixels are
   written through four out-pointers in (left, right, top, bottom) order;
   the YCbCr matrix is a uint64 codepoint set/get pair. */
kern_return_t IOSurfaceLockPlane(IOSurfaceRef b, size_t planeIndex, IOSurfaceLockOptions options, uint32_t *seed) {
    (void)planeIndex;
    return IOSurfaceLock(b, options, seed);
}
kern_return_t IOSurfaceUnlockPlane(IOSurfaceRef b, size_t planeIndex, IOSurfaceLockOptions options, uint32_t *seed) {
    (void)planeIndex;
    return IOSurfaceUnlock(b, options, seed);
}
uint32_t IOSurfaceGetSeedOfPlane(IOSurfaceRef b, size_t planeIndex) {
    (void)planeIndex;
    return IOSurfaceGetSeed(b);
}
uint64_t IOSurfaceGetIndexedTimestamp(IOSurfaceRef b, uint64_t index) {
    if (!Z2Valid(b) || index > 4) return 0;
    __IOSurface *s = (__IOSurface *)b;
    return s->_shared ? s->_shared->ts[index] : 0;
}
/* Host-measured: setting on a NULL surface returns KERN_SUCCESS (the
   host entry point returns through its early-out path).  The invalid
   index return value is not stable on the host and is not pinned. */
kern_return_t IOSurfaceSetIndexedTimestamp(IOSurfaceRef b, uint64_t index, uint64_t timestamp) {
    if (!Z2Valid(b)) return KERN_SUCCESS;
    if (index > 4) return Z2_ERR_INVALID;
    __IOSurface *s = (__IOSurface *)b;
    if (!s->_shared) s->_shared = Z2SharedNew();
    if (s->_shared) s->_shared->ts[index] = timestamp;
    return KERN_SUCCESS;
}
void IOSurfaceGetExtendedPixelsOfPlane(IOSurfaceRef b, size_t planeIndex, uint32_t *left, uint32_t *right, uint32_t *top, uint32_t *bottom) {
    /* Host-measured: left/right/bottom echo the plane (or top-level)
       creation values; the top value always reads back 0. */
    uint32_t vals[4] = {0, 0, 0, 0};
    CFDictionaryRef p = Z2Plane(b, planeIndex);
    if (p) {
        vals[0] = (uint32_t)Z2Num(p, kIOSurfacePlaneExtendedPixelsOnLeft, 0);
        vals[1] = (uint32_t)Z2Num(p, kIOSurfacePlaneExtendedPixelsOnRight, 0);
        vals[3] = (uint32_t)Z2Num(p, kIOSurfacePlaneExtendedPixelsOnBottom, 0);
    } else if (planeIndex == 0 && Z2Valid(b)) {
        __IOSurface *s = (__IOSurface *)b;
        vals[0] = s->_extL; vals[1] = s->_extR; vals[3] = s->_extB;
    }
    if (left) *left = vals[0];
    if (right) *right = vals[1];
    if (top) *top = vals[2];
    if (bottom) *bottom = vals[3];
}
kern_return_t IOSurfaceGetYCbCrMatrix(IOSurfaceRef b, uint64_t *outMatrix) {
    if (!Z2Valid(b) || !outMatrix) return Z2_ERR_INVALID;
    __IOSurface *s = (__IOSurface *)b;
    *outMatrix = s->_shared ? s->_shared->ycbcr : 0;
    return KERN_SUCCESS;
}
kern_return_t IOSurfaceSetYCbCrMatrix(IOSurfaceRef b, uint64_t matrix) {
    if (!Z2Valid(b)) return Z2_ERR_INVALID;
    __IOSurface *s = (__IOSurface *)b;
    if (!s->_shared) s->_shared = Z2SharedNew();
    /* Host-measured: the matrix is stored truncated to a byte and
       mirrored into the values dictionary as its codepoint name string
       (unrecognized codepoints as YCbCrMatrix#<byte>); bytes 0 and 2
       carry no value. */
    uint64_t byte = matrix & 0xFF;
    if (s->_shared) s->_shared->ycbcr = byte;
    if (s->_values) {
        if (s->_kernel) Z2MetaRead(s);
        if (byte == 0 || byte == 2) {
            CFDictionaryRemoveValue(s->_values, kIOSurfaceYCbCrMatrix);
        } else {
            const char *name = NULL;
            switch (byte) {
                case 1: name = "ITU_R_709_2"; break;
                case 6: name = "ITU_R_601_4"; break;
                case 7: name = "SMPTE_240M_1995"; break;
                case 9: name = "ITU_R_2020"; break;
                case 11: name = "DCI_P3"; break;
                case 12: name = "P3_D65"; break;
                case 14: name = "ITU_R_2100_ICtCp"; break;
                default: break;
            }
            CFStringRef sv = NULL;
            if (name) sv = CFStringCreateWithCString(kCFAllocatorDefault, name, kCFStringEncodingUTF8);
            else { char nbuf[32]; snprintf(nbuf, sizeof(nbuf), "YCbCrMatrix#%llu", (unsigned long long)byte);
                   sv = CFStringCreateWithCString(kCFAllocatorDefault, nbuf, kCFStringEncodingUTF8); }
            if (sv) { CFDictionarySetValue(s->_values, kIOSurfaceYCbCrMatrix, sv); CFRelease(sv); }
        }
        if (s->_kernel) Z2MetaWrite(s);
    }
    return KERN_SUCCESS;
}

/* ---- IOSurfaceObjC: toll-free bridge (host-runtime facts, F39/F44) ----
   The CF object is the ObjC object: CFRuntimeBase._cfisa is the IOSurface
   class (registered as the CF face), so CF storage and ObjC messages share
   one object, as on Apple.  +allocWithZone: returns a CF instance and the
   init methods fill it in place.  Not compiled into host (Apple SDK) builds,
   where the system IOSurface class provides the face. */
#if (defined(__EDENOS__) || defined(__RAVYNOS__)) && __has_include(<Foundation/Foundation.h>) && __has_include(<objc/runtime.h>)
static BOOL Z2Adopt(__IOSurface *dst, IOSurfaceRef ref) {
    __IOSurface *src = (__IOSurface *)ref;
    dst->_id = src->_id;
    dst->_width = src->_width; dst->_height = src->_height; dst->_bpe = src->_bpe; dst->_bpr = src->_bpr;
    dst->_elemW = src->_elemW; dst->_elemH = src->_elemH; dst->_offset = src->_offset; dst->_alloc = src->_alloc;
    dst->_pixfmt = src->_pixfmt; dst->_seed = src->_seed; dst->_purge = src->_purge;
    dst->_subsampling = src->_subsampling; dst->_cast = src->_cast; dst->_useCount = src->_useCount;
    dst->_kid = src->_kid; dst->_kernel = src->_kernel; dst->_kplanes = src->_kplanes;
    dst->_meta = src->_meta; dst->_metaCap = src->_metaCap; dst->_metaSeq = src->_metaSeq;
    dst->_parentID = src->_parentID; dst->_cacheMode = src->_cacheMode;
    dst->_prot = src->_prot; dst->_sysMem = src->_sysMem; dst->_disp = src->_disp;
    dst->_catUse[0] = src->_catUse[0]; dst->_catUse[1] = src->_catUse[1];
    dst->_isChild = src->_isChild; dst->_metal = src->_metal; dst->_tilefmt = src->_tilefmt;
    dst->_trace = src->_trace; dst->_extL = src->_extL; dst->_extR = src->_extR; dst->_extB = src->_extB;
    if (src->_shared) {
        Z2SharedRetain(src->_shared);
        Z2SharedReleaseOne(dst->_shared);
        dst->_shared = src->_shared;
    }
    if (src->_backing) {
        Z2BackingRetain(src->_backing);
        Z2BackingReleaseOne(dst->_backing);
        dst->_backing = src->_backing;
    }
    if (src->_values) {
        CFMutableDictionaryRef v = (CFMutableDictionaryRef)CFRetain(src->_values);
        if (dst->_values) CFRelease(dst->_values);
        dst->_values = v;
    }
    if (src->_planeDicts) {
        CFMutableArrayRef a = (CFMutableArrayRef)CFRetain(src->_planeDicts);
        if (dst->_planeDicts) CFRelease(dst->_planeDicts);
        dst->_planeDicts = a;
    }
    if (src->_kernel) {
        io_connect_t c = Z2Conn();
        W8SurfaceInfo info;
        size_t osz = sizeof(info);
        uint64_t kid = src->_kid;
        if (!c || IOConnectCallMethod(c, kW8SelLookupCapable, &kid, 1, NULL, 0, NULL, NULL, &info, &osz) != KERN_SUCCESS) {
            dst->_kernel = 0;
            return NO;
        }
        if (!Z2KernelMap(dst)) return NO;
    } else if (src->_store) {
        __atomic_add_fetch(&src->_store->refs, 1, __ATOMIC_RELAXED);
        dst->_store = src->_store;
        dst->_buf = src->_store->buf;
    } else if (src->_buf) {
        dst->_buf = src->_buf;
        dst->_map = src->_map;
        if (src->_isChild && src->_kid) Z2KernelMap(dst);
    }
    return dst->_buf != NULL;
}
static void Z2CheckPlane(IOSurfaceRef ref, NSUInteger idx) {
    size_t n = IOSurfaceGetPlaneCount(ref);
    if (n == 0) [NSException raise:NSGenericException format:@"IOSurface plane access on non-planar surface"];
    if (idx >= n) [NSException raise:NSRangeException format:@"IOSurface plane index %lu out of range", (unsigned long)idx];
}
static id Z2Autoreleased(CFTypeRef v) {
    return v ? [(id)v autorelease] : nil;
}

@implementation IOSurface
+ (id)allocWithZone:(NSZone *)zone {
    (void)zone;
    __IOSurface *s = (__IOSurface *)_CFRuntimeCreateInstance(kCFAllocatorDefault, Z2TypeID(),
        sizeof(__IOSurface) - sizeof(CFRuntimeBase), 0);
    if (s == NULL) return nil;
    s->_planeDicts = CFArrayCreateMutable(kCFAllocatorDefault, 0, &kCFTypeArrayCallBacks);
    s->_values = CFDictionaryCreateMutable(kCFAllocatorDefault, 0, &kCFTypeDictionaryKeyCallBacks, &kCFTypeDictionaryValueCallBacks);
    return (id)s;
}
+ (BOOL)supportsSecureCoding { return YES; }
+ (uint32_t)numberOfUseCountCategories { return (uint32_t)IOSurfaceGetNumberOfUseCountCategories(); }
- (instancetype)initWithProperties:(NSDictionary *)properties {
    /* Host-measured: any non-nil, non-dictionary argument raises
       NSInvalidArgumentException (the host sends objectForKey: to it). */
    if (properties && CFGetTypeID((CFTypeRef)properties) != CFDictionaryGetTypeID())
        [NSException raise:NSInvalidArgumentException format:@"-[%s objectForKey:]: unrecognized selector sent to instance",
            class_getName([properties class])];
    __IOSurface *s = (__IOSurface *)self;
    if (Z2Valid((IOSurfaceRef)self) && s->_buf) return self;
    if (!Z2FillSurface(s, (CFDictionaryRef)properties, NULL)) { CFRelease(self); return nil; }
    Z2RegistryAdd((__IOSurface *)self);
    return self;
}
- (instancetype)initWithSurfaceID:(IOSurfaceID)surfaceID {
    __IOSurface *s = (__IOSurface *)self;
    if (Z2Valid((IOSurfaceRef)self) && s->_buf) return self;
    IOSurfaceRef r = IOSurfaceLookup(surfaceID);
    if (!r || !Z2Adopt(s, r)) { if (r) CFRelease(r); CFRelease(self); return nil; }
    CFRelease(r);
    Z2RegistryAdd((__IOSurface *)self);
    return self;
}
- (instancetype)initWithMachPort:(mach_port_t)port {
    __IOSurface *s = (__IOSurface *)self;
    if (Z2Valid((IOSurfaceRef)self) && s->_buf) return self;
    IOSurfaceRef r = IOSurfaceLookupFromMachPort(port);
    Z2DBG("initWithMachPort port=%u r=%p\n", (unsigned)port, (void *)r);
    if (!r || !Z2Adopt(s, r)) { if (r) CFRelease(r); CFRelease(self); return nil; }
    CFRelease(r);
    Z2RegistryAdd((__IOSurface *)self);
    return self;
}
- (id)retain { return (id)CFRetain((CFTypeRef)self); }
- (oneway void)release { CFRelease((CFTypeRef)self); }
- (id)autorelease { return (id)CFAutorelease((CFTypeRef)self); }
- (NSUInteger)retainCount { return (NSUInteger)CFGetRetainCount((CFTypeRef)self); }
- (NSUInteger)hash { return (NSUInteger)CFHash((CFTypeRef)self); }
- (BOOL)isEqual:(id)other { return (BOOL)CFEqual((CFTypeRef)self, (CFTypeRef)other); }
- (unsigned)_cfTypeID { return (unsigned)IOSurfaceGetTypeID(); }
- (NSString *)description {
    return [(NSString *)Z2CreateDescription((IOSurfaceRef)self) autorelease];
}
- (NSString *)formattedDescription:(uint64_t)flags {
    return [(NSString *)Z2CreateDescriptionFlags((IOSurfaceRef)self, flags) autorelease];
}
- (void)encodeWithCoder:(NSCoder *)coder {
    (void)coder;
    [NSException raise:NSInvalidArgumentException format:@"This object may only be encoded by an NSXPCCoder."];
}
- (id)initWithCoder:(NSCoder *)coder {
    (void)coder;
    [NSException raise:NSInvalidArgumentException format:@"This object may only be decoded by an NSXPCCoder."];
    return nil;
}
- (kern_return_t)lockWithOptions:(IOSurfaceLockOptions)options seed:(uint32_t *)seed {
    return IOSurfaceLock((IOSurfaceRef)self, options, seed);
}
- (kern_return_t)unlockWithOptions:(IOSurfaceLockOptions)options seed:(uint32_t *)seed {
    return IOSurfaceUnlock((IOSurfaceRef)self, options, seed);
}
- (NSInteger)allocationSize { return (NSInteger)IOSurfaceGetAllocSize((IOSurfaceRef)self); }
- (NSInteger)width { return (NSInteger)IOSurfaceGetWidth((IOSurfaceRef)self); }
- (NSInteger)height { return (NSInteger)IOSurfaceGetHeight((IOSurfaceRef)self); }
- (void *)baseAddress { return IOSurfaceGetBaseAddress((IOSurfaceRef)self); }
- (OSType)pixelFormat { return IOSurfaceGetPixelFormat((IOSurfaceRef)self); }
- (NSInteger)bytesPerRow { return (NSInteger)IOSurfaceGetBytesPerRow((IOSurfaceRef)self); }
- (NSInteger)bytesPerElement { return (NSInteger)IOSurfaceGetBytesPerElement((IOSurfaceRef)self); }
- (NSInteger)elementWidth { return (NSInteger)IOSurfaceGetElementWidth((IOSurfaceRef)self); }
- (NSInteger)elementHeight { return (NSInteger)IOSurfaceGetElementHeight((IOSurfaceRef)self); }
- (uint32_t)surfaceID { return IOSurfaceGetID((IOSurfaceRef)self); }
- (uint32_t)seed { return IOSurfaceGetSeed((IOSurfaceRef)self); }
- (NSUInteger)planeCount { return (NSUInteger)IOSurfaceGetPlaneCount((IOSurfaceRef)self); }
- (NSInteger)widthOfPlaneAtIndex:(NSUInteger)i { Z2CheckPlane((IOSurfaceRef)self, i); return (NSInteger)IOSurfaceGetWidthOfPlane((IOSurfaceRef)self, i); }
- (NSInteger)heightOfPlaneAtIndex:(NSUInteger)i { Z2CheckPlane((IOSurfaceRef)self, i); return (NSInteger)IOSurfaceGetHeightOfPlane((IOSurfaceRef)self, i); }
- (NSInteger)bytesPerRowOfPlaneAtIndex:(NSUInteger)i { Z2CheckPlane((IOSurfaceRef)self, i); return (NSInteger)IOSurfaceGetBytesPerRowOfPlane((IOSurfaceRef)self, i); }
- (NSInteger)bytesPerElementOfPlaneAtIndex:(NSUInteger)i { Z2CheckPlane((IOSurfaceRef)self, i); return (NSInteger)IOSurfaceGetBytesPerElementOfPlane((IOSurfaceRef)self, i); }
- (NSInteger)elementWidthOfPlaneAtIndex:(NSUInteger)i { Z2CheckPlane((IOSurfaceRef)self, i); return (NSInteger)IOSurfaceGetElementWidthOfPlane((IOSurfaceRef)self, i); }
- (NSInteger)elementHeightOfPlaneAtIndex:(NSUInteger)i { Z2CheckPlane((IOSurfaceRef)self, i); return (NSInteger)IOSurfaceGetElementHeightOfPlane((IOSurfaceRef)self, i); }
- (void *)baseAddressOfPlaneAtIndex:(NSUInteger)i { Z2CheckPlane((IOSurfaceRef)self, i); return IOSurfaceGetBaseAddressOfPlane((IOSurfaceRef)self, i); }
- (void)setAttachment:(id)anObject forKey:(NSString *)key {
    /* Host-measured: a nil key raises NSInvalidArgumentException and
       a nil object is ignored (the previous attachment stays). */
    if (!key) [NSException raise:NSInvalidArgumentException format:@"nil key"];
    if (anObject) IOSurfaceSetValue((IOSurfaceRef)self, (CFStringRef)key, (CFTypeRef)anObject);
}
- (id)attachmentForKey:(NSString *)key { return Z2Autoreleased(IOSurfaceCopyValue((IOSurfaceRef)self, (CFStringRef)key)); }
- (void)removeAttachmentForKey:(NSString *)key { IOSurfaceRemoveValue((IOSurfaceRef)self, (CFStringRef)key); }
- (void)setAllAttachments:(NSDictionary *)dict { IOSurfaceSetValues((IOSurfaceRef)self, (CFDictionaryRef)dict); }
- (NSDictionary *)allAttachments { return Z2Autoreleased(IOSurfaceCopyAllValues((IOSurfaceRef)self)); }
- (void)removeAllAttachments { IOSurfaceRemoveAllValues((IOSurfaceRef)self); }
- (BOOL)isInUse { return (BOOL)IOSurfaceIsInUse((IOSurfaceRef)self); }
- (void)incrementUseCount { IOSurfaceIncrementUseCount((IOSurfaceRef)self); }
- (void)decrementUseCount { IOSurfaceDecrementUseCount((IOSurfaceRef)self); }
- (int32_t)localUseCount { return IOSurfaceGetUseCount((IOSurfaceRef)self); }
- (BOOL)allowsPixelSizeCasting { return (BOOL)IOSurfaceAllowsPixelSizeCasting((IOSurfaceRef)self); }
- (kern_return_t)setPurgeable:(IOSurfacePurgeabilityState)newState oldState:(IOSurfacePurgeabilityState *)oldState {
    return IOSurfaceSetPurgeable((IOSurfaceRef)self, (uint32_t)newState, (uint32_t *)oldState);
}
- (uint64_t)registryID { return IOSurfaceGetRegistryID((IOSurfaceRef)self); }
- (uint64_t)traceID { return IOSurfaceGetTraceID((IOSurfaceRef)self); }
- (uint64_t)protectionOptions { return IOSurfaceGetProtectionOptions((IOSurfaceRef)self); }
- (BOOL)supportsProtectionOptions:(uint64_t)options { return (BOOL)IOSurfaceSupportsProtectionOptions((IOSurfaceRef)self, options); }
- (BOOL)isDisplayable { return (BOOL)IOSurfaceIsDisplayable((IOSurfaceRef)self); }
- (BOOL)isSysMemOnly { return (BOOL)IOSurfaceIsSysMemOnly((IOSurfaceRef)self); }
- (uint64_t)timestampAtIndex:(uint64_t)index { return IOSurfaceGetIndexedTimestamp((IOSurfaceRef)self, index); }
- (void)setTimestamp:(uint64_t)timestamp atIndex:(uint64_t)index { IOSurfaceSetIndexedTimestamp((IOSurfaceRef)self, index, timestamp); }
- (void)incrementUseCountForCategory:(uint32_t)category { IOSurfaceIncrementUseCountForCategory((IOSurfaceRef)self, category); }
- (void)decrementUseCountForCategory:(uint32_t)category { IOSurfaceDecrementUseCountForCategory((IOSurfaceRef)self, category); }
- (BOOL)isInUseForCategory:(uint32_t)category { return (BOOL)IOSurfaceIsInUseForCategory((IOSurfaceRef)self, category); }
- (BOOL)isInUseForAnyOtherCategory:(uint32_t)category { return (BOOL)IOSurfaceIsInUseForAnyOtherCategory((IOSurfaceRef)self, category); }
- (IOSurface *)newChildSurfaceWithProperties:(NSDictionary *)properties {
    return (IOSurface *)(IOSurfaceCreateChildSurface((IOSurfaceRef)self, (CFDictionaryRef)properties));
}
- (id)newWiringAssertion {
    return [[IOSurfaceWiringAssertion alloc] initWithIOSurface:(IOSurfaceRef)self];
}
@end

@implementation IOSurfaceWiringAssertion
- (instancetype)initWithIOSurface:(IOSurfaceRef)surface {
    self = [super init];
    if (self) {
        _surface = surface ? (IOSurfaceRef)CFRetain(surface) : NULL;
        if (_surface && Z2Valid(_surface))
            Z2CountAdd(Z2WireCounts(), ((__IOSurface *)_surface)->_id, 1, NULL);
    }
    return self;
}
- (void)dealloc {
    if (_surface) {
        if (Z2Valid(_surface))
            Z2CountAdd(Z2WireCounts(), ((__IOSurface *)_surface)->_id, -1, NULL);
        CFRelease(_surface);
    }
    [super dealloc];
}
@end
#endif

/* ---- P8-GPU-1: VirtIO-GPU zero-copy blob bridge metadata APIs ---- */
kern_return_t IOSurfaceSetVirtIOBlobInfo(IOSurfaceRef buffer, const IOSurfaceVirtIOBlobInfo *info) {
    if (!Z2Valid(buffer) || !info) return Z2_ERR_INVALID;
    __IOSurface *s = (__IOSurface *)buffer;
    W8SurfaceVirtIOInfo w;
    w.virtio_res_id   = info->virtio_res_id;
    w.flags           = info->flags;
    w.blob_id         = info->blob_id;
    w.host_shm_offset = info->host_shm_offset;
    w.last_fence_seq  = info->last_fence_seq;
    if (s->_kernel) {
        io_connect_t c = Z2Conn();
        if (!c) return KERN_FAILURE;
        uint64_t inID = s->_kid;
        kern_return_t kr = IOConnectCallMethod(c, kW8SelSetVirtIOInfo, &inID, 1, &w, sizeof(w), NULL, NULL, NULL, NULL);
        if (kr != KERN_SUCCESS) return kr;
    }
    if (!s->_shared) s->_shared = Z2SharedNew();
    if (s->_shared) s->_shared->virtio = w;
    return KERN_SUCCESS;
}

kern_return_t IOSurfaceGetVirtIOBlobInfo(IOSurfaceRef buffer, IOSurfaceVirtIOBlobInfo *outInfo) {
    if (!Z2Valid(buffer) || !outInfo) return Z2_ERR_INVALID;
    __IOSurface *s = (__IOSurface *)buffer;
    W8SurfaceVirtIOInfo w;
    memset(&w, 0, sizeof(w));
    if (s->_kernel) {
        io_connect_t c = Z2Conn();
        if (!c) return KERN_FAILURE;
        uint64_t inID = s->_kid;
        size_t osz = sizeof(w);
        kern_return_t kr = IOConnectCallMethod(c, kW8SelGetVirtIOInfo, &inID, 1, NULL, 0, NULL, NULL, &w, &osz);
        if (kr != KERN_SUCCESS) return kr;
    } else if (s->_shared) {
        w = s->_shared->virtio;
    }
    outInfo->virtio_res_id   = w.virtio_res_id;
    outInfo->flags           = w.flags;
    outInfo->blob_id         = w.blob_id;
    outInfo->host_shm_offset = w.host_shm_offset;
    outInfo->last_fence_seq  = w.last_fence_seq;
    return KERN_SUCCESS;
}

uint32_t IOSurfaceGetVirtIOResourceID(IOSurfaceRef buffer) {
    IOSurfaceVirtIOBlobInfo info;
    memset(&info, 0, sizeof(info));
    return (IOSurfaceGetVirtIOBlobInfo(buffer, &info) == KERN_SUCCESS) ? info.virtio_res_id : 0;
}

uint64_t IOSurfaceGetVirtIOBlobID(IOSurfaceRef buffer) {
    IOSurfaceVirtIOBlobInfo info;
    memset(&info, 0, sizeof(info));
    return (IOSurfaceGetVirtIOBlobInfo(buffer, &info) == KERN_SUCCESS) ? info.blob_id : 0;
}

uint64_t IOSurfaceGetVirtIOHostShmOffset(IOSurfaceRef buffer) {
    IOSurfaceVirtIOBlobInfo info;
    memset(&info, 0, sizeof(info));
    return (IOSurfaceGetVirtIOBlobInfo(buffer, &info) == KERN_SUCCESS) ? info.host_shm_offset : 0;
}

uint64_t IOSurfaceGetVirtIOFenceSeq(IOSurfaceRef buffer) {
    IOSurfaceVirtIOBlobInfo info;
    memset(&info, 0, sizeof(info));
    return (IOSurfaceGetVirtIOBlobInfo(buffer, &info) == KERN_SUCCESS) ? info.last_fence_seq : 0;
}

kern_return_t IOSurfaceSetVirtIOFenceSeq(IOSurfaceRef buffer, uint64_t fenceSeq) {
    if (!Z2Valid(buffer)) return Z2_ERR_INVALID;
    __IOSurface *s = (__IOSurface *)buffer;
    if (s->_kernel) {
        io_connect_t c = Z2Conn();
        if (!c) return KERN_FAILURE;
        uint64_t in[2] = { s->_kid, fenceSeq };
        uint64_t prev = 0; uint32_t oc = 1;
        kern_return_t kr = IOConnectCallScalarMethod(c, kW8SelSetVirtIOFence, in, 2, &prev, &oc);
        if (kr != KERN_SUCCESS) return kr;
    }
    if (!s->_shared) s->_shared = Z2SharedNew();
    if (s->_shared) s->_shared->virtio.last_fence_seq = fenceSeq;
    return KERN_SUCCESS;
}

kern_return_t IOSurfaceGetKernelStats(uint64_t *outLiveSurfaces, uint64_t *outCreated, uint64_t *outDestroyed) {
    io_connect_t c = Z2Conn();
    if (!c) return KERN_FAILURE;
    uint64_t out[3] = {0, 0, 0};
    uint32_t oc = 3;
    kern_return_t kr = IOConnectCallScalarMethod(c, kW8SelGetStats, NULL, 0, out, &oc);
    if (kr != KERN_SUCCESS) return kr;
    if (outLiveSurfaces) *outLiveSurfaces = out[0];
    if (outCreated)      *outCreated      = out[1];
    if (outDestroyed)    *outDestroyed    = out[2];
    return KERN_SUCCESS;
}
