/* SPDX-License-Identifier: MPL-2.0 */
/*
 * AudioFileStream.c -- Clean-room AudioFileStream implementation backed by
 * upstream LGPL-2.1+ FFmpeg (libavformat / libavcodec) via a custom
 * streaming AVIOContext.
 */

#include "AudioToolbox.h"
#include "FFmpegBridge.h"

#include <libavcodec/avcodec.h>
#include <libavformat/avformat.h>
#include <libavutil/avutil.h>
#include <libavutil/log.h>
#include <libavutil/mathematics.h>
#include <libavutil/mem.h>

#include <pthread.h>
#include <stdlib.h>
#include <string.h>

#define AFS_AVIO_BUF_SZ   16384
#define AFS_COMPACT_LIMIT 65536

struct OpaqueAudioFileStreamID {
    pthread_mutex_t                      lock;
    void                                *client_data;
    AudioFileStream_PropertyListenerProc prop_proc;
    AudioFileStream_PacketsProc          packets_proc;
    AudioFileTypeID                      file_type_hint;

    /* Streaming byte buffer fed by AudioFileStreamParseBytes */
    uint8_t                             *buf;
    size_t                               len;
    size_t                               cap;
    size_t                               read_pos;
    int64_t                              base_offset;
    bool                                 eof;

    /* FFmpeg demuxer state */
    AVIOContext                         *avio;
    AVFormatContext                     *fmt;
    AVPacket                            *pkt;
    int                                  aidx;
    bool                                 is_open;
    bool                                 ready_to_produce_packets;

    /* Parsed stream properties */
    AudioFileTypeID                      file_type;
    AudioStreamBasicDescription          asbd;
    bool                                 has_data_byte_count;
    UInt64                               data_byte_count;
    bool                                 has_packet_count;
    UInt64                               packet_count;
    bool                                 has_data_offset;
    SInt64                               data_offset;
    UInt32                               bit_rate;
    UInt32                               max_packet_size;
    uint8_t                             *magic_cookie;
    UInt32                               magic_cookie_size;

    /* Sub-packet remainder for CBR/LPCM streams split across chunk boundaries */
    uint8_t                              pcm_rem[64];
    UInt32                               pcm_rem_len;
    uint8_t                             *pcm_merge_buf;
    size_t                               pcm_merge_cap;
};

static void afs_quiet_logs_once(void) {
    static bool s_done = false;
    if (!s_done) {
        av_log_set_level(AV_LOG_QUIET);
        s_done = true;
    }
}

static const char *afs_hint_to_iformat(AudioFileTypeID hint) {
    switch (hint) {
        case kAudioFileWAVEType:     return "wav";
        case kAudioFileAIFFType:
        case kAudioFileAIFCType:     return "aiff";
        case kAudioFileCAFType:      return "caf";
        case kAudioFileMP3Type:
        case kAudioFileMP2Type:
        case kAudioFileMP1Type:      return "mp3";
        case kAudioFileAAC_ADTSType: return "aac";
        case kAudioFileFLACType:     return "flac";
        case kAudioFileM4AType:
        case kAudioFileMPEG4Type:    return "mov";
        default:                     return NULL;
    }
}

static int afs_avio_read(void *opaque, uint8_t *dst, int buf_size) {
    struct OpaqueAudioFileStreamID *s = (struct OpaqueAudioFileStreamID *)opaque;
    if (!s || buf_size <= 0) return AVERROR_EOF;
    if (s->read_pos >= s->len) return AVERROR_EOF;

    size_t avail = s->len - s->read_pos;
    size_t take  = ((size_t)buf_size < avail) ? (size_t)buf_size : avail;
    memcpy(dst, s->buf + s->read_pos, take);
    s->read_pos += take;
    return (int)take;
}

static void afs_close_ffmpeg(struct OpaqueAudioFileStreamID *s) {
    if (s->pkt) av_packet_free(&s->pkt);
    if (s->fmt) avformat_close_input(&s->fmt);
    if (s->avio) {
        av_freep(&s->avio->buffer);
        avio_context_free(&s->avio);
    }
    s->is_open = false;
}

static void afs_fire_prop(struct OpaqueAudioFileStreamID *s, AudioFileStreamPropertyID prop) {
    if (!s->prop_proc) return;
    AudioFileStreamPropertyFlags flags = kAudioFileStreamPropertyFlag_PropertyIsCached;
    s->prop_proc(s->client_data, s, prop, &flags);
}

