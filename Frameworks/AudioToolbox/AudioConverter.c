/* SPDX-License-Identifier: MPL-2.0 */
/*
 * AudioConverter.c -- Clean-room LPCM converter, channel mapper,
 * polyphase windowed-sinc / linear sample-rate resampler, and ALAC decoder
 * behind AudioConverterFillComplexBuffer.
 */

#include "AudioToolbox.h"
#include "ALACDecoder.h"
#include "FFmpegBridge.h"

#include <math.h>
#include <stdlib.h>
#include <string.h>

#ifndef M_PI
#define M_PI 3.14159265358979323846
#endif

#define AC_MAX_CHANNELS 8U
#define AC_SINC_RADIUS  4  /* 8-tap Lanczos windowed sinc */

struct OpaqueAudioConverter {
    AudioStreamBasicDescription src;
    AudioStreamBasicDescription dst;

    UInt32   src_quality;
    SInt32  *channel_map;
    UInt32   channel_map_len;

    uint8_t *magic_cookie;
    UInt32   magic_cookie_size;

    bool           is_alac;
    alac_decoder_t alac;
    int32_t       *alac_pcm;
    uint32_t       alac_pcm_cap;

    bool           is_alac_encode;
    alac_encoder_t alac_enc;
    uint8_t       *alac_enc_pcm;
    size_t         alac_enc_pcm_cap;

    bool                is_ff_decode;
    ff_audio_decoder_t *ff_dec;
    bool                ff_flushed;
    double             *ff_tmp_buf;
    size_t              ff_tmp_cap;

    /* Normalized double FIFO in source sample rate, channel-mapped to dst channels */
    double  *fifo;
    size_t   fifo_frames;
    size_t   fifo_cap;
    double   resample_pos;
    bool     eof_reached;
};

/* ---- Endian & LPCM sample helpers ---- */

static uint16_t bswap16(uint16_t v) { return (uint16_t)((v >> 8) | (v << 8)); }
static uint32_t bswap32(uint32_t v) {
    return ((v & 0x000000FFU) << 24) | ((v & 0x0000FF00U) << 8) |
           ((v & 0x00FF0000U) >> 8)  | ((v & 0xFF000000U) >> 24);
}
static uint64_t bswap64(uint64_t v) {
    return ((uint64_t)bswap32((uint32_t)(v & 0xFFFFFFFFU)) << 32) |
           (uint64_t)bswap32((uint32_t)(v >> 32));
}

static double lpcm_read_sample(const uint8_t *p, const AudioStreamBasicDescription *fmt) {
    bool is_float = (fmt->mFormatFlags & kAudioFormatFlagIsFloat) != 0;
    bool is_be    = (fmt->mFormatFlags & kAudioFormatFlagIsBigEndian) != 0;
    bool is_sig   = (fmt->mFormatFlags & kAudioFormatFlagIsSignedInteger) != 0;
    UInt32 bits   = fmt->mBitsPerChannel;

    if (is_float) {
        if (bits == 32) {
            uint32_t u;
            memcpy(&u, p, 4);
            if (is_be) u = bswap32(u);
            float f;
            memcpy(&f, &u, 4);
            return (double)f;
        }
        if (bits == 64) {
            uint64_t u;
            memcpy(&u, p, 8);
            if (is_be) u = bswap64(u);
            double d;
            memcpy(&d, &u, 8);
            return d;
        }
        return 0.0;
    }

    if (bits == 8) {
        if (is_sig) return (double)(int8_t)p[0] / 128.0;
        return ((double)p[0] - 128.0) / 128.0;
    }
    if (bits == 16) {
        uint16_t u;
        memcpy(&u, p, 2);
        if (is_be) u = bswap16(u);
        return (double)(int16_t)u / 32768.0;
    }
    if (bits == 24) {
        uint32_t u = is_be
            ? (((uint32_t)p[0] << 16) | ((uint32_t)p[1] << 8) | (uint32_t)p[2])
            : ((uint32_t)p[0] | ((uint32_t)p[1] << 8) | ((uint32_t)p[2] << 16));
        int32_t s = (int32_t)(u << 8) >> 8;
        return (double)s / 8388608.0;
    }
    if (bits == 32) {
        uint32_t u;
        memcpy(&u, p, 4);
        if (is_be) u = bswap32(u);
        return (double)(int32_t)u / 2147483648.0;
    }
    return 0.0;
}

static void lpcm_write_sample(uint8_t *p, const AudioStreamBasicDescription *fmt, double v) {
    bool is_float = (fmt->mFormatFlags & kAudioFormatFlagIsFloat) != 0;
    bool is_be    = (fmt->mFormatFlags & kAudioFormatFlagIsBigEndian) != 0;
    bool is_sig   = (fmt->mFormatFlags & kAudioFormatFlagIsSignedInteger) != 0;
    UInt32 bits   = fmt->mBitsPerChannel;

    if (is_float) {
        if (bits == 32) {
            float f = (float)v;
            uint32_t u;
            memcpy(&u, &f, 4);
            if (is_be) u = bswap32(u);
            memcpy(p, &u, 4);
        } else if (bits == 64) {
            uint64_t u;
            memcpy(&u, &v, 8);
            if (is_be) u = bswap64(u);
            memcpy(p, &u, 8);
        }
        return;
    }

    if (bits == 8) {
        if (is_sig) {
            long long s = llround(v * 128.0);
            if (s < -128) s = -128;
            if (s > 127)  s = 127;
            p[0] = (uint8_t)(int8_t)s;
        } else {
            long long s = llround(v * 128.0) + 128;
            if (s < 0) s = 0;
            if (s > 255) s = 255;
            p[0] = (uint8_t)s;
        }
        return;
    }
    if (bits == 16) {
        long long s = llround(v * 32768.0);
        if (s < -32768) s = -32768;
        if (s > 32767)  s = 32767;
        uint16_t u = (uint16_t)(int16_t)s;
        if (is_be) u = bswap16(u);
        memcpy(p, &u, 2);
        return;
    }
    if (bits == 24) {
        long long s = llround(v * 8388608.0);
        if (s < -8388608) s = -8388608;
        if (s > 8388607)  s = 8388607;
        uint32_t u = (uint32_t)(int32_t)s;
        if (is_be) {
            p[0] = (uint8_t)((u >> 16) & 0xFFU);
            p[1] = (uint8_t)((u >> 8) & 0xFFU);
            p[2] = (uint8_t)(u & 0xFFU);
        } else {
            p[0] = (uint8_t)(u & 0xFFU);
            p[1] = (uint8_t)((u >> 8) & 0xFFU);
            p[2] = (uint8_t)((u >> 16) & 0xFFU);
        }
        return;
    }
    if (bits == 32) {
        long long s = llround(v * 2147483648.0);
        if (s < -2147483648LL) s = -2147483648LL;
        if (s > 2147483647LL)  s = 2147483647LL;
        uint32_t u = (uint32_t)(int32_t)s;
        if (is_be) u = bswap32(u);
        memcpy(p, &u, 4);
    }
}

