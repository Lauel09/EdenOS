/* SPDX-License-Identifier: MPL-2.0 */
/*
 * IOAudioTypes.h -- Shared kernel/userland audio ABI for IOAudioFamily,
 * IOVirtIOSound, EdenIntelHDA, coreaudiod, and CoreAudio.framework.
 *
 * Supports multi-instance /dev/edenaudio0..N + /dev/edenaudioctl,
 * zero-copy mapped DMA rings, kqueue/select period wakeups,
 * ISR-captured mach_absolute_time() timestamps, and 16/24/32-bit float PCM.
 *
 * Copyright (C) 2026 Siddharth Upadhyay.
 */

#ifndef _EDEN_IOAUDIO_TYPES_H_
#define _EDEN_IOAUDIO_TYPES_H_

#include <stdint.h>
#include <sys/ioccom.h>

#define EDEN_AUDIO_MAX_DEVS       16U
#define EDEN_AUDIO_DEV_PREFIX     "edenaudio"
#define EDEN_AUDIO_DEV_NAME       "edenaudio0"
#define EDEN_AUDIO_DEV_PATH       "/dev/edenaudio0"
#define EDEN_AUDIO_CTL_NAME       "edenaudioctl"
#define EDEN_AUDIO_CTL_PATH       "/dev/edenaudioctl"

/* Capability flags (eden_audio_info_t.capabilities) */
#define EDEN_AUDIO_CAP_PLAYBACK   (1U << 0)
#define EDEN_AUDIO_CAP_CAPTURE    (1U << 1)
#define EDEN_AUDIO_CAP_MMAP       (1U << 2)
#define EDEN_AUDIO_CAP_KQUEUE     (1U << 3)
#define EDEN_AUDIO_CAP_FLOAT32    (1U << 4)
#define EDEN_AUDIO_CAP_PCM24      (1U << 5)
#define EDEN_AUDIO_CAP_VIRTIO     (1U << 6)
#define EDEN_AUDIO_CAP_HDA        (1U << 7)

/* Stream direction masks */
#define EDEN_AUDIO_DIR_PLAYBACK   (1U << 0)
#define EDEN_AUDIO_DIR_CAPTURE    (1U << 1)

/* Sample format values (eden_audio_format_t.sample_format) */
#define EDEN_AUDIO_FMT_PCM_INT    0U  /* Signed integer PCM (16/24/32-bit) */
#define EDEN_AUDIO_FMT_FLOAT32    1U  /* IEEE-754 32-bit float PCM */

/* Backwards-compatible v1 info struct (size & layout frozen) */
typedef struct eden_audio_info {
    char     name[64];
    char     manufacturer[64];
    uint32_t sample_rate;
    uint32_t channels;
    uint32_t bits_per_sample;
    uint32_t buffer_bytes;
    uint32_t period_bytes;
    uint32_t capabilities;
    uint16_t pci_vendor_id;
    uint16_t pci_device_id;
    uint32_t codec_vendor_id;
    uint32_t active_dirs;
} eden_audio_info_t;

/* Legacy v1 status struct (64 bytes) kept for ABI compatibility with pre-P8 binaries */
typedef struct eden_audio_status_v1 {
    uint32_t play_lpib;
    uint32_t play_write_pos;
    uint64_t play_total_bytes;
    uint64_t play_written_bytes;
    uint64_t play_irq_count;
    uint32_t cap_lpib;
    uint32_t cap_read_pos;
    uint64_t cap_total_bytes;
    uint64_t cap_irq_count;
    uint32_t running_dirs;
    uint32_t reserved;
} eden_audio_status_v1_t;