static bool afs_try_open(struct OpaqueAudioFileStreamID *s) {
    afs_quiet_logs_once();
    s->read_pos = 0;

    unsigned char *avio_buf = (unsigned char *)av_malloc(AFS_AVIO_BUF_SZ);
    if (!avio_buf) return false;

    /* Non-seekable streaming AVIOContext so demuxers trust header sizes and never seek past buffered data */
    s->avio = avio_alloc_context(avio_buf, AFS_AVIO_BUF_SZ, 0,
                                 s, afs_avio_read, NULL, NULL);
    if (!s->avio) {
        av_free(avio_buf);
        return false;
    }

    s->fmt = avformat_alloc_context();
    if (!s->fmt) {
        av_freep(&s->avio->buffer);
        avio_context_free(&s->avio);
        return false;
    }
    s->fmt->pb = s->avio;
    s->fmt->flags |= AVFMT_FLAG_CUSTOM_IO;
    s->fmt->probesize = 65536;
    s->fmt->max_analyze_duration = 250000;

    const AVInputFormat *ifmt = NULL;
    const char *hint_name = afs_hint_to_iformat(s->file_type_hint);
    if (hint_name) {
        ifmt = av_find_input_format(hint_name);
    }

    int rc = avformat_open_input(&s->fmt, NULL, ifmt, NULL);
    if (rc < 0 && ifmt != NULL) {
        /* Retry auto-probe without hint */
        s->fmt = NULL;
        av_freep(&s->avio->buffer);
        avio_context_free(&s->avio);
        s->read_pos = 0;

        avio_buf = (unsigned char *)av_malloc(AFS_AVIO_BUF_SZ);
        if (!avio_buf) return false;
        s->avio = avio_alloc_context(avio_buf, AFS_AVIO_BUF_SZ, 0,
                                     s, afs_avio_read, NULL, NULL);
        if (!s->avio) {
            av_free(avio_buf);
            return false;
        }
        s->fmt = avformat_alloc_context();
        if (!s->fmt) {
            av_freep(&s->avio->buffer);
            avio_context_free(&s->avio);
            return false;
        }
        s->fmt->pb = s->avio;
        s->fmt->flags |= AVFMT_FLAG_CUSTOM_IO;
        s->fmt->probesize = 65536;
        s->fmt->max_analyze_duration = 250000;
        rc = avformat_open_input(&s->fmt, NULL, NULL, NULL);
    }

    if (rc < 0) {
        s->fmt = NULL; /* freed by avformat_open_input */
        av_freep(&s->avio->buffer);
        avio_context_free(&s->avio);
        s->read_pos = 0;
        return false;
    }

    int64_t    hdr_end_pos      = avio_tell(s->fmt->pb);
    int64_t    hdr_st_duration  = AV_NOPTS_VALUE;
    AVRational hdr_st_tb        = {0, 1};
    int64_t    hdr_fmt_duration = s->fmt->duration;
    for (unsigned int i = 0; i < s->fmt->nb_streams; i++) {
        AVStream *cand = s->fmt->streams[i];
        if (cand && cand->codecpar && cand->codecpar->codec_type == AVMEDIA_TYPE_AUDIO) {
            hdr_st_duration = cand->duration;
            hdr_st_tb       = cand->time_base;
            break;
        }
    }

    if (avformat_find_stream_info(s->fmt, NULL) < 0) {
        afs_close_ffmpeg(s);
        s->read_pos = 0;
        return false;
    }

    int aidx = av_find_best_stream(s->fmt, AVMEDIA_TYPE_AUDIO, -1, -1, NULL, 0);
    if (aidx < 0) {
        afs_close_ffmpeg(s);
        s->read_pos = 0;
        return false;
    }

    AVStream *st = s->fmt->streams[aidx];
    AVCodecParameters *par = st->codecpar;
    AudioStreamBasicDescription asbd;
    if (!ff_map_codec_to_asbd(par, &asbd)) {
        afs_close_ffmpeg(s);
        s->read_pos = 0;
        return false;
    }

    s->pkt = av_packet_alloc();
    if (!s->pkt) {
        afs_close_ffmpeg(s);
        s->read_pos = 0;
        return false;
    }

    s->aidx      = aidx;
    s->asbd      = asbd;
    s->file_type = ff_map_file_type(s->fmt->iformat ? s->fmt->iformat->name : NULL);
    s->is_open   = true;

    if (hdr_end_pos >= 0) {
        s->data_offset     = (SInt64)hdr_end_pos;
        s->has_data_offset = true;
    }

    if (par->extradata && par->extradata_size > 0) {
        free(s->magic_cookie);
        s->magic_cookie = (uint8_t *)malloc((size_t)par->extradata_size);
        if (s->magic_cookie) {
            memcpy(s->magic_cookie, par->extradata, (size_t)par->extradata_size);
            s->magic_cookie_size = (UInt32)par->extradata_size;
        }
    }

    int64_t total_frames = 0;
    if (hdr_st_duration > 0 && hdr_st_tb.den > 0 && par->sample_rate > 0) {
        total_frames = av_rescale_q(hdr_st_duration, hdr_st_tb,
                                    (AVRational){1, par->sample_rate});
    } else if (hdr_fmt_duration > 0 && par->sample_rate > 0) {
        total_frames = av_rescale(hdr_fmt_duration, par->sample_rate, AV_TIME_BASE);
    } else if (st->duration > 0 && st->time_base.den > 0 && par->sample_rate > 0) {
        total_frames = av_rescale_q(st->duration, st->time_base,
                                    (AVRational){1, par->sample_rate});
    } else if (s->fmt->duration > 0 && par->sample_rate > 0) {
        total_frames = av_rescale(s->fmt->duration, par->sample_rate, AV_TIME_BASE);
    }

    bool is_lpcm = (s->asbd.mFormatID == kAudioFormatLinearPCM);
    if (is_lpcm) {
        UInt32 bpf = s->asbd.mBytesPerFrame ? s->asbd.mBytesPerFrame : 4U;
        s->max_packet_size = bpf;
        if (total_frames > 0) {
            s->packet_count        = (UInt64)total_frames;
            s->has_packet_count    = true;
            s->data_byte_count     = (UInt64)total_frames * (UInt64)bpf;
            s->has_data_byte_count = true;
        } else if (s->file_type == kAudioFileWAVEType && hdr_end_pos >= 8 &&
                   (size_t)hdr_end_pos <= s->len &&
                   memcmp(s->buf + hdr_end_pos - 8, "data", 4) == 0) {
            /* Non-seekable FFmpeg wavdec omits st->duration; read the data chunk size FFmpeg just positioned past */
            const uint8_t *szp = s->buf + hdr_end_pos - 4;
            uint32_t data_sz = (uint32_t)szp[0] | ((uint32_t)szp[1] << 8) |
                               ((uint32_t)szp[2] << 16) | ((uint32_t)szp[3] << 24);
            if (data_sz > 0 && data_sz != 0xFFFFFFFFU) {
                s->data_byte_count     = (UInt64)data_sz;
                s->has_data_byte_count = true;
                s->packet_count        = (UInt64)(data_sz / bpf);
                s->has_packet_count    = true;
            }
        }
        if (par->bit_rate > 0) {
            s->bit_rate = (UInt32)par->bit_rate;
        } else if (s->asbd.mSampleRate > 0.0) {
            s->bit_rate = (UInt32)(s->asbd.mSampleRate * (double)bpf * 8.0);
        }
    } else {
        UInt32 max_psz = (par->block_align > 0) ? (UInt32)par->block_align : 16384U;
        if (max_psz < 4096U) max_psz = 4096U;
        s->max_packet_size = max_psz;
        if (par->bit_rate > 0) {
            s->bit_rate = (UInt32)par->bit_rate;
        } else if (s->fmt->bit_rate > 0) {
            s->bit_rate = (UInt32)s->fmt->bit_rate;
        }
        if (st->nb_frames > 0) {
            s->packet_count     = (UInt64)st->nb_frames;
            s->has_packet_count = true;
        } else if (total_frames > 0 && s->asbd.mFramesPerPacket > 0) {
            s->packet_count     = (UInt64)((total_frames + s->asbd.mFramesPerPacket - 1) /
                                           s->asbd.mFramesPerPacket);
            s->has_packet_count = true;
        }
        if (total_frames > 0 && s->bit_rate > 0 && par->sample_rate > 0) {
            s->data_byte_count     = (UInt64)((double)total_frames / (double)par->sample_rate *
                                              ((double)s->bit_rate / 8.0));
            s->has_data_byte_count = true;
        }
    }

    s->ready_to_produce_packets = true;

    /* Fire property listener callbacks in standard order (ReadyToProducePackets last) */
    afs_fire_prop(s, kAudioFileStreamProperty_FileFormat);
    afs_fire_prop(s, kAudioFileStreamProperty_DataFormat);
    if (s->has_data_byte_count) {
        afs_fire_prop(s, kAudioFileStreamProperty_AudioDataByteCount);
    }
    if (s->has_data_offset) {
        afs_fire_prop(s, kAudioFileStreamProperty_DataOffset);
    }
    if (s->has_packet_count) {
        afs_fire_prop(s, kAudioFileStreamProperty_AudioDataPacketCount);
    }
    if (s->bit_rate > 0) {
        afs_fire_prop(s, kAudioFileStreamProperty_BitRate);
    }
    if (s->magic_cookie && s->magic_cookie_size > 0) {
        afs_fire_prop(s, kAudioFileStreamProperty_MagicCookieData);
    }
    if (s->max_packet_size > 0) {
        afs_fire_prop(s, kAudioFileStreamProperty_PacketSizeUpperBound);
    }
    afs_fire_prop(s, kAudioFileStreamProperty_ReadyToProducePackets);
    return true;
}

