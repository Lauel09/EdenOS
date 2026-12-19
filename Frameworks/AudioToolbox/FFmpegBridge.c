/* SPDX-License-Identifier: MPL-2.0 */
/*
 * FFmpegBridge.c -- Thin wrapper around upstream LGPL-2.1+ FFmpeg
 * (libavformat, libavcodec, libswresample, libavutil) for compressed
 * container demuxing and audio decoding inside AudioToolbox.framework.
 */

#include "FFmpegBridge.h"

#include <libavcodec/avcodec.h>
#include <libavformat/avformat.h>
#include <libavutil/avutil.h>
#include <libavutil/channel_layout.h>
#include <libavutil/log.h>
#include <libavutil/mathematics.h>
#include <libavutil/mem.h>
#include <libswresample/swresample.h>

#include <stdlib.h>
#include <string.h>

static void ff_quiet_logs_once(void) {
    static bool s_done = false;
    if (!s_done) {
        av_log_set_level(AV_LOG_QUIET);
        s_done = true;
    }
}

/* ---- AVIO adapter over AudioFile callbacks ---- */

typedef struct {
    void                 *io_ctx;
    AudioFile_ReadProc    read_fn;
    AudioFile_GetSizeProc getsize_fn;
    SInt64                pos;
    SInt64                size;
} ff_avio_state_t;

static int ff_avio_read(void *opaque, uint8_t *buf, int buf_size) {
    ff_avio_state_t *st = (ff_avio_state_t *)opaque;
    if (!st || !st->read_fn || buf_size <= 0) return AVERROR_EOF;
    if (st->pos >= st->size) return AVERROR_EOF;

    UInt32 req = (UInt32)buf_size;
    if (st->pos + (SInt64)req > st->size) {
        req = (UInt32)(st->size - st->pos);
    }
    if (req == 0) return AVERROR_EOF;

    UInt32 got = 0;
    OSStatus rc = st->read_fn(st->io_ctx, st->pos, req, buf, &got);
    if (got == 0) return (rc == kAudioFileEndOfFileError || rc == noErr) ? AVERROR_EOF : AVERROR(EIO);
    st->pos += (SInt64)got;
    return (int)got;
}

static int64_t ff_avio_seek(void *opaque, int64_t offset, int whence) {
    ff_avio_state_t *st = (ff_avio_state_t *)opaque;
    if (!st) return -1;
    if (whence == AVSEEK_SIZE) return (int64_t)st->size;

    int64_t target = 0;
    int base = whence & ~AVSEEK_FORCE;
    if (base == SEEK_SET) target = offset;
    else if (base == SEEK_CUR) target = (int64_t)st->pos + offset;
    else if (base == SEEK_END) target = (int64_t)st->size + offset;
    else return -1;

    if (target < 0) target = 0;
    if (target > (int64_t)st->size) target = (int64_t)st->size;
    st->pos = (SInt64)target;
    return target;
}

static AudioFileTypeID ff_map_file_type(const char *fmt_name) {
    if (!fmt_name) return kAudioFileM4AType;
    if (strstr(fmt_name, "mp3"))  return kAudioFileMP3Type;
    if (strstr(fmt_name, "flac")) return kAudioFileFLACType;
    if (strstr(fmt_name, "aiff")) return kAudioFileAIFFType;
    if (strstr(fmt_name, "wav"))  return kAudioFileWAVEType;
    if (strstr(fmt_name, "caf"))  return kAudioFileCAFType;
    if (strstr(fmt_name, "aac"))  return kAudioFileAAC_ADTSType;
    if (strstr(fmt_name, "m4a"))  return kAudioFileM4AType;
    if (strstr(fmt_name, "mp4") || strstr(fmt_name, "mov")) return kAudioFileM4AType;
    return kAudioFileM4AType;
}

