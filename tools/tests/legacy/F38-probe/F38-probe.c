/* SPDX-License-Identifier: MPL-2.0 */
/* F38 IOSurface differential probe (CANON Phase 3, arm64).
   Same source runs on the macOS host (system IOSurface) and in the guest
   (Eden IOSurface framework).  Public SDK API only; every line is
   "F38 <group> <key>=<value>" and must be deterministic: no addresses,
   port names or surface IDs are printed, only relations (non-null,
   equal IDs, pointer equality yes/no, offsets).
   Usage: F38-probe [group]
     no arg   all groups
     t,c,l,m,u,p,v,b,g,x,r,s   one group (see main)
*/
#include <IOSurface/IOSurface.h>
#include <CoreFoundation/CoreFoundation.h>
#include <mach/mach.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
#include <sys/wait.h>

/* SPI beyond the public SDK header: declared here for the host build; the
   guest build gets the same declarations from Eden's IOSurfaceRef.h. */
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
extern IOSurfaceID IOSurfaceGetParentID(IOSurfaceRef);
extern IOSurfaceRef IOSurfaceCreateChildSurface(IOSurfaceRef, CFDictionaryRef);
extern uint64_t IOSurfaceGetRegistryID(IOSurfaceRef);
extern uint64_t IOSurfaceGetTraceID(IOSurfaceRef);
extern uint64_t IOSurfaceGetProtectionOptions(IOSurfaceRef);
extern Boolean IOSurfaceSupportsProtectionOptions(IOSurfaceRef, uint64_t);
extern int IOSurfaceGetCacheMode(IOSurfaceRef);
extern Boolean IOSurfaceIsTiled(IOSurfaceRef);
extern Boolean IOSurfaceIsSysMemOnly(IOSurfaceRef);
extern Boolean IOSurfaceIsDisplayable(IOSurfaceRef);
extern Boolean IOSurfaceIsMetalSharedTexture(IOSurfaceRef);
extern size_t IOSurfaceGetSliceCount(IOSurfaceRef);
extern uint32_t IOSurfaceGetProhibitUseCount(IOSurfaceRef);
extern uint32_t IOSurfaceGetWiringAssertionCount(IOSurfaceRef);
extern uint32_t IOSurfaceGetTileFormat(IOSurfaceRef);
extern uint32_t IOSurfaceGetAddressFormatOfPlane(IOSurfaceRef, size_t);
extern uintptr_t IOSurfaceGetGraphicsCommPageAddress(IOSurfaceRef);
extern size_t IOSurfaceGetCompressedTileWidthOfPlane(IOSurfaceRef, size_t);
extern size_t IOSurfaceGetCompressedTileHeightOfPlane(IOSurfaceRef, size_t);
extern size_t IOSurfaceGetBytesPerCompressedTileHeaderOfPlane(IOSurfaceRef, size_t);
extern size_t IOSurfaceGetBytesPerRowOfTileDataOfPlane(IOSurfaceRef, size_t);
extern size_t IOSurfaceGetBytesPerTileDataOfPlane(IOSurfaceRef, size_t);
extern size_t IOSurfaceGetBytesPerRowOfCompressedTileHeaderGroupsOfPlane(IOSurfaceRef, size_t);
extern size_t IOSurfaceGetCompressedTileDataRegionMemoryUsedOfPlane(IOSurfaceRef, size_t);
extern size_t IOSurfaceGetCompressionFootprintOfPlane(IOSurfaceRef, size_t);
extern uint32_t IOSurfaceGetCompressionTypeOfPlane(IOSurfaceRef, size_t);
extern size_t IOSurfaceGetWidthInCompressedTilesOfPlane(IOSurfaceRef, size_t);
extern size_t IOSurfaceGetHeightInCompressedTilesOfPlane(IOSurfaceRef, size_t);
extern size_t IOSurfaceGetHorizontalPixelOffsetWithinCompressedTileArrayOfPlane(IOSurfaceRef, size_t);
extern size_t IOSurfaceGetVerticalPixelOffsetWithinCompressedTileArrayOfPlane(IOSurfaceRef, size_t);
extern void *IOSurfaceGetBaseAddressOfCompressedTileDataRegionOfPlane(IOSurfaceRef, size_t);
extern void *IOSurfaceGetBaseAddressOfCompressedTileHeaderRegionOfPlane(IOSurfaceRef, size_t);
extern void *IOSurfaceGetBaseAddressOfCompressedTileDataRegionOfSliceAndPlane(IOSurfaceRef, size_t, size_t);
extern void *IOSurfaceGetBaseAddressOfCompressedTileHeaderRegionOfSliceAndPlane(IOSurfaceRef, size_t, size_t);
extern size_t IOSurfaceGetNumberOfUseCountCategories(void);
extern void IOSurfaceIncrementUseCountForCategory(IOSurfaceRef, uint32_t);
extern void IOSurfaceDecrementUseCountForCategory(IOSurfaceRef, uint32_t);
extern Boolean IOSurfaceIsInUseForCategory(IOSurfaceRef, uint32_t);
extern Boolean IOSurfaceIsInUseForAnyOtherCategory(IOSurfaceRef, uint32_t);
/* F43 group y: keys and plane getters (host: SDK lacks decls) */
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
extern size_t IOSurfaceGetOffsetOfPlane(IOSurfaceRef, size_t);
extern size_t IOSurfaceGetSizeOfPlane(IOSurfaceRef, size_t);
extern size_t IOSurfaceGetHTPCPredictionSelectorOfPlane(IOSurfaceRef, size_t);
extern size_t IOSurfaceGetHTPCVerticalHeaderGroupingModeOfPlane(IOSurfaceRef, size_t);
extern CFTypeRef IOSurfaceCopyGPUPolicies(IOSurfaceRef);

static void pr(const char *g, const char *k, long long v)
{
    printf("F38 %s %s=%lld\n", g, k, v);
}
static void prx(const char *g, const char *k, unsigned long long v)
{
    printf("F38 %s %s=0x%llx\n", g, k, v);
}
static void prn(const char *g, const char *k)
{
    printf("F38 %s %s=null\n", g, k);
}
static void prs(const char *g, const char *k, const char *v)
{
    printf("F38 %s %s=%s\n", g, k, v);
}

static void num(CFMutableDictionaryRef d, CFStringRef k, long long v)
{
    CFNumberRef n = CFNumberCreate(NULL, kCFNumberLongLongType, &v);
    CFDictionarySetValue(d, k, n);
    CFRelease(n);
}
static CFMutableDictionaryRef dict(void)
{
    return CFDictionaryCreateMutable(NULL, 0, &kCFTypeDictionaryKeyCallBacks,
                                     &kCFTypeDictionaryValueCallBacks);
}
static IOSurfaceRef mk(long long w, long long h)
{
    CFMutableDictionaryRef d = dict();
    num(d, kIOSurfaceWidth, w);
    num(d, kIOSurfaceHeight, h);
    num(d, kIOSurfaceBytesPerElement, 4);
    IOSurfaceRef s = IOSurfaceCreate(d);
    CFRelease(d);
    return s;
}

static const char *typename(CFTypeRef v)
{
    if (!v) return "null";
    CFTypeID t = CFGetTypeID(v);
    if (t == CFStringGetTypeID()) return "string";
    if (t == CFNumberGetTypeID()) return "number";
    if (t == CFBooleanGetTypeID()) return "bool";
    if (t == CFDictionaryGetTypeID()) return "dict";
    if (t == CFArrayGetTypeID()) return "array";
    if (t == CFDataGetTypeID()) return "data";
    return "other";
}
static void valinfo(const char *g, const char *label, CFStringRef key, IOSurfaceRef s)
{
    CFTypeRef v = IOSurfaceCopyValue(s, key);
    char buf[160] = "";
    if (v && CFGetTypeID(v) == CFStringGetTypeID())
        CFStringGetCString(v, buf, sizeof(buf), kCFStringEncodingUTF8);
    else if (v && CFGetTypeID(v) == CFNumberGetTypeID()) {
        long long n = 0; CFNumberGetValue(v, kCFNumberLongLongType, &n);
        snprintf(buf, sizeof(buf), "%lld", n);
    } else if (v && CFGetTypeID(v) == CFDictionaryGetTypeID()) {
        snprintf(buf, sizeof(buf), "count=%ld", (long)CFDictionaryGetCount(v));
    }
    printf("F38 %s %s type=%s val=%s\n", g, label, typename(v), buf);
    if (v) CFRelease(v);
}

static void props(const char *g, const char *label, IOSurfaceRef s)
{
    if (!s) { pr(g, "ok", 0); return; }
    pr(g, "ok", 1);
    printf("F38 %s %s w=%zu h=%zu bpe=%zu bpr=%zu ew=%zu eh=%zu alloc=%zu planes=%zu base=%d id=%d\n",
           g, label, IOSurfaceGetWidth(s), IOSurfaceGetHeight(s),
           IOSurfaceGetBytesPerElement(s), IOSurfaceGetBytesPerRow(s),
           IOSurfaceGetElementWidth(s), IOSurfaceGetElementHeight(s),
           IOSurfaceGetAllocSize(s), IOSurfaceGetPlaneCount(s),
           IOSurfaceGetBaseAddress(s) != NULL, IOSurfaceGetID(s) != 0);
    printf("F38 %s %s pix=0x%08x\n", g, label, (unsigned)IOSurfaceGetPixelFormat(s));
}

static void keystable(const char *g, const char *label, CFDictionaryRef all)
{
    if (!all) { prn(g, label); return; }
    CFIndex n = CFDictionaryGetCount(all);
    CFStringRef *keys = (CFStringRef *)malloc(sizeof(CFStringRef) * (size_t)n);
    CFDictionaryGetKeysAndValues(all, (const void **)keys, NULL);
    for (CFIndex i = 0; i < n; i++)
        for (CFIndex j = i + 1; j < n; j++)
            if (CFStringCompare(keys[i], keys[j], 0) == kCFCompareGreaterThan) {
                CFStringRef t = keys[i]; keys[i] = keys[j]; keys[j] = t;
            }
    printf("F38 %s %s n=%ld", g, label, (long)n);
    for (CFIndex i = 0; i < n; i++) {
        char buf[128];
        if (!CFStringGetCString(keys[i], buf, sizeof(buf), kCFStringEncodingUTF8)) buf[0] = '?', buf[1] = 0;
        printf(" %s", buf);
    }
    printf("\n");
    free(keys);
}
static void keys_of_surface(const char *g, const char *label, IOSurfaceRef s)
{
    CFDictionaryRef all = IOSurfaceCopyAllValues(s);
    keystable(g, label, all);
    if (all) CFRelease(all);
}


static IOSurfaceRef create_case(const char *g, const char *label, CFDictionaryRef d)
{
    IOSurfaceRef s = IOSurfaceCreate(d);
    props(g, label, s);
    return s;
}

static void group_type(void)
{
    const char *g = "t";
    CFTypeID t1 = IOSurfaceGetTypeID();
    CFTypeID t2 = IOSurfaceGetTypeID();
    pr(g, "nonzero", t1 != 0);
    pr(g, "stable", t1 == t2);
    pr(g, "differs-dict", t1 != CFDictionaryGetTypeID());
    IOSurfaceRef s = mk(4, 4);
    pr(g, "cf-typeid", s ? CFGetTypeID(s) == t1 : 0);
    pr(g, "null-typeid", IOSurfaceGetTypeID() != 0);
    if (s) CFRelease(s);
}

