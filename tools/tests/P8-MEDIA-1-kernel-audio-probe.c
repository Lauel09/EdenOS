/* SPDX-License-Identifier: MPL-2.0 */
/*
 * P8-MEDIA-1-kernel-audio-probe.c -- Userspace probe for P8-MEDIA-1:
 *   - Multi-instance /dev/edenaudioctl + /dev/edenaudio0..N enumeration
 *   - Dual-device verification: IOVirtIOSound (virtio-snd) + EdenIntelHDA
 *   - 16/24/32-bit float PCM format negotiation
 *   - Zero-copy DMA ring mapping (EDEN_AUDIO_IOC_MAP_RING / COMMIT / UNMAP_RING)
 *   - kqueue EVFILT_READ period wakeups & ISR mach_absolute_time() timestamps
 *   - Legacy EDEN_AUDIO_IOC_GET_STATUS_V1 ABI compatibility
 *
 * Copyright (C) 2026 Siddharth Upadhyay.
 */

#include <errno.h>
#include <fcntl.h>
#include <math.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/event.h>
#include <sys/ioctl.h>
#include <sys/time.h>
#include <unistd.h>

#include "IOAudioTypes.h"

static int g_fails = 0;

static void check(int cond, const char *desc)
{
    if (cond) {
        printf("  [PASS] %s\n", desc);
    } else {
        printf("  [FAIL] %s (errno=%d: %s)\n", desc, errno, strerror(errno));
        g_fails++;
    }
}

static void fill_sine_s16(int16_t *dst, uint32_t frames, uint32_t channels, uint32_t sample_rate, uint32_t phase_offset)
{
    const double freq = 440.0;
    const double two_pi = 6.283185307179586;
    for (uint32_t f = 0; f < frames; f++) {
        double t = (double)(phase_offset + f) / (double)sample_rate;
        int16_t s = (int16_t)(16000.0 * sin(two_pi * freq * t));
        for (uint32_t c = 0; c < channels; c++) {
            dst[f * channels + c] = s;
        }
    }
}