static bool ff_map_codec_to_asbd(const AVCodecParameters *par, AudioStreamBasicDescription *asbd) {
    memset(asbd, 0, sizeof(*asbd));
    asbd->mSampleRate       = (Float64)(par->sample_rate > 0 ? par->sample_rate : 44100);
    asbd->mChannelsPerFrame = (UInt32)(par->ch_layout.nb_channels > 0 ? par->ch_layout.nb_channels : 2);

    switch (par->codec_id) {
        case AV_CODEC_ID_AAC:
        case AV_CODEC_ID_AAC_LATM:
            asbd->mFormatID        = kAudioFormatMPEG4AAC;
            asbd->mFramesPerPacket = (UInt32)(par->frame_size > 0 ? par->frame_size : 1024);
            return true;
        case AV_CODEC_ID_MP3:
            asbd->mFormatID        = kAudioFormatMPEGLayer3;
            asbd->mFramesPerPacket = (UInt32)(par->frame_size > 0 ? par->frame_size :
                                     (par->sample_rate >= 32000 ? 1152 : 576));
            return true;
        case AV_CODEC_ID_MP2:
            asbd->mFormatID        = kAudioFormatMPEGLayer2;
            asbd->mFramesPerPacket = (UInt32)(par->frame_size > 0 ? par->frame_size : 1152);
            return true;
        case AV_CODEC_ID_MP1:
            asbd->mFormatID        = kAudioFormatMPEGLayer1;
            asbd->mFramesPerPacket = (UInt32)(par->frame_size > 0 ? par->frame_size : 384);
            return true;
        case AV_CODEC_ID_FLAC:
            asbd->mFormatID        = kAudioFormatFLAC;
            asbd->mFramesPerPacket = (UInt32)(par->frame_size > 0 ? par->frame_size : 4096);
            asbd->mBitsPerChannel  = (UInt32)(par->bits_per_raw_sample > 0 ? par->bits_per_raw_sample : 16);
            return true;
        case AV_CODEC_ID_ALAC:
            asbd->mFormatID        = kAudioFormatAppleLossless;
            asbd->mFramesPerPacket = (UInt32)(par->frame_size > 0 ? par->frame_size : 4096);
            switch (par->bits_per_raw_sample) {
                case 20: asbd->mFormatFlags = kAppleLosslessFormatFlag_20BitSourceData; break;
                case 24: asbd->mFormatFlags = kAppleLosslessFormatFlag_24BitSourceData; break;
                case 32: asbd->mFormatFlags = kAppleLosslessFormatFlag_32BitSourceData; break;
                default: asbd->mFormatFlags = kAppleLosslessFormatFlag_16BitSourceData; break;
            }
            return true;
        case AV_CODEC_ID_OPUS:
            asbd->mFormatID        = kAudioFormatOpus;
            asbd->mFramesPerPacket = 960;
            return true;
        case AV_CODEC_ID_PCM_S16LE:
        case AV_CODEC_ID_PCM_S16BE:
        case AV_CODEC_ID_PCM_S24LE:
        case AV_CODEC_ID_PCM_S24BE:
        case AV_CODEC_ID_PCM_S32LE:
        case AV_CODEC_ID_PCM_S32BE:
        case AV_CODEC_ID_PCM_F32LE:
        case AV_CODEC_ID_PCM_F32BE:
        case AV_CODEC_ID_PCM_F64LE:
        case AV_CODEC_ID_PCM_F64BE:
        case AV_CODEC_ID_PCM_U8:
        case AV_CODEC_ID_PCM_S8: {
            asbd->mFormatID        = kAudioFormatLinearPCM;
            asbd->mFramesPerPacket = 1;
            UInt32 flags = kAudioFormatFlagIsPacked;
            UInt32 bits  = 16;
            if (par->codec_id == AV_CODEC_ID_PCM_U8) { bits = 8; }
            else if (par->codec_id == AV_CODEC_ID_PCM_S8) { bits = 8; flags |= kAudioFormatFlagIsSignedInteger; }
            else if (par->codec_id == AV_CODEC_ID_PCM_S16LE) { bits = 16; flags |= kAudioFormatFlagIsSignedInteger; }
            else if (par->codec_id == AV_CODEC_ID_PCM_S16BE) { bits = 16; flags |= kAudioFormatFlagIsSignedInteger | kAudioFormatFlagIsBigEndian; }
            else if (par->codec_id == AV_CODEC_ID_PCM_S24LE) { bits = 24; flags |= kAudioFormatFlagIsSignedInteger; }
            else if (par->codec_id == AV_CODEC_ID_PCM_S24BE) { bits = 24; flags |= kAudioFormatFlagIsSignedInteger | kAudioFormatFlagIsBigEndian; }
            else if (par->codec_id == AV_CODEC_ID_PCM_S32LE) { bits = 32; flags |= kAudioFormatFlagIsSignedInteger; }
            else if (par->codec_id == AV_CODEC_ID_PCM_S32BE) { bits = 32; flags |= kAudioFormatFlagIsSignedInteger | kAudioFormatFlagIsBigEndian; }
            else if (par->codec_id == AV_CODEC_ID_PCM_F32LE) { bits = 32; flags |= kAudioFormatFlagIsFloat; }
            else if (par->codec_id == AV_CODEC_ID_PCM_F32BE) { bits = 32; flags |= kAudioFormatFlagIsFloat | kAudioFormatFlagIsBigEndian; }
            else if (par->codec_id == AV_CODEC_ID_PCM_F64LE) { bits = 64; flags |= kAudioFormatFlagIsFloat; }
            else if (par->codec_id == AV_CODEC_ID_PCM_F64BE) { bits = 64; flags |= kAudioFormatFlagIsFloat | kAudioFormatFlagIsBigEndian; }
            asbd->mFormatFlags    = flags;
            asbd->mBitsPerChannel = bits;
            asbd->mBytesPerFrame  = asbd->mChannelsPerFrame * (bits / 8U);
            asbd->mBytesPerPacket = asbd->mBytesPerFrame;
            return true;
        }
        default:
            return false;
    }
}

