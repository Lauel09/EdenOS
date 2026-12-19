/* SPDX-License-Identifier: MPL-2.0 */
/*
 * ALACDecoder.h -- Thin C interface to upstream Apple macosforge/alac
 * (Apache-2.0) ALACDecoder and ALACEncoder.
 */

#ifndef EDEN_ALAC_DECODER_H
#define EDEN_ALAC_DECODER_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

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
    void         *impl;        /* upstream ALACDecoder* */
    uint8_t      *raw_buf;
    size_t        raw_buf_cap;
} alac_decoder_t;

typedef struct {
    uint32_t frame_length;
    uint32_t sample_rate;
    uint32_t num_channels;
    uint32_t bit_depth;
    bool     initialized;
    void    *impl;             /* upstream ALACEncoder* */
} alac_encoder_t;

/* Decoder (backed by upstream macosforge/alac ALACDecoder) */
bool alac_decoder_init(alac_decoder_t *dec, const uint8_t *cookie, size_t cookie_len);
void alac_decoder_free(alac_decoder_t *dec);
bool alac_decoder_decode_packet(alac_decoder_t *dec,
                                const uint8_t  *pkt,
                                size_t          pkt_len,
                                int32_t        *out_interleaved,
                                uint32_t        max_frames,
                                uint32_t       *out_frames);

/* Encoder (backed by upstream macosforge/alac ALACEncoder) */
bool     alac_encoder_init(alac_encoder_t *enc,
                           uint32_t        sample_rate,
                           uint32_t        num_channels,
                           uint32_t        bit_depth,
                           uint32_t        frame_length);
void     alac_encoder_free(alac_encoder_t *enc);
uint32_t alac_encoder_get_magic_cookie_size(alac_encoder_t *enc);
bool     alac_encoder_get_magic_cookie(alac_encoder_t *enc,
                                       uint8_t        *out_cookie,
                                       uint32_t       *io_size);
bool     alac_encoder_encode_packet(alac_encoder_t *enc,
                                    const uint8_t  *in_pcm,
                                    uint32_t        in_pcm_bytes,
                                    uint8_t        *out_pkt,
                                    uint32_t        out_pkt_cap,
                                    uint32_t       *out_pkt_bytes);

#ifdef __cplusplus
}
#endif

#endif /* EDEN_ALAC_DECODER_H */