static void afs_deliver_lpcm(struct OpaqueAudioFileStreamID *s, const uint8_t *data, UInt32 size) {
    if (!s->packets_proc || size == 0) return;
    UInt32 bpp = s->asbd.mBytesPerPacket;
    if (bpp == 0 || bpp > sizeof(s->pcm_rem)) {
        s->packets_proc(s->client_data, size, 1, data, NULL);
        return;
    }

    if (s->pcm_rem_len == 0 && (size % bpp) == 0) {
        s->packets_proc(s->client_data, size, size / bpp, data, NULL);
        return;
    }

    size_t total = (size_t)s->pcm_rem_len + (size_t)size;
    if (total > s->pcm_merge_cap) {
        uint8_t *nb = (uint8_t *)realloc(s->pcm_merge_buf, total);
        if (!nb) return;
        s->pcm_merge_buf = nb;
        s->pcm_merge_cap = total;
    }
    if (s->pcm_rem_len > 0) {
        memcpy(s->pcm_merge_buf, s->pcm_rem, s->pcm_rem_len);
    }
    memcpy(s->pcm_merge_buf + s->pcm_rem_len, data, size);

    UInt32 full_pkts  = (UInt32)(total / bpp);
    UInt32 full_bytes = full_pkts * bpp;
    UInt32 rem        = (UInt32)(total - full_bytes);

    if (full_pkts > 0) {
        s->packets_proc(s->client_data, full_bytes, full_pkts, s->pcm_merge_buf, NULL);
    }
    if (rem > 0) {
        memcpy(s->pcm_rem, s->pcm_merge_buf + full_bytes, rem);
    }
    s->pcm_rem_len = rem;
}

