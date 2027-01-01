/* SPDX-License-Identifier: MPL-2.0 */
/* VideoToolbox.framework: VTDecompressionSession & VTCompressionSession backed
 * by dynamically linked LGPL FFmpeg (libavcodec, libavutil, libswscale),
 * BSD-2-Clause dav1d (AV1), BSD-2-Clause OpenH264 (H.264 encode), and
 * runtime-probed Vulkan Video (VK_KHR_video_decode_queue). */

#include <VideoToolbox/VideoToolbox.h>
#include <CoreFoundation/CFRuntime.h>
#include <CoreVideo/CVImageBuffer.h>
#include <CoreVideo/CVPixelBufferIOSurface.h>
#include <CoreVideo/CVPixelBufferPool.h>
#include <IOSurface/IOSurface.h>

#include <libavcodec/avcodec.h>
#include <libavutil/avutil.h>
#include <libavutil/imgutils.h>
#include <libavutil/opt.h>
#include <libswscale/swscale.h>
#include <dav1d/dav1d.h>
#include <wels/codec_api.h>

#include <Block.h>
#include <dlfcn.h>
#include <pthread.h>
#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>

/* ========================================================================
 * Exported Property & Specification Key Constants
 * ======================================================================== */

const CFStringRef kVTPropertyTypeKey = CFSTR("PropertyType");
const CFStringRef kVTPropertyType_Enumeration = CFSTR("Enumeration");
const CFStringRef kVTPropertyType_Boolean = CFSTR("Boolean");
const CFStringRef kVTPropertyType_Number = CFSTR("Number");
const CFStringRef kVTPropertyReadWriteStatusKey = CFSTR("ReadWriteStatus");
const CFStringRef kVTPropertyReadWriteStatus_ReadOnly = CFSTR("ReadOnly");
const CFStringRef kVTPropertyReadWriteStatus_ReadWrite = CFSTR("ReadWrite");
const CFStringRef kVTPropertyShouldBeSerializedKey = CFSTR("ShouldBeSerialized");

const CFStringRef kVTDecompressionPropertyKey_RealTime = CFSTR("RealTime");
const CFStringRef kVTDecompressionPropertyKey_ThreadCount = CFSTR("ThreadCount");
const CFStringRef kVTDecompressionPropertyKey_UsingHardwareAcceleratedVideoDecoder = CFSTR("UsingHardwareAcceleratedVideoDecoder");
const CFStringRef kVTDecompressionPropertyKey_PixelBufferPool = CFSTR("PixelBufferPool");
const CFStringRef kVTVideoDecoderSpecification_EnableHardwareAcceleratedVideoDecoder = CFSTR("EnableHardwareAcceleratedVideoDecoder");
const CFStringRef kVTVideoDecoderSpecification_RequireHardwareAcceleratedVideoDecoder = CFSTR("RequireHardwareAcceleratedVideoDecoder");
const CFStringRef kVTDecompressionPropertyKey_DeinterlaceMode = CFSTR("DeinterlaceMode");
const CFStringRef kVTDecompressionPropertyKey_FieldMode = CFSTR("FieldMode");
const CFStringRef kVTDecompressionProperty_DeinterlaceMode_Temporal = CFSTR("Temporal");
const CFStringRef kVTDecompressionProperty_FieldMode_DeinterlaceFields = CFSTR("DeinterlaceFields");

const CFStringRef kVTCompressionPropertyKey_RealTime = CFSTR("RealTime");
const CFStringRef kVTCompressionPropertyKey_AverageBitRate = CFSTR("AverageBitRate");
const CFStringRef kVTCompressionPropertyKey_MaxKeyFrameInterval = CFSTR("MaxKeyFrameInterval");
const CFStringRef kVTCompressionPropertyKey_MaxKeyFrameIntervalDuration = CFSTR("MaxKeyFrameIntervalDuration");
const CFStringRef kVTCompressionPropertyKey_ExpectedFrameRate = CFSTR("ExpectedFrameRate");
const CFStringRef kVTCompressionPropertyKey_AllowFrameReordering = CFSTR("AllowFrameReordering");
const CFStringRef kVTCompressionPropertyKey_ProfileLevel = CFSTR("ProfileLevel");
const CFStringRef kVTCompressionPropertyKey_H264EntropyMode = CFSTR("H264EntropyMode");
const CFStringRef kVTCompressionPropertyKey_Quality = CFSTR("Quality");
const CFStringRef kVTCompressionPropertyKey_ColorPrimaries = CFSTR("ColorPrimaries");
const CFStringRef kVTCompressionPropertyKey_MaxFrameDelayCount = CFSTR("MaxFrameDelayCount");
const CFStringRef kVTCompressionPropertyKey_TransferFunction = CFSTR("TransferFunction");
const CFStringRef kVTCompressionPropertyKey_UsingHardwareAcceleratedVideoEncoder = CFSTR("UsingHardwareAcceleratedVideoEncoder");
const CFStringRef kVTCompressionPropertyKey_YCbCrMatrix = CFSTR("YCbCrMatrix");
const CFStringRef kVTCompressionPropertyKey_BaseLayerFrameRateFraction = CFSTR("BaseLayerFrameRateFraction");
const CFStringRef kVTCompressionPropertyKey_DataRateLimits = CFSTR("DataRateLimits");
const CFStringRef kVTCompressionPropertyKey_EncoderID = CFSTR("EncoderID");
const CFStringRef kVTCompressionPropertyKey_PrioritizeEncodingSpeedOverQuality = CFSTR("PrioritizeEncodingSpeedOverQuality");
const CFStringRef kVTEncodeFrameOptionKey_ForceKeyFrame = CFSTR("EncoderForceKeyframe");
const CFStringRef kVTEncodeFrameOptionKey_BaseFrameQP = CFSTR("BaseFrameQP");

const CFStringRef kVTProfileLevel_H264_Baseline_AutoLevel = CFSTR("H264_Baseline_AutoLevel");
const CFStringRef kVTProfileLevel_H264_Main_AutoLevel = CFSTR("H264_Main_AutoLevel");
const CFStringRef kVTProfileLevel_H264_High_AutoLevel = CFSTR("H264_High_AutoLevel");
const CFStringRef kVTProfileLevel_HEVC_Main_AutoLevel = CFSTR("HEVC_Main_AutoLevel");
const CFStringRef kVTH264EntropyMode_CAVLC = CFSTR("CAVLC");
const CFStringRef kVTH264EntropyMode_CABAC = CFSTR("CABAC");

const CFStringRef kVTVideoEncoderSpecification_EncoderID = CFSTR("EncoderID");
const CFStringRef kVTVideoEncoderSpecification_EnableHardwareAcceleratedVideoEncoder = CFSTR("EnableHardwareAcceleratedVideoEncoder");
const CFStringRef kVTVideoEncoderSpecification_RequireHardwareAcceleratedVideoEncoder = CFSTR("RequireHardwareAcceleratedVideoEncoder");
const CFStringRef kVTVideoEncoderSpecification_EnableLowLatencyRateControl = CFSTR("EnableLowLatencyRateControl");

const CFStringRef kVTPixelTransferPropertyKey_ScalingMode = CFSTR("ScalingMode");
const CFStringRef kVTScalingMode_Normal = CFSTR("Normal");
const CFStringRef kVTScalingMode_CropSourceToCleanAperture = CFSTR("CropSourceToCleanAperture");
const CFStringRef kVTScalingMode_Letterbox = CFSTR("Letterbox");
const CFStringRef kVTScalingMode_Trim = CFSTR("Trim");
const CFStringRef kVTPixelTransferPropertyKey_DestinationCleanAperture = CFSTR("DestinationCleanAperture");
const CFStringRef kVTPixelTransferPropertyKey_DestinationPixelAspectRatio = CFSTR("DestinationPixelAspectRatio");
const CFStringRef kVTPixelTransferPropertyKey_DownsamplingMode = CFSTR("DownsamplingMode");
const CFStringRef kVTDownsamplingMode_Decimate = CFSTR("Decimate");
const CFStringRef kVTDownsamplingMode_Average = CFSTR("Average");
const CFStringRef kVTPixelTransferPropertyKey_DestinationColorPrimaries = CFSTR("DestinationColorPrimaries");
const CFStringRef kVTPixelTransferPropertyKey_DestinationTransferFunction = CFSTR("DestinationTransferFunction");
const CFStringRef kVTPixelTransferPropertyKey_DestinationICCProfile = CFSTR("DestinationICCProfile");
const CFStringRef kVTPixelTransferPropertyKey_DestinationYCbCrMatrix = CFSTR("DestinationYCbCrMatrix");
const CFStringRef kVTPixelTransferPropertyKey_RealTime = CFSTR("RealTime");

const CFStringRef kVTVideoEncoderListOption_IncludeStandardDefinitionDVEncoders = CFSTR("IncludeStandardDefinitionDVEncoders");
const CFStringRef kVTVideoEncoderList_CodecType = CFSTR("CodecType");
const CFStringRef kVTVideoEncoderList_EncoderID = CFSTR("EncoderID");
const CFStringRef kVTVideoEncoderList_CodecName = CFSTR("CodecName");
const CFStringRef kVTVideoEncoderList_EncoderName = CFSTR("EncoderName");
const CFStringRef kVTVideoEncoderList_DisplayName = CFSTR("DisplayName");
const CFStringRef kVTVideoEncoderList_IsHardwareAccelerated = CFSTR("IsHardwareAccelerated");
const CFStringRef kVTVideoEncoderList_SupportsFrameReordering = CFSTR("SupportsFrameReordering");

/* ========================================================================
 * Runtime Vulkan Video (VK_KHR_video_decode_queue) Capability Probe
 * ======================================================================== */

static pthread_once_t g_vk_probe_once = PTHREAD_ONCE_INIT;
static int g_vk_video_decode_available = 0;

typedef struct {
    char extensionName[256];
    uint32_t specVersion;
} vt_vk_ext_prop_t;

typedef struct {
    uint32_t sType;
    const void *pNext;
    uint32_t flags;
    const void *pApplicationInfo;
    uint32_t enabledLayerCount;
    const char *const *ppEnabledLayerNames;
    uint32_t enabledExtensionCount;
    const char *const *ppEnabledExtensionNames;
} vt_vk_inst_create_info_t;

static void vt_probe_vulkan_video_once(void) {
    g_vk_video_decode_available = 0;
    const char *candidates[] = {
        "/usr/lib/libvulkan.1.dylib",
        "/usr/local/lib/libvulkan.1.dylib",
        "libvulkan.1.dylib"
    };
    void *lib = NULL;
    for (size_t i = 0; i < sizeof(candidates) / sizeof(candidates[0]); i++) {
        lib = dlopen(candidates[i], RTLD_LAZY | RTLD_LOCAL);
        if (lib) break;
    }
    if (!lib) return;

    typedef int32_t (*pfn_vkCreateInstance)(const vt_vk_inst_create_info_t *, const void *, void **);
    typedef void (*pfn_vkDestroyInstance)(void *, const void *);
    typedef int32_t (*pfn_vkEnumPhysDevs)(void *, uint32_t *, void **);
    typedef int32_t (*pfn_vkEnumDevExts)(void *, const char *, uint32_t *, vt_vk_ext_prop_t *);

    pfn_vkCreateInstance fnCreate = (pfn_vkCreateInstance)dlsym(lib, "vkCreateInstance");
    pfn_vkDestroyInstance fnDestroy = (pfn_vkDestroyInstance)dlsym(lib, "vkDestroyInstance");
    pfn_vkEnumPhysDevs fnEnumDevs = (pfn_vkEnumPhysDevs)dlsym(lib, "vkEnumeratePhysicalDevices");
    pfn_vkEnumDevExts fnEnumExts = (pfn_vkEnumDevExts)dlsym(lib, "vkEnumerateDeviceExtensionProperties");
    if (!fnCreate || !fnDestroy || !fnEnumDevs || !fnEnumExts) {
        dlclose(lib);
        return;
    }

    vt_vk_inst_create_info_t ci;
    memset(&ci, 0, sizeof(ci));
    ci.sType = 1; /* VK_STRUCTURE_TYPE_INSTANCE_CREATE_INFO */
    void *inst = NULL;
    if (fnCreate(&ci, NULL, &inst) != 0 || !inst) {
        dlclose(lib);
        return;
    }

    uint32_t devCount = 0;
    if (fnEnumDevs(inst, &devCount, NULL) == 0 && devCount > 0) {
        if (devCount > 8) devCount = 8;
        void *devs[8];
        if (fnEnumDevs(inst, &devCount, devs) == 0) {
            for (uint32_t d = 0; d < devCount && !g_vk_video_decode_available; d++) {
                uint32_t extCount = 0;
                if (fnEnumExts(devs[d], NULL, &extCount, NULL) == 0 && extCount > 0 && extCount < 2048) {
                    vt_vk_ext_prop_t *exts = (vt_vk_ext_prop_t *)calloc(extCount, sizeof(*exts));
                    if (exts) {
                        if (fnEnumExts(devs[d], NULL, &extCount, exts) == 0) {
                            for (uint32_t e = 0; e < extCount; e++) {
                                if (strcmp(exts[e].extensionName, "VK_KHR_video_decode_queue") == 0) {
                                    g_vk_video_decode_available = 1;
                                    break;
                                }
                            }
                        }
                        free(exts);
                    }
                }
            }
        }
    }
    fnDestroy(inst, NULL);
    dlclose(lib);
}

static int vt_vulkan_video_decode_supported(void) {
    pthread_once(&g_vk_probe_once, vt_probe_vulkan_video_once);
    return g_vk_video_decode_available;
}

/* ========================================================================
 * Helper: FourCC <-> AVCodecID & Pixel Buffer Pool Creation
 * ======================================================================== */

static enum AVCodecID vt_codec_id_for_fourcc(FourCharCode cc) {
    switch (cc) {
        case 'avc1': return AV_CODEC_ID_H264;
        case 'hvc1':
        case 'hev1': return AV_CODEC_ID_HEVC;
        case 'vp08': return AV_CODEC_ID_VP8;
        case 'vp09': return AV_CODEC_ID_VP9;
        case 'av01': return AV_CODEC_ID_AV1;
        case 'jpeg': return AV_CODEC_ID_MJPEG;
        case 'apcn':
        case 'apch':
        case 'apcs':
        case 'apco': return AV_CODEC_ID_PRORES;
        default:     return AV_CODEC_ID_NONE;
    }
}

static int vt_dict_get_int(CFDictionaryRef d, CFStringRef key, int64_t *out) {
    if (!d || !key) return 0;
    CFTypeRef v = CFDictionaryGetValue(d, key);
    if (!v || CFGetTypeID(v) != CFNumberGetTypeID()) return 0;
    long long lv = 0;
    if (!CFNumberGetValue((CFNumberRef)v, kCFNumberLongLongType, &lv)) return 0;
    *out = (int64_t)lv;
    return 1;
}

static int vt_dict_get_double(CFDictionaryRef d, CFStringRef key, double *out) {
    if (!d || !key) return 0;
    CFTypeRef v = CFDictionaryGetValue(d, key);
    if (!v || CFGetTypeID(v) != CFNumberGetTypeID()) return 0;
    return CFNumberGetValue((CFNumberRef)v, kCFNumberDoubleType, out) ? 1 : 0;
}

static int vt_pixfmt_is_supported(OSType pf) {
    switch (pf) {
        case '420v':
        case '420f':
        case 'y420':
        case 'BGRA':
        case 'RGBA':
        case 'ABGR':
        case 0x00000020:
            return 1;
        default:
            return 0;
    }
}

static int vt_dict_pick_pixfmt(CFDictionaryRef d, CFStringRef key, OSType *out) {
    if (!d || !key || !out) return 0;
    CFTypeRef v = CFDictionaryGetValue(d, key);
    if (!v) return 0;
    CFTypeID tid = CFGetTypeID(v);
    if (tid == CFNumberGetTypeID()) {
        long long lv = 0;
        if (CFNumberGetValue((CFNumberRef)v, kCFNumberLongLongType, &lv) && lv != 0) {
            *out = (OSType)lv;
            return 1;
        }
        return 0;
    }
    if (tid == CFArrayGetTypeID()) {
        CFArrayRef arr = (CFArrayRef)v;
        CFIndex n = CFArrayGetCount(arr);
        OSType firstValid = 0;
        for (CFIndex i = 0; i < n; i++) {
            CFTypeRef elem = CFArrayGetValueAtIndex(arr, i);
            if (!elem || CFGetTypeID(elem) != CFNumberGetTypeID()) continue;
            long long lv = 0;
            if (!CFNumberGetValue((CFNumberRef)elem, kCFNumberLongLongType, &lv) || lv == 0) continue;
            OSType cand = (OSType)lv;
            if (vt_pixfmt_is_supported(cand)) {
                *out = cand;
                return 1;
            }
            if (!firstValid) firstValid = cand;
        }
        if (firstValid) {
            *out = firstValid;
            return 1;
        }
    }
    return 0;
}