void ff_demux_result_free(ff_demux_result_t *res) {
    if (!res) return;
    free(res->magic_cookie);
    free(res->packet_blob);
    free(res->pkt_offsets);
    free(res->pkt_sizes);
    free(res->pkt_frames);
    memset(res, 0, sizeof(*res));
}

bool ff_demux_from_callbacks(void                 *io_ctx,
                             AudioFile_ReadProc    read_fn,
                             AudioFile_GetSizeProc getsize_fn,
                             ff_demux_result_t    *out) {
    if (!read_fn || !getsize_fn || !out) return false;
    ff_quiet_logs_once();
    memset(out, 0, sizeof(*out));

    SInt64 fsz = getsize_fn(io_ctx);
    if (fsz <= 0) return false;

    ff_avio_state_t avio_st = { io_ctx, read_fn, getsize_fn, 0, fsz };
    const int avio_buf_sz = 32768;
    unsigned char *avio_buf = (unsigned char *)av_malloc(avio_buf_sz);
    if (!avio_buf) return false;

    AVIOContext *avio = avio_alloc_context(avio_buf, avio_buf_sz, 0,
                                           &avio_st, ff_avio_read, NULL, ff_avio_seek);
    if (!avio) {
        av_free(avio_buf);
        return false;
    }

    AVFormatContext *fmt = avformat_alloc_context();
    if (!fmt) {
        av_freep(&avio->buffer);
        avio_context_free(&avio);
        return false;
    }
    fmt->pb = avio;
    fmt->flags |= AVFMT_FLAG_CUSTOM_IO;

    if (avformat_open_input(&fmt, NULL, NULL, NULL) < 0) {
        /* avformat_open_input frees fmt on failure */
        av_freep(&avio->buffer);
        avio_context_free(&avio);
        return false;
    }

    if (avformat_find_stream_info(fmt, NULL) < 0) {
        avformat_close_input(&fmt);
        av_freep(&avio->buffer);
        avio_context_free(&avio);
        return false;
    }

    int aidx = av_find_best_stream(fmt, AVMEDIA_TYPE_AUDIO, -1, -1, NULL, 0);
    if (aidx < 0) {
        avformat_close_input(&fmt);
        av_freep(&avio->buffer);
        avio_context_free(&avio);
        return false;
    }

    AVStream *st = fmt->streams[aidx];
    AVCodecParameters *par = st->codecpar;
    if (!ff_map_codec_to_asbd(par, &out->asbd)) {
        avformat_close_input(&fmt);
        av_freep(&avio->buffer);
        avio_context_free(&avio);
        return false;
    }

    out->file_type = ff_map_file_type(fmt->iformat ? fmt->iformat->name : NULL);

    if (par->extradata && par->extradata_size > 0) {
        out->magic_cookie = (uint8_t *)malloc((size_t)par->extradata_size);
        if (out->magic_cookie) {
            memcpy(out->magic_cookie, par->extradata, (size_t)par->extradata_size);
            out->magic_cookie_size = (UInt32)par->extradata_size;
        }
    }

    /* Read all packets for the selected audio stream */
    size_t blob_cap = 0, blob_len = 0;
    size_t pkt_cap  = 0, pkt_cnt  = 0;
    UInt32 max_psz  = 0;
    int64_t sum_dur_frames = 0;

    AVPacket *pkt = av_packet_alloc();
    if (!pkt) {
        ff_demux_result_free(out);
        avformat_close_input(&fmt);
        av_freep(&avio->buffer);
        avio_context_free(&avio);
        return false;
    }

    bool is_lpcm = (out->asbd.mFormatID == kAudioFormatLinearPCM);
    UInt32 lpcm_bpf = out->asbd.mBytesPerFrame ? out->asbd.mBytesPerFrame : 4U;

    while (av_read_frame(fmt, pkt) >= 0) {
        if (pkt->stream_index == aidx && pkt->size > 0) {
            if (blob_len + (size_t)pkt->size > blob_cap) {
                size_t ncap = blob_cap ? blob_cap * 2 : 65536;
                while (ncap < blob_len + (size_t)pkt->size) ncap *= 2;
                uint8_t *nb = (uint8_t *)realloc(out->packet_blob, ncap);
                if (!nb) { av_packet_unref(pkt); break; }
                out->packet_blob = nb;
                blob_cap = ncap;
            }
            memcpy(out->packet_blob + blob_len, pkt->data, (size_t)pkt->size);

            if (!is_lpcm) {
                if (pkt_cnt + 1 > pkt_cap) {
                    size_t ncap = pkt_cap ? pkt_cap * 2 : 256;
                    SInt64 *no = (SInt64 *)realloc(out->pkt_offsets, ncap * sizeof(SInt64));
                    UInt32 *ns = (UInt32 *)realloc(out->pkt_sizes, ncap * sizeof(UInt32));
                    UInt32 *nf = (UInt32 *)realloc(out->pkt_frames, ncap * sizeof(UInt32));
                    if (!no || !ns || !nf) {
                        free(no); free(ns); free(nf);
                        av_packet_unref(pkt);
                        break;
                    }
                    out->pkt_offsets = no;
                    out->pkt_sizes   = ns;
                    out->pkt_frames  = nf;
                    pkt_cap = ncap;
                }

                UInt32 pframes = out->asbd.mFramesPerPacket;
                if (pkt->duration > 0 && st->time_base.den > 0 && par->sample_rate > 0) {
                    int64_t df = av_rescale_q(pkt->duration, st->time_base,
                                              (AVRational){1, par->sample_rate});
                    if (df > 0 && df < 1000000) pframes = (UInt32)df;
                }
                out->pkt_offsets[pkt_cnt] = (SInt64)blob_len;
                out->pkt_sizes[pkt_cnt]   = (UInt32)pkt->size;
                out->pkt_frames[pkt_cnt]  = pframes;
                if ((UInt32)pkt->size > max_psz) max_psz = (UInt32)pkt->size;
                sum_dur_frames += pframes;
                pkt_cnt++;
            }

            blob_len += (size_t)pkt->size;
        }
        av_packet_unref(pkt);
    }

    av_packet_free(&pkt);

    out->packet_blob_size = (UInt64)blob_len;
    if (is_lpcm) {
        out->packet_count    = lpcm_bpf ? ((UInt64)blob_len / lpcm_bpf) : 0;
        out->max_packet_size = lpcm_bpf;
        out->has_pakt        = false;
    } else {
        out->packet_count    = (UInt64)pkt_cnt;
        out->max_packet_size = max_psz;
        int64_t valid_frames = sum_dur_frames;
        if (st->duration > 0 && st->time_base.den > 0 && par->sample_rate > 0) {
            int64_t sd = av_rescale_q(st->duration, st->time_base,
                                      (AVRational){1, par->sample_rate});
            if (sd > 0) valid_frames = sd;
        } else if (fmt->duration > 0 && par->sample_rate > 0 && valid_frames == 0) {
            valid_frames = av_rescale(fmt->duration, par->sample_rate, AV_TIME_BASE);
        }
        out->pakt_info.mPrimingFrames     = (SInt32)(par->initial_padding > 0 ? par->initial_padding : 0);
        out->pakt_info.mRemainderFrames   = (SInt32)(par->trailing_padding > 0 ? par->trailing_padding : 0);
        /* Subtract priming/remainder if valid_frames equals raw packet sum */
        if (valid_frames == sum_dur_frames &&
            valid_frames > (int64_t)out->pakt_info.mPrimingFrames + (int64_t)out->pakt_info.mRemainderFrames) {
            valid_frames -= (int64_t)out->pakt_info.mPrimingFrames + (int64_t)out->pakt_info.mRemainderFrames;
        }
        out->pakt_info.mNumberValidFrames = (SInt64)valid_frames;
        out->has_pakt = true;
    }

    avformat_close_input(&fmt);
    av_freep(&avio->buffer);
    avio_context_free(&avio);

    if (out->packet_count == 0) {
        ff_demux_result_free(out);
        return false;
    }
    return true;
}

