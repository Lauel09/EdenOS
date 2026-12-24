/* SPDX-License-Identifier: MPL-2.0 */
/*
 * AudioConverter.c -- Upstream-backed LPCM converter, channel mapper,
 * sample-rate converter (speexdsp for RT/medium/low + libsamplerate for
 * High/Max quality), and compressed codec bridge (libopus, AAC, FLAC, ALAC).
 */

#include "AudioToolbox.h"
#include "ALACDecoder.h"
#include "FFmpegBridge.h"

#include <opus/opus.h>
#include <samplerate.h>
#include <speex/speex_resampler.h>

#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define AC_MAX_CHANNELS       8U
#define AC_PREALLOC_FIFO_FR   16384U
#define AC_PREALLOC_SRC_OUT   8192U
#define AC_OPUS_MAX_FRAME_FR  5760U

struct OpaqueAudioConverter {
    AudioStreamBasicDescription src;
    AudioStreamBasicDescription dst;

    UInt32   src_quality;
    UInt32   src_complexity;
    UInt32   encode_bitrate;
    SInt32  *channel_map;
    UInt32   channel_map_len;

    uint8_t *magic_cookie;
    UInt32   magic_cookie_size;

    /* ALAC decode / encode */
    bool           is_alac;
    alac_decoder_t alac;
    int32_t       *alac_pcm;
    uint32_t       alac_pcm_cap;

    bool           is_alac_encode;
    alac_encoder_t alac_enc;
    uint8_t       *alac_enc_pcm;
    size_t         alac_enc_pcm_cap;

    /* Opus decode / encode (upstream libopus) */
    bool           is_opus_decode;
    bool           is_opus_encode;
    OpusDecoder   *opus_dec;
    OpusEncoder   *opus_enc;
    float         *opus_pcm;
    size_t         opus_pcm_cap;

    /* FFmpeg decode / encode (AAC, FLAC, MP3/MP2/MP1) */
    bool                is_ff_decode;
    ff_audio_decoder_t *ff_dec;
    bool                ff_flushed;
    double             *ff_tmp_buf;
    size_t              ff_tmp_cap;

    bool                is_ff_encode;
    ff_audio_encoder_t *ff_enc;
    bool                ff_enc_flushed;
    double             *ff_enc_pcm;
    size_t              ff_enc_pcm_cap;

    /* Upstream SRC engines (speexdsp for RT/Med/Low, libsamplerate for High/Max) */
    bool                 need_src;
    bool                 use_libsamplerate;
    SpeexResamplerState *speex_src;
    SRC_STATE           *lsr_src;
    float               *src_out_buf;
    size_t               src_out_cap; /* in frames */