static CVPixelBufferPoolRef vt_create_iosurface_pool(int32_t width, int32_t height, OSType pixfmt, CFDictionaryRef extraAttrs) {
    CFMutableDictionaryRef pbAttrs = CFDictionaryCreateMutable(
        kCFAllocatorDefault, 0, &kCFTypeDictionaryKeyCallBacks, &kCFTypeDictionaryValueCallBacks);
    if (!pbAttrs) return NULL;

    if (extraAttrs) {
        CFIndex n = CFDictionaryGetCount(extraAttrs);
        if (n > 0) {
            const void **keys = (const void **)malloc((size_t)n * sizeof(void *));
            const void **vals = (const void **)malloc((size_t)n * sizeof(void *));
            if (keys && vals) {
                CFDictionaryGetKeysAndValues(extraAttrs, keys, vals);
                for (CFIndex i = 0; i < n; i++) {
                    CFDictionarySetValue(pbAttrs, keys[i], vals[i]);
                }
            }
            free(keys);
            free(vals);
        }
    }

    int32_t w = width > 0 ? width : 64;
    int32_t h = height > 0 ? height : 64;
    int32_t pf = (int32_t)(pixfmt ? pixfmt : kCVPixelFormatType_420YpCbCr8BiPlanarVideoRange);

    CFNumberRef nw = CFNumberCreate(kCFAllocatorDefault, kCFNumberSInt32Type, &w);
    CFNumberRef nh = CFNumberCreate(kCFAllocatorDefault, kCFNumberSInt32Type, &h);
    CFNumberRef npf = CFNumberCreate(kCFAllocatorDefault, kCFNumberSInt32Type, &pf);
    if (nw) { CFDictionarySetValue(pbAttrs, kCVPixelBufferWidthKey, nw); CFRelease(nw); }
    if (nh) { CFDictionarySetValue(pbAttrs, kCVPixelBufferHeightKey, nh); CFRelease(nh); }
    if (npf) { CFDictionarySetValue(pbAttrs, kCVPixelBufferPixelFormatTypeKey, npf); CFRelease(npf); }

    /* Always request IOSurface backing so decoded/source frames are zero-copy ready */
    if (!CFDictionaryGetValue(pbAttrs, kCVPixelBufferIOSurfacePropertiesKey)) {
        CFDictionaryRef empty = CFDictionaryCreate(
            kCFAllocatorDefault, NULL, NULL, 0,
            &kCFTypeDictionaryKeyCallBacks, &kCFTypeDictionaryValueCallBacks);
        if (empty) {
            CFDictionarySetValue(pbAttrs, kCVPixelBufferIOSurfacePropertiesKey, empty);
            CFRelease(empty);
        }
    }

    int32_t minBufs = 6;
    CFNumberRef nMin = CFNumberCreate(kCFAllocatorDefault, kCFNumberSInt32Type, &minBufs);
    CFMutableDictionaryRef poolAttrs = CFDictionaryCreateMutable(
        kCFAllocatorDefault, 1, &kCFTypeDictionaryKeyCallBacks, &kCFTypeDictionaryValueCallBacks);
    if (poolAttrs && nMin) {
        CFDictionarySetValue(poolAttrs, kCVPixelBufferPoolMinimumBufferCountKey, nMin);
    }

    CVPixelBufferPoolRef pool = NULL;
    CVPixelBufferPoolCreate(kCFAllocatorDefault, poolAttrs, pbAttrs, &pool);

    if (nMin) CFRelease(nMin);
    if (poolAttrs) CFRelease(poolAttrs);
    CFRelease(pbAttrs);
    return pool;
}

/* ========================================================================
 * Helper: Direct Copy / Interleave into Locked IOSurface CVPixelBuffer
 * Zero intermediate frame buffer & zero CPU YUV->RGB when target is '420v'/'420f'.
 * ======================================================================== */

static void vt_copy_yuv420p_to_nv12_locked(
    const uint8_t *srcY, int srcYStride,
    const uint8_t *srcU, int srcUStride,
    const uint8_t *srcV, int srcVStride,
    int width, int height,
    CVPixelBufferRef dstPB)
{
    uint8_t *dstY = (uint8_t *)CVPixelBufferGetBaseAddressOfPlane(dstPB, 0);
    size_t dstYStride = CVPixelBufferGetBytesPerRowOfPlane(dstPB, 0);
    uint8_t *dstUV = (uint8_t *)CVPixelBufferGetBaseAddressOfPlane(dstPB, 1);
    size_t dstUVStride = CVPixelBufferGetBytesPerRowOfPlane(dstPB, 1);
    size_t dstW = CVPixelBufferGetWidth(dstPB);
    size_t dstH = CVPixelBufferGetHeight(dstPB);
    int copyW = width < (int)dstW ? width : (int)dstW;
    int copyH = height < (int)dstH ? height : (int)dstH;

    if (dstY && srcY) {
        for (int y = 0; y < copyH; y++) {
            memcpy(dstY + (size_t)y * dstYStride, srcY + (size_t)y * (size_t)srcYStride, (size_t)copyW);
        }
    }
    if (dstUV && srcU && srcV) {
        int cw = (copyW + 1) / 2;
        int ch = (copyH + 1) / 2;
        for (int y = 0; y < ch; y++) {
            const uint8_t *uRow = srcU + (size_t)y * (size_t)srcUStride;
            const uint8_t *vRow = srcV + (size_t)y * (size_t)srcVStride;
            uint8_t *uvRow = dstUV + (size_t)y * dstUVStride;
            for (int x = 0; x < cw; x++) {
                uvRow[2 * x] = uRow[x];
                uvRow[2 * x + 1] = vRow[x];
            }
        }
    }
}

static void vt_copy_nv12_to_nv12_locked(
    const uint8_t *srcY, int srcYStride,
    const uint8_t *srcUV, int srcUVStride,
    int width, int height,
    CVPixelBufferRef dstPB)
{
    uint8_t *dstY = (uint8_t *)CVPixelBufferGetBaseAddressOfPlane(dstPB, 0);
    size_t dstYStride = CVPixelBufferGetBytesPerRowOfPlane(dstPB, 0);
    uint8_t *dstUV = (uint8_t *)CVPixelBufferGetBaseAddressOfPlane(dstPB, 1);
    size_t dstUVStride = CVPixelBufferGetBytesPerRowOfPlane(dstPB, 1);
    size_t dstW = CVPixelBufferGetWidth(dstPB);
    size_t dstH = CVPixelBufferGetHeight(dstPB);
    int copyW = width < (int)dstW ? width : (int)dstW;
    int copyH = height < (int)dstH ? height : (int)dstH;

    if (dstY && srcY) {
        for (int y = 0; y < copyH; y++) {
            memcpy(dstY + (size_t)y * dstYStride, srcY + (size_t)y * (size_t)srcYStride, (size_t)copyW);
        }
    }
    if (dstUV && srcUV) {
        int cwBytes = ((copyW + 1) / 2) * 2;
        int ch = (copyH + 1) / 2;
        for (int y = 0; y < ch; y++) {
            memcpy(dstUV + (size_t)y * dstUVStride, srcUV + (size_t)y * (size_t)srcUVStride, (size_t)cwBytes);
        }
    }
}

static void vt_copy_yuv420p_to_y420_locked(
    const uint8_t *srcY, int srcYStride,
    const uint8_t *srcU, int srcUStride,
    const uint8_t *srcV, int srcVStride,
    int width, int height,
    CVPixelBufferRef dstPB)
{
    uint8_t *dstY = (uint8_t *)CVPixelBufferGetBaseAddressOfPlane(dstPB, 0);
    uint8_t *dstU = (uint8_t *)CVPixelBufferGetBaseAddressOfPlane(dstPB, 1);
    uint8_t *dstV = (uint8_t *)CVPixelBufferGetBaseAddressOfPlane(dstPB, 2);
    size_t dstYS = CVPixelBufferGetBytesPerRowOfPlane(dstPB, 0);
    size_t dstUS = CVPixelBufferGetBytesPerRowOfPlane(dstPB, 1);
    size_t dstVS = CVPixelBufferGetBytesPerRowOfPlane(dstPB, 2);
    int cw = (width + 1) / 2;
    int ch = (height + 1) / 2;

    if (dstY && srcY) {
        for (int y = 0; y < height; y++)
            memcpy(dstY + (size_t)y * dstYS, srcY + (size_t)y * (size_t)srcYStride, (size_t)width);
    }
    if (dstU && srcU) {
        for (int y = 0; y < ch; y++)
            memcpy(dstU + (size_t)y * dstUS, srcU + (size_t)y * (size_t)srcUStride, (size_t)cw);
    }
    if (dstV && srcV) {
        for (int y = 0; y < ch; y++)
            memcpy(dstV + (size_t)y * dstVS, srcV + (size_t)y * (size_t)srcVStride, (size_t)cw);
    }
}

static enum AVPixelFormat vt_av_pixfmt_for_cv(OSType cvpf) {
    switch (cvpf) {
        case '420v':
        case '420f': return AV_PIX_FMT_NV12;
        case 'y420': return AV_PIX_FMT_YUV420P;
        case 'BGRA': return AV_PIX_FMT_BGRA;
        case 'RGBA': return AV_PIX_FMT_RGBA;
        case 'ABGR': return AV_PIX_FMT_ABGR;
        case 0x00000020: return AV_PIX_FMT_ARGB;
        default:     return AV_PIX_FMT_NV12;
    }
}

/* ========================================================================
 * VTDecompressionSession
 * ======================================================================== */

#define VT_META_RING_SIZE 64

typedef struct vt_frame_meta {
    int used;
    int64_t tag;
    CMTime pts;
    CMTime dur;
    void *refCon;
    VTDecompressionOutputHandler handler;
    int suppressOutput;
} vt_frame_meta_t;

struct OpaqueVTDecompressionSession {
    CFRuntimeBase _base;
    pthread_mutex_t lock;
    int invalidated;
    FourCharCode codecType;
    int32_t width;
    int32_t height;
    OSType dstPixelFormat;
    CMVideoFormatDescriptionRef fmtDesc;
    CFDictionaryRef dstAttrs;
    CFMutableDictionaryRef properties;
    VTDecompressionOutputCallbackRecord callback;
    CVPixelBufferPoolRef pool;
    int useDav1d;
    int useVulkanHW;

    /* libavcodec state */
    AVCodecContext *avctx;
    AVFrame *avframe;
    AVPacket *avpkt;
    struct SwsContext *sws;
    int swsSrcW, swsSrcH, swsSrcFmt;
    int swsSrcCS, swsSrcRange;

    /* libdav1d state (AV1) */
    Dav1dContext *dav1d;

    /* Per-frame PTS / timescale / handler ring for MT & delayed frames */
    vt_frame_meta_t metaRing[VT_META_RING_SIZE];
    int64_t nextMetaTag;
    CMTimeScale lastPtsScale;
    CMTimeScale lastDurScale;
};

static pthread_once_t g_vt_types_once = PTHREAD_ONCE_INIT;
static CFTypeID g_vt_decomp_type_id = _kCFRuntimeNotATypeID;
static CFTypeID g_vt_comp_type_id = _kCFRuntimeNotATypeID;
static CFTypeID g_vt_xfer_type_id = _kCFRuntimeNotATypeID;

static void vt_meta_ring_clear_locked(struct OpaqueVTDecompressionSession *s) {
    for (int i = 0; i < VT_META_RING_SIZE; i++) {
        if (s->metaRing[i].used && s->metaRing[i].handler) {
            Block_release(s->metaRing[i].handler);
        }
        memset(&s->metaRing[i], 0, sizeof(s->metaRing[i]));
    }
}

static int64_t vt_meta_ring_push_locked(struct OpaqueVTDecompressionSession *s,
                                        CMTime pts,
                                        CMTime dur,
                                        void *refCon,
                                        VTDecompressionOutputHandler handler,
                                        int suppressOutput) {
    int64_t tag = ++s->nextMetaTag;
    if (tag <= 0) {
        s->nextMetaTag = 1;
        tag = 1;
    }
    int slot = (int)((uint64_t)tag % VT_META_RING_SIZE);
    if (s->metaRing[slot].used && s->metaRing[slot].handler) {
        Block_release(s->metaRing[slot].handler);
    }
    s->metaRing[slot].used = 1;
    s->metaRing[slot].tag = tag;
    s->metaRing[slot].pts = pts;
    s->metaRing[slot].dur = dur;
    s->metaRing[slot].refCon = refCon;
    s->metaRing[slot].handler = handler ? Block_copy(handler) : NULL;
    s->metaRing[slot].suppressOutput = suppressOutput;
    if (CMTIME_IS_NUMERIC(pts) && pts.timescale > 0) {
        s->lastPtsScale = pts.timescale;
    }
    if (CMTIME_IS_NUMERIC(dur) && dur.timescale > 0) {
        s->lastDurScale = dur.timescale;
    }
    return tag;
}

static int vt_meta_ring_pop_locked(struct OpaqueVTDecompressionSession *s,
                                   int64_t tag,
                                   vt_frame_meta_t *out) {
    if (tag <= 0 || !out) return 0;
    int slot = (int)((uint64_t)tag % VT_META_RING_SIZE);
    if (s->metaRing[slot].used && s->metaRing[slot].tag == tag) {
        *out = s->metaRing[slot];
        memset(&s->metaRing[slot], 0, sizeof(s->metaRing[slot]));
        return 1;
    }
    return 0;
}

static void vt_decomp_teardown_locked(struct OpaqueVTDecompressionSession *s) {
    vt_meta_ring_clear_locked(s);
    if (s->sws) { sws_freeContext(s->sws); s->sws = NULL; }
    if (s->avframe) { av_frame_free(&s->avframe); }
    if (s->avpkt) { av_packet_free(&s->avpkt); }
    if (s->avctx) { avcodec_free_context(&s->avctx); }
    if (s->dav1d) { dav1d_close(&s->dav1d); }
    if (s->pool) { CVPixelBufferPoolRelease(s->pool); s->pool = NULL; }
}

static void vt_decomp_finalize(CFTypeRef cf) {
    struct OpaqueVTDecompressionSession *s = (struct OpaqueVTDecompressionSession *)(uintptr_t)cf;
    pthread_mutex_lock(&s->lock);
    s->invalidated = 1;
    vt_decomp_teardown_locked(s);
    pthread_mutex_unlock(&s->lock);
    if (s->fmtDesc) CFRelease(s->fmtDesc);
    if (s->dstAttrs) CFRelease(s->dstAttrs);
    if (s->properties) CFRelease(s->properties);
    pthread_mutex_destroy(&s->lock);
}

/* Forward declarations for compression & pixel transfer session finalize */
static void vt_comp_finalize(CFTypeRef cf);
static void vt_xfer_finalize(CFTypeRef cf);

static const CFRuntimeClass g_vt_decomp_class = {
    0, "VTDecompressionSession", NULL, NULL, vt_decomp_finalize, NULL, NULL, NULL, NULL
};

static const CFRuntimeClass g_vt_comp_class = {
    0, "VTCompressionSession", NULL, NULL, vt_comp_finalize, NULL, NULL, NULL, NULL
};

static const CFRuntimeClass g_vt_xfer_class = {
    0, "VTPixelTransferSession", NULL, NULL, vt_xfer_finalize, NULL, NULL, NULL, NULL
};

static void vt_init_types(void) {
    g_vt_decomp_type_id = _CFRuntimeRegisterClass(&g_vt_decomp_class);
    g_vt_comp_type_id = _CFRuntimeRegisterClass(&g_vt_comp_class);
    g_vt_xfer_type_id = _CFRuntimeRegisterClass(&g_vt_xfer_class);
}

CFTypeID VTDecompressionSessionGetTypeID(void) {
    pthread_once(&g_vt_types_once, vt_init_types);
    return g_vt_decomp_type_id;
}

CFTypeID VTCompressionSessionGetTypeID(void) {
    pthread_once(&g_vt_types_once, vt_init_types);
    return g_vt_comp_type_id;
}

CFTypeID VTPixelTransferSessionGetTypeID(void) {
    pthread_once(&g_vt_types_once, vt_init_types);
    return g_vt_xfer_type_id;
}

