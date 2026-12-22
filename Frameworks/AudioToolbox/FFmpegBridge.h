/* SPDX-License-Identifier: MPL-2.0 */
/*
 * FFmpegBridge.h -- Internal bridge to upstream LGPL-2.1+ FFmpeg
 * (libavformat, libavcodec, libswresample, libavutil) for chunked streaming
 * container demuxing (M4A/MP4/MOV/MKV/OGG/MP3/FLAC/AAC/AIFF), audio decoding,
 * and audio encoding (AAC, FLAC, Opus).
 */

#ifndef EDEN_FFMPEG_BRIDGE_H
#define EDEN_FFMPEG_BRIDGE_H

#include "AudioToolbox.h"
#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

/* ---- Chunked Streaming Demuxer (seekable AVIOContext, < 4 MB RSS) ---- */

typedef struct ff_stream_demuxer ff_stream_demuxer_t;

typedef struct {
    AudioFileTypeID             file_type;
    AudioStreamBasicDescription asbd;

    uint8_t                    *magic_cookie;
    UInt32                      magic_cookie_size;

    bool                        has_pakt;
    AudioFilePacketTableInfo    pakt_info;

    UInt64                      data_byte_count;
    UInt64                      packet_count;
    UInt32                      max_packet_size;
} ff_stream_info_t;

struct AVCodecParameters;
AudioFileTypeID ff_map_file_type(const char *fmt_name);
bool            ff_map_codec_to_asbd(const struct AVCodecParameters *par,
                                     AudioStreamBasicDescription    *asbd);

ff_stream_demuxer_t *ff_stream_demux_open(void                 *io_ctx,
                                          AudioFile_ReadProc    read_fn,
                                          AudioFile_GetSizeProc getsize_fn,
                                          ff_stream_info_t     *out_info);

void ff_stream_demux_close(ff_stream_demuxer_t *demux);

/*
 * Reads up to *io_num_packets starting at start_packet into out_buf (capacity *io_num_bytes).
 * Seeks via av_seek_frame when start_packet != current stream position.
 * Populates out_descs (if non-NULL) and updates *io_num_bytes and *io_num_packets.
 */
OSStatus ff_stream_demux_read_packets(ff_stream_demuxer_t          *demux,
                                      SInt64                        start_packet,
                                      UInt32                       *io_num_packets,
                                      UInt32                       *io_num_bytes,
                                      AudioStreamPacketDescription *out_descs,
                                      void                         *out_buf);

/* ---- FFmpeg Audio Codec Decoder ---- */

typedef struct ff_audio_decoder ff_audio_decoder_t;

bool                ff_is_supported_codec(UInt32 format_id);
ff_audio_decoder_t *ff_decoder_create(UInt32         format_id,
                                      double         sample_rate,
                                      UInt32         channels,
                                      const uint8_t *cookie,
                                      UInt32         cookie_size);
void                ff_decoder_destroy(ff_audio_decoder_t *dec);
void                ff_decoder_reset(ff_audio_decoder_t *dec);

bool ff_decoder_decode_packet(ff_audio_decoder_t *dec,
                              const uint8_t      *pkt,
                              size_t              pkt_len,
                              double            **out_buf,
                              size_t             *out_cap_frames,
                              size_t             *out_num_frames,
                              UInt32             *out_channels);

/* ---- FFmpeg Audio Codec Encoder (AAC, FLAC) ---- */

typedef struct ff_audio_encoder ff_audio_encoder_t;

bool                ff_is_supported_encoder_codec(UInt32 format_id);
ff_audio_encoder_t *ff_encoder_create(UInt32  format_id,
                                      double  sample_rate,
                                      UInt32  channels,
                                      UInt32  bitrate,
                                      UInt32 *out_frame_size);
void                ff_encoder_destroy(ff_audio_encoder_t *enc);
void                ff_encoder_reset(ff_audio_encoder_t *enc);
bool                ff_encoder_get_cookie(ff_audio_encoder_t *enc,
                                          const uint8_t     **out_data,
                                          UInt32             *out_size);
UInt32              ff_encoder_get_frame_size(ff_audio_encoder_t *enc);

/*
 * Encodes interleaved normalized double PCM (num_frames frames, or flushes if pcm == NULL).
 * Writes encoded packets into out_buf (cap out_cap) and fills out_descs (up to max_pkts).
 */
bool ff_encoder_encode_frames(ff_audio_encoder_t           *enc,
                              const double                 *interleaved_pcm,
                              size_t                        num_frames,
                              uint8_t                      *out_buf,
                              size_t                        out_cap,
                              size_t                       *out_bytes_used,
                              UInt32                       *out_num_pkts,
                              AudioStreamPacketDescription *out_descs,
                              UInt32                        max_pkts);

#ifdef __cplusplus
}
#endif

#endif /* EDEN_FFMPEG_BRIDGE_H */