static void afs_drain_packets(struct OpaqueAudioFileStreamID *s) {
    if (!s->is_open || !s->fmt || !s->pkt) return;

    if (s->avio) {
        s->avio->eof_reached = 0;
        s->avio->error       = 0;
    }

    AVStream *st = s->fmt->streams[s->aidx];
    AVCodecParameters *par = st->codecpar;
    bool is_lpcm = (s->asbd.mFormatID == kAudioFormatLinearPCM);

    while (true) {
        av_packet_unref(s->pkt);
        int rc = av_read_frame(s->fmt, s->pkt);
        if (rc < 0) break;
        if (s->pkt->stream_index != s->aidx || s->pkt->size <= 0) {
            continue;
        }
        if (s->packets_proc) {
            if (is_lpcm) {
                afs_deliver_lpcm(s, s->pkt->data, (UInt32)s->pkt->size);
            } else {
                UInt32 pframes = s->asbd.mFramesPerPacket;
                if (s->pkt->duration > 0 && st->time_base.den > 0 && par->sample_rate > 0) {
                    int64_t df = av_rescale_q(s->pkt->duration, st->time_base,
                                              (AVRational){1, par->sample_rate});
                    if (df > 0 && df < 1000000) pframes = (UInt32)df;
                }
                AudioStreamPacketDescription desc;
                desc.mStartOffset            = 0;
                desc.mVariableFramesInPacket = (s->asbd.mFramesPerPacket == 0) ? pframes : 0;
                desc.mDataByteSize           = (UInt32)s->pkt->size;
                if ((UInt32)s->pkt->size > s->max_packet_size) {
                    s->max_packet_size = (UInt32)s->pkt->size;
                }
                s->packets_proc(s->client_data, (UInt32)s->pkt->size, 1, s->pkt->data, &desc);
            }
        }
    }
    av_packet_unref(s->pkt);

    /* Compact consumed prefix so long streams stay bounded in RSS */
    if (s->read_pos >= AFS_COMPACT_LIMIT && s->read_pos <= s->len) {
        size_t rem = s->len - s->read_pos;
        if (rem > 0) {
            memmove(s->buf, s->buf + s->read_pos, rem);
        }
        s->base_offset += (int64_t)s->read_pos;
        s->len          = rem;
        s->read_pos     = 0;
    }
}