static UInt32 lpcm_sample_stride(const AudioStreamBasicDescription *fmt) {
    bool non_inter = (fmt->mFormatFlags & kAudioFormatFlagIsNonInterleaved) != 0;
    if (fmt->mBytesPerFrame > 0) {
        return non_inter ? fmt->mBytesPerFrame : (fmt->mBytesPerFrame / fmt->mChannelsPerFrame);
    }
    return (fmt->mBitsPerChannel + 7U) / 8U;
}

/* ---- FIFO management ---- */

static bool ac_fifo_reserve(struct OpaqueAudioConverter *ac, size_t add_frames) {
    UInt32 out_ch = ac->dst.mChannelsPerFrame;
    size_t need = ac->fifo_frames + add_frames;
    if (need <= ac->fifo_cap) return true;
    size_t ncap = ac->fifo_cap ? ac->fifo_cap * 2 : 1024;
    while (ncap < need) ncap *= 2;
    double *nf = (double *)realloc(ac->fifo, ncap * out_ch * sizeof(double));
    if (!nf) return false;
    ac->fifo = nf;
    ac->fifo_cap = ncap;
    return true;
}

static void ac_map_channels(const struct OpaqueAudioConverter *ac,
                            const double *in_frame, UInt32 in_ch,
                            double *out_frame, UInt32 out_ch) {
    if (ac->channel_map && ac->channel_map_len >= out_ch) {
        for (UInt32 oc = 0; oc < out_ch; oc++) {
            SInt32 src_idx = ac->channel_map[oc];
            out_frame[oc] = (src_idx >= 0 && (UInt32)src_idx < in_ch) ? in_frame[src_idx] : 0.0;
        }
        return;
    }
    if (in_ch == out_ch) {
        for (UInt32 c = 0; c < out_ch; c++) out_frame[c] = in_frame[c];
    } else if (in_ch == 1) {
        for (UInt32 c = 0; c < out_ch; c++) out_frame[c] = in_frame[0];
    } else if (out_ch == 1) {
        double sum = 0.0;
        for (UInt32 c = 0; c < in_ch; c++) sum += in_frame[c];
        out_frame[0] = sum / (double)in_ch;
    } else {
        for (UInt32 c = 0; c < out_ch; c++) {
            out_frame[c] = (c < in_ch) ? in_frame[c] : 0.0;
        }
    }
}

static bool ac_append_lpcm_abl(struct OpaqueAudioConverter *ac,
                               const AudioBufferList *abl,
                               UInt32 num_frames) {
    if (num_frames == 0) return true;
    if (!ac_fifo_reserve(ac, num_frames)) return false;

    UInt32 in_ch  = ac->src.mChannelsPerFrame;
    UInt32 out_ch = ac->dst.mChannelsPerFrame;
    bool non_inter = (ac->src.mFormatFlags & kAudioFormatFlagIsNonInterleaved) != 0;
    UInt32 stride = lpcm_sample_stride(&ac->src);

    double tmp_in[AC_MAX_CHANNELS];
    for (UInt32 f = 0; f < num_frames; f++) {
        for (UInt32 c = 0; c < in_ch; c++) {
            const uint8_t *sp = NULL;
            if (non_inter) {
                if (c < abl->mNumberBuffers && abl->mBuffers[c].mData) {
                    sp = (const uint8_t *)abl->mBuffers[c].mData + (size_t)f * stride;
                }
            } else {
                if (abl->mNumberBuffers >= 1 && abl->mBuffers[0].mData) {
                    sp = (const uint8_t *)abl->mBuffers[0].mData + (size_t)(f * in_ch + c) * stride;
                }
            }
            tmp_in[c] = sp ? lpcm_read_sample(sp, &ac->src) : 0.0;
        }
        ac_map_channels(ac, tmp_in, in_ch,
                        ac->fifo + (ac->fifo_frames + f) * out_ch, out_ch);
    }
    ac->fifo_frames += num_frames;
    return true;
}