static void group_create(void)
{
    const char *g = "c";
    CFMutableDictionaryRef d;
    IOSurfaceRef s;

    s = create_case(g, "null", NULL);
    if (s) CFRelease(s);
    d = dict();
    s = create_case(g, "empty", d);
    CFRelease(d);
    if (s) CFRelease(s);

    d = dict(); num(d, kIOSurfaceWidth, 4); num(d, kIOSurfaceHeight, 4);
    s = create_case(g, "w4h4", d); keys_of_surface(g, "w4h4-keys", s);
    if (s) {
        valinfo(g, "w4h4-width", kIOSurfaceWidth, s);
        valinfo(g, "w4h4-cprops", CFSTR("CreationProperties"), s);
        valinfo(g, "w4h4-hda", CFSTR("HorizontalDisparityAdjustment"), s);
        CFTypeRef cp = IOSurfaceCopyValue(s, CFSTR("CreationProperties"));
        if (cp && CFGetTypeID(cp) == CFDictionaryGetTypeID()) keystable(g, "cprops-keys", cp);
        if (cp) CFRelease(cp);
    }
    CFRelease(d);
    if (s) CFRelease(s);

    d = dict(); num(d, kIOSurfaceWidth, 4); num(d, kIOSurfaceHeight, 4);
    CFDictionarySetValue(d, kIOSurfaceName, CFSTR("F38Name"));
    s = create_case(g, "named", d); keys_of_surface(g, "named-keys", s);
    if (s) valinfo(g, "named-name", kIOSurfaceName, s);
    CFRelease(d);
    if (s) CFRelease(s);

    d = dict(); num(d, kIOSurfaceWidth, 0); num(d, kIOSurfaceHeight, 0);
    s = create_case(g, "w0h0", d); CFRelease(d);
    if (s) CFRelease(s);

    d = dict(); num(d, kIOSurfaceWidth, 0);
    s = create_case(g, "w0only", d); CFRelease(d);
    if (s) CFRelease(s);

    d = dict(); num(d, kIOSurfaceHeight, 4);
    s = create_case(g, "h4only", d); CFRelease(d);
    if (s) CFRelease(s);

    d = dict(); num(d, kIOSurfaceBytesPerElement, 4);
    s = create_case(g, "bpe4only", d); CFRelease(d);
    if (s) CFRelease(s);

    d = dict(); num(d, kIOSurfaceWidth, 100); num(d, kIOSurfaceHeight, 50); num(d, kIOSurfaceBytesPerElement, 4);
    s = create_case(g, "w100h50bpe4", d); CFRelease(d);
    if (s) CFRelease(s);

    d = dict(); num(d, kIOSurfaceWidth, 100); num(d, kIOSurfaceHeight, 50); num(d, kIOSurfaceBytesPerElement, 4);
    num(d, kIOSurfaceBytesPerRow, 400);
    s = create_case(g, "bpr400", d); CFRelease(d);
    if (s) CFRelease(s);

    d = dict(); num(d, kIOSurfaceWidth, 100); num(d, kIOSurfaceHeight, 50); num(d, kIOSurfaceBytesPerElement, 4);
    num(d, kIOSurfaceElementWidth, 2);
    s = create_case(g, "elemw2", d); CFRelease(d);
    if (s) CFRelease(s);

    d = dict(); num(d, kIOSurfaceWidth, 100); num(d, kIOSurfaceHeight, 50); num(d, kIOSurfaceBytesPerElement, 4);
    num(d, kIOSurfaceElementHeight, 2);
    s = create_case(g, "elemh2", d); CFRelease(d);
    if (s) CFRelease(s);

    d = dict(); num(d, kIOSurfaceWidth, 100); num(d, kIOSurfaceHeight, 50); num(d, kIOSurfaceBytesPerElement, 4);
    num(d, kIOSurfaceAllocSize, 1000);
    s = create_case(g, "alloc1000", d); CFRelease(d);
    if (s) CFRelease(s);

    d = dict(); num(d, kIOSurfaceWidth, 100); num(d, kIOSurfaceHeight, 50); num(d, kIOSurfaceBytesPerElement, 4);
    num(d, kIOSurfaceAllocSize, 100000);
    s = create_case(g, "alloc100000", d); CFRelease(d);
    if (s) CFRelease(s);

    d = dict(); num(d, kIOSurfaceAllocSize, 100);
    s = create_case(g, "alloconly100", d); CFRelease(d);
    if (s) CFRelease(s);

    d = dict(); num(d, kIOSurfaceAllocSize, 20000);
    s = create_case(g, "alloconly20000", d); CFRelease(d);
    if (s) CFRelease(s);

    d = dict(); num(d, kIOSurfaceWidth, 0); num(d, kIOSurfaceHeight, 4);
    s = create_case(g, "w0h4", d); CFRelease(d);
    if (s) CFRelease(s);

    d = dict(); num(d, kIOSurfaceWidth, 4); num(d, kIOSurfaceHeight, 0);
    s = create_case(g, "w4h0", d); CFRelease(d);
    if (s) CFRelease(s);

    d = dict(); num(d, kIOSurfaceWidth, 8); num(d, kIOSurfaceHeight, 8);
    num(d, kIOSurfaceBytesPerElement, 4); num(d, kIOSurfacePixelFormat, 0x42475241);
    s = create_case(g, "pixfmt", d); CFRelease(d);
    if (s) CFRelease(s);

    d = dict(); num(d, kIOSurfaceWidth, 8); num(d, kIOSurfaceHeight, 8);
    num(d, kIOSurfaceBytesPerElement, 4); num(d, kIOSurfaceOffset, 128);
    s = create_case(g, "offset128", d); CFRelease(d);
    if (s) CFRelease(s);

    d = dict(); num(d, kIOSurfaceWidth, 16384); num(d, kIOSurfaceHeight, 1);
    s = create_case(g, "w16384", d); CFRelease(d);
    if (s) CFRelease(s);

    d = dict(); num(d, kIOSurfaceWidth, 16385); num(d, kIOSurfaceHeight, 1);
    s = create_case(g, "w16385", d); CFRelease(d);
    if (s) CFRelease(s);

    d = dict(); num(d, kIOSurfaceWidth, 4); num(d, kIOSurfaceHeight, 4); num(d, kIOSurfaceBytesPerElement, 0);
    s = create_case(g, "bpe0", d); CFRelease(d);
    if (s) CFRelease(s);

    d = dict(); num(d, kIOSurfaceWidth, -1); num(d, kIOSurfaceHeight, 4);
    s = create_case(g, "wneg", d); CFRelease(d);
    if (s) CFRelease(s);

    {
        CFMutableArrayRef planes = CFArrayCreateMutable(NULL, 0, &kCFTypeArrayCallBacks);
        CFMutableDictionaryRef p0 = dict();
        num(p0, kIOSurfacePlaneWidth, 64); num(p0, kIOSurfacePlaneHeight, 32);
        num(p0, kIOSurfacePlaneBytesPerElement, 4);
        CFArrayAppendValue(planes, p0); CFRelease(p0);
        CFMutableDictionaryRef p1 = dict();
        num(p1, kIOSurfacePlaneWidth, 32); num(p1, kIOSurfacePlaneHeight, 16);
        num(p1, kIOSurfacePlaneBytesPerElement, 2);
        CFArrayAppendValue(planes, p1); CFRelease(p1);
        d = dict();
        num(d, kIOSurfaceWidth, 64); num(d, kIOSurfaceHeight, 32);
        CFDictionarySetValue(d, kIOSurfacePlaneInfo, planes);
        s = create_case(g, "plane2", d);
        keys_of_surface(g, "plane2-keys", s);
        if (s) {
            for (size_t i = 0; i < 3; i++)
                printf("F38 c plane2 p%zu w=%zu h=%zu bpe=%zu bpr=%zu\n", i,
                       IOSurfaceGetWidthOfPlane(s, i), IOSurfaceGetHeightOfPlane(s, i),
                       IOSurfaceGetBytesPerElementOfPlane(s, i), IOSurfaceGetBytesPerRowOfPlane(s, i));
            CFRelease(s);
        }
        CFRelease(d); CFRelease(planes);
    }
    {
        CFMutableArrayRef planes = CFArrayCreateMutable(NULL, 0, &kCFTypeArrayCallBacks);
        CFMutableDictionaryRef p0 = dict();
        num(p0, kIOSurfacePlaneWidth, 16); num(p0, kIOSurfacePlaneHeight, 16);
        CFArrayAppendValue(planes, p0); CFRelease(p0);
        d = dict();
        num(d, kIOSurfaceWidth, 16); num(d, kIOSurfaceHeight, 16);
        CFDictionarySetValue(d, kIOSurfacePlaneInfo, planes);
        s = create_case(g, "plane1-wh", d); CFRelease(d); CFRelease(planes);
        if (s) CFRelease(s);
    }
    {
        CFMutableArrayRef planes = CFArrayCreateMutable(NULL, 0, &kCFTypeArrayCallBacks);
        CFMutableDictionaryRef p0 = dict();
        num(p0, kIOSurfacePlaneWidth, 16); num(p0, kIOSurfacePlaneHeight, 16);
        num(p0, kIOSurfacePlaneBytesPerElement, 4);
        CFArrayAppendValue(planes, p0); CFRelease(p0);
        d = dict();
        num(d, kIOSurfaceWidth, 16); num(d, kIOSurfaceHeight, 16);
        CFDictionarySetValue(d, kIOSurfacePlaneInfo, planes);
        s = create_case(g, "plane1-bpe", d); CFRelease(d); CFRelease(planes);
        if (s) CFRelease(s);
    }
    {
        CFMutableArrayRef planes = CFArrayCreateMutable(NULL, 0, &kCFTypeArrayCallBacks);
        CFMutableDictionaryRef p0 = dict();
        num(p0, kIOSurfacePlaneWidth, 64); num(p0, kIOSurfacePlaneHeight, 32);
        num(p0, kIOSurfacePlaneBytesPerElement, 4); num(p0, kIOSurfacePlaneOffset, 0);
        CFArrayAppendValue(planes, p0); CFRelease(p0);
        CFMutableDictionaryRef p1 = dict();
        num(p1, kIOSurfacePlaneWidth, 32); num(p1, kIOSurfacePlaneHeight, 16);
        num(p1, kIOSurfacePlaneBytesPerElement, 2); num(p1, kIOSurfacePlaneOffset, 32768);
        CFArrayAppendValue(planes, p1); CFRelease(p1);
        d = dict();
        num(d, kIOSurfaceWidth, 64); num(d, kIOSurfaceHeight, 32);
        CFDictionarySetValue(d, kIOSurfacePlaneInfo, planes);
        s = create_case(g, "plane2-off", d);
        if (s) {
            unsigned char *bp0 = (unsigned char *)IOSurfaceGetBaseAddressOfPlane(s, 0);
            unsigned char *bp1 = (unsigned char *)IOSurfaceGetBaseAddressOfPlane(s, 1);
            if (bp0 && bp1) printf("F38 c plane2-off p1-p0-16384=%lld\n",
                                  (long long)(((size_t)(bp1 - bp0)) / 16384));
            CFRelease(s);
        }
        CFRelease(d); CFRelease(planes);
    }
    {
        CFMutableArrayRef planes = CFArrayCreateMutable(NULL, 0, &kCFTypeArrayCallBacks);
        CFMutableDictionaryRef p0 = dict();
        num(p0, kIOSurfacePlaneWidth, 64); num(p0, kIOSurfacePlaneHeight, 32);
        num(p0, kIOSurfacePlaneBytesPerElement, 4);
        CFArrayAppendValue(planes, p0); CFRelease(p0);
        d = dict();
        num(d, kIOSurfaceWidth, 64); num(d, kIOSurfaceHeight, 32);
        CFDictionarySetValue(d, kIOSurfacePlaneInfo, planes);
        CFDictionarySetValue(d, kIOSurfaceIsGlobal, kCFBooleanTrue);
        s = create_case(g, "plane-global", d); CFRelease(d); CFRelease(planes);
        if (s) CFRelease(s);
    }
}