static void test_device(uint32_t unit, const char *label)
{
    char devpath[64];
    snprintf(devpath, sizeof(devpath), "/dev/edenaudio%u", unit);
    printf("\n=== Testing %s (%s) ===\n", devpath, label);

    int fd = open(devpath, O_RDWR);
    check(fd >= 0, "open device");
    if (fd < 0)
        return;

    eden_audio_info_t info;
    memset(&info, 0, sizeof(info));
    check(ioctl(fd, EDEN_AUDIO_IOC_GET_INFO, &info) == 0, "IOC_GET_INFO");
    printf("  info: name='%s' pci=%04x:%04x caps=0x%x rate=%u ch=%u bits=%u buf=%u period=%u\n",
           info.name, info.pci_vendor_id, info.pci_device_id, info.capabilities,
           info.sample_rate, info.channels, info.bits_per_sample,
           info.buffer_bytes, info.period_bytes);

    check((info.capabilities & EDEN_AUDIO_CAP_PLAYBACK) != 0, "cap PLAYBACK");
    check((info.capabilities & EDEN_AUDIO_CAP_MMAP) != 0, "cap MMAP");
    check((info.capabilities & EDEN_AUDIO_CAP_KQUEUE) != 0, "cap KQUEUE");

    /* 1. Format negotiation: 24-bit PCM */
    eden_audio_format_t fmt;
    memset(&fmt, 0, sizeof(fmt));
    fmt.sample_rate     = 48000;
    fmt.channels        = 2;
    fmt.bits_per_sample = 24;
    fmt.sample_format   = EDEN_AUDIO_FMT_PCM_INT;
    if (info.capabilities & EDEN_AUDIO_CAP_PCM24) {
        check(ioctl(fd, EDEN_AUDIO_IOC_SET_FORMAT, &fmt) == 0, "SET_FORMAT 48k/2ch/24-bit int");
    }

    /* 2. Format negotiation: 32-bit float PCM (if supported, e.g. IOVirtIOSound) */
    if (info.capabilities & EDEN_AUDIO_CAP_FLOAT32) {
        fmt.sample_rate     = 48000;
        fmt.channels        = 2;
        fmt.bits_per_sample = 32;
        fmt.sample_format   = EDEN_AUDIO_FMT_FLOAT32;
        check(ioctl(fd, EDEN_AUDIO_IOC_SET_FORMAT, &fmt) == 0, "SET_FORMAT 48k/2ch/32-bit float");
    }

    /* 3. Restore 48kHz / 2ch / 16-bit int PCM (256-frame period = 1024 B) */
    fmt.sample_rate     = 48000;
    fmt.channels        = 2;
    fmt.bits_per_sample = 16;
    fmt.sample_format   = EDEN_AUDIO_FMT_PCM_INT;
    check(ioctl(fd, EDEN_AUDIO_IOC_SET_FORMAT, &fmt) == 0, "SET_FORMAT 48k/2ch/16-bit int");

    memset(&info, 0, sizeof(info));
    check(ioctl(fd, EDEN_AUDIO_IOC_GET_INFO, &info) == 0, "IOC_GET_INFO post-format");
    check(info.period_bytes == 1024, "256-frame period (1024 bytes @ 48k/2ch/16b)");

    /* 4. Zero-copy DMA ring mapping */
    eden_audio_ring_map_t rmap;
    memset(&rmap, 0, sizeof(rmap));
    rmap.direction = EDEN_AUDIO_DIR_PLAYBACK;
    int map_rc = ioctl(fd, EDEN_AUDIO_IOC_MAP_RING, &rmap);
    check(map_rc == 0 && rmap.user_addr != 0 && rmap.ring_bytes >= 4096 && rmap.period_bytes == 1024,
          "IOC_MAP_RING playback DMA ring");
    printf("  mapped ring: user_addr=0x%llx size=%llu ring_bytes=%u period_bytes=%u\n",
           (unsigned long long)rmap.user_addr, (unsigned long long)rmap.size_bytes,
           rmap.ring_bytes, rmap.period_bytes);

    if (map_rc == 0 && rmap.user_addr != 0) {
        uint8_t *ring = (uint8_t *)(uintptr_t)rmap.user_addr;
        uint32_t prefill_periods = 4;
        uint32_t prefill_bytes = prefill_periods * rmap.period_bytes;
        if (prefill_bytes > rmap.ring_bytes)
            prefill_bytes = rmap.ring_bytes;

        fill_sine_s16((int16_t *)ring, prefill_bytes / 4U, 2, 48000, 0);

        eden_audio_commit_t cm;
        memset(&cm, 0, sizeof(cm));
        cm.direction = EDEN_AUDIO_DIR_PLAYBACK;
        cm.bytes     = prefill_bytes;
        check(ioctl(fd, EDEN_AUDIO_IOC_COMMIT, &cm) == 0, "IOC_COMMIT prefill");

        /* 5. kqueue period wakeups + ISR mach_absolute_time() timestamps */
        int kq = kqueue();
        check(kq >= 0, "kqueue()");

        uint64_t ack_seq = 0;
        (void)ioctl(fd, EDEN_AUDIO_IOC_ACK_PERIOD, &ack_seq);

        struct kevent kev;
        EV_SET(&kev, fd, EVFILT_READ, EV_ADD | EV_CLEAR, 0, 0, NULL);
        check(kevent(kq, &kev, 1, NULL, 0, NULL) == 0, "kevent EVFILT_READ register");

        uint32_t dir = EDEN_AUDIO_DIR_PLAYBACK;
        check(ioctl(fd, EDEN_AUDIO_IOC_START, &dir) == 0, "IOC_START playback");

        int wakeups = 0;
        int mono_ts = 0;
        uint64_t prev_ts = 0;
        uint64_t prev_seq = 0;
        uint32_t write_off = prefill_bytes % rmap.ring_bytes;
        uint32_t phase = prefill_bytes / 4U;

        eden_audio_status_t st;
        memset(&st, 0, sizeof(st));

        for (int i = 0; i < 6; i++) {
            struct kevent out_ev;
            struct timespec ts_wait = { .tv_sec = 0, .tv_nsec = 500000000L }; /* 500ms */
            int nev = kevent(kq, NULL, 0, &out_ev, 1, &ts_wait);
            if (nev <= 0) {
                printf("  [WARN] kevent iteration %d returned %d (errno=%d)\n", i, nev, errno);
                break;
            }
            wakeups++;
            (void)ioctl(fd, EDEN_AUDIO_IOC_ACK_PERIOD, &ack_seq);

            if (ioctl(fd, EDEN_AUDIO_IOC_GET_STATUS, &st) == 0) {
                if (st.play_timestamp_mach > 0) {
                    if (prev_ts == 0 || st.play_timestamp_mach >= prev_ts) {
                        if (prev_ts > 0 && st.play_timestamp_mach > prev_ts)
                            mono_ts++;
                        prev_ts = st.play_timestamp_mach;
                    }
                }
                prev_seq = st.period_seq;
            }

            /* Feed next period into mapped ring */
            uint32_t per = rmap.period_bytes;
            if (write_off + per <= rmap.ring_bytes) {
                fill_sine_s16((int16_t *)(ring + write_off), per / 4U, 2, 48000, phase);
                memset(&cm, 0, sizeof(cm));
                cm.direction = EDEN_AUDIO_DIR_PLAYBACK;
                cm.bytes     = per;
                (void)ioctl(fd, EDEN_AUDIO_IOC_COMMIT, &cm);
                write_off = (write_off + per) % rmap.ring_bytes;
                phase += per / 4U;
            }
        }

        (void)ioctl(fd, EDEN_AUDIO_IOC_GET_STATUS, &st);
        printf("  status: wakeups=%d mono_ts=%d irqs=%llu total_bytes=%llu frames=%llu ts=%llu seq=%llu xruns=%llu\n",
               wakeups, mono_ts,
               (unsigned long long)st.play_irq_count,
               (unsigned long long)st.play_total_bytes,
               (unsigned long long)st.play_frame_pos,
               (unsigned long long)st.play_timestamp_mach,
               (unsigned long long)st.period_seq,
               (unsigned long long)st.play_xrun_count);

        check(wakeups >= 3, "kqueue period wakeups >= 3");
        check(st.play_timestamp_mach > 0 && mono_ts >= 1, "ISR mach_absolute_time() non-zero & monotonic");
        check(st.play_irq_count >= 3, "play_irq_count >= 3");
        check(st.play_total_bytes >= 1024 && st.play_frame_pos >= 256, "playback DMA bytes/frames advanced");
        check(prev_seq >= 3, "period_seq advanced");

        /* Legacy V1 status ABI compatibility */
        eden_audio_status_v1_t st_v1;
        memset(&st_v1, 0, sizeof(st_v1));
        check(ioctl(fd, EDEN_AUDIO_IOC_GET_STATUS_V1, &st_v1) == 0 && st_v1.play_irq_count >= 3,
              "IOC_GET_STATUS_V1 ABI compatibility");

        check(ioctl(fd, EDEN_AUDIO_IOC_STOP, &dir) == 0, "IOC_STOP playback");
        close(kq);

        check(ioctl(fd, EDEN_AUDIO_IOC_UNMAP_RING, &rmap) == 0, "IOC_UNMAP_RING playback");
    }

    /* 6. Brief capture check if supported */
    if (info.capabilities & EDEN_AUDIO_CAP_CAPTURE) {
        uint32_t cdir = EDEN_AUDIO_DIR_CAPTURE;
        check(ioctl(fd, EDEN_AUDIO_IOC_START, &cdir) == 0, "IOC_START capture");
        usleep(40000);
        uint8_t cap_buf[1024];
        ssize_t nrd = read(fd, cap_buf, sizeof(cap_buf));
        check(nrd > 0, "capture read() > 0");
        check(ioctl(fd, EDEN_AUDIO_IOC_STOP, &cdir) == 0, "IOC_STOP capture");
    }

    close(fd);
}

