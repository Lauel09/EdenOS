/* SPDX-License-Identifier: MPL-2.0 */
/*
 * ALACBridge.cpp -- Thin C-ABI bridge to upstream Apple macosforge/alac
 * (Apache-2.0) ALACDecoder and ALACEncoder.
 */

#include "ALACDecoder.h"

#include <alac/ALACDecoder.h>
#include <alac/ALACEncoder.h>
#include <alac/ALACBitUtilities.h>
#include <alac/ALACAudioTypes.h>

#include <stdlib.h>
#include <string.h>

extern "C" {

bool alac_decoder_init(alac_decoder_t *dec, const uint8_t *cookie, size_t cookie_len) {
    if (!dec || !cookie || cookie_len < 24) return false;
    alac_decoder_free(dec);

    ALACDecoder *impl = new ALACDecoder();
    if (!impl) return false;

    int32_t st = impl->Init(const_cast<uint8_t *>(cookie), (uint32_t)cookie_len);
    if (st != ALAC_noErr) {
        delete impl;
        return false;
    }

    dec->impl                   = impl;
    dec->cfg.frame_length       = impl->mConfig.frameLength;
    dec->cfg.compatible_version = impl->mConfig.compatibleVersion;
    dec->cfg.bit_depth          = impl->mConfig.bitDepth;
    dec->cfg.pb                 = impl->mConfig.pb;
    dec->cfg.mb                 = impl->mConfig.mb;
    dec->cfg.kb                 = impl->mConfig.kb;
    dec->cfg.num_channels       = impl->mConfig.numChannels;
    dec->cfg.max_run            = impl->mConfig.maxRun;
    dec->cfg.max_frame_bytes    = impl->mConfig.maxFrameBytes;
    dec->cfg.avg_bit_rate       = impl->mConfig.avgBitRate;
    dec->cfg.sample_rate        = impl->mConfig.sampleRate;
    dec->initialized            = true;
    return true;
}

void alac_decoder_free(alac_decoder_t *dec) {
    if (!dec) return;
    if (dec->impl) {
        delete static_cast<ALACDecoder *>(dec->impl);
        dec->impl = nullptr;
    }
    free(dec->raw_buf);
    dec->raw_buf     = nullptr;
    dec->raw_buf_cap = 0;
    dec->initialized = false;
}

bool alac_decoder_decode_packet(alac_decoder_t *dec,
                                const uint8_t  *pkt,
                                size_t          pkt_len,
                                int32_t        *out_interleaved,
                                uint32_t        max_frames,
                                uint32_t       *out_frames) {
    if (!dec || !dec->initialized || !dec->impl || !pkt || pkt_len == 0 ||
        !out_interleaved || !out_frames) {
        return false;
    }

    ALACDecoder *impl = static_cast<ALACDecoder *>(dec->impl);
    uint32_t ch       = dec->cfg.num_channels;
    uint32_t bits     = dec->cfg.bit_depth;
    uint32_t req_fr   = dec->cfg.frame_length;
    if (req_fr > max_frames) req_fr = max_frames;

    uint32_t bytes_per_sample = (bits == 16) ? 2U : (bits == 24 || bits == 20) ? 3U : 4U;
    size_t need_bytes = (size_t)req_fr * (size_t)ch * (size_t)bytes_per_sample;
    if (need_bytes > dec->raw_buf_cap) {
        uint8_t *nb = (uint8_t *)realloc(dec->raw_buf, need_bytes);
        if (!nb) return false;
        dec->raw_buf     = nb;
        dec->raw_buf_cap = need_bytes;
    }

    BitBuffer bb;
    BitBufferInit(&bb, const_cast<uint8_t *>(pkt), (uint32_t)pkt_len);

    uint32_t decoded = 0;
    int32_t st = impl->Decode(&bb, dec->raw_buf, req_fr, ch, &decoded);
    if (st != ALAC_noErr) {
        *out_frames = 0;
        return false;
    }
    if (decoded > max_frames) decoded = max_frames;

    size_t total_samples = (size_t)decoded * (size_t)ch;
    if (bits == 16) {
        const int16_t *s16 = (const int16_t *)dec->raw_buf;
        for (size_t i = 0; i < total_samples; i++) {
            out_interleaved[i] = (int32_t)s16[i];
        }
    } else if (bits == 24 || bits == 20) {
        /* macosforge/alac copyPredictorTo24/unmix24 writes 3-byte big-endian packed samples */
        const uint8_t *p = dec->raw_buf;
        for (size_t i = 0; i < total_samples; i++, p += 3) {
            uint32_t u = ((uint32_t)p[0] << 16) | ((uint32_t)p[1] << 8) | (uint32_t)p[2];
            int32_t  s = (int32_t)(u << 8) >> 8;
            if (bits == 20) s >>= 4;
            out_interleaved[i] = s;
        }
    } else {
        const int32_t *s32 = (const int32_t *)dec->raw_buf;
        memcpy(out_interleaved, s32, total_samples * sizeof(int32_t));
    }

    *out_frames = decoded;
    return true;
}

bool alac_encoder_init(alac_encoder_t *enc,
                       uint32_t        sample_rate,
                       uint32_t        num_channels,
                       uint32_t        bit_depth,
                       uint32_t        frame_length) {
    if (!enc || sample_rate == 0 || num_channels == 0 || num_channels > kALACMaxChannels) {
        return false;
    }
    alac_encoder_free(enc);

    uint32_t fmt_flag = 1;
    switch (bit_depth) {
        case 16: fmt_flag = 1; break;
        case 20: fmt_flag = 2; break;
        case 24: fmt_flag = 3; break;
        case 32: fmt_flag = 4; break;
        default: return false;
    }

    ALACEncoder *impl = new ALACEncoder();
    if (!impl) return false;

    uint32_t flen = frame_length ? frame_length : kALACDefaultFrameSize;
    impl->SetFrameSize(flen);

    AudioFormatDescription out_fmt;
    memset(&out_fmt, 0, sizeof(out_fmt));
    out_fmt.mSampleRate       = (double)sample_rate;
    out_fmt.mFormatID         = kALACFormatAppleLossless;
    out_fmt.mFormatFlags      = fmt_flag;
    out_fmt.mFramesPerPacket  = flen;
    out_fmt.mChannelsPerFrame = num_channels;

    if (impl->InitializeEncoder(out_fmt) != ALAC_noErr) {
        delete impl;
        return false;
    }

    enc->impl         = impl;
    enc->frame_length = flen;
    enc->sample_rate  = sample_rate;
    enc->num_channels = num_channels;
    enc->bit_depth    = bit_depth;
    enc->initialized  = true;
    return true;
}

void alac_encoder_free(alac_encoder_t *enc) {
    if (!enc) return;
    if (enc->impl) {
        delete static_cast<ALACEncoder *>(enc->impl);
        enc->impl = nullptr;
    }
    enc->initialized = false;
}

uint32_t alac_encoder_get_magic_cookie_size(alac_encoder_t *enc) {
    if (!enc || !enc->initialized || !enc->impl) return 0;
    return static_cast<ALACEncoder *>(enc->impl)->GetMagicCookieSize(enc->num_channels);
}

bool alac_encoder_get_magic_cookie(alac_encoder_t *enc,
                                   uint8_t        *out_cookie,
                                   uint32_t       *io_size) {
    if (!enc || !enc->initialized || !enc->impl || !out_cookie || !io_size) return false;
    static_cast<ALACEncoder *>(enc->impl)->GetMagicCookie(out_cookie, io_size);
    return (*io_size > 0);
}

bool alac_encoder_encode_packet(alac_encoder_t *enc,
                                const uint8_t  *in_pcm,
                                uint32_t        in_pcm_bytes,
                                uint8_t        *out_pkt,
                                uint32_t        out_pkt_cap,
                                uint32_t       *out_pkt_bytes) {
    if (!enc || !enc->initialized || !enc->impl || !in_pcm || in_pcm_bytes == 0 ||
        !out_pkt || !out_pkt_bytes) {
        return false;
    }

    uint32_t bps = (enc->bit_depth == 16) ? 2U : (enc->bit_depth == 24 || enc->bit_depth == 20) ? 3U : 4U;
    uint32_t bpf = bps * enc->num_channels;
    if (bpf == 0 || (in_pcm_bytes % bpf) != 0) return false;

    uint32_t max_out = enc->frame_length * enc->num_channels * 4U + 64U;
    if (out_pkt_cap < max_out && out_pkt_cap < in_pcm_bytes + 64U) {
        return false;
    }

    AudioFormatDescription in_fmt;
    memset(&in_fmt, 0, sizeof(in_fmt));
    in_fmt.mSampleRate       = (double)enc->sample_rate;
    in_fmt.mFormatID         = kALACFormatLinearPCM;
    in_fmt.mFormatFlags      = kALACFormatFlagIsSignedInteger | kALACFormatFlagIsPacked;
    in_fmt.mBytesPerPacket   = bpf;
    in_fmt.mFramesPerPacket  = 1;
    in_fmt.mBytesPerFrame    = bpf;
    in_fmt.mChannelsPerFrame = enc->num_channels;
    in_fmt.mBitsPerChannel   = enc->bit_depth;

    AudioFormatDescription out_fmt;
    memset(&out_fmt, 0, sizeof(out_fmt));
    out_fmt.mSampleRate       = (double)enc->sample_rate;
    out_fmt.mFormatID         = kALACFormatAppleLossless;
    out_fmt.mFramesPerPacket  = enc->frame_length;
    out_fmt.mChannelsPerFrame = enc->num_channels;

    int32_t io_bytes = (int32_t)in_pcm_bytes;
    int32_t st = static_cast<ALACEncoder *>(enc->impl)->Encode(
        in_fmt, out_fmt,
        const_cast<unsigned char *>(in_pcm),
        out_pkt,
        &io_bytes);
    if (st != ALAC_noErr || io_bytes <= 0) {
        *out_pkt_bytes = 0;
        return false;
    }

    *out_pkt_bytes = (uint32_t)io_bytes;
    return true;
}

} /* extern "C" */