static void group_edge(void)
{
    const char *g = "e";
    CFMutableDictionaryRef d;
    IOSurfaceRef s;

    d = dict(); num(d, kIOSurfaceWidth, 100); num(d, kIOSurfaceHeight, 50); num(d, kIOSurfaceBytesPerElement, 4);
    num(d, kIOSurfaceOffset, 16384);
    s = create_case(g, "off16384", d); CFRelease(d);
    if (s) CFRelease(s);

    d = dict(); num(d, kIOSurfaceWidth, 100); num(d, kIOSurfaceHeight, 50); num(d, kIOSurfaceBytesPerElement, 4);
    num(d, kIOSurfaceOffset, 16384); num(d, kIOSurfaceAllocSize, 25488);
    s = create_case(g, "off-alloc-lastrow", d); CFRelease(d);
    if (s) CFRelease(s);

    d = dict(); num(d, kIOSurfaceWidth, 100); num(d, kIOSurfaceHeight, 50); num(d, kIOSurfaceBytesPerElement, 4);
    num(d, kIOSurfaceOffset, 16384); num(d, kIOSurfaceAllocSize, 41776);
    s = create_case(g, "off-alloc-full", d); CFRelease(d);
    if (s) CFRelease(s);

    d = dict(); num(d, kIOSurfaceWidth, 8); num(d, kIOSurfaceHeight, 8); num(d, kIOSurfaceElementWidth, 0);
    s = create_case(g, "elemw0", d); CFRelease(d);
    if (s) CFRelease(s);

    d = dict(); num(d, kIOSurfaceWidth, 8); num(d, kIOSurfaceHeight, 8); num(d, kIOSurfaceElementHeight, 0);
    s = create_case(g, "elemh0", d); CFRelease(d);
    if (s) CFRelease(s);

    d = dict(); num(d, kIOSurfaceWidth, 8); num(d, kIOSurfaceHeight, 8); num(d, kIOSurfaceAllocSize, 0);
    s = create_case(g, "alloc0", d); CFRelease(d);
    if (s) CFRelease(s);

    d = dict(); num(d, kIOSurfaceWidth, 8); num(d, kIOSurfaceHeight, 8); num(d, kIOSurfaceAllocSize, 1);
    s = create_case(g, "alloc1", d); CFRelease(d);
    if (s) CFRelease(s);

    d = dict(); num(d, kIOSurfaceWidth, 1); num(d, kIOSurfaceHeight, 1); num(d, kIOSurfaceBytesPerElement, 4);
    s = create_case(g, "w1h1bpe4", d); CFRelease(d);
    if (s) CFRelease(s);

    d = dict(); num(d, kIOSurfaceWidth, 4294967296LL); num(d, kIOSurfaceHeight, 1); num(d, kIOSurfaceAllocSize, 100);
    s = create_case(g, "hugew-smallalloc", d); CFRelease(d);
    if (s) CFRelease(s);

    d = dict(); num(d, kIOSurfaceWidth, 8); num(d, kIOSurfaceHeight, 8); num(d, kIOSurfaceOffset, 1);
    s = create_case(g, "offset1", d); CFRelease(d);
    if (s) CFRelease(s);

    {
        CFMutableArrayRef a = CFArrayCreateMutable(NULL, 0, &kCFTypeArrayCallBacks);
        CFMutableDictionaryRef p = dict();
        num(p, kIOSurfacePlaneWidth, 16); num(p, kIOSurfacePlaneHeight, 16);
        num(p, kIOSurfacePlaneBytesPerElement, 4); num(p, kIOSurfacePlaneBytesPerRow, 32);
        CFArrayAppendValue(a, p); CFRelease(p);
        d = dict(); num(d, kIOSurfaceWidth, 16); num(d, kIOSurfaceHeight, 16);
        CFDictionarySetValue(d, kIOSurfacePlaneInfo, a);
        s = create_case(g, "plane-bpr-small", d); CFRelease(d); CFRelease(a);
        if (s) CFRelease(s);
    }
    {
        CFMutableArrayRef a = CFArrayCreateMutable(NULL, 0, &kCFTypeArrayCallBacks);
        CFMutableDictionaryRef p = dict();
        num(p, kIOSurfacePlaneWidth, 64); num(p, kIOSurfacePlaneHeight, 32);
        num(p, kIOSurfacePlaneBytesPerElement, 4);
        CFArrayAppendValue(a, p); CFRelease(p);
        d = dict(); num(d, kIOSurfaceWidth, 64); num(d, kIOSurfaceHeight, 32);
        num(d, kIOSurfaceAllocSize, 1000);
        CFDictionarySetValue(d, kIOSurfacePlaneInfo, a);
        s = create_case(g, "plane-small-alloc", d); CFRelease(d); CFRelease(a);
        if (s) CFRelease(s);
    }
    {
        CFMutableArrayRef a = CFArrayCreateMutable(NULL, 0, &kCFTypeArrayCallBacks);
        CFMutableDictionaryRef p0 = dict();
        num(p0, kIOSurfacePlaneWidth, 64); num(p0, kIOSurfacePlaneHeight, 32);
        num(p0, kIOSurfacePlaneBytesPerElement, 4); num(p0, kIOSurfacePlaneOffset, 0);
        CFArrayAppendValue(a, p0); CFRelease(p0);
        CFMutableDictionaryRef p1 = dict();
        num(p1, kIOSurfacePlaneWidth, 16); num(p1, kIOSurfacePlaneHeight, 16);
        num(p1, kIOSurfacePlaneBytesPerElement, 4); num(p1, kIOSurfacePlaneOffset, 512);
        CFArrayAppendValue(a, p1); CFRelease(p1);
        d = dict(); num(d, kIOSurfaceWidth, 64); num(d, kIOSurfaceHeight, 32);
        CFDictionarySetValue(d, kIOSurfacePlaneInfo, a);
        s = create_case(g, "plane-overlap", d); CFRelease(d); CFRelease(a);
        if (s) CFRelease(s);
    }
    {
        CFMutableArrayRef a = CFArrayCreateMutable(NULL, 0, &kCFTypeArrayCallBacks);
        CFMutableDictionaryRef p = dict();
        num(p, kIOSurfacePlaneWidth, 16); num(p, kIOSurfacePlaneHeight, 16);
        num(p, kIOSurfacePlaneOffset, 16384); num(p, kIOSurfacePlaneBase, 0);
        CFArrayAppendValue(a, p); CFRelease(p);
        d = dict(); num(d, kIOSurfaceWidth, 16); num(d, kIOSurfaceHeight, 16);
        CFDictionarySetValue(d, kIOSurfacePlaneInfo, a);
        s = IOSurfaceCreate(d); CFRelease(d); CFRelease(a);
        pr(g, "plane-base0-made", s != NULL);
        if (s) {
            unsigned char *b = (unsigned char *)IOSurfaceGetBaseAddress(s);
            unsigned char *p0 = (unsigned char *)IOSurfaceGetBaseAddressOfPlane(s, 0);
            printf("F38 e plane-base0 p0-off=%lld\n", (b && p0) ? (long long)(p0 - b) : -1);
            CFRelease(s);
        }
    }
    {
        CFMutableArrayRef a = CFArrayCreateMutable(NULL, 0, &kCFTypeArrayCallBacks);
        for (int i = 0; i < 3; i++) {
            CFMutableDictionaryRef p = dict();
            num(p, kIOSurfacePlaneWidth, 16); num(p, kIOSurfacePlaneHeight, 16);
            CFArrayAppendValue(a, p); CFRelease(p);
        }
        d = dict(); num(d, kIOSurfaceWidth, 16); num(d, kIOSurfaceHeight, 16);
        CFDictionarySetValue(d, kIOSurfacePlaneInfo, a);
        s = create_case(g, "plane3", d); CFRelease(d); CFRelease(a);
        if (s) CFRelease(s);
    }
    {
        d = dict(); num(d, kIOSurfaceWidth, 16); num(d, kIOSurfaceHeight, 16);
        CFDictionarySetValue(d, kIOSurfacePlaneInfo, CFSTR("notarray"));
        s = create_case(g, "plane-notarray", d); CFRelease(d);
        if (s) CFRelease(s);
    }
    {
        CFMutableArrayRef a = CFArrayCreateMutable(NULL, 0, &kCFTypeArrayCallBacks);
        CFArrayAppendValue(a, CFSTR("notdict"));
        d = dict(); num(d, kIOSurfaceWidth, 16); num(d, kIOSurfaceHeight, 16);
        CFDictionarySetValue(d, kIOSurfacePlaneInfo, a);
        s = create_case(g, "plane-entry-notdict", d); CFRelease(d); CFRelease(a);
        if (s) CFRelease(s);
    }
    {
        CFMutableArrayRef a = CFArrayCreateMutable(NULL, 0, &kCFTypeArrayCallBacks);
        d = dict(); num(d, kIOSurfaceWidth, 16); num(d, kIOSurfaceHeight, 16);
        CFDictionarySetValue(d, kIOSurfacePlaneInfo, a);
        s = create_case(g, "plane-empty", d); CFRelease(d); CFRelease(a);
        if (s) CFRelease(s);
    }
    {
        CFMutableArrayRef a = CFArrayCreateMutable(NULL, 0, &kCFTypeArrayCallBacks);
        CFMutableDictionaryRef p = dict();
        num(p, kIOSurfacePlaneWidth, 33); num(p, kIOSurfacePlaneHeight, 16);
        num(p, kIOSurfacePlaneElementWidth, 2);
        CFArrayAppendValue(a, p); CFRelease(p);
        d = dict(); num(d, kIOSurfaceWidth, 33); num(d, kIOSurfaceHeight, 16);
        CFDictionarySetValue(d, kIOSurfacePlaneInfo, a);
        s = create_case(g, "plane-odd-elemw", d); CFRelease(d); CFRelease(a);
        if (s) {
            printf("F38 e plane-odd pbpr=%zu\n", IOSurfaceGetBytesPerRowOfPlane(s, 0));
            CFRelease(s);
        }
    }
}


static void group_lookup(void)
{
    const char *g = "l";
    IOSurfaceRef a = mk(8, 8);
    IOSurfaceRef b = mk(8, 8);
    if (!a || !b) { pr(g, "made", 0); if (a) CFRelease(a); if (b) CFRelease(b); return; }
    pr(g, "made", 1);
    IOSurfaceID ida = IOSurfaceGetID(a);
    IOSurfaceID idb = IOSurfaceGetID(b);
    pr(g, "id-nonzero", ida != 0);
    pr(g, "ids-differ", ida != idb);
    pr(g, "id-stable", IOSurfaceGetID(a) == ida);
    IOSurfaceRef l = IOSurfaceLookup(ida);
    pr(g, "lookup-nonnull", l != NULL);
    pr(g, "lookup-id", l ? IOSurfaceGetID(l) == ida : 0);
    pr(g, "lookup-same-ptr", l == a);
    if (l) CFRelease(l);
    pr(g, "lookup0-null", IOSurfaceLookup(0) == NULL);
    pr(g, "lookup-missing-null", IOSurfaceLookup(0xdeadbeefu) == NULL);
    pr(g, "getid-null", IOSurfaceGetID(NULL) == 0);
    CFRelease(a);
    CFRelease(b);
}