/* ---- Public AudioFileStream API ---- */

OSStatus AudioFileStreamOpen(void *inClientData,
                             AudioFileStream_PropertyListenerProc inPropertyListenerProc,
                             AudioFileStream_PacketsProc inPacketsProc,
                             AudioFileTypeID inFileTypeHint,
                             AudioFileStreamID *outAudioFileStream) {
    if (!outAudioFileStream) return kAudio_ParamError;
    *outAudioFileStream = NULL;

    struct OpaqueAudioFileStreamID *s = (struct OpaqueAudioFileStreamID *)calloc(1, sizeof(*s));
    if (!s) return kAudioFileStreamError_UnspecifiedError;

    pthread_mutex_init(&s->lock, NULL);
    s->client_data    = inClientData;
    s->prop_proc      = inPropertyListenerProc;
    s->packets_proc   = inPacketsProc;
    s->file_type_hint = inFileTypeHint;
    s->aidx           = -1;

    *outAudioFileStream = s;
    return noErr;
}

OSStatus AudioFileStreamParseBytes(AudioFileStreamID inAudioFileStream,
                                   UInt32 inDataByteSize,
                                   const void *inData,
                                   AudioFileStreamParseFlags inFlags) {
    if (!inAudioFileStream) return kAudio_ParamError;
    struct OpaqueAudioFileStreamID *s = inAudioFileStream;

    pthread_mutex_lock(&s->lock);

    if (inFlags & kAudioFileStreamParseFlag_Discontinuity) {
        s->pcm_rem_len = 0;
        if (s->is_open && s->fmt && s->fmt->pb) {
            avio_flush(s->fmt->pb);
        }
    }

    if (inData == NULL && inDataByteSize == 0) {
        s->eof = true;
        if (!s->is_open && s->len > 0) {
            afs_try_open(s);
        }
        if (s->is_open) {
            afs_drain_packets(s);
        }
        pthread_mutex_unlock(&s->lock);
        return noErr;
    }

    if (inDataByteSize > 0) {
        if (!inData) {
            pthread_mutex_unlock(&s->lock);
            return kAudio_ParamError;
        }
        size_t need = s->len + (size_t)inDataByteSize;
        if (need > s->cap) {
            size_t ncap = s->cap ? (s->cap * 2) : 8192;
            while (ncap < need) ncap *= 2;
            uint8_t *nb = (uint8_t *)realloc(s->buf, ncap);
            if (!nb) {
                pthread_mutex_unlock(&s->lock);
                return kAudioFileStreamError_UnspecifiedError;
            }
            s->buf = nb;
            s->cap = ncap;
        }
        memcpy(s->buf + s->len, inData, inDataByteSize);
        s->len += (size_t)inDataByteSize;
    }

    if (!s->is_open) {
        if (s->len >= 12) {
            afs_try_open(s);
        }
    }

    if (s->is_open) {
        afs_drain_packets(s);
    }

    pthread_mutex_unlock(&s->lock);
    return noErr;
}