static CFDataRef vt_extract_extradata(CMVideoFormatDescriptionRef fmtDesc, FourCharCode codecType) {
    if (!fmtDesc) return NULL;
    CFTypeRef atomsVal = CMFormatDescriptionGetExtension(fmtDesc, CFSTR("SampleDescriptionExtensionAtoms"));
    if (!atomsVal || CFGetTypeID(atomsVal) != CFDictionaryGetTypeID()) return NULL;
    CFDictionaryRef atoms = (CFDictionaryRef)atomsVal;

    const CFStringRef keys[5] = {
        (codecType == 'avc1') ? CFSTR("avcC") :
        (codecType == 'hvc1' || codecType == 'hev1') ? CFSTR("hvcC") :
        (codecType == 'vp09' || codecType == 'vp08') ? CFSTR("vpcC") :
        (codecType == 'av01') ? CFSTR("av1C") : CFSTR("avcC"),
        CFSTR("avcC"), CFSTR("hvcC"), CFSTR("vpcC"), CFSTR("av1C")
    };
    for (int i = 0; i < 5; i++) {
        CFTypeRef v = CFDictionaryGetValue(atoms, keys[i]);
        if (v && CFGetTypeID(v) == CFDataGetTypeID()) {
            return (CFDataRef)v;
        }
    }
    return NULL;
}

OSStatus VTDecompressionSessionCreate(
    CFAllocatorRef allocator,
    CMVideoFormatDescriptionRef videoFormatDescription,
    CFDictionaryRef videoDecoderSpecification,
    CFDictionaryRef destinationImageBufferAttributes,
    const VTDecompressionOutputCallbackRecord *outputCallback,
    VTDecompressionSessionRef *decompressionSessionOut)
{
    (void)videoDecoderSpecification;
    if (!decompressionSessionOut) return kVTParameterErr;
    *decompressionSessionOut = NULL;
    if (!videoFormatDescription) return kVTParameterErr;

    FourCharCode codecType = CMFormatDescriptionGetMediaSubType(videoFormatDescription);
    CMVideoDimensions dims = CMVideoFormatDescriptionGetDimensions(videoFormatDescription);
    enum AVCodecID avCodecID = vt_codec_id_for_fourcc(codecType);
    if (avCodecID == AV_CODEC_ID_NONE) {
        return kVTCouldNotFindVideoDecoderErr;
    }

    OSType reqPF = kCVPixelFormatType_420YpCbCr8BiPlanarVideoRange;
    int64_t reqW = dims.width > 0 ? dims.width : 64;
    int64_t reqH = dims.height > 0 ? dims.height : 64;
    if (destinationImageBufferAttributes) {
        vt_dict_pick_pixfmt(destinationImageBufferAttributes, kCVPixelBufferPixelFormatTypeKey, &reqPF);
        int64_t aw = 0, ah = 0;
        if (vt_dict_get_int(destinationImageBufferAttributes, kCVPixelBufferWidthKey, &aw) && aw > 0) reqW = aw;
        if (vt_dict_get_int(destinationImageBufferAttributes, kCVPixelBufferHeightKey, &ah) && ah > 0) reqH = ah;
    }

    pthread_once(&g_vt_types_once, vt_init_types);
    CFAllocatorRef alloc = allocator ? allocator : kCFAllocatorDefault;
    struct OpaqueVTDecompressionSession *s = (struct OpaqueVTDecompressionSession *)(uintptr_t)
        _CFRuntimeCreateInstance(alloc, g_vt_decomp_type_id,
            sizeof(struct OpaqueVTDecompressionSession) - sizeof(CFRuntimeBase), NULL);
    if (!s) return kVTAllocationFailedErr;

    pthread_mutex_init(&s->lock, NULL);
    s->codecType = codecType;
    s->width = (int32_t)reqW;
    s->height = (int32_t)reqH;
    s->dstPixelFormat = (OSType)reqPF;
    s->fmtDesc = (CMVideoFormatDescriptionRef)CFRetain(videoFormatDescription);
    s->dstAttrs = destinationImageBufferAttributes ? CFDictionaryCreateCopy(alloc, destinationImageBufferAttributes) : NULL;
    s->properties = CFDictionaryCreateMutable(alloc, 0, &kCFTypeDictionaryKeyCallBacks, &kCFTypeDictionaryValueCallBacks);
    if (outputCallback) s->callback = *outputCallback;
    s->useVulkanHW = vt_vulkan_video_decode_supported();

    s->pool = vt_create_iosurface_pool(s->width, s->height, s->dstPixelFormat, s->dstAttrs);
    if (!s->pool) {
        CFRelease(s);
        return kVTAllocationFailedErr;
    }

    long ncpu = sysconf(_SC_NPROCESSORS_ONLN);
    int dav1dThreads = (ncpu > 1) ? (int)(ncpu > 4 ? 4 : ncpu) : 1;
    /* Cap FF_THREAD_FRAME at 2 threads so multi-threaded decode keeps pipeline
     * delay <= 1 frame (<= 33 ms at 30 fps) for live A/V sync and display layers. */
    int ffThreads = (ncpu > 1) ? 2 : 1;

    if (codecType == 'av01') {
        s->useDav1d = 1;
        Dav1dSettings ds;
        dav1d_default_settings(&ds);
        ds.n_threads = dav1dThreads;
        ds.max_frame_delay = 1; /* low-latency output */
        if (dav1d_open(&s->dav1d, &ds) < 0 || !s->dav1d) {
            CFRelease(s);
            return kVTCouldNotCreateInstanceErr;
        }
    } else {
        const AVCodec *codec = avcodec_find_decoder(avCodecID);
        if (!codec) {
            CFRelease(s);
            return kVTCouldNotFindVideoDecoderErr;
        }
        s->avctx = avcodec_alloc_context3(codec);
        if (!s->avctx) {
            CFRelease(s);
            return kVTAllocationFailedErr;
        }
        s->avctx->width = s->width;
        s->avctx->height = s->height;
        s->avctx->thread_count = ffThreads;
        s->avctx->thread_type = FF_THREAD_FRAME | FF_THREAD_SLICE;
        s->avctx->flags |= AV_CODEC_FLAG_COPY_OPAQUE;

        CFDataRef extra = vt_extract_extradata(videoFormatDescription, codecType);
        if (extra && CFDataGetLength(extra) > 0) {
            CFIndex elen = CFDataGetLength(extra);
            s->avctx->extradata = (uint8_t *)av_mallocz((size_t)elen + AV_INPUT_BUFFER_PADDING_SIZE);
            if (s->avctx->extradata) {
                memcpy(s->avctx->extradata, CFDataGetBytePtr(extra), (size_t)elen);
                s->avctx->extradata_size = (int)elen;
            }
        }

        if (avcodec_open2(s->avctx, codec, NULL) < 0) {
            CFRelease(s);
            return kVTCouldNotCreateInstanceErr;
        }
        s->avframe = av_frame_alloc();
        s->avpkt = av_packet_alloc();
        if (!s->avframe || !s->avpkt) {
            CFRelease(s);
            return kVTAllocationFailedErr;
        }
    }

    *decompressionSessionOut = s;
    return noErr;
}

void VTDecompressionSessionInvalidate(VTDecompressionSessionRef session) {
    if (!session) return;
    pthread_mutex_lock(&session->lock);
    session->invalidated = 1;
    vt_decomp_teardown_locked(session);
    pthread_mutex_unlock(&session->lock);
}

static CVPixelBufferRef vt_ensure_pool_and_alloc_pb(struct OpaqueVTDecompressionSession *s, int w, int h) {
    if (w > 0 && h > 0 && (w != s->width || h != s->height)) {
        s->width = w;
        s->height = h;
        if (s->pool) CVPixelBufferPoolRelease(s->pool);
        s->pool = vt_create_iosurface_pool(w, h, s->dstPixelFormat, s->dstAttrs);
    }
    CVPixelBufferRef pb = NULL;
    if (s->pool) {
        CVPixelBufferPoolCreatePixelBuffer(kCFAllocatorDefault, s->pool, &pb);
    }
    return pb;
}

static void vt_attach_color_info(
    CVPixelBufferRef pb,
    enum AVColorSpace cs,
    enum AVColorPrimaries prim,
    enum AVColorTransferCharacteristic trc,
    CMVideoFormatDescriptionRef fmtDesc,
    int width,
    int height,
    OSType dstPF)
{
    if (!pb) return;
    int isYUV = (dstPF == '420v' || dstPF == '420f' || dstPF == 'y420');
    int isHD = (width >= 1280 || height >= 720);

    CFStringRef ycbcrVal = NULL;
    switch (cs) {
        case AVCOL_SPC_BT709:       ycbcrVal = kCVImageBufferYCbCrMatrix_ITU_R_709_2; break;
        case AVCOL_SPC_BT470BG:
        case AVCOL_SPC_SMPTE170M:   ycbcrVal = kCVImageBufferYCbCrMatrix_ITU_R_601_4; break;
        case AVCOL_SPC_SMPTE240M:   ycbcrVal = kCVImageBufferYCbCrMatrix_SMPTE_240M_1995; break;
        case AVCOL_SPC_BT2020_NCL:
        case AVCOL_SPC_BT2020_CL:   ycbcrVal = kCVImageBufferYCbCrMatrix_ITU_R_2020; break;
        default:                    break;
    }
    if (!ycbcrVal && fmtDesc) {
        CFTypeRef ext = CMFormatDescriptionGetExtension(fmtDesc, kCVImageBufferYCbCrMatrixKey);
        if (ext && CFGetTypeID(ext) == CFStringGetTypeID()) ycbcrVal = (CFStringRef)ext;
    }
    if (!ycbcrVal && isYUV) {
        ycbcrVal = isHD ? kCVImageBufferYCbCrMatrix_ITU_R_709_2 : kCVImageBufferYCbCrMatrix_ITU_R_601_4;
    }
    if (ycbcrVal) {
        CVBufferSetAttachment(pb, kCVImageBufferYCbCrMatrixKey, ycbcrVal, kCVAttachmentMode_ShouldPropagate);
    }

    CFStringRef primVal = NULL;
    switch (prim) {
        case AVCOL_PRI_BT709:       primVal = kCVImageBufferColorPrimaries_ITU_R_709_2; break;
        case AVCOL_PRI_BT470BG:     primVal = kCVImageBufferColorPrimaries_EBU_3213; break;
        case AVCOL_PRI_SMPTE170M:
        case AVCOL_PRI_SMPTE240M:   primVal = kCVImageBufferColorPrimaries_SMPTE_C; break;
        case AVCOL_PRI_BT2020:      primVal = kCVImageBufferColorPrimaries_ITU_R_2020; break;
        case AVCOL_PRI_SMPTE431:    primVal = kCVImageBufferColorPrimaries_DCI_P3; break;
        case AVCOL_PRI_SMPTE432:    primVal = kCVImageBufferColorPrimaries_P3_D65; break;
        default:                    break;
    }
    if (!primVal && fmtDesc) {
        CFTypeRef ext = CMFormatDescriptionGetExtension(fmtDesc, kCVImageBufferColorPrimariesKey);
        if (ext && CFGetTypeID(ext) == CFStringGetTypeID()) primVal = (CFStringRef)ext;
    }
    if (!primVal) {
        primVal = (isHD || !isYUV) ? kCVImageBufferColorPrimaries_ITU_R_709_2 : kCVImageBufferColorPrimaries_SMPTE_C;
    }
    CVBufferSetAttachment(pb, kCVImageBufferColorPrimariesKey, primVal, kCVAttachmentMode_ShouldPropagate);

    CFStringRef trcVal = NULL;
    switch (trc) {
        case AVCOL_TRC_BT709:
        case AVCOL_TRC_SMPTE170M:   trcVal = kCVImageBufferTransferFunction_ITU_R_709_2; break;
        case AVCOL_TRC_SMPTE240M:   trcVal = kCVImageBufferTransferFunction_SMPTE_240M_1995; break;
        case AVCOL_TRC_LINEAR:      trcVal = kCVImageBufferTransferFunction_Linear; break;
        case AVCOL_TRC_IEC61966_2_1: trcVal = kCVImageBufferTransferFunction_sRGB; break;
        case AVCOL_TRC_BT2020_10:
        case AVCOL_TRC_BT2020_12:   trcVal = kCVImageBufferTransferFunction_ITU_R_2020; break;
        case AVCOL_TRC_SMPTE2084:   trcVal = kCVImageBufferTransferFunction_SMPTE_ST_2084_PQ; break;
        case AVCOL_TRC_ARIB_STD_B67: trcVal = kCVImageBufferTransferFunction_ITU_R_2100_HLG; break;
        case AVCOL_TRC_SMPTE428:    trcVal = kCVImageBufferTransferFunction_SMPTE_ST_428_1; break;
        default:                    break;
    }
    if (!trcVal && fmtDesc) {
        CFTypeRef ext = CMFormatDescriptionGetExtension(fmtDesc, kCVImageBufferTransferFunctionKey);
        if (ext && CFGetTypeID(ext) == CFStringGetTypeID()) trcVal = (CFStringRef)ext;
    }
    if (!trcVal) {
        trcVal = isYUV ? kCVImageBufferTransferFunction_ITU_R_709_2 : kCVImageBufferTransferFunction_sRGB;
    }
    CVBufferSetAttachment(pb, kCVImageBufferTransferFunctionKey, trcVal, kCVAttachmentMode_ShouldPropagate);
}

static int vt_sws_cs_for_avcolor(enum AVColorSpace cs, int width, int height) {
    switch (cs) {
        case AVCOL_SPC_BT709:      return SWS_CS_ITU709;
        case AVCOL_SPC_BT2020_NCL:
        case AVCOL_SPC_BT2020_CL:  return SWS_CS_BT2020;
        case AVCOL_SPC_SMPTE240M:  return SWS_CS_SMPTE240M;
        case AVCOL_SPC_BT470BG:
        case AVCOL_SPC_SMPTE170M:  return SWS_CS_ITU601;
        default:
            return (width >= 1280 || height >= 720) ? SWS_CS_ITU709 : SWS_CS_ITU601;
    }
}

static void vt_sws_ensure_and_scale(struct OpaqueVTDecompressionSession *s,
                                    int width, int height,
                                    enum AVPixelFormat srcFmt,
                                    enum AVColorSpace cs,
                                    int srcFullRange,
                                    const uint8_t *const srcData[4],
                                    const int srcLinesize[4],
                                    CVPixelBufferRef pb) {
    enum AVPixelFormat dstFmt = vt_av_pixfmt_for_cv(s->dstPixelFormat);
    int swsCS = vt_sws_cs_for_avcolor(cs, width, height);
    int dstFullRange = (s->dstPixelFormat == '420f' ||
                        s->dstPixelFormat == 'BGRA' || s->dstPixelFormat == 'RGBA' ||
                        s->dstPixelFormat == 'ABGR' || s->dstPixelFormat == 0x00000020) ? 1 : 0;

    if (!s->sws || s->swsSrcW != width || s->swsSrcH != height ||
        s->swsSrcFmt != (int)srcFmt || s->swsSrcCS != swsCS || s->swsSrcRange != srcFullRange) {
        if (s->sws) sws_freeContext(s->sws);
        s->sws = sws_getContext(width, height, srcFmt,
                                width, height, dstFmt,
                                SWS_BILINEAR, NULL, NULL, NULL);
        s->swsSrcW = width;
        s->swsSrcH = height;
        s->swsSrcFmt = (int)srcFmt;
        s->swsSrcCS = swsCS;
        s->swsSrcRange = srcFullRange;
        if (s->sws) {
            const int *invTable = sws_getCoefficients(swsCS);
            const int *table = sws_getCoefficients(swsCS);
            sws_setColorspaceDetails(s->sws, invTable, srcFullRange ? 1 : 0,
                                     table, dstFullRange,
                                     0, 1 << 16, 1 << 16);
        }
    }
    if (!s->sws) return;

    uint8_t *dstData[4] = { NULL, NULL, NULL, NULL };
    int dstLinesize[4] = { 0, 0, 0, 0 };
    if (CVPixelBufferIsPlanar(pb)) {
        size_t pc = CVPixelBufferGetPlaneCount(pb);
        for (size_t i = 0; i < pc && i < 4; i++) {
            dstData[i] = (uint8_t *)CVPixelBufferGetBaseAddressOfPlane(pb, i);
            dstLinesize[i] = (int)CVPixelBufferGetBytesPerRowOfPlane(pb, i);
        }
    } else {
        dstData[0] = (uint8_t *)CVPixelBufferGetBaseAddress(pb);
        dstLinesize[0] = (int)CVPixelBufferGetBytesPerRow(pb);
    }
    sws_scale(s->sws, srcData, srcLinesize, 0, height, dstData, dstLinesize);
}