int main(void)
{
    printf("=== P8-MEDIA-1 Kernel Audio Probe ===\n");

    int ctl = open(EDEN_AUDIO_CTL_PATH, O_RDWR);
    check(ctl >= 0, "open /dev/edenaudioctl");
    if (ctl < 0) {
        printf("P8-MEDIA-1-PROBE-FAIL (fails=%d)\n", g_fails);
        return 1;
    }

    eden_audio_enum_t en;
    memset(&en, 0, sizeof(en));
    check(ioctl(ctl, EDEN_AUDIO_IOC_ENUM_DEVICES, &en) == 0, "IOC_ENUM_DEVICES");
    printf("Enumerated %u audio device(s) (unit_mask=0x%x):\n", en.count, en.unit_mask);
    close(ctl);

    int virtio_unit = -1;
    int hda_unit    = -1;

    for (uint32_t u = 0; u < EDEN_AUDIO_MAX_DEVS; u++) {
        if ((en.unit_mask & (1U << u)) == 0)
            continue;
        char path[64];
        snprintf(path, sizeof(path), "/dev/edenaudio%u", u);
        int fd = open(path, O_RDWR);
        if (fd < 0)
            continue;
        eden_audio_info_t info;
        memset(&info, 0, sizeof(info));
        if (ioctl(fd, EDEN_AUDIO_IOC_GET_INFO, &info) == 0) {
            printf("  unit=%u name='%s' pci=%04x:%04x caps=0x%x\n",
                   u, info.name, info.pci_vendor_id, info.pci_device_id, info.capabilities);
            if ((info.capabilities & EDEN_AUDIO_CAP_VIRTIO) ||
                (info.pci_vendor_id == 0x1AF4 && info.pci_device_id == 0x1059)) {
                virtio_unit = (int)u;
            }
            if ((info.capabilities & EDEN_AUDIO_CAP_HDA) ||
                info.pci_vendor_id == 0x8086) {
                hda_unit = (int)u;
            }
        }
        close(fd);
    }

    check(en.count >= 2, "multi-instance >= 2 devices (/dev/edenaudio0..N)");
    check(virtio_unit >= 0, "IOVirtIOSound (virtio-snd 1af4:1059) enumerated");
    check(hda_unit >= 0, "EdenIntelHDA (8086) enumerated");

    if (virtio_unit >= 0)
        test_device((uint32_t)virtio_unit, "IOVirtIOSound");
    if (hda_unit >= 0)
        test_device((uint32_t)hda_unit, "EdenIntelHDA");

    if (g_fails == 0) {
        printf("\nP8-MEDIA-1-PROBE-PASS\n");
        return 0;
    }
    printf("\nP8-MEDIA-1-PROBE-FAIL (fails=%d)\n", g_fails);
    return 1;
}