static void group_base(void)
{
    const char *g = "m";
    IOSurfaceRef s = mk(64, 32);
    if (!s) { pr(g, "made", 0); return; }
    pr(g, "made", 1);
    unsigned char *base = (unsigned char *)IOSurfaceGetBaseAddress(s);
    size_t bpr = IOSurfaceGetBytesPerRow(s), h = IOSurfaceGetHeight(s), alloc = IOSurfaceGetAllocSize(s);
    pr(g, "base-nonnull", base != NULL);
    pr(g, "alloc-ge-rows", alloc >= bpr * h);
    pr(g, "offset0", base != NULL && IOSurfaceGetBaseAddressOfPlane(s, 0) == base);
    if (base) {
        memset(base, 0, bpr * h);
        base[0] = 0x5a; base[bpr * h - 1] = 0xa5;
        base[bpr + 4] = 0x33;
        pr(g, "rt0", base[0] == 0x5a);
        pr(g, "rtlast", base[bpr * h - 1] == 0xa5);
        pr(g, "rtrow", base[bpr + 4] == 0x33);
    }
    CFRelease(s);

    CFMutableArrayRef planes = CFArrayCreateMutable(NULL, 0, &kCFTypeArrayCallBacks);
    CFMutableDictionaryRef p0 = dict();
    num(p0, kIOSurfacePlaneWidth, 64); num(p0, kIOSurfacePlaneHeight, 32); num(p0, kIOSurfacePlaneBytesPerElement, 4);
    CFArrayAppendValue(planes, p0); CFRelease(p0);
    CFMutableDictionaryRef p1 = dict();
    num(p1, kIOSurfacePlaneWidth, 64); num(p1, kIOSurfacePlaneHeight, 32); num(p1, kIOSurfacePlaneBytesPerElement, 4);
    CFArrayAppendValue(planes, p1); CFRelease(p1);
    CFMutableDictionaryRef d = dict();
    num(d, kIOSurfaceWidth, 64); num(d, kIOSurfaceHeight, 32);
    CFDictionarySetValue(d, kIOSurfacePlaneInfo, planes);
    s = IOSurfaceCreate(d);
    CFRelease(d); CFRelease(planes);
    if (!s) { pr(g, "plane-made", 0); return; }
    pr(g, "plane-made", 1);
    unsigned char *b0 = (unsigned char *)IOSurfaceGetBaseAddressOfPlane(s, 0);
    unsigned char *b1 = (unsigned char *)IOSurfaceGetBaseAddressOfPlane(s, 1);
    pr(g, "p0-nonnull", b0 != NULL);
    pr(g, "p1-nonnull", b1 != NULL);
    if (b0 && b1) {
        pr(g, "p1-after-p0", b1 >= b0);
        printf("F38 m p1-off-16384=%lld\n", (long long)(((size_t)(b1 - b0)) / 16384));
        pr(g, "p2-null", IOSurfaceGetBaseAddressOfPlane(s, 2) == NULL);
    }
    if (b0 && b1) {
        memset(b0, 0x11, 16); memset(b1, 0x22, 16);
        pr(g, "plane-rt", b0[0] == 0x11 && b1[0] == 0x22);
        pr(g, "plane-distinct", b0 != b1);
    }
    CFRelease(s);
}

static void group_lock(void)
{
    const char *g = "u";
    IOSurfaceRef s = mk(16, 16);
    if (!s) { pr(g, "made", 0); return; }
    pr(g, "made", 1);
    pr(g, "seed0", IOSurfaceGetSeed(s));
    uint32_t seed = 0xffffffffu;
    kern_return_t kr = IOSurfaceLock(s, 0, &seed);
    pr(g, "lock-w-kr", kr);
    prx(g, "lock-w-seed", seed);
    pr(g, "lock-w-getseed", IOSurfaceGetSeed(s));
    seed = 0xffffffffu;
    kr = IOSurfaceUnlock(s, 0, &seed);
    pr(g, "unlock-w-kr", kr);
    prx(g, "unlock-w-seed", seed);
    pr(g, "unlock-w-getseed", IOSurfaceGetSeed(s));

    seed = 0xffffffffu;
    kr = IOSurfaceLock(s, kIOSurfaceLockReadOnly, &seed);
    pr(g, "lock-r-kr", kr);
    prx(g, "lock-r-seed", seed);
    seed = 0xffffffffu;
    kr = IOSurfaceUnlock(s, kIOSurfaceLockReadOnly, &seed);
    pr(g, "unlock-r-kr", kr);
    prx(g, "unlock-r-seed", seed);
    pr(g, "seed-after-r", IOSurfaceGetSeed(s));

    kr = IOSurfaceLock(s, 0, NULL);
    pr(g, "lock-noseed-kr", kr);
    kern_return_t kr2 = IOSurfaceLock(s, 0, NULL);
    pr(g, "lock-nested-kr", kr2);
    kr = IOSurfaceUnlock(s, 0, NULL);
    pr(g, "unlock-nested1-kr", kr);
    kr = IOSurfaceUnlock(s, 0, NULL);
    pr(g, "unlock-nested2-kr", kr);

    kr = IOSurfaceUnlock(s, 0, NULL);
    pr(g, "unlock-unlocked-kr", kr);

    kr = IOSurfaceLock(s, kIOSurfaceLockAvoidSync, NULL);
    pr(g, "lock-avoid-kr", kr);
    kr = IOSurfaceUnlock(s, kIOSurfaceLockAvoidSync, NULL);
    pr(g, "unlock-avoid-kr", kr);

    seed = 0xffffffffu;
    kr = IOSurfaceLock(NULL, 0, &seed);
    prx(g, "lock-null-kr", (unsigned long long)(uint32_t)kr);
    kr = IOSurfaceUnlock(NULL, 0, &seed);
    prx(g, "unlock-null-kr", (unsigned long long)(uint32_t)kr);

    pr(g, "seed-null", IOSurfaceGetSeed(NULL));
    kr = IOSurfaceLock(s, kIOSurfaceLockReadOnly | kIOSurfaceLockAvoidSync, NULL);
    pr(g, "lock-ra-kr", kr);
    kr = IOSurfaceUnlock(s, 0, NULL);
    pr(g, "unlock-mismatch-kr", kr);
    kr = IOSurfaceLock(s, 0, NULL);
    pr(g, "lock-w2-kr", kr);
    seed = 0xffffffffu;
    kr = IOSurfaceUnlock(s, kIOSurfaceLockReadOnly, &seed);
    pr(g, "unlock-ro-after-w-kr", kr);
    prx(g, "unlock-ro-after-w-seed", seed);
    CFRelease(s);
}

static void group_use(void)
{
    const char *g = "p";
    IOSurfaceRef s = mk(16, 16);
    if (!s) { pr(g, "made", 0); return; }
    pr(g, "made", 1);
    pr(g, "count0", IOSurfaceGetUseCount(s));
    pr(g, "inuse0", IOSurfaceIsInUse(s));
    IOSurfaceIncrementUseCount(s);
    pr(g, "count1", IOSurfaceGetUseCount(s));
    pr(g, "inuse1", IOSurfaceIsInUse(s));
    IOSurfaceIncrementUseCount(s);
    pr(g, "count2", IOSurfaceGetUseCount(s));
    IOSurfaceDecrementUseCount(s);
    pr(g, "count-after-dec", IOSurfaceGetUseCount(s));
    IOSurfaceDecrementUseCount(s);
    pr(g, "count-back0", IOSurfaceGetUseCount(s));
    pr(g, "inuse-back0", IOSurfaceIsInUse(s));
    IOSurfaceDecrementUseCount(s);
    pr(g, "count-clamp", IOSurfaceGetUseCount(s));

    IOSurfaceIncrementUseCount(s);
    mach_port_t port = IOSurfaceCreateMachPort(s);
    pr(g, "port-nonzero", port != MACH_PORT_NULL);
    IOSurfaceDecrementUseCount(s);
    pr(g, "count-port0", IOSurfaceGetUseCount(s));
    pr(g, "inuse-port0", IOSurfaceIsInUse(s));
    if (port != MACH_PORT_NULL) mach_port_deallocate(mach_task_self(), port);
    pr(g, "inuse-after-portdrop", IOSurfaceIsInUse(s));

    IOSurfaceIncrementUseCount(NULL);
    IOSurfaceDecrementUseCount(NULL);
    pr(g, "null-count", IOSurfaceGetUseCount(NULL));
    pr(g, "null-inuse", IOSurfaceIsInUse(NULL));

    IOSurfaceRef w = IOSurfaceLookup(IOSurfaceGetID(s));
    pr(g, "wrapper-nonnull", w != NULL);
    IOSurfaceIncrementUseCount(s);
    pr(g, "wrapper-count", w ? IOSurfaceGetUseCount(w) : -1);
    pr(g, "wrapper-inuse", w ? IOSurfaceIsInUse(w) : -1);
    IOSurfaceDecrementUseCount(s);
    pr(g, "wrapper-count-back", w ? IOSurfaceGetUseCount(w) : -1);
    IOSurfaceLock(s, 0, NULL);
    pr(g, "wrapper-seed", w ? (long long)IOSurfaceGetSeed(w) : -1);
    IOSurfaceUnlock(s, 0, NULL);
    if (w) CFRelease(w);

    mach_port_t p1 = IOSurfaceCreateMachPort(s);
    mach_port_t p2 = IOSurfaceCreateMachPort(s);
    pr(g, "ports-nonzero", p1 != MACH_PORT_NULL && p2 != MACH_PORT_NULL);
    pr(g, "inuse-2ports", IOSurfaceIsInUse(s));
    if (p1 != MACH_PORT_NULL) mach_port_deallocate(mach_task_self(), p1);
    pr(g, "inuse-1port", IOSurfaceIsInUse(s));
    if (p2 != MACH_PORT_NULL) mach_port_deallocate(mach_task_self(), p2);
    CFRelease(s);
}

static void group_purge(void)
{
    const char *g = "v";
    IOSurfaceRef s = mk(64, 16);
    if (!s) { pr(g, "made", 0); return; }
    pr(g, "made", 1);
    uint32_t old = 0xffffffffu;
    kern_return_t kr = IOSurfaceSetPurgeable(s, kIOSurfacePurgeableKeepCurrent, &old);
    pr(g, "keep-kr", kr);
    pr(g, "keep-old", old);

    old = 0xffffffffu;
    kr = IOSurfaceSetPurgeable(s, kIOSurfacePurgeableVolatile, &old);
    pr(g, "vol-kr", kr);
    pr(g, "vol-old", old);
    pr(g, "vol-base", IOSurfaceGetBaseAddress(s) != NULL);

    unsigned char *base = (unsigned char *)IOSurfaceGetBaseAddress(s);
    if (base) memset(base, 0x77, 64);
    old = 0xffffffffu;
    kr = IOSurfaceSetPurgeable(s, kIOSurfacePurgeableEmpty, &old);
    pr(g, "empty-kr", kr);
    pr(g, "empty-old", old);
    pr(g, "empty-base", IOSurfaceGetBaseAddress(s) != NULL);
    unsigned char *b2 = (unsigned char *)IOSurfaceGetBaseAddress(s);
    pr(g, "empty-byte0", b2 ? b2[0] : -1);

    old = 0xffffffffu;
    kr = IOSurfaceSetPurgeable(s, kIOSurfacePurgeableNonVolatile, &old);
    pr(g, "nonvol-kr", kr);
    pr(g, "nonvol-old", old);

    IOSurfaceIncrementUseCount(s);
    old = 0xffffffffu;
    kr = IOSurfaceSetPurgeable(s, kIOSurfacePurgeableVolatile, &old);
    pr(g, "vol-inuse-kr", kr);
    pr(g, "vol-inuse-old", old);
    IOSurfaceDecrementUseCount(s);
    old = 0xffffffffu;
    kr = IOSurfaceSetPurgeable(s, kIOSurfacePurgeableNonVolatile, &old);
    pr(g, "nonvol2-kr", kr);
    pr(g, "nonvol2-old", old);

    old = 0xffffffffu;
    kr = IOSurfaceSetPurgeable(s, 4, &old);
    pr(g, "state4-kr", kr);
    pr(g, "state4-old", old);

    kr = IOSurfaceSetPurgeable(s, kIOSurfacePurgeableVolatile, NULL);
    pr(g, "vol-nullold-kr", kr);
    kr = IOSurfaceSetPurgeable(s, kIOSurfacePurgeableNonVolatile, NULL);
    pr(g, "nonvol-nullold-kr", kr);

    old = 0xffffffffu;
    kr = IOSurfaceSetPurgeable(NULL, kIOSurfacePurgeableVolatile, &old);
    prx(g, "null-kr", (unsigned long long)(uint32_t)kr);
    CFRelease(s);
}