static bool ac_append_alac_packet(struct OpaqueAudioConverter *ac,
                                  const uint8_t *pkt, size_t pkt_len) {
    if (!ac->alac.initialized) return false;
    uint32_t max_fr = ac->alac.cfg.frame_length;
    uint32_t in_ch  = ac->alac.cfg.num_channels;
    uint32_t need_samples = max_fr * in_ch;
    if (need_samples > ac->alac_pcm_cap) {
        int32_t *nb = (int32_t *)realloc(ac->alac_pcm, need_samples * sizeof(int32_t));
        if (!nb) return false;
        ac->alac_pcm = nb;
        ac->alac_pcm_cap = need_samples;
    }

    uint32_t decoded = 0;
    if (!alac_decoder_decode_packet(&ac->alac, pkt, pkt_len,
                                    ac->alac_pcm, max_fr, &decoded)) {
        return false;
    }
    if (decoded == 0) return true;
    if (!ac_fifo_reserve(ac, decoded)) return false;

    double scale = (double)(1ULL << (ac->alac.cfg.bit_depth - 1U));
    UInt32 out_ch = ac->dst.mChannelsPerFrame;
    double tmp_in[AC_MAX_CHANNELS];

    for (uint32_t f = 0; f < decoded; f++) {
        for (uint32_t c = 0; c < in_ch; c++) {
            tmp_in[c] = (double)ac->alac_pcm[f * in_ch + c] / scale;
        }
        ac_map_channels(ac, tmp_in, in_ch,
                        ac->fifo + (ac->fifo_frames + f) * out_ch, out_ch);
    }
    ac->fifo_frames += decoded;
    return true;
}

static bool ac_append_ff_packet(struct OpaqueAudioConverter *ac,
                                const uint8_t *pkt, size_t pkt_len) {
    if (!ac->ff_dec) {
        ac->ff_dec = ff_decoder_create(ac->src.mFormatID, ac->src.mSampleRate,
                                       ac->src.mChannelsPerFrame,
                                       ac->magic_cookie, ac->magic_cookie_size);
        if (!ac->ff_dec) return false;
    }
    size_t decoded = 0;
    UInt32 in_ch = ac->src.mChannelsPerFrame;
    if (!ff_decoder_decode_packet(ac->ff_dec, pkt, pkt_len,
                                  &ac->ff_tmp_buf, &ac->ff_tmp_cap,
                                  &decoded, &in_ch)) {
        return false;
    }
    if (decoded == 0) return true;
    if (in_ch == 0 || in_ch > AC_MAX_CHANNELS) in_ch = ac->src.mChannelsPerFrame;
    if (!ac_fifo_reserve(ac, decoded)) return false;

    UInt32 out_ch = ac->dst.mChannelsPerFrame;
    for (size_t f = 0; f < decoded; f++) {
        ac_map_channels(ac, ac->ff_tmp_buf + f * in_ch, in_ch,
                        ac->fifo + (ac->fifo_frames + f) * out_ch, out_ch);
    }
    ac->fifo_frames += decoded;
    return true;
}

/* ---- Output writer (LPCM + Lanczos/linear resampler) ---- */

static double lanczos_sinc(double x, double a) {
    if (fabs(x) < 1e-12) return 1.0;
    if (fabs(x) >= a) return 0.0;
    double px = M_PI * x;
    return (sin(px) / px) * (sin(px / a) / (px / a));
}

static void ac_write_output_frame(const AudioStreamBasicDescription *dst,
                                  AudioBufferList *out_abl,
                                  UInt32 frame_idx,
                                  const double *samples) {
    UInt32 out_ch  = dst->mChannelsPerFrame;
    bool non_inter = (dst->mFormatFlags & kAudioFormatFlagIsNonInterleaved) != 0;
    UInt32 stride  = lpcm_sample_stride(dst);

    for (UInt32 c = 0; c < out_ch; c++) {
        uint8_t *dp = NULL;
        if (non_inter) {
            if (c < out_abl->mNumberBuffers && out_abl->mBuffers[c].mData) {
                dp = (uint8_t *)out_abl->mBuffers[c].mData + (size_t)frame_idx * stride;
            }
        } else {
            if (out_abl->mNumberBuffers >= 1 && out_abl->mBuffers[0].mData) {
                dp = (uint8_t *)out_abl->mBuffers[0].mData + (size_t)(frame_idx * out_ch + c) * stride;
            }
        }
        if (dp) lpcm_write_sample(dp, dst, samples[c]);
    }
}

/* ---- Public AudioConverter API ---- */

OSStatus AudioConverterNew(const AudioStreamBasicDescription *inSourceFormat,
                           const AudioStreamBasicDescription *inDestinationFormat,
                           AudioConverterRef *outAudioConverter) {
    if (!inSourceFormat || !inDestinationFormat || !outAudioConverter) {
        return kAudioConverterErr_UnspecifiedError;
    }
    *outAudioConverter = NULL;

    bool src_lpcm = (inSourceFormat->mFormatID == kAudioFormatLinearPCM);
    bool src_alac = (inSourceFormat->mFormatID == kAudioFormatAppleLossless);
    bool src_ff   = ff_is_supported_codec(inSourceFormat->mFormatID);
    bool dst_lpcm = (inDestinationFormat->mFormatID == kAudioFormatLinearPCM);
    bool dst_alac = (inDestinationFormat->mFormatID == kAudioFormatAppleLossless);

    bool valid_pair = (dst_lpcm && (src_lpcm || src_alac || src_ff)) ||
                      (src_lpcm && dst_alac);
    if (!valid_pair) {
        return kAudioConverterErr_FormatNotSupported;
    }
    if (inSourceFormat->mChannelsPerFrame == 0 || inSourceFormat->mChannelsPerFrame > AC_MAX_CHANNELS ||
        inDestinationFormat->mChannelsPerFrame == 0 || inDestinationFormat->mChannelsPerFrame > AC_MAX_CHANNELS) {
        return kAudioConverterErr_FormatNotSupported;
    }
    if (inSourceFormat->mSampleRate <= 0.0 || inDestinationFormat->mSampleRate <= 0.0) {
        return kAudioConverterErr_InputSampleRateOutOfRange;
    }

    struct OpaqueAudioConverter *ac = (struct OpaqueAudioConverter *)calloc(1, sizeof(*ac));
    if (!ac) return kAudioConverterErr_UnspecifiedError;

    ac->src            = *inSourceFormat;
    ac->dst            = *inDestinationFormat;
    ac->src_quality    = kAudioConverterQuality_High;
    ac->is_alac        = src_alac;
    ac->is_alac_encode = dst_alac;
    ac->is_ff_decode   = src_ff;

    if (dst_alac) {
        uint32_t flen = inDestinationFormat->mFramesPerPacket ? inDestinationFormat->mFramesPerPacket : 4096U;
        uint32_t bits = inSourceFormat->mBitsPerChannel ? inSourceFormat->mBitsPerChannel : 16U;
        if (bits != 16 && bits != 20 && bits != 24 && bits != 32) bits = 16U;
        if (!alac_encoder_init(&ac->alac_enc,
                               (uint32_t)(inDestinationFormat->mSampleRate + 0.5),
                               inDestinationFormat->mChannelsPerFrame,
                               bits, flen)) {
            free(ac);
            return kAudioConverterErr_FormatNotSupported;
        }
        ac->dst.mFramesPerPacket = flen;
    }

    *outAudioConverter = ac;
    return noErr;
}