/* ---- FFmpeg Audio Codec Decoder ---- */

struct ff_audio_decoder {
    AVCodecContext *ctx;
    AVFrame        *frame;
    AVPacket       *pkt;
    SwrContext     *swr;
    int             swr_in_rate;
    int             swr_in_ch;
    enum AVSampleFormat swr_in_fmt;
};

static enum AVCodecID ff_format_to_codec_id(UInt32 format_id) {
    switch (format_id) {
        case kAudioFormatMPEG4AAC:   return AV_CODEC_ID_AAC;
        case kAudioFormatMPEGLayer3: return AV_CODEC_ID_MP3;
        case kAudioFormatMPEGLayer2: return AV_CODEC_ID_MP2;
        case kAudioFormatMPEGLayer1: return AV_CODEC_ID_MP1;
        case kAudioFormatFLAC:       return AV_CODEC_ID_FLAC;
        case kAudioFormatOpus:       return AV_CODEC_ID_OPUS;
        default:                     return AV_CODEC_ID_NONE;
    }
}

bool ff_is_supported_codec(UInt32 format_id) {
    return ff_format_to_codec_id(format_id) != AV_CODEC_ID_NONE;
}

/*
 * If an AAC magic cookie is an MP4 ES_Descriptor (tag 0x03) instead of raw
 * AudioSpecificConfig, locate the DecoderSpecificInfo (tag 0x05) payload.
 */