    /* Pre-allocated normalized float FIFO in source sample rate, channel-mapped to dst channels */
    float   *fifo;
    size_t   fifo_frames;
    size_t   fifo_cap;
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

/* ---- Upstream Resampler Setup (speexdsp + libsamplerate) ---- */

static void ac_src_teardown(struct OpaqueAudioConverter *ac) {
    if (ac->speex_src) {
        speex_resampler_destroy(ac->speex_src);
        ac->speex_src = NULL;
    }
    if (ac->lsr_src) {
        src_delete(ac->lsr_src);
        ac->lsr_src = NULL;
    }
}

static bool ac_src_configure(struct OpaqueAudioConverter *ac) {
    ac_src_teardown(ac);
    ac->need_src = (fabs(ac->src.mSampleRate - ac->dst.mSampleRate) >= 1e-6);
    if (!ac->need_src) return true;

    UInt32 out_ch = ac->dst.mChannelsPerFrame;
    ac->use_libsamplerate = (ac->src_quality >= kAudioConverterQuality_High) ||
                            (ac->src_complexity == kAudioConverterSampleRateConverterComplexity_Mastering);

    if (ac->use_libsamplerate) {
        int conv_type = (ac->src_quality >= kAudioConverterQuality_Max ||
                         ac->src_complexity == kAudioConverterSampleRateConverterComplexity_Mastering)
                        ? SRC_SINC_BEST_QUALITY
                        : SRC_SINC_MEDIUM_QUALITY;
        int err = 0;
        ac->lsr_src = src_new(conv_type, (int)out_ch, &err);
        if (!ac->lsr_src || err != 0) return false;
    } else {
        int spx_q = 9; /* RT high stopband attenuation (>95 dB) */
        if (ac->src_quality <= kAudioConverterQuality_Min) spx_q = 4;
        else if (ac->src_quality <= kAudioConverterQuality_Low) spx_q = 7;
        else spx_q = 9;
        int err = 0;
        ac->speex_src = speex_resampler_init(out_ch,
                                             (spx_uint32_t)(ac->src.mSampleRate + 0.5),
                                             (spx_uint32_t)(ac->dst.mSampleRate + 0.5),
                                             spx_q, &err);
        if (!ac->speex_src || err != RESAMPLER_ERR_SUCCESS) return false;
        speex_resampler_skip_zeros(ac->speex_src);
    }

    if (!ac->src_out_buf) {
        ac->src_out_cap = AC_PREALLOC_SRC_OUT;
        ac->src_out_buf = (float *)calloc(ac->src_out_cap * out_ch, sizeof(float));
        if (!ac->src_out_buf) return false;
    }
    return true;
}

/* ---- FIFO management (pre-allocated for RT safety) ---- */

static bool ac_fifo_reserve(struct OpaqueAudioConverter *ac, size_t add_frames) {
    UInt32 out_ch = ac->dst.mChannelsPerFrame;
    size_t need = ac->fifo_frames + add_frames;
    if (need <= ac->fifo_cap) return true;
    size_t ncap = ac->fifo_cap ? ac->fifo_cap * 2 : AC_PREALLOC_FIFO_FR;
    while (ncap < need) ncap *= 2;
    float *nf = (float *)realloc(ac->fifo, ncap * out_ch * sizeof(float));
    if (!nf) return false;
    ac->fifo = nf;
    ac->fifo_cap = ncap;
    return true;
}

static void ac_map_channels_f(const struct OpaqueAudioConverter *ac,
                              const float *in_frame, UInt32 in_ch,
                              float *out_frame, UInt32 out_ch) {
    if (ac->channel_map && ac->channel_map_len >= out_ch) {
        for (UInt32 oc = 0; oc < out_ch; oc++) {
            SInt32 src_idx = ac->channel_map[oc];
            out_frame[oc] = (src_idx >= 0 && (UInt32)src_idx < in_ch) ? in_frame[src_idx] : 0.0f;
        }
        return;
    }
    if (in_ch == out_ch) {
        for (UInt32 c = 0; c < out_ch; c++) out_frame[c] = in_frame[c];
    } else if (in_ch == 1) {
        for (UInt32 c = 0; c < out_ch; c++) out_frame[c] = in_frame[0];
    } else if (out_ch == 1) {
        float sum = 0.0f;
        for (UInt32 c = 0; c < in_ch; c++) sum += in_frame[c];
        out_frame[0] = sum / (float)in_ch;
    } else {
        for (UInt32 c = 0; c < out_ch; c++) {
            out_frame[c] = (c < in_ch) ? in_frame[c] : 0.0f;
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

    float tmp_in[AC_MAX_CHANNELS];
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
            tmp_in[c] = sp ? (float)lpcm_read_sample(sp, &ac->src) : 0.0f;
        }
        ac_map_channels_f(ac, tmp_in, in_ch,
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
    float tmp_in[AC_MAX_CHANNELS] = { 0 };

    for (uint32_t f = 0; f < decoded; f++) {
        for (uint32_t c = 0; c < in_ch; c++) {
            tmp_in[c] = (float)((double)ac->alac_pcm[f * in_ch + c] / scale);
        }
        ac_map_channels_f(ac, tmp_in, in_ch,
                          ac->fifo + (ac->fifo_frames + f) * out_ch, out_ch);
    }
    ac->fifo_frames += decoded;
    return true;
}

static bool ac_append_opus_packet(struct OpaqueAudioConverter *ac,
                                  const uint8_t *pkt, size_t pkt_len) {
    if (!ac->opus_dec) return false;
    UInt32 in_ch = ac->src.mChannelsPerFrame;
    int decoded = opus_decode_float(ac->opus_dec, pkt, (opus_int32)pkt_len,
                                    ac->opus_pcm, (int)AC_OPUS_MAX_FRAME_FR, 0);
    if (decoded < 0) return false;
    if (decoded == 0) return true;
    if (!ac_fifo_reserve(ac, (size_t)decoded)) return false;

    UInt32 out_ch = ac->dst.mChannelsPerFrame;
    for (int f = 0; f < decoded; f++) {
        ac_map_channels_f(ac, ac->opus_pcm + (size_t)f * in_ch, in_ch,
                          ac->fifo + (ac->fifo_frames + (size_t)f) * out_ch, out_ch);
    }
    ac->fifo_frames += (size_t)decoded;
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
    float tmp_in[AC_MAX_CHANNELS] = { 0 };
    for (size_t f = 0; f < decoded; f++) {
        for (UInt32 c = 0; c < in_ch; c++) {
            tmp_in[c] = (float)ac->ff_tmp_buf[f * in_ch + c];
        }
        ac_map_channels_f(ac, tmp_in, in_ch,
                          ac->fifo + (ac->fifo_frames + f) * out_ch, out_ch);
    }
    ac->fifo_frames += decoded;
    return true;
}

static void ac_write_output_frame_f(const AudioStreamBasicDescription *dst,
                                    AudioBufferList *out_abl,
                                    UInt32 frame_idx,
                                    const float *samples) {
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
        if (dp) lpcm_write_sample(dp, dst, (double)samples[c]);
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
    bool src_opus = (inSourceFormat->mFormatID == kAudioFormatOpus);
    bool src_ff   = !src_opus && ff_is_supported_codec(inSourceFormat->mFormatID);

    bool dst_lpcm = (inDestinationFormat->mFormatID == kAudioFormatLinearPCM);
    bool dst_alac = (inDestinationFormat->mFormatID == kAudioFormatAppleLossless);
    bool dst_opus = (inDestinationFormat->mFormatID == kAudioFormatOpus);
    bool dst_ff   = ff_is_supported_encoder_codec(inDestinationFormat->mFormatID);

    bool valid_pair = (dst_lpcm && (src_lpcm || src_alac || src_opus || src_ff)) ||
                      (src_lpcm && (dst_alac || dst_opus || dst_ff));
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
    ac->src_quality    = kAudioConverterQuality_Medium; /* RT speexdsp default; High/Max -> libsamplerate */
    ac->src_complexity = kAudioConverterSampleRateConverterComplexity_Normal;
    ac->encode_bitrate = 128000U;
    ac->is_alac        = src_alac;
    ac->is_alac_encode = dst_alac;
    ac->is_opus_decode = src_opus;
    ac->is_opus_encode = dst_opus;
    ac->is_ff_decode   = src_ff;
    ac->is_ff_encode   = dst_ff;

    if (dst_lpcm) {
        ac->fifo_cap = AC_PREALLOC_FIFO_FR;
        ac->fifo = (float *)calloc(ac->fifo_cap * ac->dst.mChannelsPerFrame, sizeof(float));
        if (!ac->fifo) { free(ac); return kAudioConverterErr_UnspecifiedError; }
        if (!ac_src_configure(ac)) {
            AudioConverterDispose(ac);
            return kAudioConverterErr_FormatNotSupported;
        }
    }

    if (src_opus) {
        int sr = (int)(ac->src.mSampleRate + 0.5);
        int ch = (int)ac->src.mChannelsPerFrame;
        int err = OPUS_OK;
        ac->opus_dec = opus_decoder_create(sr, ch, &err);
        if (!ac->opus_dec || err != OPUS_OK) {
            AudioConverterDispose(ac);
            return kAudioConverterErr_FormatNotSupported;
        }
        ac->opus_pcm_cap = (size_t)AC_OPUS_MAX_FRAME_FR * (size_t)ch;
        ac->opus_pcm = (float *)calloc(ac->opus_pcm_cap, sizeof(float));
        if (!ac->opus_pcm) {
            AudioConverterDispose(ac);
            return kAudioConverterErr_UnspecifiedError;
        }
    }

    if (dst_opus) {
        int sr = (int)(ac->dst.mSampleRate + 0.5);
        int ch = (int)ac->dst.mChannelsPerFrame;
        int err = OPUS_OK;
        ac->opus_enc = opus_encoder_create(sr, ch, OPUS_APPLICATION_AUDIO, &err);
        if (!ac->opus_enc || err != OPUS_OK) {
            AudioConverterDispose(ac);
            return kAudioConverterErr_FormatNotSupported;
        }
        opus_encoder_ctl(ac->opus_enc, OPUS_SET_BITRATE(ac->encode_bitrate));
        if (ac->dst.mFramesPerPacket == 0) {
            ac->dst.mFramesPerPacket = (UInt32)((sr * 20) / 1000); /* 20 ms */
        }
        ac->opus_pcm_cap = (size_t)ac->dst.mFramesPerPacket * (size_t)ch;
        ac->opus_pcm = (float *)calloc(ac->opus_pcm_cap, sizeof(float));
        if (!ac->opus_pcm) {
            AudioConverterDispose(ac);
            return kAudioConverterErr_UnspecifiedError;
        }
    }

    if (dst_alac) {
        uint32_t flen = inDestinationFormat->mFramesPerPacket ? inDestinationFormat->mFramesPerPacket : 4096U;
        uint32_t bits = inSourceFormat->mBitsPerChannel ? inSourceFormat->mBitsPerChannel : 16U;
        if (bits != 16 && bits != 20 && bits != 24 && bits != 32) bits = 16U;
        if (!alac_encoder_init(&ac->alac_enc,
                               (uint32_t)(inDestinationFormat->mSampleRate + 0.5),
                               inDestinationFormat->mChannelsPerFrame,
                               bits, flen)) {
            AudioConverterDispose(ac);
            return kAudioConverterErr_FormatNotSupported;
        }
        ac->dst.mFramesPerPacket = flen;
    }

    if (dst_ff) {
        UInt32 flen = 0;
        ac->ff_enc = ff_encoder_create(inDestinationFormat->mFormatID,
                                       inDestinationFormat->mSampleRate,
                                       inDestinationFormat->mChannelsPerFrame,
                                       ac->encode_bitrate, &flen);
        if (!ac->ff_enc) {
            AudioConverterDispose(ac);
            return kAudioConverterErr_FormatNotSupported;
        }
        ac->dst.mFramesPerPacket = flen;
        ac->ff_enc_pcm_cap = (size_t)flen * (size_t)ac->dst.mChannelsPerFrame;
        ac->ff_enc_pcm = (double *)calloc(ac->ff_enc_pcm_cap, sizeof(double));
        if (!ac->ff_enc_pcm) {
            AudioConverterDispose(ac);
            return kAudioConverterErr_UnspecifiedError;
        }
    }

    *outAudioConverter = ac;
    return noErr;
}

OSStatus AudioConverterDispose(AudioConverterRef inAudioConverter) {
    if (!inAudioConverter) return kAudio_ParamError;
    struct OpaqueAudioConverter *ac = inAudioConverter;
    ac_src_teardown(ac);
    free(ac->src_out_buf);
    alac_decoder_free(&ac->alac);
    free(ac->alac_pcm);
    alac_encoder_free(&ac->alac_enc);
    free(ac->alac_enc_pcm);
    if (ac->opus_dec) opus_decoder_destroy(ac->opus_dec);
    if (ac->opus_enc) opus_encoder_destroy(ac->opus_enc);
    free(ac->opus_pcm);
    ff_decoder_destroy(ac->ff_dec);
    free(ac->ff_tmp_buf);
    ff_encoder_destroy(ac->ff_enc);
    free(ac->ff_enc_pcm);
    free(ac->magic_cookie);
    free(ac->channel_map);
    free(ac->fifo);
    free(ac);
    return noErr;
}

OSStatus AudioConverterReset(AudioConverterRef inAudioConverter) {
    if (!inAudioConverter) return kAudio_ParamError;
    struct OpaqueAudioConverter *ac = inAudioConverter;
    ac->fifo_frames    = 0;
    ac->eof_reached    = false;
    ac->ff_flushed     = false;
    ac->ff_enc_flushed = false;
    if (ac->speex_src) {
        speex_resampler_reset_mem(ac->speex_src);
        speex_resampler_skip_zeros(ac->speex_src);
    }
    if (ac->lsr_src)   src_reset(ac->lsr_src);
    if (ac->opus_dec)  opus_decoder_ctl(ac->opus_dec, OPUS_RESET_STATE);
    if (ac->opus_enc)  opus_encoder_ctl(ac->opus_enc, OPUS_RESET_STATE);
    if (ac->ff_dec)    ff_decoder_reset(ac->ff_dec);
    if (ac->ff_enc)    ff_encoder_reset(ac->ff_enc);
    return noErr;
}

OSStatus AudioConverterGetPropertyInfo(AudioConverterRef inAudioConverter,
                                       AudioConverterPropertyID inPropertyID,
                                       UInt32 *outSize,
                                       Boolean *outWritable) {
    if (!inAudioConverter) return kAudio_ParamError;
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
        case kAudioConverterSampleRateConverterComplexity:
        case kAudioConverterEncodeBitRate:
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
            if (ac->is_alac_encode) {
                sz = alac_encoder_get_magic_cookie_size(&ac->alac_enc);
            } else if (ac->is_ff_encode && ac->ff_enc) {
                const uint8_t *cd = NULL;
                UInt32 csz = 0;
                if (!ff_encoder_get_cookie(ac->ff_enc, &cd, &csz)) return kAudioConverterErr_PropertyNotSupported;
                sz = csz;
            } else {
                return kAudioConverterErr_PropertyNotSupported;
            }
            break;
        case kAudioConverterChannelMap:
            sz = (ac->channel_map ? ac->channel_map_len : ac->dst.mChannelsPerFrame) * sizeof(SInt32);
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
        return kAudio_ParamError;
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
            } else if (ac->is_opus_encode) {
                *(UInt32 *)outPropertyData = 4096U;
            } else if (ac->is_ff_encode) {
                *(UInt32 *)outPropertyData = 16384U;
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
        case kAudioConverterSampleRateConverterComplexity:
            if (*ioPropertyDataSize < sizeof(UInt32)) return kAudioConverterErr_BadPropertySizeError;
            *(UInt32 *)outPropertyData = ac->src_complexity;
            *ioPropertyDataSize = sizeof(UInt32);
            return noErr;
        case kAudioConverterEncodeBitRate:
            if (*ioPropertyDataSize < sizeof(UInt32)) return kAudioConverterErr_BadPropertySizeError;
            *(UInt32 *)outPropertyData = ac->encode_bitrate;
            *ioPropertyDataSize = sizeof(UInt32);
            return noErr;
        case kAudioConverterPrimeInfo: {
            if (*ioPropertyDataSize < sizeof(AudioConverterPrimeInfo)) return kAudioConverterErr_BadPropertySizeError;
            AudioConverterPrimeInfo pi = { 0, 0 };
            if (ac->speex_src) {
                pi.leadingFrames = (UInt32)speex_resampler_get_output_latency(ac->speex_src);
            }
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
            if (ac->is_alac_encode) {
                UInt32 need = alac_encoder_get_magic_cookie_size(&ac->alac_enc);
                if (*ioPropertyDataSize < need) return kAudioConverterErr_BadPropertySizeError;
                UInt32 got = *ioPropertyDataSize;
                if (!alac_encoder_get_magic_cookie(&ac->alac_enc, (uint8_t *)outPropertyData, &got)) {
                    return kAudioConverterErr_UnspecifiedError;
                }
                *ioPropertyDataSize = got;
                return noErr;
            }
            if (ac->is_ff_encode && ac->ff_enc) {
                const uint8_t *cd = NULL;
                UInt32 csz = 0;
                if (!ff_encoder_get_cookie(ac->ff_enc, &cd, &csz)) return kAudioConverterErr_PropertyNotSupported;
                if (*ioPropertyDataSize < csz) return kAudioConverterErr_BadPropertySizeError;
                memcpy(outPropertyData, cd, csz);
                *ioPropertyDataSize = csz;
                return noErr;
            }
            return kAudioConverterErr_PropertyNotSupported;
        }
        case kAudioConverterChannelMap: {
            UInt32 count = ac->channel_map ? ac->channel_map_len : ac->dst.mChannelsPerFrame;
            UInt32 need = count * sizeof(SInt32);
            if (*ioPropertyDataSize < need) return kAudioConverterErr_BadPropertySizeError;
            SInt32 *out = (SInt32 *)outPropertyData;
            if (ac->channel_map) {
                memcpy(out, ac->channel_map, need);
            } else {
                UInt32 in_ch = ac->src.mChannelsPerFrame;
                for (UInt32 c = 0; c < count; c++) {
                    if (c < in_ch) {
                        out[c] = (SInt32)c;
                    } else if (in_ch == 1U) {
                        out[c] = 0;
                    } else {
                        out[c] = -1;
                    }
                }
            }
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
    if (!inAudioConverter || !inPropertyData) return kAudio_ParamError;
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
            if ((inPropertyDataSize % sizeof(SInt32)) != 0) return kAudioConverterErr_BadPropertySizeError;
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
            if (ac->dst.mFormatID == kAudioFormatLinearPCM) {
                if (!ac_src_configure(ac)) return kAudioConverterErr_FormatNotSupported;
            }
            return noErr;
        case kAudioConverterSampleRateConverterComplexity:
            if (inPropertyDataSize < sizeof(UInt32)) return kAudioConverterErr_BadPropertySizeError;
            ac->src_complexity = *(const UInt32 *)inPropertyData;
            if (ac->dst.mFormatID == kAudioFormatLinearPCM) {
                if (!ac_src_configure(ac)) return kAudioConverterErr_FormatNotSupported;
            }
            return noErr;
        case kAudioConverterEncodeBitRate:
            if (inPropertyDataSize < sizeof(UInt32)) return kAudioConverterErr_BadPropertySizeError;
            ac->encode_bitrate = *(const UInt32 *)inPropertyData;
            if (ac->opus_enc) {
                opus_encoder_ctl(ac->opus_enc, OPUS_SET_BITRATE(ac->encode_bitrate));
            }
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
        return kAudio_ParamError;
    }
    struct OpaqueAudioConverter *ac = inAudioConverter;
    if (ac->is_alac || ac->is_alac_encode || ac->is_opus_decode || ac->is_opus_encode ||
        ac->is_ff_decode || ac->is_ff_encode) {
        return kAudioConverterErr_OperationNotSupported;
    }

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

/* Helper to pull `need_frames` of LPCM from input callback into interleaved float/double buffer */
static OSStatus ac_pull_lpcm_for_encode(struct OpaqueAudioConverter *ac,
                                        AudioConverterComplexInputDataProc inInputDataProc,
                                        void *inUserData,
                                        UInt32 need_frames,
                                        UInt32 dst_ch,
                                        float *out_f32,
                                        double *out_f64,
                                        UInt32 *out_got) {
    UInt32 got_frames = 0;
    bool in_non_inter = (ac->src.mFormatFlags & kAudioFormatFlagIsNonInterleaved) != 0;
    UInt32 stride = lpcm_sample_stride(&ac->src);

    while (got_frames < need_frames && !ac->eof_reached) {
        uint8_t abl_mem[sizeof(AudioBufferList) + AC_MAX_CHANNELS * sizeof(AudioBuffer)];
        AudioBufferList *in_abl = (AudioBufferList *)abl_mem;
        in_abl->mNumberBuffers = in_non_inter ? ac->src.mChannelsPerFrame : 1U;
        for (UInt32 b = 0; b < in_abl->mNumberBuffers; b++) {
            in_abl->mBuffers[b].mNumberChannels = in_non_inter ? 1U : ac->src.mChannelsPerFrame;
            in_abl->mBuffers[b].mDataByteSize   = 0;
            in_abl->mBuffers[b].mData           = NULL;
        }
        UInt32 in_pkts = need_frames - got_frames;
        AudioStreamPacketDescription *pkt_desc = NULL;
        OSStatus cb_st = inInputDataProc(ac, &in_pkts, in_abl, &pkt_desc, inUserData);
        if (cb_st != noErr) { *out_got = got_frames; return cb_st; }
        if (in_pkts == 0) { ac->eof_reached = true; break; }
        if (in_pkts > need_frames - got_frames) in_pkts = need_frames - got_frames;

        float tmp_in[AC_MAX_CHANNELS], tmp_out[AC_MAX_CHANNELS];
        for (UInt32 f = 0; f < in_pkts; f++) {
            for (UInt32 c = 0; c < ac->src.mChannelsPerFrame; c++) {
                const uint8_t *sp = NULL;
                if (in_non_inter) {
                    if (c < in_abl->mNumberBuffers && in_abl->mBuffers[c].mData)
                        sp = (const uint8_t *)in_abl->mBuffers[c].mData + (size_t)f * stride;
                } else if (in_abl->mBuffers[0].mData) {
                    sp = (const uint8_t *)in_abl->mBuffers[0].mData + (size_t)(f * ac->src.mChannelsPerFrame + c) * stride;
                }
                tmp_in[c] = sp ? (float)lpcm_read_sample(sp, &ac->src) : 0.0f;
            }
            ac_map_channels_f(ac, tmp_in, ac->src.mChannelsPerFrame, tmp_out, dst_ch);
            for (UInt32 c = 0; c < dst_ch; c++) {
                if (out_f32) out_f32[(size_t)(got_frames + f) * dst_ch + c] = tmp_out[c];
                if (out_f64) out_f64[(size_t)(got_frames + f) * dst_ch + c] = (double)tmp_out[c];
            }
        }
        got_frames += in_pkts;
    }

    *out_got = got_frames;
    return noErr;
}

OSStatus AudioConverterFillComplexBuffer(AudioConverterRef inAudioConverter,
                                         AudioConverterComplexInputDataProc inInputDataProc,
                                         void *inInputDataProcUserData,
                                         UInt32 *ioOutputDataPacketSize,
                                         AudioBufferList *outOutputData,
                                         AudioStreamPacketDescription *outPacketDescription) {
    if (!inAudioConverter || !inInputDataProc || !ioOutputDataPacketSize || !outOutputData) {
        return kAudio_ParamError;
    }
    struct OpaqueAudioConverter *ac = inAudioConverter;
    UInt32 req_out = *ioOutputDataPacketSize;
    UInt32 out_ch  = ac->dst.mChannelsPerFrame;

    if (req_out == 0) return noErr;
    /* Returning 0 packets from inInputDataProc only ends the current fill call;
     * callers (e.g. packet-by-packet decoders) may supply more data on the next call. */
    ac->eof_reached = false;

    /* ---- Opus Encode path (LPCM -> kAudioFormatOpus via libopus) ---- */
    if (ac->is_opus_encode) {
        if (outOutputData->mNumberBuffers < 1 || !outOutputData->mBuffers[0].mData) {
            *ioOutputDataPacketSize = 0;
            return kAudioConverterErr_UnspecifiedError;
        }
        uint8_t *out_base = (uint8_t *)outOutputData->mBuffers[0].mData;
        UInt32   out_cap  = outOutputData->mBuffers[0].mDataByteSize;
        UInt32   out_used = 0;
        UInt32   produced = 0;
        UInt32   flen     = ac->dst.mFramesPerPacket;

        for (UInt32 p = 0; p < req_out && !ac->eof_reached; p++) {
            UInt32 got = 0;
            OSStatus st = ac_pull_lpcm_for_encode(ac, inInputDataProc, inInputDataProcUserData,
                                                  flen, out_ch, ac->opus_pcm, NULL, &got);
            if (st != noErr) { *ioOutputDataPacketSize = produced; return st; }
            if (got == 0) break;
            if (got < flen) {
                memset(ac->opus_pcm + (size_t)got * out_ch, 0,
                       (size_t)(flen - got) * out_ch * sizeof(float));
            }
            if (out_cap <= out_used) break;
            opus_int32 nbytes = opus_encode_float(ac->opus_enc, ac->opus_pcm, (int)flen,
                                                  out_base + out_used, (opus_int32)(out_cap - out_used));
            if (nbytes < 0) {
                *ioOutputDataPacketSize = produced;
                outOutputData->mBuffers[0].mDataByteSize = out_used;
                return (produced > 0) ? noErr : kAudioConverterErr_UnspecifiedError;
            }
            if (outPacketDescription) {
                outPacketDescription[produced].mStartOffset            = (SInt64)out_used;
                outPacketDescription[produced].mVariableFramesInPacket = flen;
                outPacketDescription[produced].mDataByteSize           = (UInt32)nbytes;
            }
            out_used += (UInt32)nbytes;
            produced++;
        }
        outOutputData->mBuffers[0].mDataByteSize = out_used;
        *ioOutputDataPacketSize = produced;
        return noErr;
    }

    /* ---- FFmpeg Encode path (LPCM -> AAC / FLAC) ---- */
    if (ac->is_ff_encode) {
        if (outOutputData->mNumberBuffers < 1 || !outOutputData->mBuffers[0].mData) {
            *ioOutputDataPacketSize = 0;
            return kAudioConverterErr_UnspecifiedError;
        }
        uint8_t *out_base = (uint8_t *)outOutputData->mBuffers[0].mData;
        UInt32   out_cap  = outOutputData->mBuffers[0].mDataByteSize;
        UInt32   out_used = 0;
        UInt32   produced = 0;
        UInt32   flen     = ff_encoder_get_frame_size(ac->ff_enc);

        while (produced < req_out && !ac->ff_enc_flushed) {
            UInt32 got = 0;
            if (!ac->eof_reached) {
                OSStatus st = ac_pull_lpcm_for_encode(ac, inInputDataProc, inInputDataProcUserData,
                                                      flen, out_ch, NULL, ac->ff_enc_pcm, &got);
                if (st != noErr) { *ioOutputDataPacketSize = produced; return st; }
            }

            size_t step_bytes = 0;
            UInt32 step_pkts  = 0;
            AudioStreamPacketDescription *desc_ptr = outPacketDescription ? (outPacketDescription + produced) : NULL;

            if (got > 0) {
                if (got < flen) {
                    memset(ac->ff_enc_pcm + (size_t)got * out_ch, 0,
                           (size_t)(flen - got) * out_ch * sizeof(double));
                }
                if (!ff_encoder_encode_frames(ac->ff_enc, ac->ff_enc_pcm, flen,
                                              out_base + out_used, out_cap - out_used,
                                              &step_bytes, &step_pkts, desc_ptr,
                                              req_out - produced)) {
                    break;
                }
            } else {
                ac->ff_enc_flushed = true;
                ff_encoder_encode_frames(ac->ff_enc, NULL, 0,
                                         out_base + out_used, out_cap - out_used,
                                         &step_bytes, &step_pkts, desc_ptr,
                                         req_out - produced);
            }
            if (desc_ptr) {
                for (UInt32 k = 0; k < step_pkts; k++) {
                    desc_ptr[k].mStartOffset += (SInt64)out_used;
                }
            }
            out_used += (UInt32)step_bytes;
            produced += step_pkts;
        }
        outOutputData->mBuffers[0].mDataByteSize = out_used;
        *ioOutputDataPacketSize = produced;
        return noErr;
    }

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
                    float tmp_in[AC_MAX_CHANNELS], tmp_out[AC_MAX_CHANNELS];
                    for (UInt32 f = 0; f < in_pkts; f++) {
                        for (UInt32 c = 0; c < ac->src.mChannelsPerFrame; c++) {
                            const uint8_t *sp = NULL;
                            if (in_non_inter) {
                                if (c < in_abl->mNumberBuffers && in_abl->mBuffers[c].mData)
                                    sp = (const uint8_t *)in_abl->mBuffers[c].mData + (size_t)f * stride;
                            } else if (in_abl->mBuffers[0].mData) {
                                sp = (const uint8_t *)in_abl->mBuffers[0].mData + (size_t)(f * ac->src.mChannelsPerFrame + c) * stride;
                            }
                            tmp_in[c] = sp ? (float)lpcm_read_sample(sp, &ac->src) : 0.0f;
                        }
                        ac_map_channels_f(ac, tmp_in, ac->src.mChannelsPerFrame, tmp_out, ch);
                        uint8_t *dp = ac->alac_enc_pcm + (size_t)(got_frames + f) * bpf;
                        for (UInt32 c = 0; c < ch; c++) {
                            lpcm_write_sample(dp + (size_t)c * bps, &enc_fmt, (double)tmp_out[c]);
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

    /* ---- Decode / LPCM + Upstream SRC path ---- */
    double src_ratio = ac->dst.mSampleRate / ac->src.mSampleRate;
    UInt32 produced = 0;

    while (produced < req_out) {
        /* Pull more source frames into FIFO when needed */
        size_t min_fifo = ac->need_src
            ? (size_t)ceil((double)(req_out - produced) / src_ratio) + 64U
            : (size_t)(req_out - produced);
        if (min_fifo < 256U && ac->need_src) min_fifo = 256U;

        while (!ac->eof_reached && ac->fifo_frames < min_fifo) {
            uint8_t abl_mem[sizeof(AudioBufferList) + AC_MAX_CHANNELS * sizeof(AudioBuffer)];
            AudioBufferList *in_abl = (AudioBufferList *)abl_mem;
            bool is_compressed = (ac->is_alac || ac->is_opus_decode || ac->is_ff_decode);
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
                *ioOutputDataPacketSize = produced;
                return cb_st;
            }
            if (in_pkts == 0) {
                if (ac->is_ff_decode && !ac->ff_flushed && ac->ff_dec &&
                    produced == 0 && ac->fifo_frames == 0) {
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
                        *ioOutputDataPacketSize = produced;
                        return kAudioConverterErr_UnspecifiedError;
                    }
                }
            } else if (ac->is_opus_decode) {
                const uint8_t *base = (const uint8_t *)in_abl->mBuffers[0].mData;
                if (!base) { ac->eof_reached = true; break; }
                for (UInt32 p = 0; p < in_pkts; p++) {
                    SInt64 off = pkt_desc ? pkt_desc[p].mStartOffset : 0;
                    UInt32 len = pkt_desc ? pkt_desc[p].mDataByteSize : in_abl->mBuffers[0].mDataByteSize;
                    if (!ac_append_opus_packet(ac, base + off, len)) {
                        *ioOutputDataPacketSize = produced;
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
                        *ioOutputDataPacketSize = produced;
                        return kAudioConverterErr_UnspecifiedError;
                    }
                }
            } else {
                if (!ac_append_lpcm_abl(ac, in_abl, in_pkts)) {
                    *ioOutputDataPacketSize = produced;
                    return kAudioConverterErr_UnspecifiedError;
                }
            }
        }

        if (!ac->need_src) {
            UInt32 take = (ac->fifo_frames < (size_t)(req_out - produced))
                          ? (UInt32)ac->fifo_frames : (req_out - produced);
            if (take == 0) break;
            for (UInt32 f = 0; f < take; f++) {
                ac_write_output_frame_f(&ac->dst, outOutputData, produced + f,
                                        ac->fifo + (size_t)f * out_ch);
            }
            if (take < ac->fifo_frames) {
                memmove(ac->fifo, ac->fifo + (size_t)take * out_ch,
                        (ac->fifo_frames - take) * out_ch * sizeof(float));
            }
            ac->fifo_frames -= take;
            produced += take;
            if (ac->fifo_frames == 0 && ac->eof_reached) break;
        } else {
            UInt32 want = req_out - produced;
            if (want > ac->src_out_cap) want = (UInt32)ac->src_out_cap;
            if (ac->fifo_frames == 0 && !ac->eof_reached) break;

            size_t in_consumed = 0;
            UInt32 out_gen     = 0;

            if (ac->use_libsamplerate && ac->lsr_src) {
                SRC_DATA sd;
                memset(&sd, 0, sizeof(sd));
                sd.data_in       = ac->fifo;
                sd.input_frames  = (long)ac->fifo_frames;
                sd.data_out      = ac->src_out_buf;
                sd.output_frames = (long)want;
                sd.src_ratio     = src_ratio;
                sd.end_of_input  = ac->eof_reached ? 1 : 0;
                int err = src_process(ac->lsr_src, &sd);
                if (err != 0) {
                    *ioOutputDataPacketSize = produced;
                    return kAudioConverterErr_UnspecifiedError;
                }
                in_consumed = (size_t)sd.input_frames_used;
                out_gen     = (UInt32)sd.output_frames_gen;
            } else if (ac->speex_src) {
                if (ac->fifo_frames == 0) break;
                spx_uint32_t in_len  = (spx_uint32_t)ac->fifo_frames;
                spx_uint32_t out_len = (spx_uint32_t)want;
                int err = speex_resampler_process_interleaved_float(ac->speex_src,
                                                                    ac->fifo, &in_len,
                                                                    ac->src_out_buf, &out_len);
                if (err != RESAMPLER_ERR_SUCCESS) {
                    *ioOutputDataPacketSize = produced;
                    return kAudioConverterErr_UnspecifiedError;
                }
                in_consumed = (size_t)in_len;
                out_gen     = (UInt32)out_len;
            } else {
                break;
            }

            if (in_consumed > 0) {
                if (in_consumed < ac->fifo_frames) {
                    memmove(ac->fifo, ac->fifo + in_consumed * out_ch,
                            (ac->fifo_frames - in_consumed) * out_ch * sizeof(float));
                }
                ac->fifo_frames -= in_consumed;
            }
            for (UInt32 f = 0; f < out_gen; f++) {
                ac_write_output_frame_f(&ac->dst, outOutputData, produced + f,
                                        ac->src_out_buf + (size_t)f * out_ch);
            }
            produced += out_gen;

            if (out_gen == 0 && (in_consumed == 0 || ac->eof_reached)) break;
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

/* ========================================================================
 * AudioFormat Property API (SDK: AudioToolbox/AudioFormat.h)
 * ======================================================================== */

typedef struct {
    AudioChannelLayoutTag tag;
    UInt32                num_channels;
    UInt32                bitmap;
    const char           *name;
    AudioChannelLabel     labels[8];
} af_layout_entry_t;

static const af_layout_entry_t g_af_layouts[] = {
    {
        kAudioChannelLayoutTag_Mono,
        1U,
        kAudioChannelBit_Center,
        "Mono",
        { kAudioChannelLabel_Mono }
    },
    {
        kAudioChannelLayoutTag_Stereo,
        2U,
        kAudioChannelBit_Left | kAudioChannelBit_Right,
        "Stereo",
        { kAudioChannelLabel_Left, kAudioChannelLabel_Right }
    },
    {
        kAudioChannelLayoutTag_StereoHeadphones,
        2U,
        kAudioChannelBit_Left | kAudioChannelBit_Right,
        "Stereo Headphones",
        { kAudioChannelLabel_Left, kAudioChannelLabel_Right }
    },
    {
        kAudioChannelLayoutTag_MPEG_3_0_A,
        3U,
        kAudioChannelBit_Left | kAudioChannelBit_Right | kAudioChannelBit_Center,
        "3.0",
        { kAudioChannelLabel_Left, kAudioChannelLabel_Right, kAudioChannelLabel_Center }
    },
    {
        kAudioChannelLayoutTag_Quadraphonic,
        4U,
        kAudioChannelBit_Left | kAudioChannelBit_Right |
            kAudioChannelBit_LeftSurround | kAudioChannelBit_RightSurround,
        "Quadraphonic",
        { kAudioChannelLabel_Left, kAudioChannelLabel_Right,
          kAudioChannelLabel_LeftSurround, kAudioChannelLabel_RightSurround }
    },
    {
        kAudioChannelLayoutTag_MPEG_5_1_A,
        6U,
        kAudioChannelBit_Left | kAudioChannelBit_Right | kAudioChannelBit_Center |
            kAudioChannelBit_LFEScreen | kAudioChannelBit_LeftSurround |
            kAudioChannelBit_RightSurround,
        "5.1 (L R C LFE Ls Rs)",
        { kAudioChannelLabel_Left, kAudioChannelLabel_Right, kAudioChannelLabel_Center,
          kAudioChannelLabel_LFEScreen, kAudioChannelLabel_LeftSurround,
          kAudioChannelLabel_RightSurround }
    },
    {
        kAudioChannelLayoutTag_MPEG_5_1_B,
        6U,
        kAudioChannelBit_Left | kAudioChannelBit_Right | kAudioChannelBit_Center |
            kAudioChannelBit_LFEScreen | kAudioChannelBit_LeftSurround |
            kAudioChannelBit_RightSurround,
        "5.1 (L R Ls Rs C LFE)",
        { kAudioChannelLabel_Left, kAudioChannelLabel_Right,
          kAudioChannelLabel_LeftSurround, kAudioChannelLabel_RightSurround,
          kAudioChannelLabel_Center, kAudioChannelLabel_LFEScreen }
    },
    {
        kAudioChannelLayoutTag_MPEG_5_1_C,
        6U,
        kAudioChannelBit_Left | kAudioChannelBit_Right | kAudioChannelBit_Center |
            kAudioChannelBit_LFEScreen | kAudioChannelBit_LeftSurround |
            kAudioChannelBit_RightSurround,
        "5.1 (L C R Ls Rs LFE)",
        { kAudioChannelLabel_Left, kAudioChannelLabel_Center, kAudioChannelLabel_Right,
          kAudioChannelLabel_LeftSurround, kAudioChannelLabel_RightSurround,
          kAudioChannelLabel_LFEScreen }
    },
    {
        kAudioChannelLayoutTag_MPEG_5_1_D,
        6U,
        kAudioChannelBit_Left | kAudioChannelBit_Right | kAudioChannelBit_Center |
            kAudioChannelBit_LFEScreen | kAudioChannelBit_LeftSurround |
            kAudioChannelBit_RightSurround,
        "5.1 (C L R Ls Rs LFE)",
        { kAudioChannelLabel_Center, kAudioChannelLabel_Left, kAudioChannelLabel_Right,
          kAudioChannelLabel_LeftSurround, kAudioChannelLabel_RightSurround,
          kAudioChannelLabel_LFEScreen }
    },
    {
        kAudioChannelLayoutTag_MPEG_7_1_A,
        8U,
        kAudioChannelBit_Left | kAudioChannelBit_Right | kAudioChannelBit_Center |
            kAudioChannelBit_LFEScreen | kAudioChannelBit_LeftSurround |
            kAudioChannelBit_RightSurround | kAudioChannelBit_LeftCenter |
            kAudioChannelBit_RightCenter,
        "7.1 (L R C LFE Ls Rs Lc Rc)",
        { kAudioChannelLabel_Left, kAudioChannelLabel_Right, kAudioChannelLabel_Center,
          kAudioChannelLabel_LFEScreen, kAudioChannelLabel_LeftSurround,
          kAudioChannelLabel_RightSurround, kAudioChannelLabel_LeftCenter,
          kAudioChannelLabel_RightCenter }
    },
    {
        kAudioChannelLayoutTag_MPEG_7_1_C,
        8U,
        kAudioChannelBit_Left | kAudioChannelBit_Right | kAudioChannelBit_Center |
            kAudioChannelBit_LFEScreen | kAudioChannelBit_LeftSurround |
            kAudioChannelBit_RightSurround | kAudioChannelBit_LeftSurroundDirect |
            kAudioChannelBit_RightSurroundDirect,
        "7.1 (L R C LFE Ls Rs Rls Rrs)",
        { kAudioChannelLabel_Left, kAudioChannelLabel_Right, kAudioChannelLabel_Center,
          kAudioChannelLabel_LFEScreen, kAudioChannelLabel_LeftSurround,
          kAudioChannelLabel_RightSurround, kAudioChannelLabel_LeftSurroundDirect,
          kAudioChannelLabel_RightSurroundDirect }
    }
};

#define NUM_AF_LAYOUTS (sizeof(g_af_layouts) / sizeof(g_af_layouts[0]))

static const af_layout_entry_t *af_find_layout_by_tag(AudioChannelLayoutTag tag) {
    for (size_t i = 0; i < NUM_AF_LAYOUTS; i++) {
        if (g_af_layouts[i].tag == tag) return &g_af_layouts[i];
    }
    return NULL;
}

static const af_layout_entry_t *af_find_layout_by_bitmap(UInt32 bitmap) {
    for (size_t i = 0; i < NUM_AF_LAYOUTS; i++) {
        if (g_af_layouts[i].bitmap == bitmap) return &g_af_layouts[i];
    }
    return NULL;
}

static const af_layout_entry_t *af_find_layout_by_descriptions(const AudioChannelLayout *layout) {
    UInt32 n = layout->mNumberChannelDescriptions;
    for (size_t i = 0; i < NUM_AF_LAYOUTS; i++) {
        if (g_af_layouts[i].num_channels != n) continue;
        bool match = true;
        for (UInt32 c = 0; c < n; c++) {
            if (layout->mChannelDescriptions[c].mChannelLabel != g_af_layouts[i].labels[c]) {
                match = false;
                break;
            }
        }
        if (match) return &g_af_layouts[i];
    }
    return NULL;
}

static UInt32 af_layout_byte_size(UInt32 num_descriptions) {
    return (UInt32)(offsetof(AudioChannelLayout, mChannelDescriptions) +
                    (size_t)num_descriptions * sizeof(AudioChannelDescription));
}

static UInt32 af_channels_for_layout(const AudioChannelLayout *layout) {
    AudioChannelLayoutTag tag = layout->mChannelLayoutTag;
    if (tag == kAudioChannelLayoutTag_UseChannelDescriptions) {
        return layout->mNumberChannelDescriptions;
    }
    if (tag == kAudioChannelLayoutTag_UseChannelBitmap) {
        return (UInt32)__builtin_popcount(layout->mChannelBitmap);
    }
    const af_layout_entry_t *e = af_find_layout_by_tag(tag);
    if (e) return e->num_channels;
    return tag & 0xFFFFU;
}

OSStatus AudioFormatGetPropertyInfo(AudioFormatPropertyID inPropertyID,
                                    UInt32 inSpecifierSize,
                                    const void *inSpecifier,
                                    UInt32 *outPropertyDataSize) {
    if (!outPropertyDataSize) return kAudio_ParamError;

    switch (inPropertyID) {
        case kAudioFormatProperty_FormatInfo:
            *outPropertyDataSize = sizeof(AudioStreamBasicDescription);
            return noErr;

        case kAudioFormatProperty_FormatIsVBR:
        case kAudioFormatProperty_FormatIsExternallyFramed:
            if (!inSpecifier || inSpecifierSize < sizeof(AudioStreamBasicDescription)) {
                return kAudioFormatBadSpecifierSizeError;
            }
            *outPropertyDataSize = sizeof(UInt32);
            return noErr;

        case kAudioFormatProperty_FormatIsEncrypted:
            if (!inSpecifier || inSpecifierSize < sizeof(UInt32)) {
                return kAudioFormatBadSpecifierSizeError;
            }
            *outPropertyDataSize = sizeof(UInt32);
            return noErr;

        case kAudioFormatProperty_ChannelLayoutForTag: {
            if (!inSpecifier || inSpecifierSize < sizeof(AudioChannelLayoutTag)) {
                return kAudioFormatBadSpecifierSizeError;
            }
            AudioChannelLayoutTag tag = *(const AudioChannelLayoutTag *)inSpecifier;
            if (tag == kAudioChannelLayoutTag_UseChannelBitmap ||
                tag == kAudioChannelLayoutTag_UseChannelDescriptions) {
                return kAudioFormatUnknownFormatError;
            }
            const af_layout_entry_t *e = af_find_layout_by_tag(tag);
            if (!e) return kAudioFormatUnknownFormatError;
            *outPropertyDataSize = af_layout_byte_size(e->num_channels);
            return noErr;
        }

        case kAudioFormatProperty_TagForChannelLayout:
            if (!inSpecifier || inSpecifierSize < offsetof(AudioChannelLayout, mChannelDescriptions)) {
                return kAudioFormatBadSpecifierSizeError;
            }
            *outPropertyDataSize = sizeof(AudioChannelLayoutTag);
            return noErr;

        case kAudioFormatProperty_NumberOfChannelsForLayout:
            if (!inSpecifier || inSpecifierSize < offsetof(AudioChannelLayout, mChannelDescriptions)) {
                return kAudioFormatBadSpecifierSizeError;
            }
            *outPropertyDataSize = sizeof(UInt32);
            return noErr;

        case kAudioFormatProperty_BitmapForLayoutTag: {
            if (!inSpecifier || inSpecifierSize < sizeof(AudioChannelLayoutTag)) {
                return kAudioFormatBadSpecifierSizeError;
            }
            AudioChannelLayoutTag tag = *(const AudioChannelLayoutTag *)inSpecifier;
            if (!af_find_layout_by_tag(tag)) return kAudioFormatUnknownFormatError;
            *outPropertyDataSize = sizeof(UInt32);
            return noErr;
        }

        case kAudioFormatProperty_ChannelLayoutName:
            if (!inSpecifier || inSpecifierSize < offsetof(AudioChannelLayout, mChannelDescriptions)) {
                return kAudioFormatBadSpecifierSizeError;
            }
            *outPropertyDataSize = sizeof(CFStringRef);
            return noErr;

        case kAudioFormatProperty_FormatName:
            if (!inSpecifier || inSpecifierSize < sizeof(AudioStreamBasicDescription)) {
                return kAudioFormatBadSpecifierSizeError;
            }
            *outPropertyDataSize = sizeof(CFStringRef);
            return noErr;

        default:
            return kAudioFormatUnsupportedPropertyError;
    }
}

OSStatus AudioFormatGetProperty(AudioFormatPropertyID inPropertyID,
                                UInt32 inSpecifierSize,
                                const void *inSpecifier,
                                UInt32 *ioPropertyDataSize,
                                void *outPropertyData) {
    if (!ioPropertyDataSize) return kAudio_ParamError;

    switch (inPropertyID) {
        case kAudioFormatProperty_FormatInfo: {
            if (!outPropertyData) {
                *ioPropertyDataSize = sizeof(AudioStreamBasicDescription);
                return noErr;
            }
            if (*ioPropertyDataSize < sizeof(AudioStreamBasicDescription)) {
                return kAudioFormatBadPropertySizeError;
            }
            AudioStreamBasicDescription *asbd = (AudioStreamBasicDescription *)outPropertyData;
            if (asbd->mFormatID == kAudioFormatLinearPCM) {
                if (asbd->mFramesPerPacket == 0) asbd->mFramesPerPacket = 1U;
                bool non_inter = (asbd->mFormatFlags & kAudioFormatFlagIsNonInterleaved) != 0;
                UInt32 ch = asbd->mChannelsPerFrame;
                UInt32 bpc = (asbd->mBitsPerChannel > 0) ? ((asbd->mBitsPerChannel + 7U) / 8U) : 0U;
                if (asbd->mBytesPerFrame == 0 && bpc > 0 && ch > 0) {
                    asbd->mBytesPerFrame = non_inter ? bpc : (bpc * ch);
                }
                if (asbd->mBytesPerPacket == 0 && asbd->mBytesPerFrame > 0) {
                    asbd->mBytesPerPacket = asbd->mBytesPerFrame * asbd->mFramesPerPacket;
                }
                if (asbd->mBitsPerChannel == 0 && asbd->mBytesPerFrame > 0 && ch > 0) {
                    UInt32 per_ch = non_inter ? asbd->mBytesPerFrame : (asbd->mBytesPerFrame / ch);
                    asbd->mBitsPerChannel = per_ch * 8U;
                }
            } else if (asbd->mFormatID == kAudioFormatMPEG4AAC) {
                if (asbd->mFramesPerPacket == 0) asbd->mFramesPerPacket = 1024U;
            } else if (asbd->mFormatID == kAudioFormatAppleLossless) {
                if (asbd->mFramesPerPacket == 0) asbd->mFramesPerPacket = 4096U;
            } else if (asbd->mFormatID == kAudioFormatMPEGLayer3) {
                if (asbd->mFramesPerPacket == 0) asbd->mFramesPerPacket = 1152U;
            }
            *ioPropertyDataSize = sizeof(AudioStreamBasicDescription);
            return noErr;
        }

        case kAudioFormatProperty_FormatIsVBR: {
            if (!inSpecifier || inSpecifierSize < sizeof(AudioStreamBasicDescription)) {
                return kAudioFormatBadSpecifierSizeError;
            }
            if (!outPropertyData) {
                *ioPropertyDataSize = sizeof(UInt32);
                return noErr;
            }
            if (*ioPropertyDataSize < sizeof(UInt32)) {
                return kAudioFormatBadPropertySizeError;
            }
            const AudioStreamBasicDescription *asbd = (const AudioStreamBasicDescription *)inSpecifier;
            UInt32 is_vbr = (asbd->mFormatID == kAudioFormatLinearPCM)
                            ? 0U
                            : ((asbd->mBytesPerPacket == 0) ? 1U : 0U);
            *(UInt32 *)outPropertyData = is_vbr;
            *ioPropertyDataSize = sizeof(UInt32);
            return noErr;
        }

        case kAudioFormatProperty_FormatIsExternallyFramed: {
            if (!inSpecifier || inSpecifierSize < sizeof(AudioStreamBasicDescription)) {
                return kAudioFormatBadSpecifierSizeError;
            }
            if (!outPropertyData) {
                *ioPropertyDataSize = sizeof(UInt32);
                return noErr;
            }
            if (*ioPropertyDataSize < sizeof(UInt32)) {
                return kAudioFormatBadPropertySizeError;
            }
            const AudioStreamBasicDescription *asbd = (const AudioStreamBasicDescription *)inSpecifier;
            UInt32 ext_framed = (asbd->mFormatID == kAudioFormatLinearPCM) ? 0U : 1U;
            *(UInt32 *)outPropertyData = ext_framed;
            *ioPropertyDataSize = sizeof(UInt32);
            return noErr;
        }

        case kAudioFormatProperty_FormatIsEncrypted: {
            if (!inSpecifier || inSpecifierSize < sizeof(UInt32)) {
                return kAudioFormatBadSpecifierSizeError;
            }
            if (!outPropertyData) {
                *ioPropertyDataSize = sizeof(UInt32);
                return noErr;
            }
            if (*ioPropertyDataSize < sizeof(UInt32)) {
                return kAudioFormatBadPropertySizeError;
            }
            *(UInt32 *)outPropertyData = 0U;
            *ioPropertyDataSize = sizeof(UInt32);
            return noErr;
        }

        case kAudioFormatProperty_ChannelLayoutForTag: {
            if (!inSpecifier || inSpecifierSize < sizeof(AudioChannelLayoutTag)) {
                return kAudioFormatBadSpecifierSizeError;
            }
            AudioChannelLayoutTag tag = *(const AudioChannelLayoutTag *)inSpecifier;
            if (tag == kAudioChannelLayoutTag_UseChannelBitmap ||
                tag == kAudioChannelLayoutTag_UseChannelDescriptions) {
                return kAudioFormatUnknownFormatError;
            }
            const af_layout_entry_t *e = af_find_layout_by_tag(tag);
            if (!e) return kAudioFormatUnknownFormatError;
            UInt32 need = af_layout_byte_size(e->num_channels);
            if (!outPropertyData) {
                *ioPropertyDataSize = need;
                return noErr;
            }
            if (*ioPropertyDataSize < need) {
                return kAudioFormatBadPropertySizeError;
            }
            AudioChannelLayout *acl = (AudioChannelLayout *)outPropertyData;
            memset(acl, 0, need);
            acl->mChannelLayoutTag = e->tag;
            acl->mChannelBitmap = 0U;
            acl->mNumberChannelDescriptions = e->num_channels;
            for (UInt32 i = 0; i < e->num_channels; i++) {
                acl->mChannelDescriptions[i].mChannelLabel = e->labels[i];
            }
            *ioPropertyDataSize = need;
            return noErr;
        }

        case kAudioFormatProperty_TagForChannelLayout: {
            if (!inSpecifier || inSpecifierSize < offsetof(AudioChannelLayout, mChannelDescriptions)) {
                return kAudioFormatBadSpecifierSizeError;
            }
            if (!outPropertyData) {
                *ioPropertyDataSize = sizeof(AudioChannelLayoutTag);
                return noErr;
            }
            if (*ioPropertyDataSize < sizeof(AudioChannelLayoutTag)) {
                return kAudioFormatBadPropertySizeError;
            }
            const AudioChannelLayout *acl = (const AudioChannelLayout *)inSpecifier;
            AudioChannelLayoutTag out_tag = kAudioChannelLayoutTag_Unknown;
            if (acl->mChannelLayoutTag == kAudioChannelLayoutTag_UseChannelBitmap) {
                const af_layout_entry_t *e = af_find_layout_by_bitmap(acl->mChannelBitmap);
                if (!e) return kAudioFormatUnknownFormatError;
                out_tag = e->tag;
            } else if (acl->mChannelLayoutTag == kAudioChannelLayoutTag_UseChannelDescriptions) {
                UInt32 need_spec = af_layout_byte_size(acl->mNumberChannelDescriptions);
                if (inSpecifierSize < need_spec) return kAudioFormatBadSpecifierSizeError;
                const af_layout_entry_t *e = af_find_layout_by_descriptions(acl);
                if (!e) return kAudioFormatUnknownFormatError;
                out_tag = e->tag;
            } else {
                out_tag = acl->mChannelLayoutTag;
            }
            *(AudioChannelLayoutTag *)outPropertyData = out_tag;
            *ioPropertyDataSize = sizeof(AudioChannelLayoutTag);
            return noErr;
        }

        case kAudioFormatProperty_NumberOfChannelsForLayout: {
            if (!inSpecifier || inSpecifierSize < offsetof(AudioChannelLayout, mChannelDescriptions)) {
                return kAudioFormatBadSpecifierSizeError;
            }
            if (!outPropertyData) {
                *ioPropertyDataSize = sizeof(UInt32);
                return noErr;
            }
            if (*ioPropertyDataSize < sizeof(UInt32)) {
                return kAudioFormatBadPropertySizeError;
            }
            const AudioChannelLayout *acl = (const AudioChannelLayout *)inSpecifier;
            *(UInt32 *)outPropertyData = af_channels_for_layout(acl);
            *ioPropertyDataSize = sizeof(UInt32);
            return noErr;
        }

        case kAudioFormatProperty_BitmapForLayoutTag: {
            if (!inSpecifier || inSpecifierSize < sizeof(AudioChannelLayoutTag)) {
                return kAudioFormatBadSpecifierSizeError;
            }
            AudioChannelLayoutTag tag = *(const AudioChannelLayoutTag *)inSpecifier;
            const af_layout_entry_t *e = af_find_layout_by_tag(tag);
            if (!e) return kAudioFormatUnknownFormatError;
            if (!outPropertyData) {
                *ioPropertyDataSize = sizeof(UInt32);
                return noErr;
            }
            if (*ioPropertyDataSize < sizeof(UInt32)) {
                return kAudioFormatBadPropertySizeError;
            }
            *(UInt32 *)outPropertyData = e->bitmap;
            *ioPropertyDataSize = sizeof(UInt32);
            return noErr;
        }

        case kAudioFormatProperty_ChannelLayoutName: {
            if (!inSpecifier || inSpecifierSize < offsetof(AudioChannelLayout, mChannelDescriptions)) {
                return kAudioFormatBadSpecifierSizeError;
            }
            if (!outPropertyData) {
                *ioPropertyDataSize = sizeof(CFStringRef);
                return noErr;
            }
            if (*ioPropertyDataSize < sizeof(CFStringRef)) {
                return kAudioFormatBadPropertySizeError;
            }
            const AudioChannelLayout *acl = (const AudioChannelLayout *)inSpecifier;
            const af_layout_entry_t *e = NULL;
            if (acl->mChannelLayoutTag == kAudioChannelLayoutTag_UseChannelBitmap) {
                e = af_find_layout_by_bitmap(acl->mChannelBitmap);
            } else if (acl->mChannelLayoutTag == kAudioChannelLayoutTag_UseChannelDescriptions) {
                if (inSpecifierSize >= af_layout_byte_size(acl->mNumberChannelDescriptions)) {
                    e = af_find_layout_by_descriptions(acl);
                }
            } else {
                e = af_find_layout_by_tag(acl->mChannelLayoutTag);
            }
            const char *cname = e ? e->name : "Custom";
            CFStringRef s = CFStringCreateWithCString(kCFAllocatorDefault, cname, kCFStringEncodingUTF8);
            if (!s) return kAudioFormatUnspecifiedError;
            *(CFStringRef *)outPropertyData = s;
            *ioPropertyDataSize = sizeof(CFStringRef);
            return noErr;
        }

        case kAudioFormatProperty_FormatName: {
            if (!inSpecifier || inSpecifierSize < sizeof(AudioStreamBasicDescription)) {
                return kAudioFormatBadSpecifierSizeError;
            }
            if (!outPropertyData) {
                *ioPropertyDataSize = sizeof(CFStringRef);
                return noErr;
            }
            if (*ioPropertyDataSize < sizeof(CFStringRef)) {
                return kAudioFormatBadPropertySizeError;
            }
            const AudioStreamBasicDescription *asbd = (const AudioStreamBasicDescription *)inSpecifier;
            char fbuf[160];
            if (asbd->mFormatID == kAudioFormatLinearPCM) {
                const char *endian = (asbd->mFormatFlags & kAudioFormatFlagIsBigEndian)
                                         ? "big-endian"
                                         : "little-endian";
                const char *kind = (asbd->mFormatFlags & kAudioFormatFlagIsFloat)
                                       ? "floating point"
                                       : ((asbd->mFormatFlags & kAudioFormatFlagIsSignedInteger)
                                              ? "signed integer"
                                              : "unsigned integer");
                if (asbd->mBitsPerChannel > 0 && asbd->mChannelsPerFrame > 0 && asbd->mSampleRate > 0.0) {
                    snprintf(fbuf, sizeof(fbuf),
                             "Linear PCM, %u bit %s %s, %u channels, %.0f Hz",
                             (unsigned)asbd->mBitsPerChannel, endian, kind,
                             (unsigned)asbd->mChannelsPerFrame, asbd->mSampleRate);
                } else {
                    snprintf(fbuf, sizeof(fbuf), "Linear PCM");
                }
            } else {
                const char *base = "Audio Format";
                switch (asbd->mFormatID) {
                    case kAudioFormatMPEG4AAC:      base = "MPEG-4 AAC"; break;
                    case kAudioFormatAppleLossless: base = "Apple Lossless"; break;
                    case kAudioFormatFLAC:          base = "FLAC"; break;
                    case kAudioFormatOpus:          base = "Opus"; break;
                    case kAudioFormatMPEGLayer3:    base = "MPEG Layer 3"; break;
                    case kAudioFormatMPEGLayer2:    base = "MPEG Layer 2"; break;
                    case kAudioFormatMPEGLayer1:    base = "MPEG Layer 1"; break;
                    default: break;
                }
                if (asbd->mChannelsPerFrame > 0 && asbd->mSampleRate > 0.0) {
                    snprintf(fbuf, sizeof(fbuf), "%s, %u channels, %.0f Hz",
                             base, (unsigned)asbd->mChannelsPerFrame, asbd->mSampleRate);
                } else {
                    snprintf(fbuf, sizeof(fbuf), "%s", base);
                }
            }
            CFStringRef s = CFStringCreateWithCString(kCFAllocatorDefault, fbuf, kCFStringEncodingUTF8);
            if (!s) return kAudioFormatUnspecifiedError;
            *(CFStringRef *)outPropertyData = s;
            *ioPropertyDataSize = sizeof(CFStringRef);
            return noErr;
        }

        default:
            return kAudioFormatUnsupportedPropertyError;
    }
}
