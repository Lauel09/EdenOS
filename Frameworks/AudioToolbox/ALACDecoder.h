/* SPDX-License-Identifier: MPL-2.0 */
/*
 * ALACDecoder.h -- Clean-room Apple Lossless (ALAC) decoder internal API.
 */

#ifndef EDEN_ALAC_DECODER_H
#define EDEN_ALAC_DECODER_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

typedef struct {
    uint32_t frame_length;
    uint8_t  compatible_version;
    uint8_t  bit_depth;
    uint8_t  pb;
    uint8_t  mb;
    uint8_t  kb;
    uint8_t  num_channels;
    uint16_t max_run;
    uint32_t max_frame_bytes;
    uint32_t avg_bit_rate;
    uint32_t sample_rate;
} alac_config_t;

typedef struct {
    alac_config_t cfg;
    bool          initialized;
    int32_t      *mix_buf[2];
    int32_t      *pred_buf;
    uint16_t     *extra_buf[2];
    uint32_t      buf_cap;
} alac_decoder_t;

bool alac_decoder_init(alac_decoder_t *dec, const uint8_t *cookie, size_t cookie_len);
void alac_decoder_free(alac_decoder_t *dec);

/*
 * Decodes one ALAC packet into interleaved signed 32-bit PCM samples
 * (right-aligned at cfg.bit_depth bits, e.g. -32768..32767 for 16-bit,
 * -8388608..8388607 for 24-bit).
 * Returns true on success and sets *out_frames.
 */
bool alac_decoder_decode_packet(alac_decoder_t *dec,
                                const uint8_t  *pkt,
                                size_t          pkt_len,
                                int32_t        *out_interleaved,
                                uint32_t        max_frames,
                                uint32_t       *out_frames);

#endif /* EDEN_ALAC_DECODER_H */
