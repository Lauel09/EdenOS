/* SPDX-License-Identifier: MPL-2.0 */
#include <CoreMedia/CMFormatDescription.h>
#include <CoreVideo/CVPixelBuffer.h>
#include <CoreFoundation/CFRuntime.h>
#include <pthread.h>
#include <stdlib.h>
#include <string.h>

extern void _CMRemoveAllAttachmentsForBearer(CFTypeRef target);

const CFStringRef kCMFormatDescriptionExtension_SampleDescriptionExtensionAtoms =
    CFSTR("SampleDescriptionExtensionAtoms");
const CFStringRef kCMFormatDescriptionExtension_Depth = CFSTR("Depth");
const CFStringRef kCMFormatDescriptionExtension_FormatName = CFSTR("FormatName");
const CFStringRef kCMFormatDescriptionExtension_FullRangeVideo = CFSTR("FullRangeVideo");

const CFStringRef kCMFormatDescriptionColorPrimaries_DCI_P3 = CFSTR("DCI_P3");
const CFStringRef kCMFormatDescriptionColorPrimaries_ITU_R_2020 = CFSTR("ITU_R_2020");
const CFStringRef kCMFormatDescriptionColorPrimaries_P3_D65 = CFSTR("P3_D65");

const CFStringRef kCMFormatDescriptionTransferFunction_ITU_R_2020 = CFSTR("ITU_R_2020");
const CFStringRef kCMFormatDescriptionTransferFunction_ITU_R_2100_HLG = CFSTR("ITU_R_2100_HLG");
const CFStringRef kCMFormatDescriptionTransferFunction_Linear = CFSTR("Linear");
const CFStringRef kCMFormatDescriptionTransferFunction_SMPTE_ST_2084_PQ = CFSTR("SMPTE_ST_2084_PQ");
const CFStringRef kCMFormatDescriptionTransferFunction_SMPTE_ST_428_1 = CFSTR("SMPTE_ST_428_1");
const CFStringRef kCMFormatDescriptionTransferFunction_sRGB = CFSTR("IEC_sRGB");

const CFStringRef kCMFormatDescriptionYCbCrMatrix_ITU_R_2020 = CFSTR("ITU_R_2020");

const CFStringRef kCMMetadataBaseDataType_RawData = CFSTR("com.apple.metadata.datatype.raw-data");

struct opaqueCMFormatDescription {
    CFRuntimeBase _base;
    CMMediaType media_type;
    FourCharCode media_subtype;
    CFDictionaryRef extensions;

    /* Audio */
    bool has_asbd;
    AudioStreamBasicDescription asbd;
    void *channel_layout;
    size_t channel_layout_size;
    void *magic_cookie;
    size_t magic_cookie_size;

    /* Video */
    CMVideoDimensions dimensions;
    uint8_t **param_sets;
    size_t *param_set_sizes;
    size_t param_set_count;
    int nal_unit_header_length;
};

static pthread_once_t g_fd_once = PTHREAD_ONCE_INIT;
static CFTypeID g_fd_type_id = _kCFRuntimeNotATypeID;

static void fd_free_param_sets(struct opaqueCMFormatDescription *fd) {
    if (fd->param_sets) {
        for (size_t i = 0; i < fd->param_set_count; i++) {
            free(fd->param_sets[i]);
        }
        free(fd->param_sets);
    }
    free(fd->param_set_sizes);
    fd->param_sets = NULL;
    fd->param_set_sizes = NULL;
    fd->param_set_count = 0;
    fd->nal_unit_header_length = 0;
}

static void fd_finalize(CFTypeRef cf) {
    struct opaqueCMFormatDescription *fd = (struct opaqueCMFormatDescription *)(uintptr_t)cf;
    _CMRemoveAllAttachmentsForBearer(cf);
    if (fd->extensions) CFRelease(fd->extensions);
    free(fd->channel_layout);
    free(fd->magic_cookie);
    fd_free_param_sets(fd);
}

static Boolean fd_equal(CFTypeRef cf1, CFTypeRef cf2) {
    return CMFormatDescriptionEqual((CMFormatDescriptionRef)cf1, (CMFormatDescriptionRef)cf2);
}

static const CFRuntimeClass g_fd_class = {
    0, "CMFormatDescription", NULL, NULL, fd_finalize, fd_equal, NULL, NULL, NULL
};

static void fd_init_type(void) {
    g_fd_type_id = _CFRuntimeRegisterClass(&g_fd_class);
}

CFTypeID CMFormatDescriptionGetTypeID(void) {
    pthread_once(&g_fd_once, fd_init_type);
    return g_fd_type_id;
}

/* --- Minimal RBSP bitstream reader for H.264 / HEVC SPS dimension parsing --- */

typedef struct {
    const uint8_t *data;
    size_t size;
    size_t bit_pos;
} CMBitReader;

static size_t cm_strip_epb(const uint8_t *src, size_t src_len, uint8_t *dst, size_t dst_cap) {
    size_t out = 0;
    for (size_t i = 0; i < src_len && out < dst_cap; i++) {
        if (i + 2 < src_len && src[i] == 0x00 && src[i + 1] == 0x00 && src[i + 2] == 0x03) {
            if (out + 2 <= dst_cap) {
                dst[out++] = 0x00;
                dst[out++] = 0x00;
            }
            i += 2;
        } else {
            dst[out++] = src[i];
        }
    }
    return out;
}