OSStatus AudioConverterDispose(AudioConverterRef inAudioConverter) {
    if (!inAudioConverter) return kAudioConverterErr_UnspecifiedError;
    struct OpaqueAudioConverter *ac = inAudioConverter;
    alac_decoder_free(&ac->alac);
    free(ac->alac_pcm);
    alac_encoder_free(&ac->alac_enc);
    free(ac->alac_enc_pcm);
    ff_decoder_destroy(ac->ff_dec);
    free(ac->ff_tmp_buf);
    free(ac->magic_cookie);
    free(ac->channel_map);
    free(ac->fifo);
    free(ac);
    return noErr;
}

OSStatus AudioConverterReset(AudioConverterRef inAudioConverter) {
    if (!inAudioConverter) return kAudioConverterErr_UnspecifiedError;
    struct OpaqueAudioConverter *ac = inAudioConverter;
    ac->fifo_frames  = 0;
    ac->resample_pos = 0.0;
    ac->eof_reached  = false;
    ac->ff_flushed   = false;
    if (ac->ff_dec) ff_decoder_reset(ac->ff_dec);
    return noErr;
}

OSStatus AudioConverterGetPropertyInfo(AudioConverterRef inAudioConverter,
                                       AudioConverterPropertyID inPropertyID,
                                       UInt32 *outSize,
                                       Boolean *outWritable) {
    if (!inAudioConverter) return kAudioConverterErr_UnspecifiedError;
    struct OpaqueAudioConverter *ac = inAudioConverter;
    UInt32 sz = 0;
    Boolean wr = 0;

    switch (inPropertyID) {
        case kAudioConverterCurrentInputStreamDescription:
        case kAudioConverterCurrentOutputStreamDescription:
            sz = sizeof(AudioStreamBasicDescription);
            break;
        case kAudioConverterPropertyMaximumOutputPacketSize:
            sz = sizeof(UInt32);
            break;
        case kAudioConverterSampleRateConverterQuality:
            sz = sizeof(UInt32);
            wr = 1;
            break;
        case kAudioConverterPrimeInfo:
            sz = sizeof(AudioConverterPrimeInfo);
            break;
        case kAudioConverterDecompressionMagicCookie:
            sz = ac->magic_cookie_size;
            wr = 1;
            break;
        case kAudioConverterCompressionMagicCookie:
            if (!ac->is_alac_encode) return kAudioConverterErr_PropertyNotSupported;
            sz = alac_encoder_get_magic_cookie_size(&ac->alac_enc);
            break;
        case kAudioConverterChannelMap:
            sz = ac->channel_map_len * sizeof(SInt32);
            wr = 1;
            break;
        default:
            return kAudioConverterErr_PropertyNotSupported;
    }
    if (outSize) *outSize = sz;
    if (outWritable) *outWritable = wr;
    return noErr;
}