/* P8-MEDIA-1 status struct with ISR mach_absolute_time() timestamps & xrun counters */
typedef struct eden_audio_status {
    uint32_t play_lpib;
    uint32_t play_write_pos;
    uint64_t play_total_bytes;
    uint64_t play_written_bytes;
    uint64_t play_irq_count;
    uint32_t cap_lpib;
    uint32_t cap_read_pos;
    uint64_t cap_total_bytes;
    uint64_t cap_irq_count;
    uint32_t running_dirs;
    uint32_t sample_format;
    /* ISR-anchored hardware timestamps & monotonic counters */
    uint64_t play_timestamp_mach;
    uint64_t cap_timestamp_mach;
    uint64_t play_frame_pos;
    uint64_t cap_frame_pos;
    uint64_t play_xrun_count;
    uint64_t cap_xrun_count;
    uint64_t period_seq;
} eden_audio_status_t;

/* Format negotiation struct (16 bytes, ABI-compatible with legacy reserved=0) */
typedef struct eden_audio_format {
    uint32_t sample_rate;
    uint32_t channels;
    uint32_t bits_per_sample;
    uint32_t sample_format; /* EDEN_AUDIO_FMT_PCM_INT (0) or EDEN_AUDIO_FMT_FLOAT32 (1) */
} eden_audio_format_t;

/* Zero-copy DMA ring mapping request/response */
typedef struct eden_audio_ring_map {
    uint32_t direction;      /* EDEN_AUDIO_DIR_PLAYBACK or EDEN_AUDIO_DIR_CAPTURE */
    uint32_t flags;          /* reserved (0) */
    uint64_t user_addr;      /* out (MAP) / in (UNMAP): user virtual address */
    uint64_t size_bytes;     /* out: mapped ring size in bytes */
    uint32_t period_bytes;   /* out: active period size in bytes */
    uint32_t ring_bytes;     /* out: active cyclic ring length in bytes */
} eden_audio_ring_map_t;

/* Commit bytes written to / read from mapped DMA ring */
typedef struct eden_audio_commit {
    uint32_t direction;      /* EDEN_AUDIO_DIR_PLAYBACK or EDEN_AUDIO_DIR_CAPTURE */
    uint32_t bytes;          /* in: bytes produced (playback) or consumed (capture) */
    uint32_t hw_pos;         /* out: current hardware position in ring */
    uint32_t sw_pos;         /* out: updated software position in ring */
    uint64_t timestamp_mach; /* out: latest ISR mach_absolute_time() */
    uint64_t period_seq;     /* out: latest period sequence number */
} eden_audio_commit_t;

/* Multi-instance device enumeration (/dev/edenaudioctl) */
typedef struct eden_audio_enum {
    uint32_t count;          /* number of registered /dev/edenaudioN devices */
    uint32_t unit_mask;      /* bitmask of active unit indices (bit i => /dev/edenaudio<i>) */
} eden_audio_enum_t;

#define EDEN_AUDIO_IOC_GET_INFO       _IOR('E', 1, eden_audio_info_t)
#define EDEN_AUDIO_IOC_GET_STATUS_V1  _IOR('E', 2, eden_audio_status_v1_t)
#define EDEN_AUDIO_IOC_GET_STATUS     _IOR('E', 2, eden_audio_status_t)
#define EDEN_AUDIO_IOC_SET_FORMAT     _IOWR('E', 3, eden_audio_format_t)
#define EDEN_AUDIO_IOC_START          _IOW('E', 4, uint32_t)
#define EDEN_AUDIO_IOC_STOP           _IOW('E', 5, uint32_t)
#define EDEN_AUDIO_IOC_RESET          _IO('E', 6)
#define EDEN_AUDIO_IOC_MAP_RING       _IOWR('E', 7, eden_audio_ring_map_t)
#define EDEN_AUDIO_IOC_UNMAP_RING     _IOW('E', 8, eden_audio_ring_map_t)
#define EDEN_AUDIO_IOC_COMMIT         _IOWR('E', 9, eden_audio_commit_t)
#define EDEN_AUDIO_IOC_ENUM_DEVICES   _IOR('E', 10, eden_audio_enum_t)
#define EDEN_AUDIO_IOC_ACK_PERIOD     _IOR('E', 11, uint64_t)

#endif /* _EDEN_IOAUDIO_TYPES_H_ */