static uint32_t br_read_bits(CMBitReader *br, int n) {
    uint32_t val = 0;
    for (int i = 0; i < n; i++) {
        if (br->bit_pos >= br->size * 8) return 0;
        size_t byte_idx = br->bit_pos >> 3;
        int bit_idx = 7 - (int)(br->bit_pos & 7);
        val = (val << 1) | ((br->data[byte_idx] >> bit_idx) & 1U);
        br->bit_pos++;
    }
    return val;
}

static uint32_t br_read_ue(CMBitReader *br) {
    int zeros = 0;
    while (br->bit_pos < br->size * 8 && br_read_bits(br, 1) == 0 && zeros < 31) {
        zeros++;
    }
    if (zeros == 0) return 0;
    uint32_t rest = br_read_bits(br, zeros);
    return ((1U << zeros) - 1U) + rest;
}

static int32_t br_read_se(CMBitReader *br) {
    uint32_t ue = br_read_ue(br);
    int32_t mag = (int32_t)((ue + 1U) >> 1);
    return (ue & 1U) ? mag : -mag;
}

static void h264_skip_scaling_list(CMBitReader *br, int size) {
    int last_scale = 8;
    int next_scale = 8;
    for (int j = 0; j < size; j++) {
        if (next_scale != 0) {
            int32_t delta = br_read_se(br);
            next_scale = (last_scale + delta + 256) % 256;
        }
        last_scale = (next_scale == 0) ? last_scale : next_scale;
    }
}

static bool cm_parse_h264_sps_dims(const uint8_t *nal, size_t len, int32_t *w_out, int32_t *h_out) {
    if (!nal || len < 4) return false;
    if ((nal[0] & 0x1F) != 7) return false;

    uint8_t rbsp[512];
    size_t rbsp_len = cm_strip_epb(nal + 1, len - 1, rbsp, sizeof(rbsp));
    if (rbsp_len < 3) return false;

    CMBitReader br = { rbsp, rbsp_len, 0 };
    uint32_t profile_idc = br_read_bits(&br, 8);
    (void)br_read_bits(&br, 8); /* constraint flags */
    (void)br_read_bits(&br, 8); /* level_idc */
    (void)br_read_ue(&br);      /* seq_parameter_set_id */

    uint32_t chroma_format_idc = 1;
    uint32_t separate_colour_plane_flag = 0;
    if (profile_idc == 100 || profile_idc == 110 || profile_idc == 122 || profile_idc == 244 ||
        profile_idc == 44 || profile_idc == 83 || profile_idc == 86 || profile_idc == 118 ||
        profile_idc == 128 || profile_idc == 138 || profile_idc == 139 || profile_idc == 134 ||
        profile_idc == 135) {
        chroma_format_idc = br_read_ue(&br);
        if (chroma_format_idc == 3) {
            separate_colour_plane_flag = br_read_bits(&br, 1);
        }
        (void)br_read_ue(&br); /* bit_depth_luma_minus8 */
        (void)br_read_ue(&br); /* bit_depth_chroma_minus8 */
        (void)br_read_bits(&br, 1); /* qpprime_y_zero_transform_bypass_flag */
        if (br_read_bits(&br, 1)) {
            int count = (chroma_format_idc != 3) ? 8 : 12;
            for (int i = 0; i < count; i++) {
                if (br_read_bits(&br, 1)) {
                    h264_skip_scaling_list(&br, i < 6 ? 16 : 64);
                }
            }
        }
    }

    (void)br_read_ue(&br); /* log2_max_frame_num_minus4 */
    uint32_t poc_type = br_read_ue(&br);
    if (poc_type == 0) {
        (void)br_read_ue(&br);
    } else if (poc_type == 1) {
        (void)br_read_bits(&br, 1);
        (void)br_read_se(&br);
        (void)br_read_se(&br);
        uint32_t num_ref = br_read_ue(&br);
        for (uint32_t i = 0; i < num_ref && i < 256; i++) {
            (void)br_read_se(&br);
        }
    }
    (void)br_read_ue(&br);      /* max_num_ref_frames */
    (void)br_read_bits(&br, 1); /* gaps_in_frame_num_value_allowed_flag */

    uint32_t width_mbs = br_read_ue(&br) + 1;
    uint32_t height_map_units = br_read_ue(&br) + 1;
    uint32_t frame_mbs_only = br_read_bits(&br, 1);
    if (!frame_mbs_only) {
        (void)br_read_bits(&br, 1); /* mb_adaptive_frame_field_flag */
    }
    (void)br_read_bits(&br, 1); /* direct_8x8_inference_flag */

    uint32_t crop_left = 0, crop_right = 0, crop_top = 0, crop_bottom = 0;
    if (br_read_bits(&br, 1)) {
        crop_left = br_read_ue(&br);
        crop_right = br_read_ue(&br);
        crop_top = br_read_ue(&br);
        crop_bottom = br_read_ue(&br);
    }

    int32_t sub_w = 1, sub_h = 1;
    if (separate_colour_plane_flag == 0) {
        if (chroma_format_idc == 1) {
            sub_w = 2;
            sub_h = 2;
        } else if (chroma_format_idc == 2) {
            sub_w = 2;
            sub_h = 1;
        }
    }
    int32_t crop_unit_x = sub_w;
    int32_t crop_unit_y = sub_h * (int32_t)(2 - frame_mbs_only);

    int32_t w = (int32_t)(width_mbs * 16) - (int32_t)(crop_left + crop_right) * crop_unit_x;
    int32_t h = (int32_t)((2 - frame_mbs_only) * height_map_units * 16) -
                (int32_t)(crop_top + crop_bottom) * crop_unit_y;
    if (w <= 0 || h <= 0) return false;
    *w_out = w;
    *h_out = h;
    return true;
}

