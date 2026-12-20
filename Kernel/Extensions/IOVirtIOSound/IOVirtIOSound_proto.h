/* SPDX-License-Identifier: MPL-2.0 */
/*
 * IOVirtIOSound_proto.h -- VirtIO 1.2 Section 5.14 (Sound Device) wire protocol.
 *
 * Copyright (C) 2026 Siddharth Upadhyay.
 */

#ifndef _EDEN_IOVIRTIO_SOUND_PROTO_H_
#define _EDEN_IOVIRTIO_SOUND_PROTO_H_

#include <stdint.h>

/* PCI Modern VirtIO Sound Device ID: 0x1040 + 25 (0x19) = 0x1059 */
#define VIRTIO_PCI_VENDOR_ID        0x1AF4U
#define VIRTIO_SND_PCI_DEVICE_ID    0x1059U

/* Virtqueue indices (VirtIO 1.2 §5.14.2) */
#define VIRTIO_SND_VQ_CONTROL       0U
#define VIRTIO_SND_VQ_EVENT         1U
#define VIRTIO_SND_VQ_TX            2U
#define VIRTIO_SND_VQ_RX            3U

/* Device configuration space (VirtIO 1.2 §5.14.4) */
struct __attribute__((packed)) virtio_snd_config {
    uint32_t jacks;
    uint32_t streams;
    uint32_t chmaps;
};

/* Common header */
struct __attribute__((packed)) virtio_snd_hdr {
    uint32_t code;
};

/* Event notification */
struct __attribute__((packed)) virtio_snd_event {
    struct virtio_snd_hdr hdr;
    uint32_t data;
};

/* Query info request */
struct __attribute__((packed)) virtio_snd_query_info {
    struct virtio_snd_hdr hdr;
    uint32_t start_id;
    uint32_t count;
    uint32_t size;
};

struct __attribute__((packed)) virtio_snd_info {
    uint32_t hda_fn_nid;
};

/* Control request codes */
enum {
    VIRTIO_SND_R_JACK_INFO      = 0x0001U,
    VIRTIO_SND_R_JACK_REMAP     = 0x0002U,

    VIRTIO_SND_R_PCM_INFO       = 0x0100U,
    VIRTIO_SND_R_PCM_SET_PARAMS = 0x0101U,
    VIRTIO_SND_R_PCM_PREPARE    = 0x0102U,
    VIRTIO_SND_R_PCM_RELEASE    = 0x0103U,
    VIRTIO_SND_R_PCM_START      = 0x0104U,
    VIRTIO_SND_R_PCM_STOP       = 0x0105U,

    VIRTIO_SND_R_CHMAP_INFO     = 0x0200U,

    /* Status codes */
    VIRTIO_SND_S_OK             = 0x8000U,
    VIRTIO_SND_S_BAD_MSG        = 0x8001U,
    VIRTIO_SND_S_NOT_SUPP       = 0x8002U,
    VIRTIO_SND_S_IO_ERR         = 0x8003U
};

/* Stream directions */
enum {
    VIRTIO_SND_D_OUTPUT = 0U,
    VIRTIO_SND_D_INPUT  = 1U
};

/* PCM formats (VirtIO 1.2 §5.14.6.8.1) */
enum {
    VIRTIO_SND_PCM_FMT_IMA_ADPCM = 0,
    VIRTIO_SND_PCM_FMT_MU_LAW    = 1,
    VIRTIO_SND_PCM_FMT_A_LAW     = 2,
    VIRTIO_SND_PCM_FMT_S8        = 3,
    VIRTIO_SND_PCM_FMT_U8        = 4,
    VIRTIO_SND_PCM_FMT_S16       = 5,
    VIRTIO_SND_PCM_FMT_U16       = 6,
    VIRTIO_SND_PCM_FMT_S18_3     = 7,
    VIRTIO_SND_PCM_FMT_U18_3     = 8,
    VIRTIO_SND_PCM_FMT_S20_3     = 9,
    VIRTIO_SND_PCM_FMT_U20_3     = 10,
    VIRTIO_SND_PCM_FMT_S24_3     = 11,
    VIRTIO_SND_PCM_FMT_U24_3     = 12,
    VIRTIO_SND_PCM_FMT_S20       = 13,
    VIRTIO_SND_PCM_FMT_U20       = 14,
    VIRTIO_SND_PCM_FMT_S24       = 15,
    VIRTIO_SND_PCM_FMT_U24       = 16,
    VIRTIO_SND_PCM_FMT_S32       = 17,
    VIRTIO_SND_PCM_FMT_U32       = 18,
    VIRTIO_SND_PCM_FMT_FLOAT     = 19,
    VIRTIO_SND_PCM_FMT_FLOAT64   = 20
};

/* PCM rates (VirtIO 1.2 §5.14.6.8.1) */
enum {
    VIRTIO_SND_PCM_RATE_5512   = 0,
    VIRTIO_SND_PCM_RATE_8000   = 1,
    VIRTIO_SND_PCM_RATE_11025  = 2,
    VIRTIO_SND_PCM_RATE_16000  = 3,
    VIRTIO_SND_PCM_RATE_22050  = 4,
    VIRTIO_SND_PCM_RATE_32000  = 5,
    VIRTIO_SND_PCM_RATE_44100  = 6,
    VIRTIO_SND_PCM_RATE_48000  = 7,
    VIRTIO_SND_PCM_RATE_64000  = 8,
    VIRTIO_SND_PCM_RATE_88200  = 9,
    VIRTIO_SND_PCM_RATE_96000  = 10,
    VIRTIO_SND_PCM_RATE_176400 = 11,
    VIRTIO_SND_PCM_RATE_192000 = 12,
    VIRTIO_SND_PCM_RATE_384000 = 13
};

struct __attribute__((packed)) virtio_snd_pcm_info {
    struct virtio_snd_info hdr;
    uint32_t features;
    uint64_t formats;
    uint64_t rates;
    uint8_t  direction;
    uint8_t  channels_min;
    uint8_t  channels_max;
    uint8_t  padding[5];
};

struct __attribute__((packed)) virtio_snd_pcm_hdr {
    struct virtio_snd_hdr hdr;
    uint32_t stream_id;
};

struct __attribute__((packed)) virtio_snd_pcm_set_params {
    struct virtio_snd_pcm_hdr hdr;
    uint32_t buffer_bytes;
    uint32_t period_bytes;
    uint32_t features;
    uint8_t  channels;
    uint8_t  format;
    uint8_t  rate;
    uint8_t  padding;
};

/* PCM I/O transfer header and status */
struct __attribute__((packed)) virtio_snd_pcm_xfer {
    uint32_t stream_id;
};

struct __attribute__((packed)) virtio_snd_pcm_status {
    uint32_t status;
    uint32_t latency_bytes;
};

#endif /* _EDEN_IOVIRTIO_SOUND_PROTO_H_ */
