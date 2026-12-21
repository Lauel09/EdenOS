/* SPDX-License-Identifier: MPL-2.0 */
/*
 * FFmpegBridge.c -- Thin wrapper around upstream LGPL-2.1+ FFmpeg
 * (libavformat, libavcodec, libswresample, libavutil) for chunked streaming
 * container demuxing (< 4 MB RSS on 100 MB+ files), audio decoding, and
 * audio encoding inside AudioToolbox.framework.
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

#include <pthread.h>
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

/* ---- Chunked Streaming Demuxer Implementation ---- */

#define FF_STREAM_AVIO_BUF_SZ 32768
#define FF_PKT_CACHE_SLOTS    16

typedef struct {
    SInt64   pkt_index;
    uint8_t *data;
    UInt32   size;
    UInt32   cap;
    UInt32   frames;
    bool     valid;
} ff_cached_pkt_t;

struct ff_stream_demuxer {
    pthread_mutex_t             lock;
    ff_avio_state_t             avio_st;
    AVIOContext                *avio;
    AVFormatContext            *fmt;
    AVPacket                   *pkt;
    int                         aidx;
    AudioStreamBasicDescription asbd;
    UInt64                      est_packet_count;
    SInt64                      next_pkt_index;
    bool                        eof;

    /* Small bounded ring cache (16 packets) for re-reads / peek without re-seeking */
    ff_cached_pkt_t             cache[FF_PKT_CACHE_SLOTS];
    uint32_t                    cache_wr;

    /* Pending packet if caller's output buffer was too small on previous call */
    bool                        has_pending;
    SInt64                      pending_idx;
    uint8_t                    *pending_data;
    UInt32                      pending_size;
    UInt32                      pending_cap;
    UInt32                      pending_frames;
};

static void ff_stream_cache_clear(ff_stream_demuxer_t *d) {
    for (int i = 0; i < FF_PKT_CACHE_SLOTS; i++) {
        d->cache[i].valid = false;
    }
    d->has_pending = false;
}

static void ff_stream_cache_put(ff_stream_demuxer_t *d, SInt64 idx,
                                const uint8_t *data, UInt32 size, UInt32 frames) {
    ff_cached_pkt_t *slot = &d->cache[d->cache_wr % FF_PKT_CACHE_SLOTS];
    d->cache_wr++;
    if (size > slot->cap) {
        uint8_t *nb = (uint8_t *)realloc(slot->data, size);
        if (!nb) { slot->valid = false; return; }
        slot->data = nb;
        slot->cap  = size;
    }
    if (size > 0 && data) memcpy(slot->data, data, size);
    slot->pkt_index = idx;
    slot->size      = size;
    slot->frames    = frames;
    slot->valid     = true;
}

static const ff_cached_pkt_t *ff_stream_cache_find(const ff_stream_demuxer_t *d, SInt64 idx) {
    for (int i = 0; i < FF_PKT_CACHE_SLOTS; i++) {
        if (d->cache[i].valid && d->cache[i].pkt_index == idx) {
            return &d->cache[i];
        }
    }
    return NULL;
}