static bool cm_parse_hevc_sps_dims(const uint8_t *nal, size_t len, int32_t *w_out, int32_t *h_out) {
    if (!nal || len < 15) return false;
    if (((nal[0] >> 1) & 0x3F) != 33) return false;

    uint8_t rbsp[512];
    size_t rbsp_len = cm_strip_epb(nal + 2, len - 2, rbsp, sizeof(rbsp));
    if (rbsp_len < 14) return false;

    CMBitReader br = { rbsp, rbsp_len, 0 };
    (void)br_read_bits(&br, 4); /* sps_video_parameter_set_id */
    uint32_t max_sub_layers_minus1 = br_read_bits(&br, 3);
    (void)br_read_bits(&br, 1); /* sps_temporal_id_nesting_flag */

    /* profile_tier_level(1, max_sub_layers_minus1) */
    br.bit_pos += 96; /* 11 bytes general profile/constraint + 1 byte general_level_idc */
    uint8_t sub_prof[8] = { 0 };
    uint8_t sub_lvl[8] = { 0 };
    for (uint32_t i = 0; i < max_sub_layers_minus1 && i < 8; i++) {
        sub_prof[i] = (uint8_t)br_read_bits(&br, 1);
        sub_lvl[i] = (uint8_t)br_read_bits(&br, 1);
    }
    if (max_sub_layers_minus1 > 0) {
        for (uint32_t i = max_sub_layers_minus1; i < 8; i++) {
            br.bit_pos += 2;
        }
    }
    for (uint32_t i = 0; i < max_sub_layers_minus1 && i < 8; i++) {
        if (sub_prof[i]) br.bit_pos += 88;
        if (sub_lvl[i]) br.bit_pos += 8;
    }

    (void)br_read_ue(&br); /* sps_seq_parameter_set_id */
    uint32_t chroma_format_idc = br_read_ue(&br);
    if (chroma_format_idc == 3) {
        (void)br_read_bits(&br, 1); /* separate_colour_plane_flag */
    }
    uint32_t w = br_read_ue(&br);
    uint32_t h = br_read_ue(&br);
    if (br_read_bits(&br, 1)) {
        uint32_t left = br_read_ue(&br);
        uint32_t right = br_read_ue(&br);
        uint32_t top = br_read_ue(&br);
        uint32_t bottom = br_read_ue(&br);
        uint32_t sub_w = (chroma_format_idc == 1 || chroma_format_idc == 2) ? 2 : 1;
        uint32_t sub_h = (chroma_format_idc == 1) ? 2 : 1;
        uint32_t dx = sub_w * (left + right);
        uint32_t dy = sub_h * (top + bottom);
        if (w > dx) w -= dx;
        if (h > dy) h -= dy;
    }
    if (w == 0 || h == 0) return false;
    *w_out = (int32_t)w;
    *h_out = (int32_t)h;
    return true;
}

static OSStatus fd_store_param_sets(
    struct opaqueCMFormatDescription *fd,
    size_t count,
    const uint8_t *const *ptrs,
    const size_t *sizes,
    int nal_len)
{
    fd_free_param_sets(fd);
    if (count == 0) return noErr;
    fd->param_sets = (uint8_t **)calloc(count, sizeof(uint8_t *));
    fd->param_set_sizes = (size_t *)calloc(count, sizeof(size_t));
    if (!fd->param_sets || !fd->param_set_sizes) {
        fd_free_param_sets(fd);
        return kCMFormatDescriptionError_AllocationFailed;
    }
    for (size_t i = 0; i < count; i++) {
        if (!ptrs[i] || sizes[i] == 0) {
            fd_free_param_sets(fd);
            return kCMFormatDescriptionError_InvalidParameter;
        }
        fd->param_sets[i] = (uint8_t *)malloc(sizes[i]);
        if (!fd->param_sets[i]) {
            fd_free_param_sets(fd);
            return kCMFormatDescriptionError_AllocationFailed;
        }
        memcpy(fd->param_sets[i], ptrs[i], sizes[i]);
        fd->param_set_sizes[i] = sizes[i];
        fd->param_set_count = i + 1;
    }
    fd->nal_unit_header_length = nal_len;
    return noErr;
}