static void group_values(void)
{
    const char *g = "b";
    IOSurfaceRef s = mk(16, 16);
    if (!s) { pr(g, "made", 0); return; }
    pr(g, "made", 1);
    CFStringRef k1 = CFSTR("F38KeyOne");
    CFStringRef k2 = CFSTR("F38KeyTwo");
    pr(g, "missing-null", IOSurfaceCopyValue(s, k1) == NULL);
    IOSurfaceSetValue(s, k1, CFSTR("hello"));
    CFTypeRef v = IOSurfaceCopyValue(s, k1);
    pr(g, "get-nonnull", v != NULL);
    pr(g, "get-type-string", v && CFGetTypeID(v) == CFStringGetTypeID());
    pr(g, "get-equal", v && CFEqual(v, CFSTR("hello")));
    if (v) CFRelease(v);
    CFMutableDictionaryRef kv = dict();
    CFDictionarySetValue(kv, k2, CFSTR("world"));
    IOSurfaceSetValues(s, kv);
    CFRelease(kv);
    CFDictionaryRef all = IOSurfaceCopyAllValues(s);
    pr(g, "all-nonnull", all != NULL);
    pr(g, "all-count", all ? CFDictionaryGetCount(all) : -1);
    if (all) CFRelease(all);
    IOSurfaceRemoveValue(s, k1);
    pr(g, "removed-null", IOSurfaceCopyValue(s, k1) == NULL);
    IOSurfaceRemoveAllValues(s);
    all = IOSurfaceCopyAllValues(s);
    pr(g, "all-after-remove-count", all ? CFDictionaryGetCount(all) : -1);
    if (all) CFRelease(all);

    CFBooleanRef bt = kCFBooleanTrue;
    IOSurfaceSetValue(s, kIOSurfacePixelSizeCastingAllowed, bt);
    pr(g, "cast-true", IOSurfaceAllowsPixelSizeCasting(s));
    IOSurfaceSetValue(s, kIOSurfacePixelSizeCastingAllowed, kCFBooleanFalse);
    pr(g, "cast-false", IOSurfaceAllowsPixelSizeCasting(s));
    IOSurfaceSetValue(s, kIOSurfacePixelSizeCastingAllowed, bt);
    pr(g, "cast-back", IOSurfaceAllowsPixelSizeCasting(s));

    IOSurfaceSetValue(NULL, k1, CFSTR("x"));
    pr(g, "null-surface-get", IOSurfaceCopyValue(NULL, k1) == NULL);
    pr(g, "null-all", IOSurfaceCopyAllValues(NULL) == NULL);
    IOSurfaceRemoveValue(NULL, k1);
    IOSurfaceRemoveAllValues(NULL);
    pr(g, "null-survived", 1);
    CFRelease(s);
}

static void group_port(void)
{
    const char *g = "x";
    IOSurfaceRef s = mk(16, 16);
    if (!s) { pr(g, "made", 0); return; }
    pr(g, "made", 1);
    mach_port_t p = IOSurfaceCreateMachPort(s);
    pr(g, "port-nonzero", p != MACH_PORT_NULL);
    if (p != MACH_PORT_NULL) {
        mach_port_type_t type = 0;
        kern_return_t kr = mach_port_type(mach_task_self(), p, &type);
        pr(g, "type-kr", kr);
        pr(g, "is-send", (type & MACH_PORT_TYPE_SEND) != 0);
        pr(g, "is-receive", (type & MACH_PORT_TYPE_RECEIVE) != 0);
        pr(g, "is-dead", (type & MACH_PORT_TYPE_DEAD_NAME) != 0);
        mach_port_urefs_t refs = 0;
        kr = mach_port_get_refs(mach_task_self(), p, MACH_PORT_RIGHT_SEND, &refs);
        pr(g, "send-refs", kr == KERN_SUCCESS ? (long long)refs : -1);
        IOSurfaceRef l = IOSurfaceLookupFromMachPort(p);
        pr(g, "lookup-nonnull", l != NULL);
        pr(g, "lookup-id", l ? IOSurfaceGetID(l) == IOSurfaceGetID(s) : 0);
        pr(g, "lookup-same-ptr", l == s);
        pr(g, "lookup-inuse", IOSurfaceIsInUse(s));
        if (l) CFRelease(l);
        mach_port_deallocate(mach_task_self(), p);
    }
    pr(g, "null-port-lookup", IOSurfaceLookupFromMachPort(MACH_PORT_NULL) == NULL);
    pr(g, "port-null-create", IOSurfaceCreateMachPort(NULL) == MACH_PORT_NULL);
    mach_port_t plain = MACH_PORT_NULL;
    if (mach_port_allocate(mach_task_self(), MACH_PORT_RIGHT_RECEIVE, &plain) == KERN_SUCCESS) {
        pr(g, "plain-lookup-null", IOSurfaceLookupFromMachPort(plain) == NULL);
        mach_port_mod_refs(mach_task_self(), plain, MACH_PORT_RIGHT_RECEIVE, -1);
    }
    CFRelease(s);
}

static const char *gSelf;
static int global_child(const char *idarg, const char *fdarg)
{
    IOSurfaceID id = (IOSurfaceID)strtoul(idarg, NULL, 10);
    int wfd = atoi(fdarg);
    IOSurfaceRef c = IOSurfaceLookup(id);
    long long msg[2] = { c ? 1 : 0, 0 };
    if (c) {
        unsigned char *cb = (unsigned char *)IOSurfaceGetBaseAddress(c);
        msg[1] = cb ? cb[0] : -1;
        CFRelease(c);
    }
    if (write(wfd, msg, sizeof(msg)) != (ssize_t)sizeof(msg)) return 1;
    return 0;
}

static void group_global(void)
{
    const char *g = "g";
    CFMutableDictionaryRef d = dict();
    num(d, kIOSurfaceWidth, 16); num(d, kIOSurfaceHeight, 16); num(d, kIOSurfaceBytesPerElement, 4);
    CFDictionarySetValue(d, kIOSurfaceIsGlobal, kCFBooleanTrue);
    IOSurfaceRef s = IOSurfaceCreate(d);
    CFRelease(d);
    if (!s) { pr(g, "made", 0); return; }
    pr(g, "made", 1);
    IOSurfaceID id = IOSurfaceGetID(s);
    unsigned char *base = (unsigned char *)IOSurfaceGetBaseAddress(s);
    if (base) memset(base, 0x42, 64);
    int fds[2];
    if (pipe(fds) != 0) { pr(g, "pipe", 0); CFRelease(s); return; }
    char idbuf[24], fdbuf[24];
    snprintf(idbuf, sizeof(idbuf), "%u", (unsigned)id);
    snprintf(fdbuf, sizeof(fdbuf), "%d", fds[1]);
    pid_t pid = fork();
    if (pid == 0) {
        close(fds[0]);
        execl(gSelf, gSelf, "gchild", idbuf, fdbuf, (char *)NULL);
        _exit(127);
    }
    close(fds[1]);
    long long msg[2] = { -2, -2 };
    ssize_t got = read(fds[0], msg, sizeof(msg));
    close(fds[0]);
    int st = 0;
    waitpid(pid, &st, 0);
    pr(g, "global-child-read", got == (ssize_t)sizeof(msg));
    pr(g, "global-child-exit", WIFEXITED(st) ? WEXITSTATUS(st) : -(WTERMSIG(st)));
    pr(g, "global-child-lookup", msg[0]);
    pr(g, "global-child-pixel", msg[1]);
    CFRelease(s);

    d = dict();
    num(d, kIOSurfaceWidth, 16); num(d, kIOSurfaceHeight, 16); num(d, kIOSurfaceBytesPerElement, 4);
    IOSurfaceRef t = IOSurfaceCreate(d);
    CFRelease(d);
    if (!t) { pr(g, "nonglobal-made", 0); return; }
    pr(g, "nonglobal-made", 1);
    IOSurfaceID tid = IOSurfaceGetID(t);
    int fds2[2];
    if (pipe(fds2) != 0) { pr(g, "pipe2", 0); CFRelease(t); return; }
    snprintf(idbuf, sizeof(idbuf), "%u", (unsigned)tid);
    snprintf(fdbuf, sizeof(fdbuf), "%d", fds2[1]);
    pid_t pid2 = fork();
    if (pid2 == 0) {
        close(fds2[0]);
        execl(gSelf, gSelf, "gchild", idbuf, fdbuf, (char *)NULL);
        _exit(127);
    }
    close(fds2[1]);
    msg[0] = msg[1] = -2;
    got = read(fds2[0], msg, sizeof(msg));
    close(fds2[0]);
    int st2 = 0;
    waitpid(pid2, &st2, 0);
    pr(g, "nonglobal-child-read", got == (ssize_t)sizeof(msg));
    pr(g, "nonglobal-child-exit", WIFEXITED(st2) ? WEXITSTATUS(st2) : -(WTERMSIG(st2)));
    pr(g, "nonglobal-child-lookup", msg[0]);
    CFRelease(t);
}

static void group_xpc(void)
{
    const char *g = "s";
    IOSurfaceRef s = mk(16, 16);
    if (!s) { pr(g, "made", 0); return; }
    pr(g, "made", 1);
    xpc_object_t x = IOSurfaceCreateXPCObject(s);
    pr(g, "xpc-nonnull", x != NULL);
    if (x) {
        IOSurfaceRef l = IOSurfaceLookupFromXPCObject(x);
        pr(g, "xpc-lookup-nonnull", l != NULL);
        pr(g, "xpc-lookup-id", l ? IOSurfaceGetID(l) == IOSurfaceGetID(s) : 0);
        if (l) CFRelease(l);
        xpc_release(x);
    }
    pr(g, "xpc-null", IOSurfaceLookupFromXPCObject(NULL) == NULL);
    xpc_object_t str = xpc_string_create("F38");
    pr(g, "xpc-string-null", IOSurfaceLookupFromXPCObject(str) == NULL);
    xpc_release(str);
    pr(g, "xpc-null-create", IOSurfaceCreateXPCObject(NULL) == NULL);
    CFRelease(s);
}

static void group_retain(void)
{
    const char *g = "r";
    IOSurfaceRef s = mk(8, 8);
    IOSurfaceRef t = mk(8, 8);
    if (!s || !t) { pr(g, "made", 0); if (s) CFRelease(s); if (t) CFRelease(t); return; }
    pr(g, "made", 1);
    CFRetain(s);
    pr(g, "retained-id", IOSurfaceGetID(s) != 0);
    CFRelease(s);
    pr(g, "equal-self", CFEqual(s, s));
    pr(g, "equal-other", CFEqual(s, t));
    pr(g, "hash-stable", CFHash(s) == CFHash(s));
    CFRelease(s);
    CFRelease(t);
}

static void group_prop(void)
{
    const char *g = "q";
    struct { const char *name; CFStringRef key; } tab[] = {
        {"AllocSize", kIOSurfaceAllocSize}, {"Width", kIOSurfaceWidth},
        {"Height", kIOSurfaceHeight}, {"BytesPerRow", kIOSurfaceBytesPerRow},
        {"BytesPerElement", kIOSurfaceBytesPerElement}, {"ElementWidth", kIOSurfaceElementWidth},
        {"ElementHeight", kIOSurfaceElementHeight}, {"Offset", kIOSurfaceOffset},
        {"PlaneWidth", kIOSurfacePlaneWidth}, {"PlaneHeight", kIOSurfacePlaneHeight},
        {"PlaneBytesPerRow", kIOSurfacePlaneBytesPerRow}, {"PlaneOffset", kIOSurfacePlaneOffset},
        {"PlaneSize", kIOSurfacePlaneSize}, {"PlaneBase", kIOSurfacePlaneBase},
        {"IsGlobal", kIOSurfaceIsGlobal}, {"PixelFormat", kIOSurfacePixelFormat},
        {"CacheMode", kIOSurfaceCacheMode},
    };
    for (size_t i = 0; i < sizeof(tab) / sizeof(tab[0]); i++)
        printf("F38 q prop %s align=%zu max=%zu\n", tab[i].name,
               IOSurfaceGetPropertyAlignment(tab[i].key),
               IOSurfaceGetPropertyMaximum(tab[i].key));
    CFStringRef unk = CFSTR("F38NoSuchProperty");
    printf("F38 q prop Unknown align=%zu max=%zu\n",
           IOSurfaceGetPropertyAlignment(unk), IOSurfaceGetPropertyMaximum(unk));
    size_t vals[] = {1, 127, 128, 129, 1000, 16384, 16385};
    for (size_t i = 0; i < sizeof(vals) / sizeof(vals[0]); i++)
        printf("F38 q align bpr %zu -> %zu\n", vals[i], IOSurfaceAlignProperty(kIOSurfaceBytesPerRow, vals[i]));
    for (size_t i = 0; i < sizeof(vals) / sizeof(vals[0]); i++)
        printf("F38 q align width %zu -> %zu\n", vals[i], IOSurfaceAlignProperty(kIOSurfaceWidth, vals[i]));
    /* Host traps (SIGTRAP) on NULL property for all three helpers; not probed. */
    pr(g, "align-null-string", IOSurfaceAlignProperty(CFSTR("F38NoSuchProperty"), 100) == 100);
}