static enum AVPixelFormat vt_av_pixfmt_for_dav1d(int bpc, enum Dav1dPixelLayout layout) {
    if (bpc == 8) {
        switch (layout) {
            case DAV1D_PIXEL_LAYOUT_I420: return AV_PIX_FMT_YUV420P;
            case DAV1D_PIXEL_LAYOUT_I422: return AV_PIX_FMT_YUV422P;
            case DAV1D_PIXEL_LAYOUT_I444: return AV_PIX_FMT_YUV444P;
            case DAV1D_PIXEL_LAYOUT_I400: return AV_PIX_FMT_GRAY8;
            default:                      return AV_PIX_FMT_NONE;
        }
    } else if (bpc == 10) {
        switch (layout) {
            case DAV1D_PIXEL_LAYOUT_I420: return AV_PIX_FMT_YUV420P10LE;
            case DAV1D_PIXEL_LAYOUT_I422: return AV_PIX_FMT_YUV422P10LE;
            case DAV1D_PIXEL_LAYOUT_I444: return AV_PIX_FMT_YUV444P10LE;
            case DAV1D_PIXEL_LAYOUT_I400: return AV_PIX_FMT_GRAY10LE;
            default:                      return AV_PIX_FMT_NONE;
        }
    } else if (bpc == 12) {
        switch (layout) {
            case DAV1D_PIXEL_LAYOUT_I420: return AV_PIX_FMT_YUV420P12LE;
            case DAV1D_PIXEL_LAYOUT_I422: return AV_PIX_FMT_YUV422P12LE;
            case DAV1D_PIXEL_LAYOUT_I444: return AV_PIX_FMT_YUV444P12LE;
            case DAV1D_PIXEL_LAYOUT_I400: return AV_PIX_FMT_GRAY12LE;
            default:                      return AV_PIX_FMT_NONE;
        }
    }
    return AV_PIX_FMT_NONE;
}

static CVPixelBufferRef vt_avframe_to_pixelbuffer(struct OpaqueVTDecompressionSession *s, const AVFrame *f) {
    if (!f || f->width <= 0 || f->height <= 0) return NULL;
    CVPixelBufferRef pb = vt_ensure_pool_and_alloc_pb(s, f->width, f->height);
    if (!pb) return NULL;

    if (CVPixelBufferLockBaseAddress(pb, 0) != kCVReturnSuccess) {
        CVPixelBufferRelease(pb);
        return NULL;
    }

    int isNV12Target = (s->dstPixelFormat == '420v' || s->dstPixelFormat == '420f');
    int isY420Target = (s->dstPixelFormat == 'y420');

    if (isNV12Target && f->format == AV_PIX_FMT_NV12) {
        vt_copy_nv12_to_nv12_locked(f->data[0], f->linesize[0], f->data[1], f->linesize[1], f->width, f->height, pb);
    } else if (isNV12Target && (f->format == AV_PIX_FMT_YUV420P || f->format == AV_PIX_FMT_YUVJ420P)) {
        vt_copy_yuv420p_to_nv12_locked(
            f->data[0], f->linesize[0],
            f->data[1], f->linesize[1],
            f->data[2], f->linesize[2],
            f->width, f->height, pb);
    } else if (isY420Target && (f->format == AV_PIX_FMT_YUV420P || f->format == AV_PIX_FMT_YUVJ420P)) {
        vt_copy_yuv420p_to_y420_locked(
            f->data[0], f->linesize[0],
            f->data[1], f->linesize[1],
            f->data[2], f->linesize[2],
            f->width, f->height, pb);
    } else {
        int srcFullRange = (f->color_range == AVCOL_RANGE_JPEG ||
                            f->format == AV_PIX_FMT_YUVJ420P ||
                            f->format == AV_PIX_FMT_YUVJ422P ||
                            f->format == AV_PIX_FMT_YUVJ444P) ? 1 : 0;
        vt_sws_ensure_and_scale(s, f->width, f->height, (enum AVPixelFormat)f->format,
                                f->colorspace, srcFullRange,
                                (const uint8_t *const *)f->data, f->linesize, pb);
    }

    CVPixelBufferUnlockBaseAddress(pb, 0);
    vt_attach_color_info(pb, f->colorspace, f->color_primaries, f->color_trc,
                         s->fmtDesc, f->width, f->height, s->dstPixelFormat);
    return pb;
}

static CVPixelBufferRef vt_dav1d_pic_to_pixelbuffer(struct OpaqueVTDecompressionSession *s, const Dav1dPicture *pic) {
    if (!pic || pic->p.w <= 0 || pic->p.h <= 0) return NULL;
    CVPixelBufferRef pb = vt_ensure_pool_and_alloc_pb(s, pic->p.w, pic->p.h);
    if (!pb) return NULL;

    if (CVPixelBufferLockBaseAddress(pb, 0) != kCVReturnSuccess) {
        CVPixelBufferRelease(pb);
        return NULL;
    }

    int isNV12Target = (s->dstPixelFormat == '420v' || s->dstPixelFormat == '420f');
    int isY420Target = (s->dstPixelFormat == 'y420');
    enum AVColorSpace dcs = pic->seq_hdr ? (enum AVColorSpace)pic->seq_hdr->mtrx : AVCOL_SPC_UNSPECIFIED;
    int srcFullRange = (pic->seq_hdr && pic->seq_hdr->color_range) ? 1 : 0;

    if (pic->p.bpc == 8 && pic->p.layout == DAV1D_PIXEL_LAYOUT_I420 && isNV12Target) {
        vt_copy_yuv420p_to_nv12_locked(
            (const uint8_t *)pic->data[0], (int)pic->stride[0],
            (const uint8_t *)pic->data[1], (int)pic->stride[1],
            (const uint8_t *)pic->data[2], (int)pic->stride[1],
            pic->p.w, pic->p.h, pb);
    } else if (pic->p.bpc == 8 && pic->p.layout == DAV1D_PIXEL_LAYOUT_I420 && isY420Target) {
        vt_copy_yuv420p_to_y420_locked(
            (const uint8_t *)pic->data[0], (int)pic->stride[0],
            (const uint8_t *)pic->data[1], (int)pic->stride[1],
            (const uint8_t *)pic->data[2], (int)pic->stride[1],
            pic->p.w, pic->p.h, pb);
    } else {
        enum AVPixelFormat srcFmt = vt_av_pixfmt_for_dav1d(pic->p.bpc, pic->p.layout);
        if (srcFmt != AV_PIX_FMT_NONE) {
            const uint8_t *srcData[4] = {
                (const uint8_t *)pic->data[0],
                (pic->p.layout != DAV1D_PIXEL_LAYOUT_I400) ? (const uint8_t *)pic->data[1] : NULL,
                (pic->p.layout != DAV1D_PIXEL_LAYOUT_I400) ? (const uint8_t *)pic->data[2] : NULL,
                NULL
            };
            int srcStride[4] = {
                (int)pic->stride[0],
                (pic->p.layout != DAV1D_PIXEL_LAYOUT_I400) ? (int)pic->stride[1] : 0,
                (pic->p.layout != DAV1D_PIXEL_LAYOUT_I400) ? (int)pic->stride[1] : 0,
                0
            };
            vt_sws_ensure_and_scale(s, pic->p.w, pic->p.h, srcFmt, dcs, srcFullRange,
                                    srcData, srcStride, pb);
        }
    }

    CVPixelBufferUnlockBaseAddress(pb, 0);
    enum AVColorPrimaries dpri = pic->seq_hdr ? (enum AVColorPrimaries)pic->seq_hdr->pri : AVCOL_PRI_UNSPECIFIED;
    enum AVColorTransferCharacteristic dtrc = pic->seq_hdr ? (enum AVColorTransferCharacteristic)pic->seq_hdr->trc : AVCOL_TRC_UNSPECIFIED;
    vt_attach_color_info(pb, dcs, dpri, dtrc, s->fmtDesc, pic->p.w, pic->p.h, s->dstPixelFormat);
    return pb;
}

static void vt_deliver_decoded_frame_locked(struct OpaqueVTDecompressionSession *session,
                                            CVPixelBufferRef pb,
                                            const vt_frame_meta_t *meta,
                                            CMTime fallbackPts,
                                            CMTime fallbackDur,
                                            void *fallbackRefCon,
                                            VTDecompressionOutputHandler fallbackHandler) {
    if (!pb) return;
    int suppress = meta ? meta->suppressOutput : 0;
    CMTime outPts = (meta && CMTIME_IS_NUMERIC(meta->pts)) ? meta->pts : fallbackPts;
    CMTime outDur = (meta && CMTIME_IS_NUMERIC(meta->dur)) ? meta->dur : fallbackDur;
    void *refCon = meta ? meta->refCon : fallbackRefCon;
    VTDecompressionOutputHandler h = (meta && meta->handler) ? meta->handler : fallbackHandler;
    VTDecompressionOutputCallback cbFn = session->callback.decompressionOutputCallback;
    void *cbRefCon = session->callback.decompressionOutputRefCon;

    if (!suppress) {
        pthread_mutex_unlock(&session->lock);
        if (h) h(noErr, 0, pb, outPts, outDur);
        else if (cbFn) cbFn(cbRefCon, refCon, noErr, 0, pb, outPts, outDur);
        pthread_mutex_lock(&session->lock);
    }
    CVPixelBufferRelease(pb);
}

static OSStatus vt_decode_common(
    VTDecompressionSessionRef session,
    CMSampleBufferRef sampleBuffer,
    VTDecodeFrameFlags decodeFlags,
    void *sourceFrameRefCon,
    VTDecodeInfoFlags *infoFlagsOut,
    VTDecompressionOutputHandler handler)
{
    if (!session || !sampleBuffer) return kVTParameterErr;
    if (infoFlagsOut) *infoFlagsOut = 0;

    CMBlockBufferRef bb = CMSampleBufferGetDataBuffer(sampleBuffer);
    if (!bb) return kVTParameterErr;

    size_t dataLen = CMBlockBufferGetDataLength(bb);
    if (dataLen == 0) return kVTVideoDecoderBadDataErr;

    uint8_t *dataCopy = (uint8_t *)malloc(dataLen + AV_INPUT_BUFFER_PADDING_SIZE);
    if (!dataCopy) return kVTAllocationFailedErr;
    memset(dataCopy + dataLen, 0, AV_INPUT_BUFFER_PADDING_SIZE);
    if (CMBlockBufferCopyDataBytes(bb, 0, dataLen, dataCopy) != noErr) {
        free(dataCopy);
        return kVTVideoDecoderBadDataErr;
    }

    CMTime pts = CMSampleBufferGetPresentationTimeStamp(sampleBuffer);
    CMTime dur = CMSampleBufferGetDuration(sampleBuffer);
    int suppressOutput = (decodeFlags & kVTDecodeFrame_DoNotOutputFrame) != 0;

    pthread_mutex_lock(&session->lock);
    if (session->invalidated) {
        pthread_mutex_unlock(&session->lock);
        free(dataCopy);
        return kVTInvalidSessionErr;
    }

    int64_t metaTag = vt_meta_ring_push_locked(session, pts, dur, sourceFrameRefCon,
                                               handler, suppressOutput);
    OSStatus status = noErr;

    if (session->useDav1d) {
        Dav1dData dd;
        memset(&dd, 0, sizeof(dd));
        uint8_t *dptr = dav1d_data_create(&dd, dataLen);
        if (!dptr) {
            vt_frame_meta_t tmp;
            if (vt_meta_ring_pop_locked(session, metaTag, &tmp) && tmp.handler) {
                Block_release(tmp.handler);
            }
            pthread_mutex_unlock(&session->lock);
            free(dataCopy);
            return kVTAllocationFailedErr;
        }
        memcpy(dptr, dataCopy, dataLen);
        free(dataCopy);
        dd.m.timestamp = CMTIME_IS_NUMERIC(pts) ? pts.value : 0;
        dd.m.duration = CMTIME_IS_NUMERIC(dur) ? dur.value : 0;
        dd.m.offset = metaTag;

        int sendRes = 0;
        int gotPic = 0;
        while (dd.sz > 0) {
            sendRes = dav1d_send_data(session->dav1d, &dd);
            if (sendRes < 0 && sendRes != DAV1D_ERR(EAGAIN)) {
                dav1d_data_unref(&dd);
                status = kVTVideoDecoderBadDataErr;
                break;
            }
            for (;;) {
                Dav1dPicture pic;
                memset(&pic, 0, sizeof(pic));
                int getRes = dav1d_get_picture(session->dav1d, &pic);
                if (getRes == 0) {
                    gotPic = 1;
                    vt_frame_meta_t meta;
                    int hasMeta = vt_meta_ring_pop_locked(session, pic.m.offset, &meta);
                    CMTimeScale pScale = session->lastPtsScale > 0 ? session->lastPtsScale : 90000;
                    CMTimeScale dScale = session->lastDurScale > 0 ? session->lastDurScale : pScale;
                    CMTime picPts = CMTimeMake(pic.m.timestamp, pScale);
                    CMTime picDur = (pic.m.duration > 0) ? CMTimeMake(pic.m.duration, dScale) : dur;
                    int effSuppress = hasMeta ? meta.suppressOutput : suppressOutput;
                    CVPixelBufferRef pb = effSuppress ? NULL : vt_dav1d_pic_to_pixelbuffer(session, &pic);
                    dav1d_picture_unref(&pic);
                    vt_deliver_decoded_frame_locked(session, pb, hasMeta ? &meta : NULL,
                                                    picPts, picDur, sourceFrameRefCon, handler);
                    if (hasMeta && meta.handler) Block_release(meta.handler);
                } else {
                    break;
                }
            }
            if (sendRes == 0) break;
        }
        /* Try draining one picture immediately if none emitted yet */
        if (status == noErr && !gotPic) {
            Dav1dPicture pic;
            memset(&pic, 0, sizeof(pic));
            if (dav1d_get_picture(session->dav1d, &pic) == 0) {
                vt_frame_meta_t meta;
                int hasMeta = vt_meta_ring_pop_locked(session, pic.m.offset, &meta);
                CMTimeScale pScale = session->lastPtsScale > 0 ? session->lastPtsScale : 90000;
                CMTimeScale dScale = session->lastDurScale > 0 ? session->lastDurScale : pScale;
                CMTime picPts = CMTimeMake(pic.m.timestamp, pScale);
                CMTime picDur = (pic.m.duration > 0) ? CMTimeMake(pic.m.duration, dScale) : dur;
                int effSuppress = hasMeta ? meta.suppressOutput : suppressOutput;
                CVPixelBufferRef pb = effSuppress ? NULL : vt_dav1d_pic_to_pixelbuffer(session, &pic);
                dav1d_picture_unref(&pic);
                vt_deliver_decoded_frame_locked(session, pb, hasMeta ? &meta : NULL,
                                                picPts, picDur, sourceFrameRefCon, handler);
                if (hasMeta && meta.handler) Block_release(meta.handler);
            }
        }
    } else {
        av_packet_unref(session->avpkt);
        session->avpkt->data = dataCopy;
        session->avpkt->size = (int)dataLen;
        session->avpkt->pts = CMTIME_IS_NUMERIC(pts) ? pts.value : AV_NOPTS_VALUE;
        session->avpkt->duration = CMTIME_IS_NUMERIC(dur) ? dur.value : 0;
        session->avpkt->opaque = (void *)(uintptr_t)metaTag;

        int r = avcodec_send_packet(session->avctx, session->avpkt);
        session->avpkt->data = NULL;
        session->avpkt->size = 0;
        session->avpkt->opaque = NULL;
        free(dataCopy);

        if (r < 0 && r != AVERROR(EAGAIN)) {
            status = kVTVideoDecoderBadDataErr;
        } else {
            while (1) {
                int rr = avcodec_receive_frame(session->avctx, session->avframe);
                if (rr == AVERROR(EAGAIN) || rr == AVERROR_EOF) break;
                if (rr < 0) {
                    status = kVTVideoDecoderMalfunctionErr;
                    break;
                }
                int64_t ftag = (int64_t)(uintptr_t)session->avframe->opaque;
                vt_frame_meta_t meta;
                int hasMeta = vt_meta_ring_pop_locked(session, ftag, &meta);
                int64_t fpts = session->avframe->pts;
                CMTimeScale pScale = session->lastPtsScale > 0 ? session->lastPtsScale : 90000;
                CMTime outPts = (fpts != AV_NOPTS_VALUE) ? CMTimeMake(fpts, pScale) : pts;
                int effSuppress = hasMeta ? meta.suppressOutput : suppressOutput;
                CVPixelBufferRef pb = effSuppress ? NULL : vt_avframe_to_pixelbuffer(session, session->avframe);
                av_frame_unref(session->avframe);
                vt_deliver_decoded_frame_locked(session, pb, hasMeta ? &meta : NULL,
                                                outPts, dur, sourceFrameRefCon, handler);
                if (hasMeta && meta.handler) Block_release(meta.handler);
            }
        }
    }

    pthread_mutex_unlock(&session->lock);
    return status;
}

OSStatus VTDecompressionSessionDecodeFrame(
    VTDecompressionSessionRef session,
    CMSampleBufferRef sampleBuffer,
    VTDecodeFrameFlags decodeFlags,
    void *sourceFrameRefCon,
    VTDecodeInfoFlags *infoFlagsOut)
{
    return vt_decode_common(session, sampleBuffer, decodeFlags, sourceFrameRefCon, infoFlagsOut, NULL);
}