OSStatus AudioConverterGetProperty(AudioConverterRef inAudioConverter,
                                   AudioConverterPropertyID inPropertyID,
                                   UInt32 *ioPropertyDataSize,
                                   void *outPropertyData) {
    if (!inAudioConverter || !ioPropertyDataSize || !outPropertyData) {
        return kAudioConverterErr_UnspecifiedError;
    }
    struct OpaqueAudioConverter *ac = inAudioConverter;

    switch (inPropertyID) {
        case kAudioConverterCurrentInputStreamDescription:
            if (*ioPropertyDataSize < sizeof(AudioStreamBasicDescription)) return kAudioConverterErr_BadPropertySizeError;
            *(AudioStreamBasicDescription *)outPropertyData = ac->src;
            *ioPropertyDataSize = sizeof(AudioStreamBasicDescription);
            return noErr;
        case kAudioConverterCurrentOutputStreamDescription:
            if (*ioPropertyDataSize < sizeof(AudioStreamBasicDescription)) return kAudioConverterErr_BadPropertySizeError;
            *(AudioStreamBasicDescription *)outPropertyData = ac->dst;
            *ioPropertyDataSize = sizeof(AudioStreamBasicDescription);
            return noErr;
        case kAudioConverterPropertyMaximumOutputPacketSize:
            if (*ioPropertyDataSize < sizeof(UInt32)) return kAudioConverterErr_BadPropertySizeError;
            if (ac->is_alac_encode) {
                UInt32 bps = (ac->alac_enc.bit_depth == 16) ? 2U : (ac->alac_enc.bit_depth == 24 || ac->alac_enc.bit_depth == 20) ? 3U : 4U;
                *(UInt32 *)outPropertyData = ac->alac_enc.frame_length * ac->alac_enc.num_channels * bps + 1024U;
            } else {
                *(UInt32 *)outPropertyData = ac->dst.mBytesPerPacket ? ac->dst.mBytesPerPacket
                                                                     : (ac->dst.mChannelsPerFrame * ((ac->dst.mBitsPerChannel + 7U) / 8U));
            }
            *ioPropertyDataSize = sizeof(UInt32);
            return noErr;
        case kAudioConverterSampleRateConverterQuality:
            if (*ioPropertyDataSize < sizeof(UInt32)) return kAudioConverterErr_BadPropertySizeError;
            *(UInt32 *)outPropertyData = ac->src_quality;
            *ioPropertyDataSize = sizeof(UInt32);
            return noErr;
        case kAudioConverterPrimeInfo: {
            if (*ioPropertyDataSize < sizeof(AudioConverterPrimeInfo)) return kAudioConverterErr_BadPropertySizeError;
            AudioConverterPrimeInfo pi = { 0, 0 };
            *(AudioConverterPrimeInfo *)outPropertyData = pi;
            *ioPropertyDataSize = sizeof(pi);
            return noErr;
        }
        case kAudioConverterDecompressionMagicCookie:
            if (*ioPropertyDataSize < ac->magic_cookie_size) return kAudioConverterErr_BadPropertySizeError;
            if (ac->magic_cookie_size > 0 && ac->magic_cookie) {
                memcpy(outPropertyData, ac->magic_cookie, ac->magic_cookie_size);
            }
            *ioPropertyDataSize = ac->magic_cookie_size;
            return noErr;
        case kAudioConverterCompressionMagicCookie: {
            if (!ac->is_alac_encode) return kAudioConverterErr_PropertyNotSupported;
            UInt32 need = alac_encoder_get_magic_cookie_size(&ac->alac_enc);
            if (*ioPropertyDataSize < need) return kAudioConverterErr_BadPropertySizeError;
            UInt32 got = *ioPropertyDataSize;
            if (!alac_encoder_get_magic_cookie(&ac->alac_enc, (uint8_t *)outPropertyData, &got)) {
                return kAudioConverterErr_UnspecifiedError;
            }
            *ioPropertyDataSize = got;
            return noErr;
        }
        case kAudioConverterChannelMap: {
            UInt32 need = ac->channel_map_len * sizeof(SInt32);
            if (*ioPropertyDataSize < need) return kAudioConverterErr_BadPropertySizeError;
            if (need > 0 && ac->channel_map) memcpy(outPropertyData, ac->channel_map, need);
            *ioPropertyDataSize = need;
            return noErr;
        }
        default:
            return kAudioConverterErr_PropertyNotSupported;
    }
}

OSStatus AudioConverterSetProperty(AudioConverterRef inAudioConverter,
                                   AudioConverterPropertyID inPropertyID,
                                   UInt32 inPropertyDataSize,
                                   const void *inPropertyData) {
    if (!inAudioConverter || !inPropertyData) return kAudioConverterErr_UnspecifiedError;
    struct OpaqueAudioConverter *ac = inAudioConverter;

    switch (inPropertyID) {
        case kAudioConverterDecompressionMagicCookie: {
            free(ac->magic_cookie);
            ac->magic_cookie = (uint8_t *)malloc(inPropertyDataSize);
            if (!ac->magic_cookie && inPropertyDataSize > 0) return kAudioConverterErr_UnspecifiedError;
            if (inPropertyDataSize > 0) memcpy(ac->magic_cookie, inPropertyData, inPropertyDataSize);
            ac->magic_cookie_size = inPropertyDataSize;
            if (ac->is_alac) {
                alac_decoder_free(&ac->alac);
                if (!alac_decoder_init(&ac->alac, ac->magic_cookie, ac->magic_cookie_size)) {
                    return kAudioConverterErr_FormatNotSupported;
                }
            } else if (ac->is_ff_decode) {
                ff_decoder_destroy(ac->ff_dec);
                ac->ff_dec = ff_decoder_create(ac->src.mFormatID, ac->src.mSampleRate,
                                               ac->src.mChannelsPerFrame,
                                               ac->magic_cookie, ac->magic_cookie_size);
                if (!ac->ff_dec) return kAudioConverterErr_FormatNotSupported;
                ac->ff_flushed = false;
            }
            return noErr;
        }
        case kAudioConverterChannelMap: {
            UInt32 n = inPropertyDataSize / sizeof(SInt32);
            if (n != ac->dst.mChannelsPerFrame) return kAudioConverterErr_BadPropertySizeError;
            free(ac->channel_map);
            ac->channel_map = (SInt32 *)malloc(inPropertyDataSize);
            if (!ac->channel_map) return kAudioConverterErr_UnspecifiedError;
            memcpy(ac->channel_map, inPropertyData, inPropertyDataSize);
            ac->channel_map_len = n;
            return noErr;
        }
        case kAudioConverterSampleRateConverterQuality:
            if (inPropertyDataSize < sizeof(UInt32)) return kAudioConverterErr_BadPropertySizeError;
            ac->src_quality = *(const UInt32 *)inPropertyData;
            return noErr;
        default:
            return kAudioConverterErr_PropertyNotSupported;
    }
}

typedef struct {
    const void *data;
    UInt32      size;
    UInt32      frame_bytes;
    bool        done;
} ac_simple_ctx_t;

static OSStatus ac_simple_input_proc(AudioConverterRef ac,
                                     UInt32 *ioPackets,
                                     AudioBufferList *ioData,
                                     AudioStreamPacketDescription **outDesc,
                                     void *userData) {
    (void)ac;
    (void)outDesc;
    ac_simple_ctx_t *ctx = (ac_simple_ctx_t *)userData;
    if (ctx->done || ctx->size == 0) {
        *ioPackets = 0;
        ioData->mBuffers[0].mData = NULL;
        ioData->mBuffers[0].mDataByteSize = 0;
        return noErr;
    }
    UInt32 pkts = ctx->size / ctx->frame_bytes;
    *ioPackets = pkts;
    ioData->mBuffers[0].mData = (void *)ctx->data;
    ioData->mBuffers[0].mDataByteSize = pkts * ctx->frame_bytes;
    ctx->done = true;
    return noErr;
}