static void group_y(void)
{
    const char *g = "y";
    struct { const char *n; CFStringRef v; } keys[] = {
        {"AddressFormat", kIOSurfaceAddressFormat},
        {"AllocateFromSuperbuffer", kIOSurfaceAllocateFromSuperbuffer},
        {"AlphaChannelIsOpaque", kIOSurfaceAlphaChannelIsOpaque},
        {"AlphaChannelMode", kIOSurfaceAlphaChannelMode},
        {"AlphaChannelMode_PremultipliedAlpha", kIOSurfaceAlphaChannelMode_PremultipliedAlpha},
        {"AlphaChannelMode_StraightAlpha", kIOSurfaceAlphaChannelMode_StraightAlpha},
        {"BufferTileFormat", kIOSurfaceBufferTileFormat},
        {"BufferTileMode", kIOSurfaceBufferTileMode},
        {"ChromaLocationBottomField", kIOSurfaceChromaLocationBottomField},
        {"ChromaLocationTopField", kIOSurfaceChromaLocationTopField},
        {"ChromaLocation_Bottom", kIOSurfaceChromaLocation_Bottom},
        {"ChromaLocation_BottomLeft", kIOSurfaceChromaLocation_BottomLeft},
        {"ChromaLocation_Center", kIOSurfaceChromaLocation_Center},
        {"ChromaLocation_DV420", kIOSurfaceChromaLocation_DV420},
        {"ChromaLocation_Left", kIOSurfaceChromaLocation_Left},
        {"ChromaLocation_Top", kIOSurfaceChromaLocation_Top},
        {"ChromaLocation_TopLeft", kIOSurfaceChromaLocation_TopLeft},
        {"ChromaSubsampling", kIOSurfaceChromaSubsampling},
        {"ChromaSubsampling_411", kIOSurfaceChromaSubsampling_411},
        {"ChromaSubsampling_420", kIOSurfaceChromaSubsampling_420},
        {"ChromaSubsampling_422", kIOSurfaceChromaSubsampling_422},
        {"ClassName", kIOSurfaceClassName},
        {"CleanAperture", kIOSurfaceCleanAperture},
        {"CleanApertureHeight", kIOSurfaceCleanApertureHeight},
        {"CleanApertureHorizontalOffset", kIOSurfaceCleanApertureHorizontalOffset},
        {"CleanApertureVerticalOffset", kIOSurfaceCleanApertureVerticalOffset},
        {"CleanApertureWidth", kIOSurfaceCleanApertureWidth},
        {"ClientAddress", kIOSurfaceClientAddress},
        {"ClientAddressOffset", kIOSurfaceClientAddressOffset},
        {"ClientAddressRanges", kIOSurfaceClientAddressRanges},
        {"ClientDirection", kIOSurfaceClientDirection},
        {"ColorPrimaries", kIOSurfaceColorPrimaries},
        {"ColorPrimaries_DCI_P3", kIOSurfaceColorPrimaries_DCI_P3},
        {"ColorPrimaries_EBU_3213", kIOSurfaceColorPrimaries_EBU_3213},
        {"ColorPrimaries_ITU_R_2020", kIOSurfaceColorPrimaries_ITU_R_2020},
        {"ColorPrimaries_ITU_R_709_2", kIOSurfaceColorPrimaries_ITU_R_709_2},
        {"ColorPrimaries_JEDEC_P22", kIOSurfaceColorPrimaries_JEDEC_P22},
        {"ColorPrimaries_P3_D65", kIOSurfaceColorPrimaries_P3_D65},
        {"ColorPrimaries_SMPTE_C", kIOSurfaceColorPrimaries_SMPTE_C},
        {"ColorSpaceID", kIOSurfaceColorSpaceID},
        {"ContentLightLevelInfo", kIOSurfaceContentLightLevelInfo},
        {"CreationProperties", kIOSurfaceCreationProperties},
        {"DecoderTimes", kIOSurfaceDecoderTimes},
        {"DefaultAttachments", kIOSurfaceDefaultAttachments},
        {"DefaultBulkAttachments", kIOSurfaceDefaultBulkAttachments},
        {"DisplayDitherCbThresholds", kIOSurfaceDisplayDitherCbThresholds},
        {"DisplayDitherCrThresholds", kIOSurfaceDisplayDitherCrThresholds},
        {"DisplayDitherThresholds", kIOSurfaceDisplayDitherThresholds},
        {"DisplayDitherYThresholds", kIOSurfaceDisplayDitherYThresholds},
        {"DisplayMaskRectangle", kIOSurfaceDisplayMaskRectangle},
        {"DisplayMaskRectangle_RectangleHeight", kIOSurfaceDisplayMaskRectangle_RectangleHeight},
        {"DisplayMaskRectangle_RectangleLeft", kIOSurfaceDisplayMaskRectangle_RectangleLeft},
        {"DisplayMaskRectangle_RectangleTop", kIOSurfaceDisplayMaskRectangle_RectangleTop},
        {"DisplayMaskRectangle_RectangleWidth", kIOSurfaceDisplayMaskRectangle_RectangleWidth},
        {"DisplayMaskRectangle_ReferenceRasterHeight", kIOSurfaceDisplayMaskRectangle_ReferenceRasterHeight},
        {"DisplayMaskRectangle_ReferenceRasterWidth", kIOSurfaceDisplayMaskRectangle_ReferenceRasterWidth},
        {"DisplayTimes", kIOSurfaceDisplayTimes},
        {"DolbyVisionRPUData", kIOSurfaceDolbyVisionRPUData},
        {"EDRFactor", kIOSurfaceEDRFactor},
        {"EnableStatistics", kIOSurfaceEnableStatistics},
        {"EncoderTimes", kIOSurfaceEncoderTimes},
        {"FieldCount", kIOSurfaceFieldCount},
        {"FieldDetail", kIOSurfaceFieldDetail},
        {"FieldDetail_SpatialFirstLineEarly", kIOSurfaceFieldDetail_SpatialFirstLineEarly},
        {"FieldDetail_SpatialFirstLineLate", kIOSurfaceFieldDetail_SpatialFirstLineLate},
        {"FieldDetail_TemporalBottomFirst", kIOSurfaceFieldDetail_TemporalBottomFirst},
        {"FieldDetail_TemporalTopFirst", kIOSurfaceFieldDetail_TemporalTopFirst},
        {"GPUGlobalRO", kIOSurfaceGPUGlobalRO},
        {"GPUTimes", kIOSurfaceGPUTimes},
        {"GammaLevel", kIOSurfaceGammaLevel},
        {"HDRImageStatisticsInfoFiltered", kIOSurfaceHDRImageStatisticsInfoFiltered},
        {"HDRImageStatisticsInfoRaw", kIOSurfaceHDRImageStatisticsInfoRaw},
        {"HDRImageStatisticsInfoTransferFunction", kIOSurfaceHDRImageStatisticsInfoTransferFunction},
        {"HDRImageStatisticsInfo_Average", kIOSurfaceHDRImageStatisticsInfo_Average},
        {"HDRImageStatisticsInfo_Maximum", kIOSurfaceHDRImageStatisticsInfo_Maximum},
        {"HDRImageStatisticsInfo_Minimum", kIOSurfaceHDRImageStatisticsInfo_Minimum},
        {"HorizontalDisparityAdjustment", kIOSurfaceHorizontalDisparityAdjustment},
        {"HostOnly", kIOSurfaceHostOnly},
        {"IsDisplayable", kIOSurfaceIsDisplayable},
        {"IsPrivate", kIOSurfaceIsPrivate},
        {"MapCacheAttribute", kIOSurfaceMapCacheAttribute},
        {"MasteringDisplayColorVolume", kIOSurfaceMasteringDisplayColorVolume},
        {"MemoryPoolCacheModeSwitchEnabled", kIOSurfaceMemoryPoolCacheModeSwitchEnabled},
        {"MemoryPoolEntitlement", kIOSurfaceMemoryPoolEntitlement},
        {"MemoryPoolSize", kIOSurfaceMemoryPoolSize},
        {"MemoryPoolZeroFillEnabled", kIOSurfaceMemoryPoolZeroFillEnabled},
        {"MemoryRegion", kIOSurfaceMemoryRegion},
        {"MetalSharedTexture", kIOSurfaceMetalSharedTexture},
        {"NonPurgeable", kIOSurfaceNonPurgeable},
        {"PixelAspectRatio", kIOSurfacePixelAspectRatio},
        {"PixelAspectRatioHorizontalSpacing", kIOSurfacePixelAspectRatioHorizontalSpacing},
        {"PixelAspectRatioVerticalSpacing", kIOSurfacePixelAspectRatioVerticalSpacing},
        {"PixelCastingAllowed", kIOSurfacePixelCastingAllowed},
        {"PlaneBytesPerCompressedTileHeader", kIOSurfacePlaneBytesPerCompressedTileHeader},
        {"PlaneBytesPerRowOfCompressedTileHeaderGroups", kIOSurfacePlaneBytesPerRowOfCompressedTileHeaderGroups},
        {"PlaneBytesPerRowOfTileData", kIOSurfacePlaneBytesPerRowOfTileData},
        {"PlaneBytesPerTileData", kIOSurfacePlaneBytesPerTileData},
        {"PlaneCompressedTileDataRegionOffset", kIOSurfacePlaneCompressedTileDataRegionOffset},
        {"PlaneCompressedTileHeaderRegionOffset", kIOSurfacePlaneCompressedTileHeaderRegionOffset},
        {"PlaneCompressedTileHeight", kIOSurfacePlaneCompressedTileHeight},
        {"PlaneCompressedTileWidth", kIOSurfacePlaneCompressedTileWidth},
        {"PlaneCompressionFootprint", kIOSurfacePlaneCompressionFootprint},
        {"PlaneCompressionType", kIOSurfacePlaneCompressionType},
        {"PlaneDataRegionBytesPerSlice", kIOSurfacePlaneDataRegionBytesPerSlice},
        {"PlaneExtendedPixelsOnBottom", kIOSurfacePlaneExtendedPixelsOnBottom},
        {"PlaneExtendedPixelsOnLeft", kIOSurfacePlaneExtendedPixelsOnLeft},
        {"PlaneExtendedPixelsOnRight", kIOSurfacePlaneExtendedPixelsOnRight},
        {"PlaneExtendedPixelsOnTop", kIOSurfacePlaneExtendedPixelsOnTop},
        {"PlaneHTPCPredictionSelector", kIOSurfacePlaneHTPCPredictionSelector},
        {"PlaneHTPCVerticalHeaderGroupingMode", kIOSurfacePlaneHTPCVerticalHeaderGroupingMode},
        {"PlaneHeaderRegionBytesPerSlice", kIOSurfacePlaneHeaderRegionBytesPerSlice},
        {"PlaneHeightInCompressedTiles", kIOSurfacePlaneHeightInCompressedTiles},
        {"PlaneHorizontalPixelOffsetWithinCompressedTileArray", kIOSurfacePlaneHorizontalPixelOffsetWithinCompressedTileArray},
        {"PlaneVerticalPixelOffsetWithinCompressedTileArray", kIOSurfacePlaneVerticalPixelOffsetWithinCompressedTileArray},
        {"PlaneWidthInCompressedTiles", kIOSurfacePlaneWidthInCompressedTiles},
        {"PreallocPages", kIOSurfacePreallocPages},
        {"PrefetchPages", kIOSurfacePrefetchPages},
        {"PrefixForUnrecognizedColorPrimariesCodePoint", kIOSurfacePrefixForUnrecognizedColorPrimariesCodePoint},
        {"PrefixForUnrecognizedTransferFunctionCodePoint", kIOSurfacePrefixForUnrecognizedTransferFunctionCodePoint},
        {"PrefixForUnrecognizedYCbCrMatrixCodePoint", kIOSurfacePrefixForUnrecognizedYCbCrMatrixCodePoint},
        {"ProhibitUseCount", kIOSurfaceProhibitUseCount},
        {"ProtectionOptions", kIOSurfaceProtectionOptions},
        {"PurgeWhenNotInUse", kIOSurfacePurgeWhenNotInUse},
        {"ResetDefaultAttachmentsWhenNotInUse", kIOSurfaceResetDefaultAttachmentsWhenNotInUse},
        {"ScalerTimes", kIOSurfaceScalerTimes},
        {"SceneIllumination", kIOSurfaceSceneIllumination},
        {"SliceCount", kIOSurfaceSliceCount},
        {"Superbuffer", kIOSurfaceSuperbuffer},
        {"SysMemOnly", kIOSurfaceSysMemOnly},
        {"TimingInfo", kIOSurfaceTimingInfo},
        {"TouchEventTimes", kIOSurfaceTouchEventTimes},
        {"TransferFunction", kIOSurfaceTransferFunction},
        {"TransferFunction_ARIB_STD_B67_HLG", kIOSurfaceTransferFunction_ARIB_STD_B67_HLG},
        {"TransferFunction_ITU_R_2020", kIOSurfaceTransferFunction_ITU_R_2020},
        {"TransferFunction_ITU_R_2100_HLG", kIOSurfaceTransferFunction_ITU_R_2100_HLG},
        {"TransferFunction_ITU_R_709_2", kIOSurfaceTransferFunction_ITU_R_709_2},
        {"TransferFunction_Linear", kIOSurfaceTransferFunction_Linear},
        {"TransferFunction_SMPTE_240M_1995", kIOSurfaceTransferFunction_SMPTE_240M_1995},
        {"TransferFunction_SMPTE_ST_2084_PQ", kIOSurfaceTransferFunction_SMPTE_ST_2084_PQ},
        {"TransferFunction_SMPTE_ST_428_1", kIOSurfaceTransferFunction_SMPTE_ST_428_1},
        {"TransferFunction_UseGamma", kIOSurfaceTransferFunction_UseGamma},
        {"TransferFunction_aYCC", kIOSurfaceTransferFunction_aYCC},
        {"TransferFunction_sRGB", kIOSurfaceTransferFunction_sRGB},
        {"Type", kIOSurfaceType},
        {"UseReserve", kIOSurfaceUseReserve},
        {"VersatileSenselArrayPattern", kIOSurfaceVersatileSenselArrayPattern},
        {"YCbCrMatrix", kIOSurfaceYCbCrMatrix},
        {"YCbCrMatrix_IPT_String", kIOSurfaceYCbCrMatrix_IPT_String},
        {"YCbCrMatrix_ITU_R_2020_String", kIOSurfaceYCbCrMatrix_ITU_R_2020_String},
        {"YCbCrMatrix_ITU_R_2100_ICtCp_String", kIOSurfaceYCbCrMatrix_ITU_R_2100_ICtCp_String},
        {"YCbCrMatrix_ITU_R_601_4_String", kIOSurfaceYCbCrMatrix_ITU_R_601_4_String},
        {"YCbCrMatrix_ITU_R_709_2_String", kIOSurfaceYCbCrMatrix_ITU_R_709_2_String},
        {"YCbCrMatrix_Identity_String", kIOSurfaceYCbCrMatrix_Identity_String},
        {"YCbCrMatrix_SMPTE_240M_1995_String", kIOSurfaceYCbCrMatrix_SMPTE_240M_1995_String},
    };
    for (size_t i = 0; i < sizeof(keys) / sizeof(keys[0]); i++) {
        char buf[96] = "-";
        if (keys[i].v && CFGetTypeID(keys[i].v) == CFStringGetTypeID())
            CFStringGetCString(keys[i].v, buf, sizeof(buf), kCFStringEncodingUTF8);
        printf("F38 y key %s=%s\n", keys[i].n, buf);
    }
    printf("F38 y remote=%s\n", kIOSurfaceRemoteServiceName ? kIOSurfaceRemoteServiceName : "(null)");
    IOSurfaceRef s = mk(64, 64);
    IOSurfaceRef s2 = NULL, sc = NULL, so = NULL, sh = NULL;
    {
        CFMutableDictionaryRef d = dict();
        num(d, kIOSurfaceWidth, 64); num(d, kIOSurfaceHeight, 64); num(d, kIOSurfaceBytesPerElement, 4);
        CFMutableArrayRef pi = CFArrayCreateMutable(NULL, 0, &kCFTypeArrayCallBacks);
        for (int i = 0; i < 2; i++) {
            CFMutableDictionaryRef pl = dict();
            num(pl, kIOSurfacePlaneWidth, 64); num(pl, kIOSurfacePlaneHeight, 64);
            num(pl, kIOSurfacePlaneBytesPerElement, 2); num(pl, kIOSurfacePlaneOffset, i * 16384);
            num(pl, kIOSurfacePlaneBase, i * 16384);
            CFArrayAppendValue(pi, pl); CFRelease(pl);
        }
        CFDictionarySetValue(d, kIOSurfacePlaneInfo, pi);
        s2 = IOSurfaceCreate(d); CFRelease(pi); CFRelease(d);
    }
    {
        CFMutableDictionaryRef d = dict();
        num(d, kIOSurfaceWidth, 16); num(d, kIOSurfaceHeight, 16); num(d, kIOSurfaceBytesPerElement, 4);
        num(d, kIOSurfaceBytesPerRow, 128);
        sc = IOSurfaceCreate(d); CFRelease(d);
    }
    {
        CFMutableDictionaryRef d = dict();
        num(d, kIOSurfaceWidth, 16); num(d, kIOSurfaceHeight, 16); num(d, kIOSurfaceBytesPerElement, 4);
        num(d, kIOSurfaceOffset, 4096);
        so = IOSurfaceCreate(d); CFRelease(d);
    }
    {
        CFMutableDictionaryRef d = dict();
        num(d, kIOSurfaceWidth, 16); num(d, kIOSurfaceHeight, 16); num(d, kIOSurfaceBytesPerElement, 4);
        CFMutableDictionaryRef pl = dict();
        num(pl, kIOSurfacePlaneWidth, 16); num(pl, kIOSurfacePlaneHeight, 16);
        num(pl, kIOSurfacePlaneBytesPerElement, 4);
        num(pl, kIOSurfacePlaneHTPCPredictionSelector, 7);
        num(pl, kIOSurfacePlaneHTPCVerticalHeaderGroupingMode, 9);
        CFMutableArrayRef pi = CFArrayCreateMutable(NULL, 0, &kCFTypeArrayCallBacks);
        CFArrayAppendValue(pi, pl); CFRelease(pl);
        CFDictionarySetValue(d, kIOSurfacePlaneInfo, pi);
        sh = IOSurfaceCreate(d); CFRelease(pi); CFRelease(d);
    }
    pr(g, "made", s && s2 && sc && so && sh);
    struct { const char *n; IOSurfaceRef s; } cases[] = {{"plain", s}, {"2p", s2}, {"bpr128", sc}, {"off4096", so}, {"htpc", sh}};
    for (size_t c = 0; c < sizeof(cases) / sizeof(cases[0]); c++) {
        if (!cases[c].s) continue;
        for (size_t p = 0; p < 3; p++)
            printf("F38 y %s p%zu off=%zu size=%zu htpc=%zu grp=%zu\n", cases[c].n, p,
                   IOSurfaceGetOffsetOfPlane(cases[c].s, p), IOSurfaceGetSizeOfPlane(cases[c].s, p),
                   IOSurfaceGetHTPCPredictionSelectorOfPlane(cases[c].s, p),
                   IOSurfaceGetHTPCVerticalHeaderGroupingModeOfPlane(cases[c].s, p));
    }
    pr(g, "gpupol-null", IOSurfaceCopyGPUPolicies(s) == NULL);
    if (s) CFRelease(s); if (s2) CFRelease(s2); if (sc) CFRelease(sc); if (so) CFRelease(so); if (sh) CFRelease(sh);
}