OSStatus VTDecompressionSessionDecodeFrameWithOutputHandler(
    VTDecompressionSessionRef session,
    CMSampleBufferRef sampleBuffer,
    VTDecodeFrameFlags decodeFlags,
    VTDecodeInfoFlags *infoFlagsOut,
    VTDecompressionOutputHandler outputHandler)
{
    return vt_decode_common(session, sampleBuffer, decodeFlags, NULL, infoFlagsOut, outputHandler);
}

OSStatus VTDecompressionSessionFinishDelayedFrames(VTDecompressionSessionRef session) {
    if (!session) return kVTParameterErr;
    pthread_mutex_lock(&session->lock);
    if (session->invalidated) {
        pthread_mutex_unlock(&session->lock);
        return kVTInvalidSessionErr;
    }
    CMTimeScale pScale = session->lastPtsScale > 0 ? session->lastPtsScale : 90000;
    CMTimeScale dScale = session->lastDurScale > 0 ? session->lastDurScale : pScale;

    if (session->useDav1d && session->dav1d) {
        for (;;) {
            Dav1dPicture pic;
            memset(&pic, 0, sizeof(pic));
            int getRes = dav1d_get_picture(session->dav1d, &pic);
            if (getRes != 0) break;
            vt_frame_meta_t meta;
            int hasMeta = vt_meta_ring_pop_locked(session, pic.m.offset, &meta);
            CMTime pts = CMTimeMake(pic.m.timestamp, pScale);
            CMTime dur = (pic.m.duration > 0) ? CMTimeMake(pic.m.duration, dScale) : kCMTimeInvalid;
            CVPixelBufferRef pb = (hasMeta && meta.suppressOutput) ? NULL : vt_dav1d_pic_to_pixelbuffer(session, &pic);
            dav1d_picture_unref(&pic);
            vt_deliver_decoded_frame_locked(session, pb, hasMeta ? &meta : NULL,
                                            pts, dur, NULL, NULL);
            if (hasMeta && meta.handler) Block_release(meta.handler);
        }
        dav1d_flush(session->dav1d);
    } else if (session->avctx) {
        avcodec_send_packet(session->avctx, NULL);
        while (avcodec_receive_frame(session->avctx, session->avframe) == 0) {
            int64_t ftag = (int64_t)(uintptr_t)session->avframe->opaque;
            vt_frame_meta_t meta;
            int hasMeta = vt_meta_ring_pop_locked(session, ftag, &meta);
            CMTime pts = (session->avframe->pts != AV_NOPTS_VALUE) ? CMTimeMake(session->avframe->pts, pScale) : kCMTimeInvalid;
            CVPixelBufferRef pb = (hasMeta && meta.suppressOutput) ? NULL : vt_avframe_to_pixelbuffer(session, session->avframe);
            av_frame_unref(session->avframe);
            vt_deliver_decoded_frame_locked(session, pb, hasMeta ? &meta : NULL,
                                            pts, kCMTimeInvalid, NULL, NULL);
            if (hasMeta && meta.handler) Block_release(meta.handler);
        }
        avcodec_flush_buffers(session->avctx);
    }

    vt_meta_ring_clear_locked(session);
    pthread_mutex_unlock(&session->lock);
    return noErr;
}

OSStatus VTDecompressionSessionWaitForAsynchronousFrames(VTDecompressionSessionRef session) {
    if (!session) return kVTParameterErr;
    pthread_mutex_lock(&session->lock);
    int inv = session->invalidated;
    pthread_mutex_unlock(&session->lock);
    return inv ? kVTInvalidSessionErr : noErr;
}

Boolean VTDecompressionSessionCanAcceptFormatDescription(
    VTDecompressionSessionRef session,
    CMFormatDescriptionRef newFormatDesc)
{
    if (!session || !newFormatDesc) return false;
    if (CMFormatDescriptionGetMediaType(newFormatDesc) != kCMMediaType_Video) return false;
    FourCharCode cc = CMFormatDescriptionGetMediaSubType(newFormatDesc);
    CMVideoDimensions dims = CMVideoFormatDescriptionGetDimensions(newFormatDesc);
    return (cc == session->codecType && dims.width == session->width && dims.height == session->height) ? true : false;
}

/* ========================================================================
 * VTCompressionSession (H.264 via OpenH264; MJPEG/ProRes via libavcodec)
 * ======================================================================== */

struct OpaqueVTCompressionSession {
    CFRuntimeBase _base;
    pthread_mutex_t lock;
    int invalidated;
    int prepared;
    int32_t width;
    int32_t height;
    CMVideoCodecType codecType;
    int bitrate;
    double fps;
    int maxKeyInterval;
    int frameCount;
    VTCompressionOutputCallback outputCallback;
    void *outputCallbackRefCon;
    CFMutableDictionaryRef properties;
    CVPixelBufferPoolRef sourcePool;
    CMVideoFormatDescriptionRef outFmtDesc;

    /* OpenH264 encoder state */
    int useOpenH264;
    ISVCEncoder *openh264;
    uint8_t *i420Buf;
    size_t i420Cap;
    uint8_t *spsBuf;
    size_t spsLen;
    uint8_t *ppsBuf;
    size_t ppsLen;

    /* libavcodec encoder state (MJPEG / ProRes) */
    AVCodecContext *avctx;
    AVFrame *avframe;
    AVPacket *avpkt;
    struct SwsContext *sws;
    int swsSrcFmt;
};

static void vt_comp_teardown_locked(struct OpaqueVTCompressionSession *s) {
    if (s->openh264) {
        (*s->openh264)->Uninitialize(s->openh264);
        WelsDestroySVCEncoder(s->openh264);
        s->openh264 = NULL;
    }
    free(s->i420Buf); s->i420Buf = NULL; s->i420Cap = 0;
    free(s->spsBuf); s->spsBuf = NULL; s->spsLen = 0;
    free(s->ppsBuf); s->ppsBuf = NULL; s->ppsLen = 0;
    if (s->sws) { sws_freeContext(s->sws); s->sws = NULL; }
    if (s->avframe) av_frame_free(&s->avframe);
    if (s->avpkt) av_packet_free(&s->avpkt);
    if (s->avctx) avcodec_free_context(&s->avctx);
    if (s->sourcePool) { CVPixelBufferPoolRelease(s->sourcePool); s->sourcePool = NULL; }
    if (s->outFmtDesc) { CFRelease(s->outFmtDesc); s->outFmtDesc = NULL; }
}

static void vt_comp_finalize(CFTypeRef cf) {
    struct OpaqueVTCompressionSession *s = (struct OpaqueVTCompressionSession *)(uintptr_t)cf;
    pthread_mutex_lock(&s->lock);
    s->invalidated = 1;
    vt_comp_teardown_locked(s);
    pthread_mutex_unlock(&s->lock);
    if (s->properties) CFRelease(s->properties);
    pthread_mutex_destroy(&s->lock);
}

OSStatus VTCompressionSessionCreate(
    CFAllocatorRef allocator,
    int32_t width,
    int32_t height,
    CMVideoCodecType codecType,
    CFDictionaryRef encoderSpecification,
    CFDictionaryRef sourceImageBufferAttributes,
    CFAllocatorRef compressedDataAllocator,
    VTCompressionOutputCallback outputCallback,
    void *outputCallbackRefCon,
    VTCompressionSessionRef *compressionSessionOut)
{
    (void)encoderSpecification;
    (void)compressedDataAllocator;
    if (!compressionSessionOut) return kVTParameterErr;
    *compressionSessionOut = NULL;
    if (width <= 0 || height <= 0) return kVTParameterErr;
    if (codecType != 'avc1' && codecType != 'jpeg' &&
        codecType != 'apcn' && codecType != 'apch' && codecType != 'apcs') {
        return kVTCouldNotFindVideoEncoderErr;
    }

    pthread_once(&g_vt_types_once, vt_init_types);
    CFAllocatorRef alloc = allocator ? allocator : kCFAllocatorDefault;
    struct OpaqueVTCompressionSession *s = (struct OpaqueVTCompressionSession *)(uintptr_t)
        _CFRuntimeCreateInstance(alloc, g_vt_comp_type_id,
            sizeof(struct OpaqueVTCompressionSession) - sizeof(CFRuntimeBase), NULL);
    if (!s) return kVTAllocationFailedErr;

    pthread_mutex_init(&s->lock, NULL);
    s->width = width;
    s->height = height;
    s->codecType = codecType;
    s->bitrate = 2000000;
    s->fps = 30.0;
    s->maxKeyInterval = 30;
    s->outputCallback = outputCallback;
    s->outputCallbackRefCon = outputCallbackRefCon;
    s->properties = CFDictionaryCreateMutable(alloc, 0, &kCFTypeDictionaryKeyCallBacks, &kCFTypeDictionaryValueCallBacks);
    s->useOpenH264 = (codecType == 'avc1') ? 1 : 0;

    OSType srcPF = kCVPixelFormatType_420YpCbCr8BiPlanarVideoRange;
    if (sourceImageBufferAttributes) {
        vt_dict_pick_pixfmt(sourceImageBufferAttributes, kCVPixelBufferPixelFormatTypeKey, &srcPF);
    }
    s->sourcePool = vt_create_iosurface_pool(width, height, srcPF, sourceImageBufferAttributes);

    *compressionSessionOut = s;
    return noErr;
}

void VTCompressionSessionInvalidate(VTCompressionSessionRef session) {
    if (!session) return;
    pthread_mutex_lock(&session->lock);
    session->invalidated = 1;
    vt_comp_teardown_locked(session);
    pthread_mutex_unlock(&session->lock);
}

CVPixelBufferPoolRef VTCompressionSessionGetPixelBufferPool(VTCompressionSessionRef session) {
    if (!session) return NULL;
    return session->sourcePool;
}

static OSStatus vt_comp_prepare_locked(struct OpaqueVTCompressionSession *s) {
    if (s->prepared) return noErr;

    int64_t iv = 0;
    double dv = 0.0;
    if (vt_dict_get_int(s->properties, kVTCompressionPropertyKey_AverageBitRate, &iv) && iv > 0)
        s->bitrate = (int)iv;
    if (vt_dict_get_double(s->properties, kVTCompressionPropertyKey_ExpectedFrameRate, &dv) && dv > 0.0)
        s->fps = dv;
    if (vt_dict_get_int(s->properties, kVTCompressionPropertyKey_MaxKeyFrameInterval, &iv) && iv > 0)
        s->maxKeyInterval = (int)iv;

    if (s->useOpenH264) {
        if (WelsCreateSVCEncoder(&s->openh264) != 0 || !s->openh264) {
            return kVTCouldNotCreateInstanceErr;
        }
        int logLevel = WELS_LOG_QUIET;
        (*s->openh264)->SetOption(s->openh264, ENCODER_OPTION_TRACE_LEVEL, &logLevel);

        SEncParamExt param;
        memset(&param, 0, sizeof(param));
        (*s->openh264)->GetDefaultParams(s->openh264, &param);
        param.iUsageType = CAMERA_VIDEO_REAL_TIME;
        param.iPicWidth = s->width;
        param.iPicHeight = s->height;
        param.iTargetBitrate = s->bitrate;
        param.iMaxBitrate = s->bitrate * 2;
        param.iRCMode = RC_BITRATE_MODE;
        param.fMaxFrameRate = (float)s->fps;
        param.uiIntraPeriod = (unsigned int)s->maxKeyInterval;
        param.bEnableDenoise = false;
        param.bEnableFrameSkip = false;
        param.iMinQp = 12;
        param.iMaxQp = 28;
        param.iMultipleThreadIdc = 1;
        param.iSpatialLayerNum = 1;
        param.sSpatialLayers[0].iVideoWidth = s->width;
        param.sSpatialLayers[0].iVideoHeight = s->height;
        param.sSpatialLayers[0].fFrameRate = (float)s->fps;
        param.sSpatialLayers[0].iSpatialBitrate = s->bitrate;
        param.sSpatialLayers[0].iMaxSpatialBitrate = s->bitrate * 2;
        param.sSpatialLayers[0].sSliceArgument.uiSliceMode = SM_SINGLE_SLICE;

        if ((*s->openh264)->InitializeExt(s->openh264, &param) != 0) {
            WelsDestroySVCEncoder(s->openh264);
            s->openh264 = NULL;
            return kVTCouldNotCreateInstanceErr;
        }
        int videoFormat = videoFormatI420;
        (*s->openh264)->SetOption(s->openh264, ENCODER_OPTION_DATAFORMAT, &videoFormat);

        size_t ySize = (size_t)s->width * (size_t)s->height;
        size_t uvSize = ((size_t)(s->width + 1) / 2) * ((size_t)(s->height + 1) / 2);
        s->i420Cap = ySize + 2 * uvSize;
        s->i420Buf = (uint8_t *)malloc(s->i420Cap);
        if (!s->i420Buf) return kVTAllocationFailedErr;
    } else {
        enum AVCodecID cid = (s->codecType == 'jpeg') ? AV_CODEC_ID_MJPEG : AV_CODEC_ID_PRORES;
        const AVCodec *codec = avcodec_find_encoder(cid);
        if (!codec) return kVTCouldNotFindVideoEncoderErr;
        s->avctx = avcodec_alloc_context3(codec);
        if (!s->avctx) return kVTAllocationFailedErr;
        s->avctx->width = s->width;
        s->avctx->height = s->height;
        s->avctx->time_base = (AVRational){ 1, (int)(s->fps > 0 ? s->fps : 30) };
        s->avctx->framerate = (AVRational){ (int)(s->fps > 0 ? s->fps : 30), 1 };
        s->avctx->bit_rate = s->bitrate;
        s->avctx->pix_fmt = (cid == AV_CODEC_ID_MJPEG) ? AV_PIX_FMT_YUVJ420P : AV_PIX_FMT_YUV422P10LE;
        if (avcodec_open2(s->avctx, codec, NULL) < 0) {
            avcodec_free_context(&s->avctx);
            return kVTCouldNotCreateInstanceErr;
        }
        s->avframe = av_frame_alloc();
        s->avpkt = av_packet_alloc();
        if (!s->avframe || !s->avpkt) return kVTAllocationFailedErr;
        s->avframe->format = s->avctx->pix_fmt;
        s->avframe->width = s->width;
        s->avframe->height = s->height;
        if (av_frame_get_buffer(s->avframe, 32) < 0) return kVTAllocationFailedErr;
        CMVideoFormatDescriptionCreate(kCFAllocatorDefault, s->codecType, s->width, s->height, NULL, &s->outFmtDesc);
    }

    s->prepared = 1;
    return noErr;
}

OSStatus VTCompressionSessionPrepareToEncodeFrames(VTCompressionSessionRef session) {
    if (!session) return kVTParameterErr;
    pthread_mutex_lock(&session->lock);
    if (session->invalidated) {
        pthread_mutex_unlock(&session->lock);
        return kVTInvalidSessionErr;
    }
    OSStatus st = vt_comp_prepare_locked(session);
    pthread_mutex_unlock(&session->lock);
    return st;
}

static CMVideoFormatDescriptionRef vt_build_avcc_format_desc(
    int32_t width, int32_t height,
    const uint8_t *sps, size_t spsLen,
    const uint8_t *pps, size_t ppsLen)
{
    if (!sps || spsLen < 4 || !pps || ppsLen < 1) return NULL;
    /* ISO/IEC 14496-15 AVCDecoderConfigurationRecord */
    size_t avccLen = 6 + 2 + spsLen + 1 + 2 + ppsLen;
    uint8_t *avcc = (uint8_t *)malloc(avccLen);
    if (!avcc) return NULL;

    size_t p = 0;
    avcc[p++] = 1;           /* configurationVersion */
    avcc[p++] = sps[1];      /* AVCProfileIndication */
    avcc[p++] = sps[2];      /* profile_compatibility */
    avcc[p++] = sps[3];      /* AVCLevelIndication */
    avcc[p++] = 0xFF;        /* lengthSizeMinusOne = 3 (4-byte NALU lengths) */
    avcc[p++] = 0xE1;        /* numOfSequenceParameterSets = 1 */
    avcc[p++] = (uint8_t)((spsLen >> 8) & 0xFF);
    avcc[p++] = (uint8_t)(spsLen & 0xFF);
    memcpy(avcc + p, sps, spsLen); p += spsLen;
    avcc[p++] = 1;           /* numOfPictureParameterSets = 1 */
    avcc[p++] = (uint8_t)((ppsLen >> 8) & 0xFF);
    avcc[p++] = (uint8_t)(ppsLen & 0xFF);
    memcpy(avcc + p, pps, ppsLen); p += ppsLen;

    CFDataRef avccData = CFDataCreate(kCFAllocatorDefault, avcc, (CFIndex)avccLen);
    free(avcc);
    if (!avccData) return NULL;

    CFMutableDictionaryRef atoms = CFDictionaryCreateMutable(
        kCFAllocatorDefault, 1, &kCFTypeDictionaryKeyCallBacks, &kCFTypeDictionaryValueCallBacks);
    CFDictionarySetValue(atoms, CFSTR("avcC"), avccData);
    CFRelease(avccData);

    CFMutableDictionaryRef ext = CFDictionaryCreateMutable(
        kCFAllocatorDefault, 1, &kCFTypeDictionaryKeyCallBacks, &kCFTypeDictionaryValueCallBacks);
    CFDictionarySetValue(ext, CFSTR("SampleDescriptionExtensionAtoms"), atoms);
    CFRelease(atoms);

    CMVideoFormatDescriptionRef desc = NULL;
    CMVideoFormatDescriptionCreate(kCFAllocatorDefault, 'avc1', width, height, ext, &desc);
    CFRelease(ext);
    return desc;
}