ff_stream_demuxer_t *ff_stream_demux_open(void                 *io_ctx,
                                          AudioFile_ReadProc    read_fn,
                                          AudioFile_GetSizeProc getsize_fn,
                                          ff_stream_info_t     *out_info) {
    if (!read_fn || !getsize_fn || !out_info) return NULL;
    ff_quiet_logs_once();
    memset(out_info, 0, sizeof(*out_info));

    SInt64 fsz = getsize_fn(io_ctx);
    if (fsz <= 0) return NULL;

    ff_stream_demuxer_t *d = (ff_stream_demuxer_t *)calloc(1, sizeof(*d));
    if (!d) return NULL;
    pthread_mutex_init(&d->lock, NULL);

    d->avio_st.io_ctx     = io_ctx;
    d->avio_st.read_fn    = read_fn;
    d->avio_st.getsize_fn = getsize_fn;
    d->avio_st.pos        = 0;
    d->avio_st.size       = fsz;

    unsigned char *avio_buf = (unsigned char *)av_malloc(FF_STREAM_AVIO_BUF_SZ);
    if (!avio_buf) {
        pthread_mutex_destroy(&d->lock);
        free(d);
        return NULL;
    }

    d->avio = avio_alloc_context(avio_buf, FF_STREAM_AVIO_BUF_SZ, 0,
                                 &d->avio_st, ff_avio_read, NULL, ff_avio_seek);
    if (!d->avio) {
        av_free(avio_buf);
        pthread_mutex_destroy(&d->lock);
        free(d);
        return NULL;
    }

    d->fmt = avformat_alloc_context();
    if (!d->fmt) {
        av_freep(&d->avio->buffer);
        avio_context_free(&d->avio);
        pthread_mutex_destroy(&d->lock);
        free(d);
        return NULL;
    }
    d->fmt->pb = d->avio;
    d->fmt->flags |= AVFMT_FLAG_CUSTOM_IO;
    /* Bound probe/analyze sizes so opening a 100 MB+ file stays < 4 MB RSS */
    d->fmt->probesize = 262144;
    d->fmt->max_analyze_duration = 500000;

    if (avformat_open_input(&d->fmt, NULL, NULL, NULL) < 0) {
        d->fmt = NULL; /* freed by avformat_open_input */
        av_freep(&d->avio->buffer);
        avio_context_free(&d->avio);
        pthread_mutex_destroy(&d->lock);
        free(d);
        return NULL;
    }

    if (avformat_find_stream_info(d->fmt, NULL) < 0) {
        ff_stream_demux_close(d);
        return NULL;
    }

    int aidx = av_find_best_stream(d->fmt, AVMEDIA_TYPE_AUDIO, -1, -1, NULL, 0);
    if (aidx < 0) {
        ff_stream_demux_close(d);
        return NULL;
    }
    d->aidx = aidx;

    AVStream *st = d->fmt->streams[aidx];
    AVCodecParameters *par = st->codecpar;
    if (!ff_map_codec_to_asbd(par, &out_info->asbd)) {
        ff_stream_demux_close(d);
        return NULL;
    }
    d->asbd = out_info->asbd;

    d->pkt = av_packet_alloc();
    if (!d->pkt) {
        ff_stream_demux_close(d);
        return NULL;
    }

    out_info->file_type = ff_map_file_type(d->fmt->iformat ? d->fmt->iformat->name : NULL);

    if (par->extradata && par->extradata_size > 0) {
        out_info->magic_cookie = (uint8_t *)malloc((size_t)par->extradata_size);
        if (out_info->magic_cookie) {
            memcpy(out_info->magic_cookie, par->extradata, (size_t)par->extradata_size);
            out_info->magic_cookie_size = (UInt32)par->extradata_size;
        }
    }

    /* Compute duration / packet count from stream metadata without reading the file */
    int64_t total_frames = 0;
    if (st->duration > 0 && st->time_base.den > 0 && par->sample_rate > 0) {
        total_frames = av_rescale_q(st->duration, st->time_base,
                                    (AVRational){1, par->sample_rate});
    } else if (d->fmt->duration > 0 && par->sample_rate > 0) {
        total_frames = av_rescale(d->fmt->duration, par->sample_rate, AV_TIME_BASE);
    }

    bool is_lpcm = (out_info->asbd.mFormatID == kAudioFormatLinearPCM);
    UInt32 fpp = out_info->asbd.mFramesPerPacket ? out_info->asbd.mFramesPerPacket : 1024U;

    if (is_lpcm) {
        UInt32 bpf = out_info->asbd.mBytesPerFrame ? out_info->asbd.mBytesPerFrame : 4U;
        if (total_frames <= 0 && fsz > 64) {
            total_frames = (fsz - 64) / (SInt64)bpf;
        }
        out_info->packet_count    = (UInt64)(total_frames > 0 ? total_frames : 1);
        out_info->max_packet_size = bpf;
        out_info->data_byte_count = out_info->packet_count * (UInt64)bpf;
        out_info->has_pakt        = false;
    } else {
        UInt64 pkt_cnt = 0;
        if (st->nb_frames > 0) {
            pkt_cnt = (UInt64)st->nb_frames;
        } else if (total_frames > 0) {
            pkt_cnt = (UInt64)((total_frames + (int64_t)fpp - 1) / (int64_t)fpp);
        } else {
            /* Conservative non-zero estimate so callers can stream until EOF */
            pkt_cnt = (UInt64)((fsz / 256) + 1);
        }
        if (total_frames <= 0) total_frames = (int64_t)(pkt_cnt * fpp);

        out_info->packet_count = pkt_cnt;
        UInt32 max_psz = (par->block_align > 0) ? (UInt32)par->block_align : 16384U;
        if (max_psz < 4096U) max_psz = 4096U;
        out_info->max_packet_size = max_psz;
        out_info->data_byte_count = (UInt64)fsz;

        out_info->pakt_info.mPrimingFrames     = (SInt32)(par->initial_padding > 0 ? par->initial_padding : 0);
        out_info->pakt_info.mRemainderFrames   = (SInt32)(par->trailing_padding > 0 ? par->trailing_padding : 0);
        out_info->pakt_info.mNumberValidFrames = (SInt64)total_frames;
        out_info->has_pakt = true;
    }

    d->est_packet_count = out_info->packet_count;
    d->next_pkt_index   = 0;
    d->eof              = false;

    /* Seek back to start of audio stream so packet 0 is cleanly ready */
    av_seek_frame(d->fmt, d->aidx, 0, AVSEEK_FLAG_BACKWARD);
    return d;
}