static void fd_parse_avcc_atom(struct opaqueCMFormatDescription *fd, CFDataRef avcc) {
    if (!avcc) return;
    CFIndex len = CFDataGetLength(avcc);
    if (len < 7) return;
    const uint8_t *b = CFDataGetBytePtr(avcc);
    int nal_len = (int)((b[4] & 0x03) + 1);
    size_t pos = 5;

    size_t cap = 8;
    const uint8_t **ptrs = (const uint8_t **)malloc(cap * sizeof(uint8_t *));
    size_t *sizes = (size_t *)malloc(cap * sizeof(size_t));
    size_t count = 0;
    if (!ptrs || !sizes) {
        free(ptrs);
        free(sizes);
        return;
    }

    size_t num_sps = b[pos++] & 0x1F;
    for (size_t i = 0; i < num_sps && pos + 2 <= (size_t)len; i++) {
        size_t nlen = ((size_t)b[pos] << 8) | b[pos + 1];
        pos += 2;
        if (pos + nlen > (size_t)len) break;
        if (count == cap) {
            cap *= 2;
            const uint8_t **np = (const uint8_t **)realloc(ptrs, cap * sizeof(uint8_t *));
            size_t *ns = (size_t *)realloc(sizes, cap * sizeof(size_t));
            if (!np || !ns) { free(np ? np : ptrs); free(ns ? ns : sizes); return; }
            ptrs = np;
            sizes = ns;
        }
        ptrs[count] = b + pos;
        sizes[count] = nlen;
        count++;
        pos += nlen;
    }

    if (pos < (size_t)len) {
        size_t num_pps = b[pos++];
        for (size_t i = 0; i < num_pps && pos + 2 <= (size_t)len; i++) {
            size_t nlen = ((size_t)b[pos] << 8) | b[pos + 1];
            pos += 2;
            if (pos + nlen > (size_t)len) break;
            if (count == cap) {
                cap *= 2;
                const uint8_t **np = (const uint8_t **)realloc(ptrs, cap * sizeof(uint8_t *));
                size_t *ns = (size_t *)realloc(sizes, cap * sizeof(size_t));
                if (!np || !ns) { free(np ? np : ptrs); free(ns ? ns : sizes); return; }
                ptrs = np;
                sizes = ns;
            }
            ptrs[count] = b + pos;
            sizes[count] = nlen;
            count++;
            pos += nlen;
        }
    }

    if (count > 0) {
        (void)fd_store_param_sets(fd, count, ptrs, sizes, nal_len);
    }
    free(ptrs);
    free(sizes);
}

static void fd_parse_hvcc_atom(struct opaqueCMFormatDescription *fd, CFDataRef hvcc) {
    if (!hvcc) return;
    CFIndex len = CFDataGetLength(hvcc);
    if (len < 23) return;
    const uint8_t *b = CFDataGetBytePtr(hvcc);
    int nal_len = (int)((b[21] & 0x03) + 1);
    size_t num_arrays = b[22];
    size_t pos = 23;

    size_t cap = 8;
    const uint8_t **ptrs = (const uint8_t **)malloc(cap * sizeof(uint8_t *));
    size_t *sizes = (size_t *)malloc(cap * sizeof(size_t));
    size_t count = 0;
    if (!ptrs || !sizes) {
        free(ptrs);
        free(sizes);
        return;
    }

    for (size_t a = 0; a < num_arrays && pos + 3 <= (size_t)len; a++) {
        pos++; /* array_completeness | nal_unit_type */
        size_t num_nalus = ((size_t)b[pos] << 8) | b[pos + 1];
        pos += 2;
        for (size_t i = 0; i < num_nalus && pos + 2 <= (size_t)len; i++) {
            size_t nlen = ((size_t)b[pos] << 8) | b[pos + 1];
            pos += 2;
            if (pos + nlen > (size_t)len) break;
            if (count == cap) {
                cap *= 2;
                const uint8_t **np = (const uint8_t **)realloc(ptrs, cap * sizeof(uint8_t *));
                size_t *ns = (size_t *)realloc(sizes, cap * sizeof(size_t));
                if (!np || !ns) { free(np ? np : ptrs); free(ns ? ns : sizes); return; }
                ptrs = np;
                sizes = ns;
            }
            ptrs[count] = b + pos;
            sizes[count] = nlen;
            count++;
            pos += nlen;
        }
    }

    if (count > 0) {
        (void)fd_store_param_sets(fd, count, ptrs, sizes, nal_len);
    }
    free(ptrs);
    free(sizes);
}

static struct opaqueCMFormatDescription *fd_alloc(
    CFAllocatorRef allocator,
    CMMediaType mediaType,
    FourCharCode mediaSubType,
    CFDictionaryRef extensions)
{
    CFAllocatorRef alloc = allocator ? allocator : kCFAllocatorDefault;
    struct opaqueCMFormatDescription *fd =
        (struct opaqueCMFormatDescription *)(uintptr_t)_CFRuntimeCreateInstance(
            alloc, CMFormatDescriptionGetTypeID(),
            sizeof(struct opaqueCMFormatDescription) - sizeof(CFRuntimeBase), NULL);
    if (!fd) return NULL;
    fd->media_type = mediaType;
    fd->media_subtype = mediaSubType;
    fd->extensions = extensions ? CFDictionaryCreateCopy(alloc, extensions) : NULL;
    fd->has_asbd = false;
    memset(&fd->asbd, 0, sizeof(fd->asbd));
    fd->channel_layout = NULL;
    fd->channel_layout_size = 0;
    fd->magic_cookie = NULL;
    fd->magic_cookie_size = 0;
    fd->dimensions.width = 0;
    fd->dimensions.height = 0;
    fd->param_sets = NULL;
    fd->param_set_sizes = NULL;
    fd->param_set_count = 0;
    fd->nal_unit_header_length = 0;
    return fd;
}

OSStatus CMFormatDescriptionCreate(
    CFAllocatorRef allocator,
    CMMediaType mediaType,
    FourCharCode mediaSubType,
    CFDictionaryRef extensions,
    CMFormatDescriptionRef *formatDescriptionOut)
{
    if (!formatDescriptionOut) return kCMFormatDescriptionError_InvalidParameter;
    *formatDescriptionOut = NULL;
    struct opaqueCMFormatDescription *fd = fd_alloc(allocator, mediaType, mediaSubType, extensions);
    if (!fd) return kCMFormatDescriptionError_AllocationFailed;
    *formatDescriptionOut = fd;
    return noErr;
}