OSStatus AudioConverterConvertBuffer(AudioConverterRef inAudioConverter,
                                     UInt32 inInputDataSize,
                                     const void *inInputData,
                                     UInt32 *ioOutputDataSize,
                                     void *outOutputData) {
    if (!inAudioConverter || !inInputData || !ioOutputDataSize || !outOutputData) {
        return kAudioConverterErr_UnspecifiedError;
    }
    struct OpaqueAudioConverter *ac = inAudioConverter;
    if (ac->is_alac || ac->is_alac_encode || ac->is_ff_decode) return kAudioConverterErr_OperationNotSupported;

    UInt32 in_bpf  = ac->src.mBytesPerFrame ? ac->src.mBytesPerFrame
                     : (ac->src.mChannelsPerFrame * ((ac->src.mBitsPerChannel + 7U) / 8U));
    UInt32 out_bpf = ac->dst.mBytesPerFrame ? ac->dst.mBytesPerFrame
                     : (ac->dst.mChannelsPerFrame * ((ac->dst.mBitsPerChannel + 7U) / 8U));

    UInt32 out_pkts = *ioOutputDataSize / out_bpf;
    AudioBufferList abl;
    abl.mNumberBuffers = 1;
    abl.mBuffers[0].mNumberChannels = ac->dst.mChannelsPerFrame;
    abl.mBuffers[0].mDataByteSize   = *ioOutputDataSize;
    abl.mBuffers[0].mData           = outOutputData;

    ac_simple_ctx_t ctx = { inInputData, inInputDataSize, in_bpf, false };
    OSStatus st = AudioConverterFillComplexBuffer(ac, ac_simple_input_proc, &ctx,
                                                  &out_pkts, &abl, NULL);
    *ioOutputDataSize = out_pkts * out_bpf;
    return st;
}