void ff_stream_demux_close(ff_stream_demuxer_t *d) {
    if (!d) return;
    pthread_mutex_lock(&d->lock);
    for (int i = 0; i < FF_PKT_CACHE_SLOTS; i++) {
        free(d->cache[i].data);
        d->cache[i].data = NULL;
    }
    free(d->pending_data);
    d->pending_data = NULL;
    if (d->pkt) av_packet_free(&d->pkt);
    if (d->fmt) avformat_close_input(&d->fmt);
    if (d->avio) {
        av_freep(&d->avio->buffer);
        avio_context_free(&d->avio);
    }
    pthread_mutex_unlock(&d->lock);
    pthread_mutex_destroy(&d->lock);
    free(d);
}

static bool ff_stream_seek_to_packet(ff_stream_demuxer_t *d, SInt64 target_pkt) {
    AVStream *st = d->fmt->streams[d->aidx];
    AVCodecParameters *par = st->codecpar;
    UInt32 fpp = d->asbd.mFramesPerPacket ? d->asbd.mFramesPerPacket : 1024U;
    int sr = par->sample_rate > 0 ? par->sample_rate : 44100;

    int64_t target_ts = 0;
    if (target_pkt > 0 && st->time_base.den > 0) {
        int64_t sample_pos = target_pkt * (int64_t)fpp;
        target_ts = av_rescale_q(sample_pos, (AVRational){1, sr}, st->time_base);
        if (st->start_time != AV_NOPTS_VALUE) target_ts += st->start_time;
    }

    ff_stream_cache_clear(d);
    d->eof = false;

    int rc = av_seek_frame(d->fmt, d->aidx, target_ts, AVSEEK_FLAG_BACKWARD);
    if (rc < 0) {
        /* Fallback: byte seek to start if timestamp seek unsupported */
        av_seek_frame(d->fmt, -1, 0, AVSEEK_FLAG_BYTE);
    }
    d->next_pkt_index = target_pkt;
    return true;
}

static bool ff_stream_read_one(ff_stream_demuxer_t *d,
                               const uint8_t **out_ptr,
                               UInt32 *out_size,
                               UInt32 *out_frames) {
    if (d->has_pending && d->pending_idx == d->next_pkt_index) {
        *out_ptr    = d->pending_data;
        *out_size   = d->pending_size;
        *out_frames = d->pending_frames;
        d->has_pending = false;
        return true;
    }

    AVStream *st = d->fmt->streams[d->aidx];
    AVCodecParameters *par = st->codecpar;
    while (true) {
        av_packet_unref(d->pkt);
        int rc = av_read_frame(d->fmt, d->pkt);
        if (rc < 0) {
            d->eof = true;
            return false;
        }
        if (d->pkt->stream_index != d->aidx || d->pkt->size <= 0) {
            continue;
        }
        UInt32 pframes = d->asbd.mFramesPerPacket;
        if (d->pkt->duration > 0 && st->time_base.den > 0 && par->sample_rate > 0) {
            int64_t df = av_rescale_q(d->pkt->duration, st->time_base,
                                      (AVRational){1, par->sample_rate});
            if (df > 0 && df < 1000000) pframes = (UInt32)df;
        }
        *out_ptr    = d->pkt->data;
        *out_size   = (UInt32)d->pkt->size;
        *out_frames = pframes;
        return true;
    }
}