OSStatus CMAudioFormatDescriptionCreate(
    CFAllocatorRef allocator,
    const AudioStreamBasicDescription *asbd,
    size_t layoutSize,
    const AudioChannelLayout *layout,
    size_t magicCookieSize,
    const void *magicCookie,
    CFDictionaryRef extensions,
    CMAudioFormatDescriptionRef *formatDescriptionOut)
{
    if (!asbd || !formatDescriptionOut) return kCMFormatDescriptionError_InvalidParameter;
    *formatDescriptionOut = NULL;

    struct opaqueCMFormatDescription *fd = fd_alloc(allocator, kCMMediaType_Audio, asbd->mFormatID, extensions);
    if (!fd) return kCMFormatDescriptionError_AllocationFailed;

    fd->has_asbd = true;
    fd->asbd = *asbd;
    if (layout && layoutSize > 0) {
        fd->channel_layout = malloc(layoutSize);
        if (!fd->channel_layout) { CFRelease(fd); return kCMFormatDescriptionError_AllocationFailed; }
        memcpy(fd->channel_layout, layout, layoutSize);
        fd->channel_layout_size = layoutSize;
    }
    if (magicCookie && magicCookieSize > 0) {
        fd->magic_cookie = malloc(magicCookieSize);
        if (!fd->magic_cookie) { CFRelease(fd); return kCMFormatDescriptionError_AllocationFailed; }
        memcpy(fd->magic_cookie, magicCookie, magicCookieSize);
        fd->magic_cookie_size = magicCookieSize;
    }
    *formatDescriptionOut = fd;
    return noErr;
}

const AudioStreamBasicDescription *CMAudioFormatDescriptionGetStreamBasicDescription(
    CMAudioFormatDescriptionRef desc)
{
    if (!desc || !desc->has_asbd) return NULL;
    return &desc->asbd;
}

OSStatus CMVideoFormatDescriptionCreate(
    CFAllocatorRef allocator,
    CMVideoCodecType codecType,
    int32_t width,
    int32_t height,
    CFDictionaryRef extensions,
    CMVideoFormatDescriptionRef *formatDescriptionOut)
{
    if (!formatDescriptionOut || width <= 0 || height <= 0) {
        return kCMFormatDescriptionError_InvalidParameter;
    }
    *formatDescriptionOut = NULL;
    struct opaqueCMFormatDescription *fd = fd_alloc(allocator, kCMMediaType_Video, codecType, extensions);
    if (!fd) return kCMFormatDescriptionError_AllocationFailed;
    fd->dimensions.width = width;
    fd->dimensions.height = height;

    if (fd->extensions) {
        CFTypeRef atoms_val = CFDictionaryGetValue(
            fd->extensions, kCMFormatDescriptionExtension_SampleDescriptionExtensionAtoms);
        if (atoms_val && CFGetTypeID(atoms_val) == CFDictionaryGetTypeID()) {
            CFDictionaryRef atoms = (CFDictionaryRef)atoms_val;
            if (codecType == kCMVideoCodecType_H264) {
                CFTypeRef avcc = CFDictionaryGetValue(atoms, CFSTR("avcC"));
                if (avcc && CFGetTypeID(avcc) == CFDataGetTypeID()) {
                    fd_parse_avcc_atom(fd, (CFDataRef)avcc);
                }
            } else if (codecType == kCMVideoCodecType_HEVC || codecType == 'hev1') {
                CFTypeRef hvcc = CFDictionaryGetValue(atoms, CFSTR("hvcC"));
                if (hvcc && CFGetTypeID(hvcc) == CFDataGetTypeID()) {
                    fd_parse_hvcc_atom(fd, (CFDataRef)hvcc);
                }
            }
        }
    }

    *formatDescriptionOut = fd;
    return noErr;
}

OSStatus CMVideoFormatDescriptionCreateForImageBuffer(
    CFAllocatorRef allocator,
    CVImageBufferRef imageBuffer,
    CMVideoFormatDescriptionRef *formatDescriptionOut)
{
    if (!imageBuffer || !formatDescriptionOut) {
        return kCMFormatDescriptionError_InvalidParameter;
    }
    *formatDescriptionOut = NULL;
    CVPixelBufferRef pb = (CVPixelBufferRef)imageBuffer;
    size_t w = CVPixelBufferGetWidth(pb);
    size_t h = CVPixelBufferGetHeight(pb);
    OSType pf = CVPixelBufferGetPixelFormatType(pb);
    if (w == 0 || h == 0) return kCMFormatDescriptionError_InvalidParameter;
    return CMVideoFormatDescriptionCreate(allocator, pf, (int32_t)w, (int32_t)h, NULL, formatDescriptionOut);
}