static void ff_extract_aac_asc(const uint8_t *cookie, UInt32 cookie_size,
                               const uint8_t **out_ptr, UInt32 *out_size) {
    *out_ptr  = cookie;
    *out_size = cookie_size;
    if (!cookie || cookie_size < 4 || cookie[0] != 0x03) return;

    /* Walk simple ESDS tag structure looking for tag 0x05 */
    size_t pos = 0;
    while (pos + 2 < cookie_size) {
        uint8_t tag = cookie[pos++];
        uint32_t len = 0;
        for (int i = 0; i < 4 && pos < cookie_size; i++) {
            uint8_t b = cookie[pos++];
            len = (len << 7) | (b & 0x7FU);
            if (!(b & 0x80U)) break;
        }
        if (tag == 0x03) {
            /* ES_Descriptor: skip ES_ID (2) + flags (1) */
            if (pos + 3 > cookie_size) return;
            uint8_t flags = cookie[pos + 2];
            pos += 3;
            if (flags & 0x80) pos += 2;
            if (flags & 0x40) { if (pos < cookie_size) pos += 1 + cookie[pos]; }
            if (flags & 0x20) pos += 2;
        } else if (tag == 0x04) {
            /* DecoderConfigDescriptor: skip 13-byte fixed header */
            if (pos + 13 > cookie_size) return;
            pos += 13;
        } else if (tag == 0x05) {
            if (len > 0 && pos + len <= cookie_size) {
                *out_ptr  = cookie + pos;
                *out_size = len;
            }
            return;
        } else {
            pos += len;
        }
    }
}

