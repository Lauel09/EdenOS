/* SPDX-License-Identifier: MPL-2.0 */
/*
 * IOAudioTypes.h -- Shared kernel/userland audio ABI for IOAudioFamily
 * and CoreAudio.framework (/dev/edenaudio0).
 *
 * Copyright (C) 2026 Siddharth Upadhyay.
 */

#ifndef _EDEN_IOAUDIO_TYPES_H_
#define _EDEN_IOAUDIO_TYPES_H_

#include <stdint.h>
#include <sys/ioccom.h>

#define EDEN_AUDIO_DEV_NAME       "edenaudio0"
#define EDEN_AUDIO_DEV_PATH       "/dev/edenaudio0"

#define EDEN_AUDIO_CAP_PLAYBACK   (1U << 0)
#define EDEN_AUDIO_CAP_CAPTURE    (1U << 1)

#define EDEN_AUDIO_DIR_PLAYBACK   (1U << 0)
#define EDEN_AUDIO_DIR_CAPTURE    (1U << 1)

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
    uint32_t reserved;
} eden_audio_status_t;

typedef struct eden_audio_format {
    uint32_t sample_rate;
    uint32_t channels;
    uint32_t bits_per_sample;
    uint32_t reserved;
} eden_audio_format_t;

#define EDEN_AUDIO_IOC_GET_INFO    _IOR('E', 1, eden_audio_info_t)
#define EDEN_AUDIO_IOC_GET_STATUS  _IOR('E', 2, eden_audio_status_t)
#define EDEN_AUDIO_IOC_SET_FORMAT  _IOWR('E', 3, eden_audio_format_t)
#define EDEN_AUDIO_IOC_START       _IOW('E', 4, uint32_t)
#define EDEN_AUDIO_IOC_STOP        _IOW('E', 5, uint32_t)
#define EDEN_AUDIO_IOC_RESET       _IO('E', 6)

#endif /* _EDEN_IOAUDIO_TYPES_H_ */