OSStatus AudioConverterFillComplexBuffer(AudioConverterRef inAudioConverter,
                                         AudioConverterComplexInputDataProc inInputDataProc,
                                         void *inInputDataProcUserData,
                                         UInt32 *ioOutputDataPacketSize,
                                         AudioBufferList *outOutputData,
                                         AudioStreamPacketDescription *outPacketDescription) {
    if (!inAudioConverter || !inInputDataProc || !ioOutputDataPacketSize || !outOutputData) {
        return kAudioConverterErr_UnspecifiedError;
    }
    struct OpaqueAudioConverter *ac = inAudioConverter;
    UInt32 req_out = *ioOutputDataPacketSize;
    UInt32 out_ch  = ac->dst.mChannelsPerFrame;

    if (req_out == 0) return noErr;

    /* ---- ALAC Encode path (LPCM -> kAudioFormatAppleLossless) ---- */
    if (ac->is_alac_encode) {
        if (outOutputData->mNumberBuffers < 1 || !outOutputData->mBuffers[0].mData) {
            *ioOutputDataPacketSize = 0;
            return kAudioConverterErr_UnspecifiedError;
        }
        uint8_t *out_base = (uint8_t *)outOutputData->mBuffers[0].mData;
        UInt32   out_cap  = outOutputData->mBuffers[0].mDataByteSize;
        UInt32   out_used = 0;
        UInt32   produced_pkts = 0;

        UInt32 flen = ac->alac_enc.frame_length;
        UInt32 ch   = ac->alac_enc.num_channels;
        UInt32 bits = ac->alac_enc.bit_depth;
        UInt32 bps  = (bits == 16) ? 2U : (bits == 24 || bits == 20) ? 3U : 4U;
        UInt32 bpf  = ch * bps;
        size_t need_pcm = (size_t)flen * (size_t)bpf;
        if (need_pcm > ac->alac_enc_pcm_cap) {
            uint8_t *nb = (uint8_t *)realloc(ac->alac_enc_pcm, need_pcm);
            if (!nb) { *ioOutputDataPacketSize = 0; return kAudioConverterErr_UnspecifiedError; }
            ac->alac_enc_pcm = nb;
            ac->alac_enc_pcm_cap = need_pcm;
        }

        AudioStreamBasicDescription enc_fmt;
        memset(&enc_fmt, 0, sizeof(enc_fmt));
        enc_fmt.mSampleRate       = ac->dst.mSampleRate;
        enc_fmt.mFormatID         = kAudioFormatLinearPCM;
        enc_fmt.mFormatFlags      = kAudioFormatFlagIsSignedInteger | kAudioFormatFlagIsPacked;
        enc_fmt.mBytesPerPacket   = bpf;
        enc_fmt.mFramesPerPacket  = 1;
        enc_fmt.mBytesPerFrame    = bpf;
        enc_fmt.mChannelsPerFrame = ch;
        enc_fmt.mBitsPerChannel   = bits;

        bool exact_match = ((ac->src.mFormatFlags & (kAudioFormatFlagIsFloat | kAudioFormatFlagIsBigEndian | kAudioFormatFlagIsNonInterleaved)) == 0) &&
                           ((ac->src.mFormatFlags & kAudioFormatFlagIsSignedInteger) != 0) &&
                           (ac->src.mChannelsPerFrame == ch) &&
                           (ac->src.mBitsPerChannel == bits);

        for (UInt32 p = 0; p < req_out && !ac->eof_reached; p++) {
            UInt32 got_frames = 0;
            while (got_frames < flen && !ac->eof_reached) {
                uint8_t abl_mem[sizeof(AudioBufferList) + AC_MAX_CHANNELS * sizeof(AudioBuffer)];
                AudioBufferList *in_abl = (AudioBufferList *)abl_mem;
                bool in_non_inter = (ac->src.mFormatFlags & kAudioFormatFlagIsNonInterleaved) != 0;
                in_abl->mNumberBuffers = in_non_inter ? ac->src.mChannelsPerFrame : 1U;
                for (UInt32 b = 0; b < in_abl->mNumberBuffers; b++) {
                    in_abl->mBuffers[b].mNumberChannels = in_non_inter ? 1U : ac->src.mChannelsPerFrame;
                    in_abl->mBuffers[b].mDataByteSize   = 0;
                    in_abl->mBuffers[b].mData           = NULL;
                }
                UInt32 in_pkts = flen - got_frames;
                AudioStreamPacketDescription *pkt_desc = NULL;
                OSStatus cb_st = inInputDataProc(ac, &in_pkts, in_abl, &pkt_desc, inInputDataProcUserData);
                if (cb_st != noErr) { *ioOutputDataPacketSize = 0; return cb_st; }
                if (in_pkts == 0) { ac->eof_reached = true; break; }
                if (in_pkts > flen - got_frames) in_pkts = flen - got_frames;

                if (exact_match && in_abl->mBuffers[0].mData) {
                    memcpy(ac->alac_enc_pcm + (size_t)got_frames * bpf,
                           in_abl->mBuffers[0].mData,
                           (size_t)in_pkts * bpf);
                } else {
                    UInt32 stride = lpcm_sample_stride(&ac->src);
                    double tmp_in[AC_MAX_CHANNELS], tmp_out[AC_MAX_CHANNELS];
                    for (UInt32 f = 0; f < in_pkts; f++) {
                        for (UInt32 c = 0; c < ac->src.mChannelsPerFrame; c++) {
                            const uint8_t *sp = NULL;
                            if (in_non_inter) {
                                if (c < in_abl->mNumberBuffers && in_abl->mBuffers[c].mData)
                                    sp = (const uint8_t *)in_abl->mBuffers[c].mData + (size_t)f * stride;
                            } else if (in_abl->mBuffers[0].mData) {
                                sp = (const uint8_t *)in_abl->mBuffers[0].mData + (size_t)(f * ac->src.mChannelsPerFrame + c) * stride;
                            }
                            tmp_in[c] = sp ? lpcm_read_sample(sp, &ac->src) : 0.0;
                        }
                        ac_map_channels(ac, tmp_in, ac->src.mChannelsPerFrame, tmp_out, ch);
                        uint8_t *dp = ac->alac_enc_pcm + (size_t)(got_frames + f) * bpf;
                        for (UInt32 c = 0; c < ch; c++) {
                            lpcm_write_sample(dp + (size_t)c * bps, &enc_fmt, tmp_out[c]);
                        }
                    }
                }
                got_frames += in_pkts;
            }
            if (got_frames == 0) break;

            UInt32 pkt_bytes = 0;
            if (!alac_encoder_encode_packet(&ac->alac_enc,
                                            ac->alac_enc_pcm, got_frames * bpf,
                                            out_base + out_used, out_cap - out_used,
                                            &pkt_bytes)) {
                *ioOutputDataPacketSize = produced_pkts;
                outOutputData->mBuffers[0].mDataByteSize = out_used;
                return (produced_pkts > 0) ? noErr : kAudioConverterErr_UnspecifiedError;
            }
            if (outPacketDescription) {
                outPacketDescription[produced_pkts].mStartOffset            = (SInt64)out_used;
                outPacketDescription[produced_pkts].mVariableFramesInPacket = (got_frames == flen) ? 0U : got_frames;
                outPacketDescription[produced_pkts].mDataByteSize           = pkt_bytes;
            }
            out_used += pkt_bytes;
            produced_pkts++;
        }

        outOutputData->mBuffers[0].mDataByteSize = out_used;
        *ioOutputDataPacketSize = produced_pkts;
        return noErr;
    }

    double ratio = ac->src.mSampleRate / ac->dst.mSampleRate;
    bool same_rate = (fabs(ac->src.mSampleRate - ac->dst.mSampleRate) < 1e-6);
    bool use_sinc  = (!same_rate && ac->src_quality >= kAudioConverterQuality_Medium);
    size_t lookahead = same_rate ? 1 : (use_sinc ? (AC_SINC_RADIUS + 1) : 2);

    /* Ensure we have enough source frames in FIFO */
    while (!ac->eof_reached) {
        double needed_end = same_rate
            ? (double)req_out
            : (ac->resample_pos + (double)req_out * ratio + (double)lookahead);
        if ((double)ac->fifo_frames >= needed_end) break;

        /* Build input AudioBufferList on stack */
        uint8_t abl_mem[sizeof(AudioBufferList) + AC_MAX_CHANNELS * sizeof(AudioBuffer)];
        AudioBufferList *in_abl = (AudioBufferList *)abl_mem;
        bool is_compressed = (ac->is_alac || ac->is_ff_decode);
        bool in_non_inter = (!is_compressed && (ac->src.mFormatFlags & kAudioFormatFlagIsNonInterleaved) != 0);
        in_abl->mNumberBuffers = in_non_inter ? ac->src.mChannelsPerFrame : 1U;
        for (UInt32 b = 0; b < in_abl->mNumberBuffers; b++) {
            in_abl->mBuffers[b].mNumberChannels = in_non_inter ? 1U : ac->src.mChannelsPerFrame;
            in_abl->mBuffers[b].mDataByteSize   = 0;
            in_abl->mBuffers[b].mData           = NULL;
        }

        UInt32 in_pkts = is_compressed ? 1U : 1024U;
        AudioStreamPacketDescription *pkt_desc = NULL;
        OSStatus cb_st = inInputDataProc(ac, &in_pkts, in_abl, &pkt_desc, inInputDataProcUserData);
        if (cb_st != noErr) {
            *ioOutputDataPacketSize = 0;
            return cb_st;
        }
        if (in_pkts == 0) {
            if (ac->is_ff_decode && !ac->ff_flushed && ac->ff_dec) {
                ac->ff_flushed = true;
                ac_append_ff_packet(ac, NULL, 0);
            }
            ac->eof_reached = true;
            break;
        }

        if (ac->is_alac) {
            const uint8_t *base = (const uint8_t *)in_abl->mBuffers[0].mData;
            if (!base) { ac->eof_reached = true; break; }
            for (UInt32 p = 0; p < in_pkts; p++) {
                SInt64 off = pkt_desc ? pkt_desc[p].mStartOffset : 0;
                UInt32 len = pkt_desc ? pkt_desc[p].mDataByteSize : in_abl->mBuffers[0].mDataByteSize;
                if (!ac_append_alac_packet(ac, base + off, len)) {
                    *ioOutputDataPacketSize = 0;
                    return kAudioConverterErr_UnspecifiedError;
                }
            }
        } else if (ac->is_ff_decode) {
            const uint8_t *base = (const uint8_t *)in_abl->mBuffers[0].mData;
            if (!base) { ac->eof_reached = true; break; }
            for (UInt32 p = 0; p < in_pkts; p++) {
                SInt64 off = pkt_desc ? pkt_desc[p].mStartOffset : 0;
                UInt32 len = pkt_desc ? pkt_desc[p].mDataByteSize : in_abl->mBuffers[0].mDataByteSize;
                if (!ac_append_ff_packet(ac, base + off, len)) {
                    *ioOutputDataPacketSize = 0;
                    return kAudioConverterErr_UnspecifiedError;
                }
            }
        } else {
            if (!ac_append_lpcm_abl(ac, in_abl, in_pkts)) {
                *ioOutputDataPacketSize = 0;
                return kAudioConverterErr_UnspecifiedError;
            }
        }
    }

    UInt32 produced = 0;
    if (same_rate) {
        produced = (ac->fifo_frames < req_out) ? (UInt32)ac->fifo_frames : req_out;
        for (UInt32 f = 0; f < produced; f++) {
            ac_write_output_frame(&ac->dst, outOutputData, f, ac->fifo + (size_t)f * out_ch);
        }
        if (produced > 0 && produced < ac->fifo_frames) {
            memmove(ac->fifo, ac->fifo + (size_t)produced * out_ch,
                    (ac->fifo_frames - produced) * out_ch * sizeof(double));
        }
        ac->fifo_frames -= produced;
    } else {
        double out_sample[AC_MAX_CHANNELS];
        double cutoff = (ratio > 1.0) ? (1.0 / ratio) : 1.0;

        while (produced < req_out) {
            if (ac->fifo_frames == 0) break;
            if (!ac->eof_reached && ac->resample_pos + (double)lookahead >= (double)ac->fifo_frames) {
                break;
            }
            if (ac->eof_reached && ac->resample_pos >= (double)ac->fifo_frames) {
                break;
            }

            if (use_sinc) {
                int64_t center = (int64_t)floor(ac->resample_pos);
                for (UInt32 c = 0; c < out_ch; c++) out_sample[c] = 0.0;
                double wsum = 0.0;
                for (int k = -(AC_SINC_RADIUS - 1); k <= AC_SINC_RADIUS; k++) {
                    int64_t idx = center + k;
                    double x = (ac->resample_pos - (double)idx) * cutoff;
                    double w = lanczos_sinc(x, (double)AC_SINC_RADIUS);
                    wsum += w;
                    int64_t cidx = idx;
                    if (cidx < 0) cidx = 0;
                    if ((size_t)cidx >= ac->fifo_frames) cidx = (int64_t)ac->fifo_frames - 1;
                    const double *src_f = ac->fifo + (size_t)cidx * out_ch;
                    for (UInt32 c = 0; c < out_ch; c++) {
                        out_sample[c] += src_f[c] * w;
                    }
                }
                if (fabs(wsum) > 1e-12) {
                    for (UInt32 c = 0; c < out_ch; c++) out_sample[c] /= wsum;
                }
            } else {
                size_t i0 = (size_t)floor(ac->resample_pos);
                size_t i1 = (i0 + 1 < ac->fifo_frames) ? (i0 + 1) : i0;
                double frac = ac->resample_pos - (double)i0;
                const double *f0 = ac->fifo + i0 * out_ch;
                const double *f1 = ac->fifo + i1 * out_ch;
                for (UInt32 c = 0; c < out_ch; c++) {
                    out_sample[c] = f0[c] + (f1[c] - f0[c]) * frac;
                }
            }

            ac_write_output_frame(&ac->dst, outOutputData, produced, out_sample);
            produced++;
            ac->resample_pos += ratio;
        }

        /* Compact consumed history while keeping AC_SINC_RADIUS frames behind resample_pos */
        size_t keep_behind = use_sinc ? (size_t)AC_SINC_RADIUS : 1U;
        size_t floor_pos = (size_t)floor(ac->resample_pos);
        if (floor_pos > keep_behind) {
            size_t drop = floor_pos - keep_behind;
            if (drop > ac->fifo_frames) drop = ac->fifo_frames;
            if (drop < ac->fifo_frames) {
                memmove(ac->fifo, ac->fifo + drop * out_ch,
                        (ac->fifo_frames - drop) * out_ch * sizeof(double));
            }
            ac->fifo_frames -= drop;
            ac->resample_pos -= (double)drop;
        }
    }

    /* Update output AudioBufferList mDataByteSize */
    bool out_non_inter = (ac->dst.mFormatFlags & kAudioFormatFlagIsNonInterleaved) != 0;
    UInt32 out_stride  = lpcm_sample_stride(&ac->dst);
    if (out_non_inter) {
        for (UInt32 b = 0; b < outOutputData->mNumberBuffers && b < out_ch; b++) {
            outOutputData->mBuffers[b].mDataByteSize = produced * out_stride;
        }
    } else if (outOutputData->mNumberBuffers >= 1) {
        outOutputData->mBuffers[0].mDataByteSize = produced * out_stride * out_ch;
    }

    *ioOutputDataPacketSize = produced;
    return noErr;
}