ff_audio_decoder_t *ff_decoder_create(UInt32         format_id,
                                      double         sample_rate,
                                      UInt32         channels,
                                      const uint8_t *cookie,
                                      UInt32         cookie_size) {
    ff_quiet_logs_once();
    enum AVCodecID cid = ff_format_to_codec_id(format_id);
    if (cid == AV_CODEC_ID_NONE) return NULL;

    const AVCodec *codec = avcodec_find_decoder(cid);
    if (!codec) return NULL;

    ff_audio_decoder_t *dec = (ff_audio_decoder_t *)calloc(1, sizeof(*dec));
    if (!dec) return NULL;

    dec->ctx = avcodec_alloc_context3(codec);
    dec->frame = av_frame_alloc();
    dec->pkt = av_packet_alloc();
    if (!dec->ctx || !dec->frame || !dec->pkt) {
        ff_decoder_destroy(dec);
        return NULL;
    }

    dec->ctx->sample_rate = (int)(sample_rate > 0.0 ? sample_rate : 44100.0);
    av_channel_layout_default(&dec->ctx->ch_layout, (int)(channels > 0 ? channels : 2));

    if (cookie && cookie_size > 0) {
        const uint8_t *ed = cookie;
        UInt32 ed_sz = cookie_size;
        if (format_id == kAudioFormatMPEG4AAC) {
            ff_extract_aac_asc(cookie, cookie_size, &ed, &ed_sz);
        }
        dec->ctx->extradata = (uint8_t *)av_mallocz((size_t)ed_sz + AV_INPUT_BUFFER_PADDING_SIZE);
        if (!dec->ctx->extradata) {
            ff_decoder_destroy(dec);
            return NULL;
        }
        memcpy(dec->ctx->extradata, ed, ed_sz);
        dec->ctx->extradata_size = (int)ed_sz;
    }

    if (avcodec_open2(dec->ctx, codec, NULL) < 0) {
        ff_decoder_destroy(dec);
        return NULL;
    }

    dec->swr_in_fmt = AV_SAMPLE_FMT_NONE;
    return dec;
}

void ff_decoder_destroy(ff_audio_decoder_t *dec) {
    if (!dec) return;
    if (dec->swr)   swr_free(&dec->swr);
    if (dec->frame) av_frame_free(&dec->frame);
    if (dec->pkt)   av_packet_free(&dec->pkt);
    if (dec->ctx)   avcodec_free_context(&dec->ctx);
    free(dec);
}

void ff_decoder_reset(ff_audio_decoder_t *dec) {
    if (!dec || !dec->ctx) return;
    avcodec_flush_buffers(dec->ctx);
}