static int vt_extract_i420_from_pb(struct OpaqueVTCompressionSession *s, CVPixelBufferRef pb) {
    if (CVPixelBufferLockBaseAddress(pb, kCVPixelBufferLock_ReadOnly) != kCVReturnSuccess)
        return -1;

    OSType pf = CVPixelBufferGetPixelFormatType(pb);
    int w = s->width;
    int h = s->height;
    int cw = (w + 1) / 2;
    int ch = (h + 1) / 2;
    uint8_t *dstY = s->i420Buf;
    uint8_t *dstU = dstY + (size_t)w * (size_t)h;
    uint8_t *dstV = dstU + (size_t)cw * (size_t)ch;

    if (pf == '420v' || pf == '420f') {
        const uint8_t *srcY = (const uint8_t *)CVPixelBufferGetBaseAddressOfPlane(pb, 0);
        size_t srcYS = CVPixelBufferGetBytesPerRowOfPlane(pb, 0);
        const uint8_t *srcUV = (const uint8_t *)CVPixelBufferGetBaseAddressOfPlane(pb, 1);
        size_t srcUVS = CVPixelBufferGetBytesPerRowOfPlane(pb, 1);
        for (int y = 0; y < h; y++)
            memcpy(dstY + (size_t)y * (size_t)w, srcY + (size_t)y * srcYS, (size_t)w);
        for (int y = 0; y < ch; y++) {
            const uint8_t *uv = srcUV + (size_t)y * srcUVS;
            uint8_t *uRow = dstU + (size_t)y * (size_t)cw;
            uint8_t *vRow = dstV + (size_t)y * (size_t)cw;
            for (int x = 0; x < cw; x++) {
                uRow[x] = uv[2 * x];
                vRow[x] = uv[2 * x + 1];
            }
        }
    } else if (pf == 'y420') {
        const uint8_t *srcY = (const uint8_t *)CVPixelBufferGetBaseAddressOfPlane(pb, 0);
        const uint8_t *srcU = (const uint8_t *)CVPixelBufferGetBaseAddressOfPlane(pb, 1);
        const uint8_t *srcV = (const uint8_t *)CVPixelBufferGetBaseAddressOfPlane(pb, 2);
        size_t srcYS = CVPixelBufferGetBytesPerRowOfPlane(pb, 0);
        size_t srcUS = CVPixelBufferGetBytesPerRowOfPlane(pb, 1);
        size_t srcVS = CVPixelBufferGetBytesPerRowOfPlane(pb, 2);
        for (int y = 0; y < h; y++)
            memcpy(dstY + (size_t)y * (size_t)w, srcY + (size_t)y * srcYS, (size_t)w);
        for (int y = 0; y < ch; y++) {
            memcpy(dstU + (size_t)y * (size_t)cw, srcU + (size_t)y * srcUS, (size_t)cw);
            memcpy(dstV + (size_t)y * (size_t)cw, srcV + (size_t)y * srcVS, (size_t)cw);
        }
    } else {
        enum AVPixelFormat srcFmt = vt_av_pixfmt_for_cv(pf);
        if (!s->sws || s->swsSrcFmt != (int)srcFmt) {
            if (s->sws) sws_freeContext(s->sws);
            s->sws = sws_getContext(w, h, srcFmt, w, h, AV_PIX_FMT_YUV420P, SWS_BILINEAR, NULL, NULL, NULL);
            s->swsSrcFmt = (int)srcFmt;
        }
        if (s->sws) {
            const uint8_t *srcData[4] = { (const uint8_t *)CVPixelBufferGetBaseAddress(pb), NULL, NULL, NULL };
            int srcStride[4] = { (int)CVPixelBufferGetBytesPerRow(pb), 0, 0, 0 };
            uint8_t *dstData[4] = { dstY, dstU, dstV, NULL };
            int dstStride[4] = { w, cw, cw, 0 };
            sws_scale(s->sws, srcData, srcStride, 0, h, dstData, dstStride);
        }
    }

    CVPixelBufferUnlockBaseAddress(pb, kCVPixelBufferLock_ReadOnly);
    return 0;
}

static OSStatus vt_encode_common(
    VTCompressionSessionRef session,
    CVImageBufferRef imageBuffer,
    CMTime presentationTimeStamp,
    CMTime duration,
    CFDictionaryRef frameProperties,
    void *sourceFrameRefCon,
    VTEncodeInfoFlags *infoFlagsOut,
    VTCompressionOutputHandler handler)
{
    if (!session || !imageBuffer) return kVTParameterErr;
    if (infoFlagsOut) *infoFlagsOut = 0;

    pthread_mutex_lock(&session->lock);
    if (session->invalidated) {
        pthread_mutex_unlock(&session->lock);
        return kVTInvalidSessionErr;
    }
    OSStatus st = vt_comp_prepare_locked(session);
    if (st != noErr) {
        pthread_mutex_unlock(&session->lock);
        return st;
    }

    int forceKey = 0;
    if (frameProperties) {
        CFTypeRef fk = CFDictionaryGetValue(frameProperties, kVTEncodeFrameOptionKey_ForceKeyFrame);
        if (fk == kCFBooleanTrue) forceKey = 1;
    }

    VTCompressionOutputCallback cbFn = session->outputCallback;
    void *cbRefCon = session->outputCallbackRefCon;
    CMSampleBufferRef outSB = NULL;

    if (session->useOpenH264) {
        if (vt_extract_i420_from_pb(session, (CVPixelBufferRef)imageBuffer) != 0) {
            pthread_mutex_unlock(&session->lock);
            return kVTVideoEncoderMalfunctionErr;
        }
        if (forceKey || session->frameCount == 0) {
            (*session->openh264)->ForceIntraFrame(session->openh264, true);
        }

        int w = session->width, h = session->height;
        int cw = (w + 1) / 2, ch = (h + 1) / 2;
        SSourcePicture pic;
        memset(&pic, 0, sizeof(pic));
        pic.iColorFormat = videoFormatI420;
        pic.iPicWidth = w;
        pic.iPicHeight = h;
        pic.iStride[0] = w;
        pic.iStride[1] = cw;
        pic.iStride[2] = cw;
        pic.pData[0] = session->i420Buf;
        pic.pData[1] = session->i420Buf + (size_t)w * (size_t)h;
        pic.pData[2] = pic.pData[1] + (size_t)cw * (size_t)ch;
        pic.uiTimeStamp = CMTIME_IS_NUMERIC(presentationTimeStamp)
            ? (long long)(CMTimeGetSeconds(presentationTimeStamp) * 1000.0) : (long long)(session->frameCount * 33);

        SFrameBSInfo bsInfo;
        memset(&bsInfo, 0, sizeof(bsInfo));
        int eret = (*session->openh264)->EncodeFrame(session->openh264, &pic, &bsInfo);
        session->frameCount++;

        if (eret != 0) {
            pthread_mutex_unlock(&session->lock);
            return kVTVideoEncoderMalfunctionErr;
        }
        if (bsInfo.eFrameType == videoFrameTypeSkip) {
            if (infoFlagsOut) *infoFlagsOut = kVTEncodeInfo_FrameDropped;
            pthread_mutex_unlock(&session->lock);
            return noErr;
        }

        /* Collect NALUs: extract SPS/PPS for avcC, pack slice NALUs in 4-byte length-prefixed AVCC */
        size_t totalAvcc = 0;
        for (int li = 0; li < bsInfo.iLayerNum; li++) {
            const SLayerBSInfo *layer = &bsInfo.sLayerInfo[li];
            for (int ni = 0; ni < layer->iNalCount; ni++) {
                totalAvcc += (size_t)layer->pNalLengthInByte[ni] + 4;
            }
        }
        uint8_t *avccBuf = (uint8_t *)malloc(totalAvcc > 0 ? totalAvcc : 16);
        size_t avccPos = 0;
        int isKeyframe = (bsInfo.eFrameType == videoFrameTypeIDR || bsInfo.eFrameType == videoFrameTypeI);
        int updatedPS = 0;

        for (int li = 0; li < bsInfo.iLayerNum; li++) {
            const SLayerBSInfo *layer = &bsInfo.sLayerInfo[li];
            const uint8_t *p = layer->pBsBuf;
            for (int ni = 0; ni < layer->iNalCount; ni++) {
                int nlen = layer->pNalLengthInByte[ni];
                const uint8_t *nal = p;
                p += nlen;
                /* Strip Annex-B start code (00 00 00 01 or 00 00 01) */
                if (nlen >= 4 && nal[0] == 0 && nal[1] == 0 && nal[2] == 0 && nal[3] == 1) {
                    nal += 4; nlen -= 4;
                } else if (nlen >= 3 && nal[0] == 0 && nal[1] == 0 && nal[2] == 1) {
                    nal += 3; nlen -= 3;
                }
                if (nlen <= 0) continue;
                uint8_t nalType = nal[0] & 0x1F;
                if (nalType == 7) { /* SPS */
                    free(session->spsBuf);
                    session->spsBuf = (uint8_t *)malloc((size_t)nlen);
                    if (session->spsBuf) {
                        memcpy(session->spsBuf, nal, (size_t)nlen);
                        session->spsLen = (size_t)nlen;
                        updatedPS = 1;
                    }
                    continue;
                }
                if (nalType == 8) { /* PPS */
                    free(session->ppsBuf);
                    session->ppsBuf = (uint8_t *)malloc((size_t)nlen);
                    if (session->ppsBuf) {
                        memcpy(session->ppsBuf, nal, (size_t)nlen);
                        session->ppsLen = (size_t)nlen;
                        updatedPS = 1;
                    }
                    continue;
                }
                if (nalType == 5) isKeyframe = 1;
                /* Write 4-byte big-endian length + NALU payload */
                avccBuf[avccPos++] = (uint8_t)((nlen >> 24) & 0xFF);
                avccBuf[avccPos++] = (uint8_t)((nlen >> 16) & 0xFF);
                avccBuf[avccPos++] = (uint8_t)((nlen >> 8) & 0xFF);
                avccBuf[avccPos++] = (uint8_t)(nlen & 0xFF);
                memcpy(avccBuf + avccPos, nal, (size_t)nlen);
                avccPos += (size_t)nlen;
            }
        }

        if (updatedPS && session->spsBuf && session->ppsBuf) {
            if (session->outFmtDesc) CFRelease(session->outFmtDesc);
            session->outFmtDesc = vt_build_avcc_format_desc(
                session->width, session->height,
                session->spsBuf, session->spsLen,
                session->ppsBuf, session->ppsLen);
        }

        if (avccPos > 0 && session->outFmtDesc) {
            CMBlockBufferRef bb = NULL;
            if (CMBlockBufferCreateWithMemoryBlock(kCFAllocatorDefault, NULL, avccPos,
                                                   kCFAllocatorDefault, NULL, 0, avccPos, 0, &bb) == noErr && bb) {
                CMBlockBufferReplaceDataBytes(avccBuf, bb, 0, avccPos);
                CMSampleTimingInfo timing;
                timing.duration = duration;
                timing.presentationTimeStamp = presentationTimeStamp;
                timing.decodeTimeStamp = presentationTimeStamp;
                size_t sampleSize = avccPos;
                if (CMSampleBufferCreateReady(kCFAllocatorDefault, bb, session->outFmtDesc,
                                              1, 1, &timing, 1, &sampleSize, &outSB) == noErr && outSB) {
                    CFArrayRef atts = CMSampleBufferGetSampleAttachmentsArray(outSB, true);
                    if (atts && CFArrayGetCount(atts) > 0) {
                        CFMutableDictionaryRef att = (CFMutableDictionaryRef)CFArrayGetValueAtIndex(atts, 0);
                        CFDictionarySetValue(att, kCMSampleAttachmentKey_NotSync,
                                             isKeyframe ? kCFBooleanFalse : kCFBooleanTrue);
                    }
                }
                CFRelease(bb);
            }
        }
        free(avccBuf);
    } else {
        /* MJPEG / ProRes via libavcodec */
        CVPixelBufferRef pb = (CVPixelBufferRef)imageBuffer;
        if (CVPixelBufferLockBaseAddress(pb, kCVPixelBufferLock_ReadOnly) != kCVReturnSuccess) {
            pthread_mutex_unlock(&session->lock);
            return kVTVideoEncoderMalfunctionErr;
        }
        enum AVPixelFormat srcFmt = vt_av_pixfmt_for_cv(CVPixelBufferGetPixelFormatType(pb));
        if (!session->sws || session->swsSrcFmt != (int)srcFmt) {
            if (session->sws) sws_freeContext(session->sws);
            session->sws = sws_getContext(session->width, session->height, srcFmt,
                                          session->width, session->height, session->avctx->pix_fmt,
                                          SWS_BILINEAR, NULL, NULL, NULL);
            session->swsSrcFmt = (int)srcFmt;
        }
        const uint8_t *srcData[4] = { NULL, NULL, NULL, NULL };
        int srcStride[4] = { 0, 0, 0, 0 };
        if (CVPixelBufferIsPlanar(pb)) {
            size_t pc = CVPixelBufferGetPlaneCount(pb);
            for (size_t i = 0; i < pc && i < 4; i++) {
                srcData[i] = (const uint8_t *)CVPixelBufferGetBaseAddressOfPlane(pb, i);
                srcStride[i] = (int)CVPixelBufferGetBytesPerRowOfPlane(pb, i);
            }
        } else {
            srcData[0] = (const uint8_t *)CVPixelBufferGetBaseAddress(pb);
            srcStride[0] = (int)CVPixelBufferGetBytesPerRow(pb);
        }
        av_frame_make_writable(session->avframe);
        if (session->sws) {
            sws_scale(session->sws, srcData, srcStride, 0, session->height,
                      session->avframe->data, session->avframe->linesize);
        }
        CVPixelBufferUnlockBaseAddress(pb, kCVPixelBufferLock_ReadOnly);

        session->avframe->pts = session->frameCount++;
        if (avcodec_send_frame(session->avctx, session->avframe) == 0 &&
            avcodec_receive_packet(session->avctx, session->avpkt) == 0) {
            CMBlockBufferRef bb = NULL;
            size_t pktLen = (size_t)session->avpkt->size;
            if (CMBlockBufferCreateWithMemoryBlock(kCFAllocatorDefault, NULL, pktLen,
                                                   kCFAllocatorDefault, NULL, 0, pktLen, 0, &bb) == noErr && bb) {
                CMBlockBufferReplaceDataBytes(session->avpkt->data, bb, 0, pktLen);
                CMSampleTimingInfo timing = { duration, presentationTimeStamp, presentationTimeStamp };
                CMSampleBufferCreateReady(kCFAllocatorDefault, bb, session->outFmtDesc,
                                          1, 1, &timing, 1, &pktLen, &outSB);
                CFRelease(bb);
            }
            av_packet_unref(session->avpkt);
        }
    }

    pthread_mutex_unlock(&session->lock);

    if (outSB) {
        if (handler) handler(noErr, 0, outSB);
        else if (cbFn) cbFn(cbRefCon, sourceFrameRefCon, noErr, 0, outSB);
        CFRelease(outSB);
    }
    return noErr;
}

OSStatus VTCompressionSessionEncodeFrame(
    VTCompressionSessionRef session,
    CVImageBufferRef imageBuffer,
    CMTime presentationTimeStamp,
    CMTime duration,
    CFDictionaryRef frameProperties,
    void *sourceFrameRefCon,
    VTEncodeInfoFlags *infoFlagsOut)
{
    return vt_encode_common(session, imageBuffer, presentationTimeStamp, duration,
                            frameProperties, sourceFrameRefCon, infoFlagsOut, NULL);
}

OSStatus VTCompressionSessionEncodeFrameWithOutputHandler(
    VTCompressionSessionRef session,
    CVImageBufferRef imageBuffer,
    CMTime presentationTimeStamp,
    CMTime duration,
    CFDictionaryRef frameProperties,
    VTEncodeInfoFlags *infoFlagsOut,
    VTCompressionOutputHandler outputHandler)
{
    return vt_encode_common(session, imageBuffer, presentationTimeStamp, duration,
                            frameProperties, NULL, infoFlagsOut, outputHandler);
}