static CFDictionaryRef fd_build_ext_with_atom(
    CFAllocatorRef alloc,
    CFDictionaryRef base_ext,
    CFStringRef atom_key,
    const uint8_t *atom_bytes,
    size_t atom_len)
{
    CFDataRef atom_data = CFDataCreate(alloc, atom_bytes, (CFIndex)atom_len);
    if (!atom_data) return NULL;

    CFMutableDictionaryRef ext = base_ext
        ? CFDictionaryCreateMutableCopy(alloc, 0, base_ext)
        : CFDictionaryCreateMutable(alloc, 1, &kCFTypeDictionaryKeyCallBacks, &kCFTypeDictionaryValueCallBacks);
    if (!ext) {
        CFRelease(atom_data);
        return NULL;
    }

    CFMutableDictionaryRef atoms = NULL;
    CFTypeRef existing = CFDictionaryGetValue(ext, kCMFormatDescriptionExtension_SampleDescriptionExtensionAtoms);
    if (existing && CFGetTypeID(existing) == CFDictionaryGetTypeID()) {
        atoms = CFDictionaryCreateMutableCopy(alloc, 0, (CFDictionaryRef)existing);
    } else {
        atoms = CFDictionaryCreateMutable(alloc, 1, &kCFTypeDictionaryKeyCallBacks, &kCFTypeDictionaryValueCallBacks);
    }
    if (!atoms) {
        CFRelease(atom_data);
        CFRelease(ext);
        return NULL;
    }

    CFDictionarySetValue(atoms, atom_key, atom_data);
    CFDictionarySetValue(ext, kCMFormatDescriptionExtension_SampleDescriptionExtensionAtoms, atoms);
    CFRelease(atoms);
    CFRelease(atom_data);
    return ext;
}

OSStatus CMVideoFormatDescriptionCreateFromH264ParameterSets(
    CFAllocatorRef allocator,
    size_t parameterSetCount,
    const uint8_t *const *parameterSetPointers,
    const size_t *parameterSetSizes,
    int NALUnitHeaderLength,
    CMFormatDescriptionRef *formatDescriptionOut)
{
    if (!formatDescriptionOut || !parameterSetPointers || !parameterSetSizes || parameterSetCount < 2) {
        return kCMFormatDescriptionError_InvalidParameter;
    }
    if (NALUnitHeaderLength != 1 && NALUnitHeaderLength != 2 && NALUnitHeaderLength != 4) {
        return kCMFormatDescriptionError_InvalidParameter;
    }
    *formatDescriptionOut = NULL;

    size_t sps_count = 0;
    size_t pps_count = 0;
    size_t sps_bytes = 0;
    size_t pps_bytes = 0;
    const uint8_t *first_sps = NULL;
    size_t first_sps_len = 0;
    int32_t width = 0;
    int32_t height = 0;

    for (size_t i = 0; i < parameterSetCount; i++) {
        if (!parameterSetPointers[i] || parameterSetSizes[i] == 0) {
            return kCMFormatDescriptionError_InvalidParameter;
        }
        uint8_t nal_type = parameterSetPointers[i][0] & 0x1F;
        if (nal_type == 7) {
            if (!first_sps) {
                first_sps = parameterSetPointers[i];
                first_sps_len = parameterSetSizes[i];
                (void)cm_parse_h264_sps_dims(first_sps, first_sps_len, &width, &height);
            }
            sps_count++;
            sps_bytes += 2 + parameterSetSizes[i];
        } else if (nal_type == 8) {
            pps_count++;
            pps_bytes += 2 + parameterSetSizes[i];
        }
    }
    if (sps_count == 0 || pps_count == 0 || sps_count > 31 || pps_count > 255) {
        return kCMFormatDescriptionError_InvalidParameter;
    }

    size_t avcc_len = 7 + sps_bytes + pps_bytes;
    uint8_t *avcc = (uint8_t *)malloc(avcc_len);
    if (!avcc) return kCMFormatDescriptionError_AllocationFailed;

    size_t pos = 0;
    avcc[pos++] = 1;
    avcc[pos++] = (first_sps_len > 1) ? first_sps[1] : 0x42;
    avcc[pos++] = (first_sps_len > 2) ? first_sps[2] : 0x00;
    avcc[pos++] = (first_sps_len > 3) ? first_sps[3] : 0x1E;
    avcc[pos++] = (uint8_t)(0xFC | ((NALUnitHeaderLength - 1) & 0x03));
    avcc[pos++] = (uint8_t)(0xE0 | (sps_count & 0x1F));
    for (size_t i = 0; i < parameterSetCount; i++) {
        if ((parameterSetPointers[i][0] & 0x1F) == 7) {
            size_t sz = parameterSetSizes[i];
            avcc[pos++] = (uint8_t)((sz >> 8) & 0xFF);
            avcc[pos++] = (uint8_t)(sz & 0xFF);
            memcpy(avcc + pos, parameterSetPointers[i], sz);
            pos += sz;
        }
    }
    avcc[pos++] = (uint8_t)(pps_count & 0xFF);
    for (size_t i = 0; i < parameterSetCount; i++) {
        if ((parameterSetPointers[i][0] & 0x1F) == 8) {
            size_t sz = parameterSetSizes[i];
            avcc[pos++] = (uint8_t)((sz >> 8) & 0xFF);
            avcc[pos++] = (uint8_t)(sz & 0xFF);
            memcpy(avcc + pos, parameterSetPointers[i], sz);
            pos += sz;
        }
    }

    CFAllocatorRef alloc = allocator ? allocator : kCFAllocatorDefault;
    CFDictionaryRef ext = fd_build_ext_with_atom(alloc, NULL, CFSTR("avcC"), avcc, pos);
    free(avcc);
    if (!ext) return kCMFormatDescriptionError_AllocationFailed;

    struct opaqueCMFormatDescription *fd = fd_alloc(alloc, kCMMediaType_Video, kCMVideoCodecType_H264, ext);
    CFRelease(ext);
    if (!fd) return kCMFormatDescriptionError_AllocationFailed;

    fd->dimensions.width = width;
    fd->dimensions.height = height;
    OSStatus st = fd_store_param_sets(fd, parameterSetCount, parameterSetPointers, parameterSetSizes, NALUnitHeaderLength);
    if (st != noErr) {
        CFRelease(fd);
        return st;
    }

    *formatDescriptionOut = fd;
    return noErr;
}