OSStatus ff_stream_demux_read_packets(ff_stream_demuxer_t          *d,
                                      SInt64                        start_packet,
                                      UInt32                       *io_num_packets,
                                      UInt32                       *io_num_bytes,
                                      AudioStreamPacketDescription *out_descs,
                                      void                         *out_buf) {
    if (!d || !io_num_packets || !io_num_bytes || !out_buf) {
        return kAudioFileUnspecifiedError;
    }
    if (start_packet < 0) return kAudioFileInvalidPacketOffsetError;

    pthread_mutex_lock(&d->lock);

    UInt32 req_pkts  = *io_num_packets;
    UInt32 cap_bytes = *io_num_bytes;
    UInt32 out_pkts  = 0;
    UInt32 used_bytes = 0;
    uint8_t *dst = (uint8_t *)out_buf;

    for (UInt32 i = 0; i < req_pkts; i++) {
        SInt64 want_idx = start_packet + (SInt64)i;

        /* 1. Check small bounded packet cache first */
        const ff_cached_pkt_t *cached = ff_stream_cache_find(d, want_idx);
        if (cached) {
            if (used_bytes + cached->size > cap_bytes) break;
            if (cached->size > 0) memcpy(dst + used_bytes, cached->data, cached->size);
            if (out_descs) {
                out_descs[out_pkts].mStartOffset            = (SInt64)used_bytes;
                out_descs[out_pkts].mVariableFramesInPacket =
                    (d->asbd.mFramesPerPacket == 0) ? cached->frames : 0;
                out_descs[out_pkts].mDataByteSize           = cached->size;
            }
            used_bytes += cached->size;
            out_pkts++;
            continue;
        }

        /* 2. Seek if caller jumped outside sequential stream position */
        if (want_idx != d->next_pkt_index) {
            if (want_idx > d->next_pkt_index && (want_idx - d->next_pkt_index) <= 8 && !d->eof) {
                /* Small forward skip: read and cache intermediate packets */
                while (d->next_pkt_index < want_idx) {
                    const uint8_t *p = NULL;
                    UInt32 psz = 0, pfr = 0;
                    if (!ff_stream_read_one(d, &p, &psz, &pfr)) break;
                    ff_stream_cache_put(d, d->next_pkt_index, p, psz, pfr);
                    d->next_pkt_index++;
                }
            } else {
                ff_stream_seek_to_packet(d, want_idx);
            }
        }

        if (d->eof) break;

        const uint8_t *p = NULL;
        UInt32 psz = 0, pfr = 0;
        if (!ff_stream_read_one(d, &p, &psz, &pfr)) break;

        if (used_bytes + psz > cap_bytes) {
            /* Save as pending so next call doesn't lose this packet */
            if (psz > d->pending_cap) {
                uint8_t *nb = (uint8_t *)realloc(d->pending_data, psz);
                if (nb) {
                    d->pending_data = nb;
                    d->pending_cap  = psz;
                }
            }
            if (d->pending_data && psz <= d->pending_cap) {
                memcpy(d->pending_data, p, psz);
                d->pending_size   = psz;
                d->pending_frames = pfr;
                d->pending_idx    = d->next_pkt_index;
                d->has_pending    = true;
            }
            break;
        }

        if (psz > 0) memcpy(dst + used_bytes, p, psz);
        ff_stream_cache_put(d, d->next_pkt_index, p, psz, pfr);
        d->next_pkt_index++;

        if (out_descs) {
            out_descs[out_pkts].mStartOffset            = (SInt64)used_bytes;
            out_descs[out_pkts].mVariableFramesInPacket =
                (d->asbd.mFramesPerPacket == 0) ? pfr : 0;
            out_descs[out_pkts].mDataByteSize           = psz;
        }
        used_bytes += psz;
        out_pkts++;
    }

    *io_num_packets = out_pkts;
    *io_num_bytes   = used_bytes;
    bool hit_eof = (out_pkts == 0 && d->eof);
    pthread_mutex_unlock(&d->lock);
    return hit_eof ? kAudioFileEndOfFileError : noErr;
}

/* ---- FFmpeg Audio Codec Decoder ---- */