OSStatus VTCompressionSessionCompleteFrames(
    VTCompressionSessionRef session,
    CMTime completeUntilPresentationTimeStamp)
{
    (void)completeUntilPresentationTimeStamp;
    if (!session) return kVTParameterErr;
    pthread_mutex_lock(&session->lock);
    int inv = session->invalidated;
    pthread_mutex_unlock(&session->lock);
    return inv ? kVTInvalidSessionErr : noErr;
}

/* ========================================================================
 * VTPixelTransferSession
 * ======================================================================== */

struct OpaqueVTPixelTransferSession {
    CFRuntimeBase _base;
    pthread_mutex_t lock;
    int invalidated;
    CFMutableDictionaryRef properties;
    struct SwsContext *sws;
    int swsSrcW;
    int swsSrcH;
    int swsSrcFmt;
    int swsSrcRange;
    int swsDstW;
    int swsDstH;
    int swsDstFmt;
    int swsDstRange;
};

static void vt_xfer_teardown_locked(struct OpaqueVTPixelTransferSession *s) {
    if (s->sws) {
        sws_freeContext(s->sws);
        s->sws = NULL;
    }
    s->swsSrcW = 0;
    s->swsSrcH = 0;
    s->swsSrcFmt = AV_PIX_FMT_NONE;
    s->swsSrcRange = 0;
    s->swsDstW = 0;
    s->swsDstH = 0;
    s->swsDstFmt = AV_PIX_FMT_NONE;
    s->swsDstRange = 0;
}

static void vt_xfer_finalize(CFTypeRef cf) {
    struct OpaqueVTPixelTransferSession *s = (struct OpaqueVTPixelTransferSession *)(uintptr_t)cf;
    pthread_mutex_lock(&s->lock);
    s->invalidated = 1;
    vt_xfer_teardown_locked(s);
    pthread_mutex_unlock(&s->lock);
    if (s->properties) CFRelease(s->properties);
    pthread_mutex_destroy(&s->lock);
}

static enum AVPixelFormat vt_av_pixfmt_for_cv_strict(OSType cvpf) {
    switch (cvpf) {
        case '420v':
        case '420f':     return AV_PIX_FMT_NV12;
        case 'y420':     return AV_PIX_FMT_YUV420P;
        case 'BGRA':     return AV_PIX_FMT_BGRA;
        case 'RGBA':     return AV_PIX_FMT_RGBA;
        case 'ABGR':     return AV_PIX_FMT_ABGR;
        case 0x00000020: return AV_PIX_FMT_ARGB;
        case '2vuy':     return AV_PIX_FMT_UYVY422;
        case 'yuvs':     return AV_PIX_FMT_YUYV422;
        case 0x00000018: return AV_PIX_FMT_RGB24;
        case '24BG':     return AV_PIX_FMT_BGR24;
        default:         return AV_PIX_FMT_NONE;
    }
}

static size_t vt_packed_bpp_for_cv(OSType cvpf) {
    switch (cvpf) {
        case 'BGRA':
        case 'RGBA':
        case 'ABGR':
        case 0x00000020: return 4;
        case 0x00000018:
        case '24BG':     return 3;
        case '2vuy':
        case 'yuvs':     return 2;
        default:         return 0;
    }
}

OSStatus VTPixelTransferSessionCreate(
    CFAllocatorRef allocator,
    VTPixelTransferSessionRef *pixelTransferSessionOut)
{
    if (!pixelTransferSessionOut) return kVTParameterErr;
    *pixelTransferSessionOut = NULL;

    pthread_once(&g_vt_types_once, vt_init_types);
    CFAllocatorRef alloc = allocator ? allocator : kCFAllocatorDefault;
    struct OpaqueVTPixelTransferSession *s = (struct OpaqueVTPixelTransferSession *)(uintptr_t)
        _CFRuntimeCreateInstance(alloc, g_vt_xfer_type_id,
            sizeof(struct OpaqueVTPixelTransferSession) - sizeof(CFRuntimeBase), NULL);
    if (!s) return kVTAllocationFailedErr;

    pthread_mutex_init(&s->lock, NULL);
    s->invalidated = 0;
    s->properties = CFDictionaryCreateMutable(
        alloc, 0, &kCFTypeDictionaryKeyCallBacks, &kCFTypeDictionaryValueCallBacks);
    s->sws = NULL;
    s->swsSrcW = 0;
    s->swsSrcH = 0;
    s->swsSrcFmt = AV_PIX_FMT_NONE;
    s->swsDstW = 0;
    s->swsDstH = 0;
    s->swsDstFmt = AV_PIX_FMT_NONE;

    *pixelTransferSessionOut = s;
    return noErr;
}

void VTPixelTransferSessionInvalidate(VTPixelTransferSessionRef session) {
    if (!session) return;
    pthread_mutex_lock(&session->lock);
    session->invalidated = 1;
    vt_xfer_teardown_locked(session);
    pthread_mutex_unlock(&session->lock);
}

OSStatus VTPixelTransferSessionTransferImage(
    VTPixelTransferSessionRef session,
    CVPixelBufferRef sourceBuffer,
    CVPixelBufferRef destinationBuffer)
{
    if (!session) return kVTParameterErr;

    pthread_mutex_lock(&session->lock);
    if (session->invalidated) {
        pthread_mutex_unlock(&session->lock);
        return kVTInvalidSessionErr;
    }
    if (!sourceBuffer || !destinationBuffer) {
        pthread_mutex_unlock(&session->lock);
        return noErr;
    }

    size_t srcW = CVPixelBufferGetWidth(sourceBuffer);
    size_t srcH = CVPixelBufferGetHeight(sourceBuffer);
    size_t dstW = CVPixelBufferGetWidth(destinationBuffer);
    size_t dstH = CVPixelBufferGetHeight(destinationBuffer);
    if (srcW == 0 || srcH == 0 || dstW == 0 || dstH == 0) {
        pthread_mutex_unlock(&session->lock);
        return kVTParameterErr;
    }

    OSType srcPF = CVPixelBufferGetPixelFormatType(sourceBuffer);
    OSType dstPF = CVPixelBufferGetPixelFormatType(destinationBuffer);

    if (CVPixelBufferLockBaseAddress(sourceBuffer, kCVPixelBufferLock_ReadOnly) != kCVReturnSuccess) {
        pthread_mutex_unlock(&session->lock);
        return kVTPixelTransferNotSupportedErr;
    }
    if (CVPixelBufferLockBaseAddress(destinationBuffer, 0) != kCVReturnSuccess) {
        CVPixelBufferUnlockBaseAddress(sourceBuffer, kCVPixelBufferLock_ReadOnly);
        pthread_mutex_unlock(&session->lock);
        return kVTPixelTransferNotSupportedErr;
    }

    OSStatus status = noErr;
    int srcPlanar = CVPixelBufferIsPlanar(sourceBuffer) ? 1 : 0;
    int dstPlanar = CVPixelBufferIsPlanar(destinationBuffer) ? 1 : 0;

    if (srcPF == dstPF && srcW == dstW && srcH == dstH && srcPlanar == dstPlanar) {
        if (srcPlanar) {
            size_t planes = CVPixelBufferGetPlaneCount(sourceBuffer);
            if (planes == 0 || planes != CVPixelBufferGetPlaneCount(destinationBuffer)) {
                status = kVTPixelTransferNotSupportedErr;
            } else {
                for (size_t p = 0; p < planes; p++) {
                    const uint8_t *sp = (const uint8_t *)CVPixelBufferGetBaseAddressOfPlane(sourceBuffer, p);
                    uint8_t *dp = (uint8_t *)CVPixelBufferGetBaseAddressOfPlane(destinationBuffer, p);
                    size_t sBpr = CVPixelBufferGetBytesPerRowOfPlane(sourceBuffer, p);
                    size_t dBpr = CVPixelBufferGetBytesPerRowOfPlane(destinationBuffer, p);
                    size_t pH = CVPixelBufferGetHeightOfPlane(sourceBuffer, p);
                    size_t pW = CVPixelBufferGetWidthOfPlane(sourceBuffer, p);
                    if (!sp || !dp || sBpr == 0 || dBpr == 0) {
                        status = kVTPixelTransferNotSupportedErr;
                        break;
                    }
                    size_t rowBytes = sBpr < dBpr ? sBpr : dBpr;
                    if ((srcPF == '420v' || srcPF == '420f') && p == 0 && pW > 0) {
                        rowBytes = pW;
                    } else if ((srcPF == '420v' || srcPF == '420f') && p == 1 && pW > 0) {
                        rowBytes = pW * 2;
                    } else if (srcPF == 'y420' && pW > 0) {
                        rowBytes = pW;
                    }
                    if (rowBytes > sBpr) rowBytes = sBpr;
                    if (rowBytes > dBpr) rowBytes = dBpr;
                    for (size_t y = 0; y < pH; y++) {
                        memcpy(dp + y * dBpr, sp + y * sBpr, rowBytes);
                    }
                }
            }
        } else {
            const uint8_t *sp = (const uint8_t *)CVPixelBufferGetBaseAddress(sourceBuffer);
            uint8_t *dp = (uint8_t *)CVPixelBufferGetBaseAddress(destinationBuffer);
            size_t sBpr = CVPixelBufferGetBytesPerRow(sourceBuffer);
            size_t dBpr = CVPixelBufferGetBytesPerRow(destinationBuffer);
            if (!sp || !dp || sBpr == 0 || dBpr == 0) {
                status = kVTPixelTransferNotSupportedErr;
            } else {
                size_t bpp = vt_packed_bpp_for_cv(srcPF);
                size_t rowBytes = bpp ? (srcW * bpp) : (sBpr < dBpr ? sBpr : dBpr);
                if (rowBytes > sBpr) rowBytes = sBpr;
                if (rowBytes > dBpr) rowBytes = dBpr;
                for (size_t y = 0; y < srcH; y++) {
                    memcpy(dp + y * dBpr, sp + y * sBpr, rowBytes);
                }
            }
        }
    } else {
        enum AVPixelFormat srcFmt = vt_av_pixfmt_for_cv_strict(srcPF);
        enum AVPixelFormat dstFmt = vt_av_pixfmt_for_cv_strict(dstPF);
        if (srcFmt == AV_PIX_FMT_NONE || dstFmt == AV_PIX_FMT_NONE) {
            status = kVTPixelTransferNotSupportedErr;
        } else {
            int srcRange = (srcPF == '420f') ? 1 : 0;
            int dstRange = (dstPF == '420f') ? 1 : 0;
            if (!session->sws ||
                session->swsSrcW != (int)srcW || session->swsSrcH != (int)srcH ||
                session->swsSrcFmt != (int)srcFmt || session->swsSrcRange != srcRange ||
                session->swsDstW != (int)dstW || session->swsDstH != (int)dstH ||
                session->swsDstFmt != (int)dstFmt || session->swsDstRange != dstRange) {
                if (session->sws) sws_freeContext(session->sws);
                session->sws = sws_getContext(
                    (int)srcW, (int)srcH, srcFmt,
                    (int)dstW, (int)dstH, dstFmt,
                    SWS_BILINEAR, NULL, NULL, NULL);
                if (session->sws && (srcRange != 0 || dstRange != 0)) {
                    const int *invTable = sws_getCoefficients(SWS_CS_ITU601);
                    const int *table = sws_getCoefficients(SWS_CS_ITU601);
                    sws_setColorspaceDetails(session->sws, invTable, srcRange,
                                             table, dstRange, 0, 1 << 16, 1 << 16);
                }
                session->swsSrcW = (int)srcW;
                session->swsSrcH = (int)srcH;
                session->swsSrcFmt = (int)srcFmt;
                session->swsSrcRange = srcRange;
                session->swsDstW = (int)dstW;
                session->swsDstH = (int)dstH;
                session->swsDstFmt = (int)dstFmt;
                session->swsDstRange = dstRange;
            }
            if (!session->sws) {
                status = kVTPixelTransferNotSupportedErr;
            } else {
                const uint8_t *srcData[4] = { NULL, NULL, NULL, NULL };
                int srcStride[4] = { 0, 0, 0, 0 };
                uint8_t *dstData[4] = { NULL, NULL, NULL, NULL };
                int dstStride[4] = { 0, 0, 0, 0 };
                if (srcPlanar) {
                    size_t pc = CVPixelBufferGetPlaneCount(sourceBuffer);
                    for (size_t i = 0; i < pc && i < 4; i++) {
                        srcData[i] = (const uint8_t *)CVPixelBufferGetBaseAddressOfPlane(sourceBuffer, i);
                        srcStride[i] = (int)CVPixelBufferGetBytesPerRowOfPlane(sourceBuffer, i);
                    }
                } else {
                    srcData[0] = (const uint8_t *)CVPixelBufferGetBaseAddress(sourceBuffer);
                    srcStride[0] = (int)CVPixelBufferGetBytesPerRow(sourceBuffer);
                }
                if (dstPlanar) {
                    size_t pc = CVPixelBufferGetPlaneCount(destinationBuffer);
                    for (size_t i = 0; i < pc && i < 4; i++) {
                        dstData[i] = (uint8_t *)CVPixelBufferGetBaseAddressOfPlane(destinationBuffer, i);
                        dstStride[i] = (int)CVPixelBufferGetBytesPerRowOfPlane(destinationBuffer, i);
                    }
                } else {
                    dstData[0] = (uint8_t *)CVPixelBufferGetBaseAddress(destinationBuffer);
                    dstStride[0] = (int)CVPixelBufferGetBytesPerRow(destinationBuffer);
                }
                if (!srcData[0] || !dstData[0]) {
                    status = kVTPixelTransferNotSupportedErr;
                } else {
                    sws_scale(session->sws, srcData, srcStride, 0, (int)srcH, dstData, dstStride);
                }
            }
        }
    }

    CVPixelBufferUnlockBaseAddress(destinationBuffer, 0);
    CVPixelBufferUnlockBaseAddress(sourceBuffer, kCVPixelBufferLock_ReadOnly);
    pthread_mutex_unlock(&session->lock);
    return status;
}

/* ========================================================================
 * Decoder Utility & Video Encoder List Functions
 * ======================================================================== */

Boolean VTIsHardwareDecodeSupported(CMVideoCodecType codecType) {
    (void)codecType;
    return false;
}

void VTRegisterSupplementalVideoDecoderIfAvailable(CMVideoCodecType codecType) {
    (void)codecType;
}

static CFDictionaryRef vt_make_encoder_entry(
    CMVideoCodecType codecType,
    CFStringRef encoderID,
    CFStringRef codecName,
    CFStringRef encoderName,
    CFStringRef displayName)
{
    int32_t ct = (int32_t)codecType;
    CFNumberRef ctNum = CFNumberCreate(kCFAllocatorDefault, kCFNumberSInt32Type, &ct);
    if (!ctNum) return NULL;
    const void *keys[7] = {
        kVTVideoEncoderList_CodecType,
        kVTVideoEncoderList_EncoderID,
        kVTVideoEncoderList_CodecName,
        kVTVideoEncoderList_EncoderName,
        kVTVideoEncoderList_DisplayName,
        kVTVideoEncoderList_IsHardwareAccelerated,
        kVTVideoEncoderList_SupportsFrameReordering
    };
    const void *vals[7] = {
        ctNum,
        encoderID,
        codecName,
        encoderName,
        displayName,
        kCFBooleanFalse,
        kCFBooleanFalse
    };
    CFDictionaryRef dict = CFDictionaryCreate(
        kCFAllocatorDefault, keys, vals, 7,
        &kCFTypeDictionaryKeyCallBacks, &kCFTypeDictionaryValueCallBacks);
    CFRelease(ctNum);
    return dict;
}

OSStatus VTCopyVideoEncoderList(
    CFDictionaryRef options,
    CFArrayRef *listOfVideoEncodersOut)
{
    (void)options;
    if (!listOfVideoEncodersOut) return kVTParameterErr;
    *listOfVideoEncodersOut = NULL;

    CFMutableArrayRef arr = CFArrayCreateMutable(kCFAllocatorDefault, 3, &kCFTypeArrayCallBacks);
    if (!arr) return kVTAllocationFailedErr;

    CFDictionaryRef eH264 = vt_make_encoder_entry(
        'avc1',
        CFSTR("org.edenos.videotoolbox.videoencoder.openh264"),
        CFSTR("H.264"),
        CFSTR("OpenH264 H.264"),
        CFSTR("H.264"));
    CFDictionaryRef eJpeg = vt_make_encoder_entry(
        'jpeg',
        CFSTR("org.edenos.videotoolbox.videoencoder.jpeg"),
        CFSTR("Photo - JPEG"),
        CFSTR("FFmpeg JPEG"),
        CFSTR("Photo - JPEG"));
    CFDictionaryRef eProRes = vt_make_encoder_entry(
        'apcn',
        CFSTR("org.edenos.videotoolbox.videoencoder.prores"),
        CFSTR("Apple ProRes 422"),
        CFSTR("FFmpeg ProRes 422"),
        CFSTR("Apple ProRes 422"));

    if (eH264) { CFArrayAppendValue(arr, eH264); CFRelease(eH264); }
    if (eJpeg) { CFArrayAppendValue(arr, eJpeg); CFRelease(eJpeg); }
    if (eProRes) { CFArrayAppendValue(arr, eProRes); CFRelease(eProRes); }

    *listOfVideoEncodersOut = arr;
    return noErr;
}