OSStatus CMVideoFormatDescriptionGetH264ParameterSetAtIndex(
    CMFormatDescriptionRef videoDesc,
    size_t parameterSetIndex,
    const uint8_t **parameterSetPointerOut,
    size_t *parameterSetSizeOut,
    size_t *parameterSetCountOut,
    int *NALUnitHeaderLengthOut)
{
    if (!videoDesc || videoDesc->media_type != kCMMediaType_Video ||
        videoDesc->media_subtype != kCMVideoCodecType_H264 ||
        videoDesc->param_set_count == 0) {
        return kCMFormatDescriptionError_InvalidParameter;
    }
    if (parameterSetCountOut) *parameterSetCountOut = videoDesc->param_set_count;
    if (NALUnitHeaderLengthOut) *NALUnitHeaderLengthOut = videoDesc->nal_unit_header_length;
    if (!parameterSetPointerOut && !parameterSetSizeOut) {
        return noErr;
    }
    if (parameterSetIndex >= videoDesc->param_set_count) {
        if (parameterSetPointerOut) *parameterSetPointerOut = NULL;
        if (parameterSetSizeOut) *parameterSetSizeOut = 0;
        return kCMFormatDescriptionError_InvalidParameter;
    }
    if (parameterSetPointerOut) *parameterSetPointerOut = videoDesc->param_sets[parameterSetIndex];
    if (parameterSetSizeOut) *parameterSetSizeOut = videoDesc->param_set_sizes[parameterSetIndex];
    return noErr;
}

OSStatus CMVideoFormatDescriptionCreateFromHEVCParameterSets(
    CFAllocatorRef allocator,
    size_t parameterSetCount,
    const uint8_t *const *parameterSetPointers,
    const size_t *parameterSetSizes,
    int NALUnitHeaderLength,
    CFDictionaryRef extensions,
    CMFormatDescriptionRef *formatDescriptionOut)
{
    if (!formatDescriptionOut || !parameterSetPointers || !parameterSetSizes || parameterSetCount < 3) {
        return kCMFormatDescriptionError_InvalidParameter;
    }
    if (NALUnitHeaderLength != 1 && NALUnitHeaderLength != 2 && NALUnitHeaderLength != 4) {
        return kCMFormatDescriptionError_InvalidParameter;
    }
    *formatDescriptionOut = NULL;

    static const uint8_t hevc_types[5] = { 32, 33, 34, 39, 40 };
    size_t counts[5] = { 0, 0, 0, 0, 0 };
    const uint8_t *first_sps = NULL;
    size_t first_sps_len = 0;
    int32_t width = 0;
    int32_t height = 0;
    size_t total_nal_bytes = 0;

    for (size_t i = 0; i < parameterSetCount; i++) {
        if (!parameterSetPointers[i] || parameterSetSizes[i] < 2) {
            return kCMFormatDescriptionError_InvalidParameter;
        }
        uint8_t nal_type = (parameterSetPointers[i][0] >> 1) & 0x3F;
        bool known = false;
        for (int t = 0; t < 5; t++) {
            if (nal_type == hevc_types[t]) {
                counts[t]++;
                known = true;
                break;
            }
        }
        if (!known) return kCMFormatDescriptionError_InvalidParameter;
        if (nal_type == 33 && !first_sps) {
            first_sps = parameterSetPointers[i];
            first_sps_len = parameterSetSizes[i];
            (void)cm_parse_hevc_sps_dims(first_sps, first_sps_len, &width, &height);
        }
        total_nal_bytes += 2 + parameterSetSizes[i];
    }
    if (counts[0] == 0 || counts[1] == 0 || counts[2] == 0) {
        return kCMFormatDescriptionError_InvalidParameter;
    }

    size_t num_arrays = 0;
    for (int t = 0; t < 5; t++) {
        if (counts[t] > 0) num_arrays++;
    }

    size_t hvcc_len = 23 + num_arrays * 3 + total_nal_bytes;
    uint8_t *hvcc = (uint8_t *)calloc(1, hvcc_len);
    if (!hvcc) return kCMFormatDescriptionError_AllocationFailed;

    hvcc[0] = 1; /* configurationVersion */
    if (first_sps && first_sps_len >= 15) {
        uint8_t rbsp[32];
        size_t rlen = cm_strip_epb(first_sps + 2, first_sps_len - 2, rbsp, sizeof(rbsp));
        if (rlen >= 13) {
            memcpy(hvcc + 1, rbsp + 1, 12);
        }
    }
    hvcc[13] = 0xF0;
    hvcc[14] = 0x00;
    hvcc[15] = 0xFC;
    hvcc[16] = 0xFD;
    hvcc[17] = 0xF8;
    hvcc[18] = 0xF8;
    hvcc[21] = (uint8_t)((NALUnitHeaderLength - 1) & 0x03);
    hvcc[22] = (uint8_t)num_arrays;

    size_t pos = 23;
    for (int t = 0; t < 5; t++) {
        if (counts[t] == 0) continue;
        hvcc[pos++] = (uint8_t)(0x80 | (hevc_types[t] & 0x3F));
        hvcc[pos++] = (uint8_t)((counts[t] >> 8) & 0xFF);
        hvcc[pos++] = (uint8_t)(counts[t] & 0xFF);
        for (size_t i = 0; i < parameterSetCount; i++) {
            uint8_t nal_type = (parameterSetPointers[i][0] >> 1) & 0x3F;
            if (nal_type == hevc_types[t]) {
                size_t sz = parameterSetSizes[i];
                hvcc[pos++] = (uint8_t)((sz >> 8) & 0xFF);
                hvcc[pos++] = (uint8_t)(sz & 0xFF);
                memcpy(hvcc + pos, parameterSetPointers[i], sz);
                pos += sz;
            }
        }
    }

    CFAllocatorRef alloc = allocator ? allocator : kCFAllocatorDefault;
    CFDictionaryRef ext = fd_build_ext_with_atom(alloc, extensions, CFSTR("hvcC"), hvcc, pos);
    free(hvcc);
    if (!ext) return kCMFormatDescriptionError_AllocationFailed;

    struct opaqueCMFormatDescription *fd = fd_alloc(alloc, kCMMediaType_Video, kCMVideoCodecType_HEVC, ext);
    CFRelease(ext);
    if (!fd) return kCMFormatDescriptionError_AllocationFailed;

    fd->dimensions.width = width;
    fd->dimensions.height = height;
    OSStatus st = fd_store_param_sets(fd, parameterSetCount, parameterSetPointers, parameterSetSizes, NALUnitHeaderLength);
    if (st != noErr) {
        CFRelease(fd);
        return st;
    }

    *formatDescriptionOut = fd;
    return noErr;
}