static void group_spi(void)
{
    const char *g = "z";
    /* Property key accessors are data symbols on the host (__DATA_CONST),
       not functions; read the CFString values. */
    struct { const char *n; CFStringRef v; } keys[] = {
        {"AllocSize", IOSurfacePropertyKeyAllocSize}, {"Width", IOSurfacePropertyKeyWidth},
        {"Height", IOSurfacePropertyKeyHeight}, {"BytesPerRow", IOSurfacePropertyKeyBytesPerRow},
        {"BytesPerElement", IOSurfacePropertyKeyBytesPerElement},
        {"ElementWidth", IOSurfacePropertyKeyElementWidth},
        {"ElementHeight", IOSurfacePropertyKeyElementHeight}, {"Offset", IOSurfacePropertyKeyOffset},
        {"PlaneInfo", IOSurfacePropertyKeyPlaneInfo}, {"PlaneWidth", IOSurfacePropertyKeyPlaneWidth},
        {"PlaneHeight", IOSurfacePropertyKeyPlaneHeight},
        {"PlaneBytesPerRow", IOSurfacePropertyKeyPlaneBytesPerRow},
        {"PlaneBytesPerElement", IOSurfacePropertyKeyPlaneBytesPerElement},
        {"PlaneElementWidth", IOSurfacePropertyKeyPlaneElementWidth},
        {"PlaneElementHeight", IOSurfacePropertyKeyPlaneElementHeight},
        {"PlaneOffset", IOSurfacePropertyKeyPlaneOffset}, {"PlaneSize", IOSurfacePropertyKeyPlaneSize},
        {"PlaneBase", IOSurfacePropertyKeyPlaneBase}, {"PixelFormat", IOSurfacePropertyKeyPixelFormat},
        {"CacheMode", IOSurfacePropertyKeyCacheMode}, {"Name", IOSurfacePropertyKeyName},
        {"PixelSizeCastingAllowed", IOSurfacePropertyKeyPixelSizeCastingAllowed},
        {"ProtectionOptions", IOSurfacePropertyKeyProtectionOptions},
    };
    for (size_t i = 0; i < sizeof(keys) / sizeof(keys[0]); i++) {
        char buf[96] = "-";
        if (keys[i].v && CFGetTypeID(keys[i].v) == CFStringGetTypeID())
            CFStringGetCString(keys[i].v, buf, sizeof(buf), kCFStringEncodingUTF8);
        printf("F38 z pk %s=%s\n", keys[i].n, buf);
    }

    IOSurfaceRef s = mk(64, 64);
    IOSurfaceRef y;
    {
        CFMutableDictionaryRef d = dict();
        num(d, kIOSurfaceWidth, 64); num(d, kIOSurfaceHeight, 64);
        num(d, kIOSurfaceBytesPerElement, 2); num(d, kIOSurfacePixelFormat, '420v');
        y = IOSurfaceCreate(d);
        CFRelease(d);
    }
    if (!s || !y) { pr(g, "made", 0); if (s) CFRelease(s); if (y) CFRelease(y); return; }
    pr(g, "made", 1);
    pr(g, "q parent", IOSurfaceGetParentID(s));
    pr(g, "q registry-nonzero", IOSurfaceGetRegistryID(s) != 0);
    {
        uint64_t t1 = IOSurfaceGetTraceID(s), t2 = IOSurfaceGetTraceID(s), ty = IOSurfaceGetTraceID(y);
        pr(g, "q trace-nonzero", t1 != 0);
        pr(g, "q trace-stable", t1 == t2);
        pr(g, "q trace-differs", t1 != ty);
    }
    pr(g, "q protection", IOSurfaceGetProtectionOptions(s));
    pr(g, "q supports0", IOSurfaceSupportsProtectionOptions(s, 0));
    pr(g, "q supports1", IOSurfaceSupportsProtectionOptions(s, 1));
    pr(g, "q supports-null", IOSurfaceSupportsProtectionOptions(NULL, 0));
    pr(g, "q cache", IOSurfaceGetCacheMode(s));
    pr(g, "q tiled", IOSurfaceIsTiled(s));
    pr(g, "q sysmem", IOSurfaceIsSysMemOnly(s));
    pr(g, "q displayable", IOSurfaceIsDisplayable(s));
    pr(g, "q metal-shared", IOSurfaceIsMetalSharedTexture(s));
    pr(g, "q slices", IOSurfaceGetSliceCount(s));
    pr(g, "q subsampling-bgra", IOSurfaceGetSubsampling(s));
    pr(g, "q subsampling-420v", IOSurfaceGetSubsampling(y));
    pr(g, "q prohibit", IOSurfaceGetProhibitUseCount(s));
    pr(g, "q wiring", IOSurfaceGetWiringAssertionCount(s));
    pr(g, "q commpage-nonnull", IOSurfaceGetGraphicsCommPageAddress(s) != 0);
    pr(g, "q tileformat", IOSurfaceGetTileFormat(s));
    pr(g, "q addrformat-p0", IOSurfaceGetAddressFormatOfPlane(s, 0));
    pr(g, "q addrformat-p1", IOSurfaceGetAddressFormatOfPlane(s, 1));
    {
        long long cv[] = {0, 1, 256, 257, 1024, 2048, 4096, 2560};
        for (size_t i = 0; i < sizeof(cv) / sizeof(cv[0]); i++) {
            CFMutableDictionaryRef d = dict();
            num(d, kIOSurfaceWidth, 16); num(d, kIOSurfaceHeight, 16); num(d, kIOSurfaceBytesPerElement, 4);
            num(d, kIOSurfaceCacheMode, cv[i]);
            IOSurfaceRef t = IOSurfaceCreate(d);
            CFRelease(d);
            printf("F38 z cache %lld made=%d get=%d\n", cv[i], t != NULL, t ? IOSurfaceGetCacheMode(t) : -1);
            if (t) CFRelease(t);
        }
    }
    /* Compressed-tile accessors on a non-tiled surface. */
    for (size_t i = 0; i < 2; i++) {
        printf("F38 z tile p%zu ctw=%zu cth=%zu bpcth=%zu bprtd=%zu bptd=%zu bprcthg=%zu memused=%zu footprint=%zu ctype=%u wit=%zu hit=%zu hoff=%zu voff=%zu data-eq-base=%d hdr-eq-base=%d\n",
               i, IOSurfaceGetCompressedTileWidthOfPlane(s, i),
               IOSurfaceGetCompressedTileHeightOfPlane(s, i),
               IOSurfaceGetBytesPerCompressedTileHeaderOfPlane(s, i),
               IOSurfaceGetBytesPerRowOfTileDataOfPlane(s, i),
               IOSurfaceGetBytesPerTileDataOfPlane(s, i),
               IOSurfaceGetBytesPerRowOfCompressedTileHeaderGroupsOfPlane(s, i),
               IOSurfaceGetCompressedTileDataRegionMemoryUsedOfPlane(s, i),
               IOSurfaceGetCompressionFootprintOfPlane(s, i),
               IOSurfaceGetCompressionTypeOfPlane(s, i),
               IOSurfaceGetWidthInCompressedTilesOfPlane(s, i),
               IOSurfaceGetHeightInCompressedTilesOfPlane(s, i),
               IOSurfaceGetHorizontalPixelOffsetWithinCompressedTileArrayOfPlane(s, i),
               IOSurfaceGetVerticalPixelOffsetWithinCompressedTileArrayOfPlane(s, i),
               IOSurfaceGetBaseAddressOfCompressedTileDataRegionOfPlane(s, i) == IOSurfaceGetBaseAddress(s),
               IOSurfaceGetBaseAddressOfCompressedTileHeaderRegionOfPlane(s, i) == IOSurfaceGetBaseAddress(s));
    }
    pr(g, "tile slice0-p0", IOSurfaceGetBaseAddressOfCompressedTileDataRegionOfSliceAndPlane(s, 0, 0) != NULL);
    pr(g, "tile slice1-p0", IOSurfaceGetBaseAddressOfCompressedTileDataRegionOfSliceAndPlane(s, 1, 0) != NULL);
    pr(g, "tile hslice0-p0", IOSurfaceGetBaseAddressOfCompressedTileHeaderRegionOfSliceAndPlane(s, 0, 0) != NULL);
    pr(g, "tile hslice1-p0", IOSurfaceGetBaseAddressOfCompressedTileHeaderRegionOfSliceAndPlane(s, 1, 0) != NULL);

    /* Use-count categories. */
    pr(g, "use categories", IOSurfaceGetNumberOfUseCountCategories());
    pr(g, "use cat0-inuse0", IOSurfaceIsInUseForCategory(s, 0));
    IOSurfaceIncrementUseCountForCategory(s, 1);
    pr(g, "use inc1-use", IOSurfaceGetUseCount(s));
    pr(g, "use inc1-inuse", IOSurfaceIsInUse(s));
    pr(g, "use inc1-c0", IOSurfaceIsInUseForCategory(s, 0));
    pr(g, "use inc1-c1", IOSurfaceIsInUseForCategory(s, 1));
    pr(g, "use inc1-any0", IOSurfaceIsInUseForAnyOtherCategory(s, 0));
    pr(g, "use inc1-any1", IOSurfaceIsInUseForAnyOtherCategory(s, 1));
    IOSurfaceDecrementUseCountForCategory(s, 1);
    pr(g, "use dec1-use", IOSurfaceGetUseCount(s));
    pr(g, "use dec1-inuse", IOSurfaceIsInUse(s));
    IOSurfaceDecrementUseCountForCategory(s, 0);
    pr(g, "use dec0-again", IOSurfaceGetUseCount(s));

    /* Child surface and parent id. */
    {
        CFMutableDictionaryRef d = dict();
        num(d, kIOSurfaceWidth, 8); num(d, kIOSurfaceHeight, 8); num(d, kIOSurfaceBytesPerElement, 4);
        IOSurfaceRef ch = IOSurfaceCreateChildSurface(s, d);
        CFRelease(d);
        pr(g, "child made", ch != NULL);
        if (ch) {
            pr(g, "child id-nonzero", IOSurfaceGetID(ch) != 0);
            pr(g, "child parent-eq", IOSurfaceGetParentID(ch) == IOSurfaceGetID(s));
            pr(g, "child w", IOSurfaceGetWidth(ch));
            pr(g, "child h", IOSurfaceGetHeight(ch));
            pr(g, "child bpr", IOSurfaceGetBytesPerRow(ch));
            CFRelease(ch);
        }
        pr(g, "child parent-id0", IOSurfaceGetParentID(s));
    }

    /* Component accessors with an explicit plane component array. */
    {
        CFMutableDictionaryRef d = dict();
        num(d, kIOSurfaceWidth, 16); num(d, kIOSurfaceHeight, 16); num(d, kIOSurfaceBytesPerElement, 4);
        CFMutableArrayRef names = CFArrayCreateMutable(NULL, 0, &kCFTypeArrayCallBacks);
        CFMutableArrayRef types = CFArrayCreateMutable(NULL, 0, &kCFTypeArrayCallBacks);
        CFMutableArrayRef ranges = CFArrayCreateMutable(NULL, 0, &kCFTypeArrayCallBacks);
        CFMutableArrayRef depths = CFArrayCreateMutable(NULL, 0, &kCFTypeArrayCallBacks);
        CFMutableArrayRef offs = CFArrayCreateMutable(NULL, 0, &kCFTypeArrayCallBacks);
        int namev[] = {2, 3, 4, 1}, typev[] = {1, 1, 1, 1}, rangev[] = {1, 1, 1, 1}, depthv[] = {8, 8, 8, 8}, offv[] = {16, 8, 0, 24};
        for (int i = 0; i < 4; i++) {
            CFNumberRef n = CFNumberCreate(NULL, kCFNumberIntType, &namev[i]); CFArrayAppendValue(names, n); CFRelease(n);
            n = CFNumberCreate(NULL, kCFNumberIntType, &typev[i]); CFArrayAppendValue(types, n); CFRelease(n);
            n = CFNumberCreate(NULL, kCFNumberIntType, &rangev[i]); CFArrayAppendValue(ranges, n); CFRelease(n);
            n = CFNumberCreate(NULL, kCFNumberIntType, &depthv[i]); CFArrayAppendValue(depths, n); CFRelease(n);
            n = CFNumberCreate(NULL, kCFNumberIntType, &offv[i]); CFArrayAppendValue(offs, n); CFRelease(n);
        }
        CFMutableDictionaryRef pl = dict();
        num(pl, kIOSurfacePlaneWidth, 16); num(pl, kIOSurfacePlaneHeight, 16); num(pl, kIOSurfacePlaneBytesPerElement, 4);
        CFDictionarySetValue(pl, kIOSurfacePlaneComponentNames, names);
        CFDictionarySetValue(pl, kIOSurfacePlaneComponentTypes, types);
        CFDictionarySetValue(pl, kIOSurfacePlaneComponentRanges, ranges);
        CFDictionarySetValue(pl, kIOSurfacePlaneComponentBitDepths, depths);
        CFDictionarySetValue(pl, kIOSurfacePlaneComponentBitOffsets, offs);
        CFMutableArrayRef pinfo = CFArrayCreateMutable(NULL, 0, &kCFTypeArrayCallBacks);
        CFArrayAppendValue(pinfo, pl);
        CFDictionarySetValue(d, kIOSurfacePlaneInfo, pinfo);
        IOSurfaceRef cs = IOSurfaceCreate(d);
        pr(g, "comp made", cs != NULL);
        if (cs) {
            size_t n = IOSurfaceGetNumberOfComponentsOfPlane(cs, 0);
            printf("F38 z comp n=%zu\n", n);
            for (size_t i = 0; i <= n; i++)
                printf("F38 z comp c%zu name=%d type=%d range=%d depth=%zu off=%zu\n", i,
                       IOSurfaceGetNameOfComponentOfPlane(cs, 0, i),
                       IOSurfaceGetTypeOfComponentOfPlane(cs, 0, i),
                       IOSurfaceGetRangeOfComponentOfPlane(cs, 0, i),
                       IOSurfaceGetBitDepthOfComponentOfPlane(cs, 0, i),
                       IOSurfaceGetBitOffsetOfComponentOfPlane(cs, 0, i));
            CFRelease(cs);
        }
        CFRelease(pinfo); CFRelease(pl);
        CFRelease(names); CFRelease(types); CFRelease(ranges); CFRelease(depths); CFRelease(offs);
        CFRelease(d);
    }
    CFRelease(s);
    CFRelease(y);
}