/* ========================================================================
 * VTSession Property APIs
 * ======================================================================== */

enum {
    VT_SESSION_KIND_UNKNOWN = 0,
    VT_SESSION_KIND_DECOMP  = 1,
    VT_SESSION_KIND_COMP    = 2,
    VT_SESSION_KIND_XFER    = 3
};

typedef struct {
    const CFStringRef *key;
    const CFStringRef *type;
    int readOnly;
    int serializable;
} vt_prop_spec_t;

static const vt_prop_spec_t g_vt_xfer_props[] = {
    { &kVTPixelTransferPropertyKey_ScalingMode, &kVTPropertyType_Enumeration, 0, 1 },
    { &kVTPixelTransferPropertyKey_DestinationCleanAperture, NULL, 0, 1 },
    { &kVTPixelTransferPropertyKey_DestinationPixelAspectRatio, NULL, 0, 1 },
    { &kVTPixelTransferPropertyKey_DownsamplingMode, &kVTPropertyType_Enumeration, 0, 1 },
    { &kVTPixelTransferPropertyKey_DestinationColorPrimaries, NULL, 0, 1 },
    { &kVTPixelTransferPropertyKey_DestinationTransferFunction, NULL, 0, 1 },
    { &kVTPixelTransferPropertyKey_DestinationICCProfile, NULL, 0, 1 },
    { &kVTPixelTransferPropertyKey_DestinationYCbCrMatrix, NULL, 0, 1 },
    { &kVTPixelTransferPropertyKey_RealTime, &kVTPropertyType_Boolean, 0, 1 }
};

static const vt_prop_spec_t g_vt_decomp_props[] = {
    { &kVTDecompressionPropertyKey_RealTime, &kVTPropertyType_Boolean, 0, 1 },
    { &kVTDecompressionPropertyKey_ThreadCount, &kVTPropertyType_Number, 0, 1 },
    { &kVTDecompressionPropertyKey_UsingHardwareAcceleratedVideoDecoder, &kVTPropertyType_Boolean, 1, 0 },
    { &kVTDecompressionPropertyKey_PixelBufferPool, NULL, 1, 0 },
    { &kVTDecompressionPropertyKey_DeinterlaceMode, &kVTPropertyType_Enumeration, 0, 1 },
    { &kVTDecompressionPropertyKey_FieldMode, &kVTPropertyType_Enumeration, 0, 1 }
};

static const vt_prop_spec_t g_vt_comp_props[] = {
    { &kVTCompressionPropertyKey_RealTime, &kVTPropertyType_Boolean, 0, 1 },
    { &kVTCompressionPropertyKey_AverageBitRate, &kVTPropertyType_Number, 0, 1 },
    { &kVTCompressionPropertyKey_MaxKeyFrameInterval, &kVTPropertyType_Number, 0, 1 },
    { &kVTCompressionPropertyKey_MaxKeyFrameIntervalDuration, &kVTPropertyType_Number, 0, 1 },
    { &kVTCompressionPropertyKey_ExpectedFrameRate, &kVTPropertyType_Number, 0, 1 },
    { &kVTCompressionPropertyKey_AllowFrameReordering, &kVTPropertyType_Boolean, 0, 1 },
    { &kVTCompressionPropertyKey_ProfileLevel, &kVTPropertyType_Enumeration, 0, 1 },
    { &kVTCompressionPropertyKey_H264EntropyMode, &kVTPropertyType_Enumeration, 0, 1 },
    { &kVTCompressionPropertyKey_Quality, &kVTPropertyType_Number, 0, 1 },
    { &kVTCompressionPropertyKey_ColorPrimaries, NULL, 0, 1 },
    { &kVTCompressionPropertyKey_MaxFrameDelayCount, &kVTPropertyType_Number, 0, 1 },
    { &kVTCompressionPropertyKey_TransferFunction, NULL, 0, 1 },
    { &kVTCompressionPropertyKey_UsingHardwareAcceleratedVideoEncoder, &kVTPropertyType_Boolean, 1, 0 },
    { &kVTCompressionPropertyKey_YCbCrMatrix, NULL, 0, 1 },
    { &kVTCompressionPropertyKey_BaseLayerFrameRateFraction, &kVTPropertyType_Number, 0, 1 },
    { &kVTCompressionPropertyKey_DataRateLimits, NULL, 0, 1 },
    { &kVTCompressionPropertyKey_EncoderID, NULL, 1, 0 },
    { &kVTCompressionPropertyKey_PrioritizeEncodingSpeedOverQuality, &kVTPropertyType_Boolean, 0, 1 }
};

static const vt_prop_spec_t *vt_session_prop_table(int kind, size_t *countOut) {
    if (kind == VT_SESSION_KIND_XFER) {
        *countOut = sizeof(g_vt_xfer_props) / sizeof(g_vt_xfer_props[0]);
        return g_vt_xfer_props;
    }
    if (kind == VT_SESSION_KIND_DECOMP) {
        *countOut = sizeof(g_vt_decomp_props) / sizeof(g_vt_decomp_props[0]);
        return g_vt_decomp_props;
    }
    if (kind == VT_SESSION_KIND_COMP) {
        *countOut = sizeof(g_vt_comp_props) / sizeof(g_vt_comp_props[0]);
        return g_vt_comp_props;
    }
    *countOut = 0;
    return NULL;
}

static const vt_prop_spec_t *vt_find_prop_spec(int kind, CFStringRef propertyKey) {
    size_t count = 0;
    const vt_prop_spec_t *tbl = vt_session_prop_table(kind, &count);
    for (size_t i = 0; i < count; i++) {
        if (CFEqual(propertyKey, *tbl[i].key)) return &tbl[i];
    }
    return NULL;
}

static CFMutableDictionaryRef vt_session_info(
    VTSessionRef session,
    pthread_mutex_t **outLock,
    int **outInvalidated,
    int *outKind)
{
    if (!session) return NULL;
    CFTypeID tid = CFGetTypeID(session);
    if (tid == VTDecompressionSessionGetTypeID()) {
        struct OpaqueVTDecompressionSession *s = (struct OpaqueVTDecompressionSession *)(uintptr_t)session;
        if (outLock) *outLock = &s->lock;
        if (outInvalidated) *outInvalidated = &s->invalidated;
        if (outKind) *outKind = VT_SESSION_KIND_DECOMP;
        return s->properties;
    }
    if (tid == VTCompressionSessionGetTypeID()) {
        struct OpaqueVTCompressionSession *s = (struct OpaqueVTCompressionSession *)(uintptr_t)session;
        if (outLock) *outLock = &s->lock;
        if (outInvalidated) *outInvalidated = &s->invalidated;
        if (outKind) *outKind = VT_SESSION_KIND_COMP;
        return s->properties;
    }
    if (tid == VTPixelTransferSessionGetTypeID()) {
        struct OpaqueVTPixelTransferSession *s = (struct OpaqueVTPixelTransferSession *)(uintptr_t)session;
        if (outLock) *outLock = &s->lock;
        if (outInvalidated) *outInvalidated = &s->invalidated;
        if (outKind) *outKind = VT_SESSION_KIND_XFER;
        return s->properties;
    }
    return NULL;
}

OSStatus VTSessionSetProperty(VTSessionRef session, CFStringRef propertyKey, CFTypeRef propertyValue) {
    if (!session || !propertyKey) return kVTParameterErr;
    pthread_mutex_t *lk = NULL;
    int *inv = NULL;
    int kind = VT_SESSION_KIND_UNKNOWN;
    CFMutableDictionaryRef props = vt_session_info(session, &lk, &inv, &kind);
    if (!props || !lk || !inv) return kVTInvalidSessionErr;

    pthread_mutex_lock(lk);
    if (*inv) {
        pthread_mutex_unlock(lk);
        return kVTInvalidSessionErr;
    }
    const vt_prop_spec_t *spec = vt_find_prop_spec(kind, propertyKey);
    if (!spec) {
        pthread_mutex_unlock(lk);
        return kVTPropertyNotSupportedErr;
    }
    if (spec->readOnly) {
        pthread_mutex_unlock(lk);
        return kVTPropertyReadOnlyErr;
    }
    if (propertyValue) CFDictionarySetValue(props, propertyKey, propertyValue);
    else CFDictionaryRemoveValue(props, propertyKey);
    pthread_mutex_unlock(lk);
    return noErr;
}

OSStatus VTSessionCopyProperty(VTSessionRef session, CFStringRef propertyKey, CFAllocatorRef allocator, void *propertyValueOut) {
    (void)allocator;
    if (!session || !propertyKey || !propertyValueOut) return kVTParameterErr;
    *(CFTypeRef *)propertyValueOut = NULL;

    pthread_mutex_t *lk = NULL;
    int *inv = NULL;
    int kind = VT_SESSION_KIND_UNKNOWN;
    CFMutableDictionaryRef props = vt_session_info(session, &lk, &inv, &kind);
    if (!props || !lk || !inv) return kVTInvalidSessionErr;

    pthread_mutex_lock(lk);
    if (*inv) {
        pthread_mutex_unlock(lk);
        return kVTInvalidSessionErr;
    }
    if (kind == VT_SESSION_KIND_DECOMP) {
        struct OpaqueVTDecompressionSession *s = (struct OpaqueVTDecompressionSession *)(uintptr_t)session;
        if (CFEqual(propertyKey, kVTDecompressionPropertyKey_UsingHardwareAcceleratedVideoDecoder)) {
            *(CFTypeRef *)propertyValueOut = s->useVulkanHW ? kCFBooleanTrue : kCFBooleanFalse;
            pthread_mutex_unlock(lk);
            return noErr;
        }
        if (CFEqual(propertyKey, kVTDecompressionPropertyKey_PixelBufferPool)) {
            *(CFTypeRef *)propertyValueOut = s->pool ? CFRetain(s->pool) : NULL;
            pthread_mutex_unlock(lk);
            return noErr;
        }
    } else if (kind == VT_SESSION_KIND_COMP) {
        struct OpaqueVTCompressionSession *s = (struct OpaqueVTCompressionSession *)(uintptr_t)session;
        if (CFEqual(propertyKey, kVTCompressionPropertyKey_UsingHardwareAcceleratedVideoEncoder)) {
            *(CFTypeRef *)propertyValueOut = kCFBooleanFalse;
            pthread_mutex_unlock(lk);
            return noErr;
        }
        if (CFEqual(propertyKey, kVTCompressionPropertyKey_EncoderID)) {
            CFStringRef eid = (s->codecType == 'avc1')
                ? CFSTR("org.edenos.videotoolbox.videoencoder.openh264")
                : (s->codecType == 'jpeg')
                    ? CFSTR("org.edenos.videotoolbox.videoencoder.jpeg")
                    : CFSTR("org.edenos.videotoolbox.videoencoder.prores");
            *(CFTypeRef *)propertyValueOut = CFRetain(eid);
            pthread_mutex_unlock(lk);
            return noErr;
        }
    }

    const vt_prop_spec_t *spec = vt_find_prop_spec(kind, propertyKey);
    if (!spec) {
        pthread_mutex_unlock(lk);
        return kVTPropertyNotSupportedErr;
    }
    CFTypeRef v = CFDictionaryGetValue(props, propertyKey);
    if (!v && kind == VT_SESSION_KIND_XFER) {
        if (CFEqual(propertyKey, kVTPixelTransferPropertyKey_ScalingMode)) {
            v = kVTScalingMode_Normal;
        } else if (CFEqual(propertyKey, kVTPixelTransferPropertyKey_DownsamplingMode)) {
            v = kVTDownsamplingMode_Decimate;
        }
    }
    if (v) *(CFTypeRef *)propertyValueOut = CFRetain(v);
    pthread_mutex_unlock(lk);
    return noErr;
}

OSStatus VTSessionSetProperties(VTSessionRef session, CFDictionaryRef propertyDictionary) {
    if (!session || !propertyDictionary) return kVTParameterErr;
    pthread_mutex_t *lk = NULL;
    int *inv = NULL;
    int kind = VT_SESSION_KIND_UNKNOWN;
    CFMutableDictionaryRef props = vt_session_info(session, &lk, &inv, &kind);
    if (!props || !lk || !inv) return kVTInvalidSessionErr;
    pthread_mutex_lock(lk);
    int isInv = *inv;
    pthread_mutex_unlock(lk);
    if (isInv) return kVTInvalidSessionErr;

    CFIndex n = CFDictionaryGetCount(propertyDictionary);
    if (n <= 0) return noErr;
    const void **keys = (const void **)malloc((size_t)n * sizeof(void *));
    const void **vals = (const void **)malloc((size_t)n * sizeof(void *));
    if (!keys || !vals) { free(keys); free(vals); return kVTAllocationFailedErr; }
    CFDictionaryGetKeysAndValues(propertyDictionary, keys, vals);
    OSStatus firstErr = noErr;
    for (CFIndex i = 0; i < n; i++) {
        OSStatus st = VTSessionSetProperty(session, (CFStringRef)keys[i], (CFTypeRef)vals[i]);
        if (st != noErr && firstErr == noErr) firstErr = st;
    }
    free(keys);
    free(vals);
    return firstErr;
}

OSStatus VTSessionCopySupportedPropertyDictionary(VTSessionRef session, CFDictionaryRef *supportedPropertyDictionaryOut) {
    if (!session || !supportedPropertyDictionaryOut) return kVTParameterErr;
    *supportedPropertyDictionaryOut = NULL;

    pthread_mutex_t *lk = NULL;
    int *inv = NULL;
    int kind = VT_SESSION_KIND_UNKNOWN;
    CFMutableDictionaryRef props = vt_session_info(session, &lk, &inv, &kind);
    if (!props || !lk || !inv) return kVTInvalidSessionErr;

    pthread_mutex_lock(lk);
    int isInv = *inv;
    pthread_mutex_unlock(lk);
    if (isInv) return kVTInvalidSessionErr;

    size_t count = 0;
    const vt_prop_spec_t *tbl = vt_session_prop_table(kind, &count);
    CFMutableDictionaryRef dict = CFDictionaryCreateMutable(
        kCFAllocatorDefault, (CFIndex)count,
        &kCFTypeDictionaryKeyCallBacks, &kCFTypeDictionaryValueCallBacks);
    if (!dict) return kVTAllocationFailedErr;

    for (size_t i = 0; i < count; i++) {
        CFMutableDictionaryRef meta = CFDictionaryCreateMutable(
            kCFAllocatorDefault, 3,
            &kCFTypeDictionaryKeyCallBacks, &kCFTypeDictionaryValueCallBacks);
        if (!meta) continue;
        if (tbl[i].type) {
            CFDictionarySetValue(meta, kVTPropertyTypeKey, *tbl[i].type);
        }
        CFDictionarySetValue(meta, kVTPropertyReadWriteStatusKey,
                             tbl[i].readOnly ? kVTPropertyReadWriteStatus_ReadOnly
                                             : kVTPropertyReadWriteStatus_ReadWrite);
        CFDictionarySetValue(meta, kVTPropertyShouldBeSerializedKey,
                             tbl[i].serializable ? kCFBooleanTrue : kCFBooleanFalse);
        CFDictionarySetValue(dict, *tbl[i].key, meta);
        CFRelease(meta);
    }

    *supportedPropertyDictionaryOut = dict;
    return noErr;
}

OSStatus VTSessionCopySerializableProperties(VTSessionRef session, CFAllocatorRef allocator, CFDictionaryRef *dictionaryOut) {
    if (!session || !dictionaryOut) return kVTParameterErr;
    *dictionaryOut = NULL;
    pthread_mutex_t *lk = NULL;
    int *inv = NULL;
    int kind = VT_SESSION_KIND_UNKNOWN;
    CFMutableDictionaryRef props = vt_session_info(session, &lk, &inv, &kind);
    if (!props || !lk || !inv) return kVTInvalidSessionErr;
    pthread_mutex_lock(lk);
    if (*inv) {
        pthread_mutex_unlock(lk);
        return kVTInvalidSessionErr;
    }
    *dictionaryOut = CFDictionaryCreateCopy(allocator ? allocator : kCFAllocatorDefault, props);
    pthread_mutex_unlock(lk);
    return *dictionaryOut ? noErr : kVTAllocationFailedErr;
}
