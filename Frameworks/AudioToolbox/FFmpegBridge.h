/* SPDX-License-Identifier: MPL-2.0 */
/*
 * FFmpegBridge.h -- Internal bridge to upstream LGPL-2.1+ FFmpeg
 * (libavformat, libavcodec, libswresample, libavutil) for compressed
 * container demuxing (M4A/MP4/MOV/MP3/FLAC/AAC/AIFF) and audio decoding.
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

typedef struct {
    AudioFileTypeID             file_type;
    AudioStreamBasicDescription asbd;

    uint8_t                    *magic_cookie;
    UInt32                      magic_cookie_size;

    bool                        has_pakt;
    AudioFilePacketTableInfo    pakt_info;

    uint8_t                    *packet_blob;
    UInt64                      packet_blob_size;
    UInt64                      packet_count;
    UInt32                      max_packet_size;
    SInt64                     *pkt_offsets;
    UInt32                     *pkt_sizes;
    UInt32                     *pkt_frames;
} ff_demux_result_t;

bool ff_demux_from_callbacks(void                 *io_ctx,
                             AudioFile_ReadProc    read_fn,
                             AudioFile_GetSizeProc getsize_fn,
                             ff_demux_result_t    *out);

void ff_demux_result_free(ff_demux_result_t *res);

typedef struct ff_audio_decoder ff_audio_decoder_t;

bool                ff_is_supported_codec(UInt32 format_id);
ff_audio_decoder_t *ff_decoder_create(UInt32         format_id,
                                      double         sample_rate,
                                      UInt32         channels,
                                      const uint8_t *cookie,
                                      UInt32         cookie_size);
void                ff_decoder_destroy(ff_audio_decoder_t *dec);
void                ff_decoder_reset(ff_audio_decoder_t *dec);

/*
 * Decodes one compressed packet (or flushes when pkt == NULL && pkt_len == 0).
 * Appends interleaved normalized double PCM samples to *out_buf (realloc'd as needed).
 * Returns true on success (even if 0 frames were emitted yet due to codec delay).
 */
bool ff_decoder_decode_packet(ff_audio_decoder_t *dec,
                              const uint8_t      *pkt,
                              size_t              pkt_len,
                              double            **out_buf,
                              size_t             *out_cap_frames,
                              size_t             *out_num_frames,
                              UInt32             *out_channels);

#ifdef __cplusplus
}
#endif

#endif /* EDEN_FFMPEG_BRIDGE_H */