int main(int argc, char **argv)
{
    gSelf = argv[0];
    if (argc > 2 && strcmp(argv[1], "gchild") == 0)
        return global_child(argv[2], argc > 3 ? argv[3] : "1");
    const char *which = argc > 1 ? argv[1] : "all";
    int all = strcmp(which, "all") == 0;
    if (all || strcmp(which, "t") == 0) group_type();
    if (all || strcmp(which, "c") == 0) group_create();
    if (all || strcmp(which, "e") == 0) group_edge();
    if (all || strcmp(which, "l") == 0) group_lookup();
    if (all || strcmp(which, "m") == 0) group_base();
    if (all || strcmp(which, "u") == 0) group_lock();
    if (all || strcmp(which, "p") == 0) group_use();
    if (all || strcmp(which, "v") == 0) group_purge();
    if (all || strcmp(which, "b") == 0) group_values();
    if (all || strcmp(which, "x") == 0) group_port();
    if (all || strcmp(which, "g") == 0) group_global();
    if (all || strcmp(which, "s") == 0) group_xpc();
    if (all || strcmp(which, "r") == 0) group_retain();
    if (all || strcmp(which, "q") == 0) group_prop();
    if (all || strcmp(which, "z") == 0) group_spi();
    if (all || strcmp(which, "y") == 0) group_y();
    return 0;
}