OSStatus CMVideoFormatDescriptionGetHEVCParameterSetAtIndex(
    CMFormatDescriptionRef videoDesc,
    size_t parameterSetIndex,
    const uint8_t **parameterSetPointerOut,
    size_t *parameterSetSizeOut,
    size_t *parameterSetCountOut,
    int *NALUnitHeaderLengthOut)
{
    if (!videoDesc || videoDesc->media_type != kCMMediaType_Video ||
        (videoDesc->media_subtype != kCMVideoCodecType_HEVC && videoDesc->media_subtype != 'hev1') ||
        videoDesc->param_set_count == 0) {
        return kCMFormatDescriptionError_InvalidParameter;
    }
    if (parameterSetCountOut) *parameterSetCountOut = videoDesc->param_set_count;
    if (NALUnitHeaderLengthOut) *NALUnitHeaderLengthOut = videoDesc->nal_unit_header_length;
    if (!parameterSetPointerOut && !parameterSetSizeOut) {
        return noErr;
    }
    if (parameterSetIndex >= videoDesc->param_set_count) {
        if (parameterSetPointerOut) *parameterSetPointerOut = NULL;
        if (parameterSetSizeOut) *parameterSetSizeOut = 0;
        return kCMFormatDescriptionError_InvalidParameter;
    }
    if (parameterSetPointerOut) *parameterSetPointerOut = videoDesc->param_sets[parameterSetIndex];
    if (parameterSetSizeOut) *parameterSetSizeOut = videoDesc->param_set_sizes[parameterSetIndex];
    return noErr;
}

CMVideoDimensions CMVideoFormatDescriptionGetDimensions(CMVideoFormatDescriptionRef videoDesc) {
    CMVideoDimensions d = { 0, 0 };
    if (!videoDesc) return d;
    return videoDesc->dimensions;
}

CMMediaType CMFormatDescriptionGetMediaType(CMFormatDescriptionRef desc) {
    return desc ? desc->media_type : 0;
}

FourCharCode CMFormatDescriptionGetMediaSubType(CMFormatDescriptionRef desc) {
    return desc ? desc->media_subtype : 0;
}

CFDictionaryRef CMFormatDescriptionGetExtensions(CMFormatDescriptionRef desc) {
    return desc ? desc->extensions : NULL;
}

CFPropertyListRef CMFormatDescriptionGetExtension(CMFormatDescriptionRef desc, CFStringRef extensionKey) {
    if (!desc || !desc->extensions || !extensionKey) return NULL;
    return CFDictionaryGetValue(desc->extensions, extensionKey);
}

Boolean CMFormatDescriptionEqual(CMFormatDescriptionRef d1, CMFormatDescriptionRef d2) {
    if (d1 == d2) return true;
    if (!d1 || !d2) return false;
    if (d1->media_type != d2->media_type || d1->media_subtype != d2->media_subtype) return false;
    if (d1->media_type == kCMMediaType_Video) {
        if (d1->dimensions.width != d2->dimensions.width ||
            d1->dimensions.height != d2->dimensions.height) return false;
    }
    if (d1->has_asbd != d2->has_asbd) return false;
    if (d1->has_asbd && memcmp(&d1->asbd, &d2->asbd, sizeof(AudioStreamBasicDescription)) != 0) return false;
    if (d1->extensions == NULL && d2->extensions == NULL) return true;
    if (d1->extensions == NULL || d2->extensions == NULL) return false;
    return CFEqual(d1->extensions, d2->extensions);
}