static bool ff_ensure_swr(ff_audio_decoder_t *dec, const AVFrame *fr) {
    int ch = fr->ch_layout.nb_channels > 0 ? fr->ch_layout.nb_channels : dec->ctx->ch_layout.nb_channels;
    int sr = fr->sample_rate > 0 ? fr->sample_rate : dec->ctx->sample_rate;
    enum AVSampleFormat fmt = (enum AVSampleFormat)fr->format;

    if (dec->swr && dec->swr_in_rate == sr && dec->swr_in_ch == ch && dec->swr_in_fmt == fmt) {
        return true;
    }
    if (dec->swr) swr_free(&dec->swr);

    AVChannelLayout layout;
    av_channel_layout_default(&layout, ch);
    int rc = swr_alloc_set_opts2(&dec->swr,
                                 &layout, AV_SAMPLE_FMT_DBL, sr,
                                 &fr->ch_layout, fmt, sr,
                                 0, NULL);
    av_channel_layout_uninit(&layout);
    if (rc < 0 || !dec->swr) return false;
    if (swr_init(dec->swr) < 0) {
        swr_free(&dec->swr);
        return false;
    }
    dec->swr_in_rate = sr;
    dec->swr_in_ch   = ch;
    dec->swr_in_fmt  = fmt;
    return true;
}

bool ff_decoder_decode_packet(ff_audio_decoder_t *dec,
                              const uint8_t      *pkt,
                              size_t              pkt_len,
                              double            **out_buf,
                              size_t             *out_cap_frames,
                              size_t             *out_num_frames,
                              UInt32             *out_channels) {
    if (!dec || !dec->ctx || !out_buf || !out_cap_frames || !out_num_frames || !out_channels) {
        return false;
    }
    *out_num_frames = 0;

    int rc = 0;
    if (pkt && pkt_len > 0) {
        av_packet_unref(dec->pkt);
        if (av_new_packet(dec->pkt, (int)pkt_len) < 0) return false;
        memcpy(dec->pkt->data, pkt, pkt_len);
        rc = avcodec_send_packet(dec->ctx, dec->pkt);
        av_packet_unref(dec->pkt);
    } else {
        rc = avcodec_send_packet(dec->ctx, NULL);
    }
    if (rc < 0 && rc != AVERROR_EOF && rc != AVERROR(EAGAIN)) {
        return false;
    }

    size_t total_frames = 0;
    UInt32 ch_out = (UInt32)(dec->ctx->ch_layout.nb_channels > 0 ? dec->ctx->ch_layout.nb_channels : 2);

    while (true) {
        int r = avcodec_receive_frame(dec->ctx, dec->frame);
        if (r == AVERROR(EAGAIN) || r == AVERROR_EOF) break;
        if (r < 0) return false;

        int n = dec->frame->nb_samples;
        int ch = dec->frame->ch_layout.nb_channels > 0 ? dec->frame->ch_layout.nb_channels : (int)ch_out;
        ch_out = (UInt32)ch;
        if (n <= 0) {
            av_frame_unref(dec->frame);
            continue;
        }
        if (!ff_ensure_swr(dec, dec->frame)) {
            av_frame_unref(dec->frame);
            return false;
        }

        size_t need = total_frames + (size_t)n;
        if (need > *out_cap_frames) {
            size_t ncap = *out_cap_frames ? (*out_cap_frames * 2) : 2048;
            while (ncap < need) ncap *= 2;
            double *nb = (double *)realloc(*out_buf, ncap * (size_t)ch * sizeof(double));
            if (!nb) {
                av_frame_unref(dec->frame);
                return false;
            }
            *out_buf = nb;
            *out_cap_frames = ncap;
        }

        uint8_t *dst_planes[1] = { (uint8_t *)(*out_buf + total_frames * (size_t)ch) };
        int conv = swr_convert(dec->swr, dst_planes, n,
                               (const uint8_t **)dec->frame->extended_data, n);
        av_frame_unref(dec->frame);
        if (conv < 0) return false;
        total_frames += (size_t)conv;
    }

    *out_num_frames = total_frames;
    *out_channels   = ch_out;
    return true;
}