struct ff_audio_decoder {
    AVCodecContext     *ctx;
    AVFrame            *frame;
    AVPacket           *pkt;
    SwrContext         *swr;
    int                 swr_in_rate;
    int                 swr_in_ch;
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

static void ff_extract_aac_asc(const uint8_t *cookie, UInt32 cookie_size,
                               const uint8_t **out_ptr, UInt32 *out_size) {
    *out_ptr  = cookie;
    *out_size = cookie_size;
    if (!cookie || cookie_size < 4 || cookie[0] != 0x03) return;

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
            if (pos + 3 > cookie_size) return;
            uint8_t flags = cookie[pos + 2];
            pos += 3;
            if (flags & 0x80) pos += 2;
            if (flags & 0x40) { if (pos < cookie_size) pos += 1 + cookie[pos]; }
            if (flags & 0x20) pos += 2;
        } else if (tag == 0x04) {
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

    dec->ctx   = avcodec_alloc_context3(codec);
    dec->frame = av_frame_alloc();
    dec->pkt   = av_packet_alloc();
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

/* ---- FFmpeg Audio Codec Encoder (AAC, FLAC) ---- */

struct ff_audio_encoder {
    AVCodecContext *ctx;
    AVFrame        *frame;
    AVPacket       *pkt;
    SwrContext     *swr;
    int64_t         next_pts;
    UInt32          frame_size;
    UInt32          channels;
};

bool ff_is_supported_encoder_codec(UInt32 format_id) {
    return (format_id == kAudioFormatMPEG4AAC || format_id == kAudioFormatFLAC);
}

ff_audio_encoder_t *ff_encoder_create(UInt32  format_id,
                                      double  sample_rate,
                                      UInt32  channels,
                                      UInt32  bitrate,
                                      UInt32 *out_frame_size) {
    ff_quiet_logs_once();
    enum AVCodecID cid = AV_CODEC_ID_NONE;
    if (format_id == kAudioFormatMPEG4AAC) cid = AV_CODEC_ID_AAC;
    else if (format_id == kAudioFormatFLAC) cid = AV_CODEC_ID_FLAC;
    else return NULL;

    const AVCodec *codec = avcodec_find_encoder(cid);
    if (!codec) return NULL;

    ff_audio_encoder_t *enc = (ff_audio_encoder_t *)calloc(1, sizeof(*enc));
    if (!enc) return NULL;

    enc->ctx   = avcodec_alloc_context3(codec);
    enc->frame = av_frame_alloc();
    enc->pkt   = av_packet_alloc();
    if (!enc->ctx || !enc->frame || !enc->pkt) {
        ff_encoder_destroy(enc);
        return NULL;
    }

    int sr = (int)(sample_rate > 0.0 ? (sample_rate + 0.5) : 48000.0);
    int ch = (int)(channels > 0 ? channels : 2);

    enc->ctx->sample_rate = sr;
    av_channel_layout_default(&enc->ctx->ch_layout, ch);
    if (format_id == kAudioFormatMPEG4AAC) {
        enc->ctx->sample_fmt = AV_SAMPLE_FMT_FLTP;
        enc->ctx->bit_rate   = bitrate > 0 ? (int64_t)bitrate : 128000;
        enc->ctx->flags     |= AV_CODEC_FLAG_GLOBAL_HEADER;
    } else {
        enc->ctx->sample_fmt = AV_SAMPLE_FMT_S16;
        enc->ctx->flags     |= AV_CODEC_FLAG_GLOBAL_HEADER;
    }

    if (avcodec_open2(enc->ctx, codec, NULL) < 0) {
        ff_encoder_destroy(enc);
        return NULL;
    }

    enc->frame_size = (UInt32)(enc->ctx->frame_size > 0 ? enc->ctx->frame_size : 1024);
    enc->channels   = (UInt32)ch;

    AVChannelLayout in_layout;
    av_channel_layout_default(&in_layout, ch);
    int rc = swr_alloc_set_opts2(&enc->swr,
                                 &enc->ctx->ch_layout, enc->ctx->sample_fmt, sr,
                                 &in_layout, AV_SAMPLE_FMT_DBL, sr,
                                 0, NULL);
    av_channel_layout_uninit(&in_layout);
    if (rc < 0 || !enc->swr || swr_init(enc->swr) < 0) {
        ff_encoder_destroy(enc);
        return NULL;
    }

    enc->frame->format     = enc->ctx->sample_fmt;
    enc->frame->nb_samples = (int)enc->frame_size;
    av_channel_layout_copy(&enc->frame->ch_layout, &enc->ctx->ch_layout);
    if (av_frame_get_buffer(enc->frame, 0) < 0) {
        ff_encoder_destroy(enc);
        return NULL;
    }

    if (out_frame_size) *out_frame_size = enc->frame_size;
    return enc;
}

void ff_encoder_destroy(ff_audio_encoder_t *enc) {
    if (!enc) return;
    if (enc->swr)   swr_free(&enc->swr);
    if (enc->frame) av_frame_free(&enc->frame);
    if (enc->pkt)   av_packet_free(&enc->pkt);
    if (enc->ctx)   avcodec_free_context(&enc->ctx);
    free(enc);
}

void ff_encoder_reset(ff_audio_encoder_t *enc) {
    if (!enc || !enc->ctx) return;
    avcodec_flush_buffers(enc->ctx);
    enc->next_pts = 0;
}

bool ff_encoder_get_cookie(ff_audio_encoder_t *enc,
                           const uint8_t     **out_data,
                           UInt32             *out_size) {
    if (!enc || !enc->ctx || !out_data || !out_size) return false;
    *out_data = enc->ctx->extradata;
    *out_size = (UInt32)(enc->ctx->extradata_size > 0 ? enc->ctx->extradata_size : 0);
    return (*out_data != NULL && *out_size > 0);
}

UInt32 ff_encoder_get_frame_size(ff_audio_encoder_t *enc) {
    return enc ? enc->frame_size : 1024U;
}

bool ff_encoder_encode_frames(ff_audio_encoder_t           *enc,
                              const double                 *interleaved_pcm,
                              size_t                        num_frames,
                              uint8_t                      *out_buf,
                              size_t                        out_cap,
                              size_t                       *out_bytes_used,
                              UInt32                       *out_num_pkts,
                              AudioStreamPacketDescription *out_descs,
                              UInt32                        max_pkts) {
    if (!enc || !enc->ctx || !out_buf || !out_bytes_used || !out_num_pkts) return false;
    *out_bytes_used = 0;
    *out_num_pkts   = 0;

    int rc = 0;
    if (interleaved_pcm && num_frames > 0) {
        if (av_frame_make_writable(enc->frame) < 0) return false;
        enc->frame->nb_samples = (int)num_frames;
        const uint8_t *in_planes[1] = { (const uint8_t *)interleaved_pcm };
        int conv = swr_convert(enc->swr, enc->frame->extended_data, (int)num_frames,
                               in_planes, (int)num_frames);
        if (conv < 0) return false;
        enc->frame->nb_samples = conv;
        enc->frame->pts = enc->next_pts;
        enc->next_pts += conv;
        rc = avcodec_send_frame(enc->ctx, enc->frame);
    } else {
        rc = avcodec_send_frame(enc->ctx, NULL);
    }
    if (rc < 0 && rc != AVERROR_EOF && rc != AVERROR(EAGAIN)) return false;

    size_t used = 0;
    UInt32 pkts = 0;
    while (pkts < max_pkts) {
        av_packet_unref(enc->pkt);
        int r = avcodec_receive_packet(enc->ctx, enc->pkt);
        if (r == AVERROR(EAGAIN) || r == AVERROR_EOF) break;
        if (r < 0) return false;
        if (used + (size_t)enc->pkt->size > out_cap) {
            av_packet_unref(enc->pkt);
            break;
        }
        memcpy(out_buf + used, enc->pkt->data, (size_t)enc->pkt->size);
        if (out_descs) {
            out_descs[pkts].mStartOffset            = (SInt64)used;
            out_descs[pkts].mVariableFramesInPacket =
                (enc->pkt->duration > 0) ? (UInt32)enc->pkt->duration : enc->frame_size;
            out_descs[pkts].mDataByteSize           = (UInt32)enc->pkt->size;
        }
        used += (size_t)enc->pkt->size;
        pkts++;
    }
    av_packet_unref(enc->pkt);

    *out_bytes_used = used;
    *out_num_pkts   = pkts;
    return true;
}