OSStatus AudioFileStreamGetPropertyInfo(AudioFileStreamID inAudioFileStream,
                                        AudioFileStreamPropertyID inPropertyID,
                                        UInt32 *outPropertyDataSize,
                                        Boolean *outWritable) {
    if (!inAudioFileStream) return kAudio_ParamError;
    struct OpaqueAudioFileStreamID *s = inAudioFileStream;

    UInt32 sz = 0;
    Boolean wr = 0;
    OSStatus st = noErr;

    switch (inPropertyID) {
        case kAudioFileStreamProperty_ReadyToProducePackets:
            sz = sizeof(UInt32);
            break;
        case kAudioFileStreamProperty_FileFormat:
            if (!s->is_open) st = kAudioFileStreamError_DataUnavailable;
            else sz = sizeof(AudioFileTypeID);
            break;
        case kAudioFileStreamProperty_DataFormat:
            if (!s->is_open) st = kAudioFileStreamError_DataUnavailable;
            else sz = sizeof(AudioStreamBasicDescription);
            break;
        case kAudioFileStreamProperty_AudioDataByteCount:
            if (!s->has_data_byte_count) st = kAudioFileStreamError_DataUnavailable;
            else sz = sizeof(UInt64);
            break;
        case kAudioFileStreamProperty_AudioDataPacketCount:
            if (!s->has_packet_count) st = kAudioFileStreamError_DataUnavailable;
            else sz = sizeof(UInt64);
            break;
        case kAudioFileStreamProperty_DataOffset:
            if (!s->has_data_offset) st = kAudioFileStreamError_DataUnavailable;
            else sz = sizeof(SInt64);
            break;
        case kAudioFileStreamProperty_BitRate:
            if (s->bit_rate == 0) st = kAudioFileStreamError_DataUnavailable;
            else sz = sizeof(UInt32);
            break;
        case kAudioFileStreamProperty_MagicCookieData:
            if (!s->magic_cookie || s->magic_cookie_size == 0) st = kAudioFileStreamError_DataUnavailable;
            else sz = s->magic_cookie_size;
            break;
        case kAudioFileStreamProperty_PacketSizeUpperBound:
        case kAudioFileStreamProperty_MaximumPacketSize:
            if (s->max_packet_size == 0) st = kAudioFileStreamError_ValueUnknown;
            else sz = sizeof(UInt32);
            break;
        default:
            st = kAudioFileStreamError_UnsupportedProperty;
            break;
    }

    if (st == noErr) {
        if (outPropertyDataSize) *outPropertyDataSize = sz;
        if (outWritable)         *outWritable         = wr;
    }
    return st;
}

OSStatus AudioFileStreamGetProperty(AudioFileStreamID inAudioFileStream,
                                    AudioFileStreamPropertyID inPropertyID,
                                    UInt32 *ioPropertyDataSize,
                                    void *outPropertyData) {
    if (!inAudioFileStream || !ioPropertyDataSize || !outPropertyData) return kAudio_ParamError;
    struct OpaqueAudioFileStreamID *s = inAudioFileStream;

    UInt32 need = 0;
    OSStatus st = AudioFileStreamGetPropertyInfo(s, inPropertyID, &need, NULL);
    if (st != noErr) return st;
    if (*ioPropertyDataSize < need) return kAudioFileStreamError_BadPropertySize;

    switch (inPropertyID) {
        case kAudioFileStreamProperty_ReadyToProducePackets:
            *(UInt32 *)outPropertyData = s->ready_to_produce_packets ? 1U : 0U;
            break;
        case kAudioFileStreamProperty_FileFormat:
            *(AudioFileTypeID *)outPropertyData = s->file_type;
            break;
        case kAudioFileStreamProperty_DataFormat:
            *(AudioStreamBasicDescription *)outPropertyData = s->asbd;
            break;
        case kAudioFileStreamProperty_AudioDataByteCount:
            *(UInt64 *)outPropertyData = s->data_byte_count;
            break;
        case kAudioFileStreamProperty_AudioDataPacketCount:
            *(UInt64 *)outPropertyData = s->packet_count;
            break;
        case kAudioFileStreamProperty_DataOffset:
            *(SInt64 *)outPropertyData = s->data_offset;
            break;
        case kAudioFileStreamProperty_BitRate:
            *(UInt32 *)outPropertyData = s->bit_rate;
            break;
        case kAudioFileStreamProperty_MagicCookieData:
            memcpy(outPropertyData, s->magic_cookie, s->magic_cookie_size);
            break;
        case kAudioFileStreamProperty_PacketSizeUpperBound:
        case kAudioFileStreamProperty_MaximumPacketSize:
            *(UInt32 *)outPropertyData = s->max_packet_size;
            break;
        default:
            return kAudioFileStreamError_UnsupportedProperty;
    }

    *ioPropertyDataSize = need;
    return noErr;
}

OSStatus AudioFileStreamClose(AudioFileStreamID inAudioFileStream) {
    if (!inAudioFileStream) return kAudio_ParamError;
    struct OpaqueAudioFileStreamID *s = inAudioFileStream;

    pthread_mutex_lock(&s->lock);
    afs_close_ffmpeg(s);
    free(s->buf);
    free(s->magic_cookie);
    free(s->pcm_merge_buf);
    pthread_mutex_unlock(&s->lock);

    pthread_mutex_destroy(&s->lock);
    free(s);
    return noErr;
}
