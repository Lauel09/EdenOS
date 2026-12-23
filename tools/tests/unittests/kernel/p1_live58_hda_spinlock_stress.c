/* SPDX-License-Identifier: MPL-2.0 */
/*
 * p1_live58_hda_spinlock_stress.c -- Multi-thread /dev/edenaudio0 HDA stress
 * test for P1-LIVE-58 (EdenIntelHDA MMIO-under-spinlock & arm64 virtualized
 * LOCK_PANIC_TIMEOUT).
 *
 * Starts HDA playback + capture so the 5ms HDA poll timer fires continuously,
 * then hammers EDEN_AUDIO_IOC_GET_STATUS, EDEN_AUDIO_IOC_GET_INFO, and
 * write() concurrently across multiple threads and CPUs.
 */

#include <errno.h>
#include <fcntl.h>
#include <pthread.h>
#include <stdatomic.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/ioctl.h>
#include <time.h>
#include <unistd.h>

#include "IOAudioTypes.h"

#define NUM_STATUS_THREADS 4

static int g_fd = -1;
static atomic_int g_stop = 0;

struct worker_stats {
    uint64_t ops;
    uint64_t errs;
    uint64_t max_us;
};

static uint64_t now_us(void) {
    struct timespec ts;
    clock_gettime(CLOCK_MONOTONIC, &ts);
    return (uint64_t)ts.tv_sec * 1000000ULL + (uint64_t)(ts.tv_nsec / 1000L);
}

static void *status_worker(void *arg) {
    struct worker_stats *st = (struct worker_stats *)arg;
    eden_audio_status_t status;

    while (!atomic_load_explicit(&g_stop, memory_order_relaxed)) {
        uint64_t t0 = now_us();
        memset(&status, 0, sizeof(status));
        int rc = ioctl(g_fd, EDEN_AUDIO_IOC_GET_STATUS, &status);
        uint64_t dt = now_us() - t0;
        if (dt > st->max_us) {
            st->max_us = dt;
        }
        if (rc != 0) {
            st->errs++;
        } else {
            st->ops++;
        }
    }
    return NULL;
}

static void *write_worker(void *arg) {
    struct worker_stats *st = (struct worker_stats *)arg;
    int16_t buf[512]; /* 256 stereo frames = 1024 bytes */
    for (size_t i = 0; i < 512; i++) {
        buf[i] = (int16_t)((i & 1) ? 1000 : -1000);
    }

    while (!atomic_load_explicit(&g_stop, memory_order_relaxed)) {
        uint64_t t0 = now_us();
        ssize_t nw = write(g_fd, buf, sizeof(buf));
        uint64_t dt = now_us() - t0;
        if (dt > st->max_us) {
            st->max_us = dt;
        }
        if (nw < 0) {
            if (errno != EAGAIN && errno != EINTR) {
                st->errs++;
            }
            usleep(1000);
        } else {
            st->ops++;
            if (nw == 0) {
                usleep(1000);
            }
        }
    }
    return NULL;
}

static void *info_worker(void *arg) {
    struct worker_stats *st = (struct worker_stats *)arg;
    eden_audio_info_t info;
    eden_audio_status_v1_t status_v1;

    while (!atomic_load_explicit(&g_stop, memory_order_relaxed)) {
        uint64_t t0 = now_us();
        memset(&info, 0, sizeof(info));
        int rc1 = ioctl(g_fd, EDEN_AUDIO_IOC_GET_INFO, &info);
        memset(&status_v1, 0, sizeof(status_v1));
        int rc2 = ioctl(g_fd, EDEN_AUDIO_IOC_GET_STATUS_V1, &status_v1);
        uint64_t dt = now_us() - t0;
        if (dt > st->max_us) {
            st->max_us = dt;
        }
        if (rc1 != 0 || rc2 != 0) {
            st->errs++;
        } else {
            st->ops++;
        }
    }
    return NULL;
}

static int open_hda_device(eden_audio_info_t *out_info, char *out_path, size_t path_len) {
    char candidate[64];
    for (unsigned i = 0; i < 8; i++) {
        snprintf(candidate, sizeof(candidate), "/dev/edenaudio%u", i);
        int fd = open(candidate, O_RDWR | O_NONBLOCK);
        if (fd < 0) {
            continue;
        }
        eden_audio_info_t info;
        memset(&info, 0, sizeof(info));
        if (ioctl(fd, EDEN_AUDIO_IOC_GET_INFO, &info) == 0 &&
            (info.capabilities & EDEN_AUDIO_CAP_HDA) != 0) {
            *out_info = info;
            snprintf(out_path, path_len, "%s", candidate);
            return fd;
        }
        close(fd);
    }

    /* Fallback to /dev/edenaudio0 or /dev/audio0 if no HDA cap bit found */
    const char *fallbacks[] = {"/dev/edenaudio0", "/dev/audio0"};
    for (size_t i = 0; i < 2; i++) {
        int fd = open(fallbacks[i], O_RDWR | O_NONBLOCK);
        if (fd >= 0) {
            memset(out_info, 0, sizeof(*out_info));
            (void)ioctl(fd, EDEN_AUDIO_IOC_GET_INFO, out_info);
            snprintf(out_path, path_len, "%s", fallbacks[i]);
            return fd;
        }
    }
    return -1;
}

int main(int argc, char **argv) {
    int duration_s = 18;
    if (argc > 1) {
        int v = atoi(argv[1]);
        if (v > 0 && v <= 120) {
            duration_s = v;
        }
    }

    int fails = 0;
    eden_audio_info_t info;
    char dev_path[64];
    memset(&info, 0, sizeof(info));
    memset(dev_path, 0, sizeof(dev_path));

    g_fd = open_hda_device(&info, dev_path, sizeof(dev_path));
    if (g_fd < 0) {
        printf("CHECK open_hda_device FAIL errno=%d\n", errno);
        printf("FAILS=1\n");
        printf("P1-LIVE-58-STRESS-DONE\n");
        return 1;
    }
    printf("CHECK open_hda_device PASS path=%s name=%s caps=0x%x\n", dev_path, info.name,
           info.capabilities);

    if ((info.capabilities & EDEN_AUDIO_CAP_HDA) == 0) {
        printf("CHECK hda_capability FAIL caps=0x%x\n", info.capabilities);
        fails++;
    } else {
        printf("CHECK hda_capability PASS caps=0x%x\n", info.capabilities);
    }

    eden_audio_format_t fmt;
    memset(&fmt, 0, sizeof(fmt));
    fmt.sample_rate = 48000;
    fmt.channels = 2;
    fmt.bits_per_sample = 16;
    fmt.sample_format = EDEN_AUDIO_FMT_PCM_INT;
    if (ioctl(g_fd, EDEN_AUDIO_IOC_SET_FORMAT, &fmt) != 0) {
        printf("CHECK set_format FAIL errno=%d\n", errno);
        fails++;
    } else {
        printf("CHECK set_format PASS rate=%u ch=%u bits=%u\n", fmt.sample_rate, fmt.channels,
               fmt.bits_per_sample);
    }

    /* Prime playback ring before starting streams */
    uint8_t prime[4096];
    memset(prime, 0, sizeof(prime));
    (void)write(g_fd, prime, sizeof(prime));

    uint32_t dirs = EDEN_AUDIO_DIR_PLAYBACK | EDEN_AUDIO_DIR_CAPTURE;
    if (ioctl(g_fd, EDEN_AUDIO_IOC_START, &dirs) != 0) {
        printf("CHECK stream_start FAIL errno=%d\n", errno);
        fails++;
    } else {
        printf("CHECK stream_start PASS dirs=0x%x\n", dirs);
    }

    printf("P1-LIVE-58-STRESS-RUNNING duration=%ds\n", duration_s);
    fflush(stdout);

    pthread_t status_tids[NUM_STATUS_THREADS];
    pthread_t write_tid;
    pthread_t info_tid;
    struct worker_stats status_st[NUM_STATUS_THREADS];
    struct worker_stats write_st;
    struct worker_stats info_st;
    memset(status_st, 0, sizeof(status_st));
    memset(&write_st, 0, sizeof(write_st));
    memset(&info_st, 0, sizeof(info_st));

    for (int i = 0; i < NUM_STATUS_THREADS; i++) {
        if (pthread_create(&status_tids[i], NULL, status_worker, &status_st[i]) != 0) {
            printf("CHECK spawn_status_thread_%d FAIL\n", i);
            fails++;
        }
    }
    if (pthread_create(&write_tid, NULL, write_worker, &write_st) != 0) {
        printf("CHECK spawn_write_thread FAIL\n");
        fails++;
    }
    if (pthread_create(&info_tid, NULL, info_worker, &info_st) != 0) {
        printf("CHECK spawn_info_thread FAIL\n");
        fails++;
    }

    sleep((unsigned)duration_s);
    atomic_store_explicit(&g_stop, 1, memory_order_relaxed);

    for (int i = 0; i < NUM_STATUS_THREADS; i++) {
        pthread_join(status_tids[i], NULL);
    }
    pthread_join(write_tid, NULL);
    pthread_join(info_tid, NULL);

    eden_audio_status_t final_st;
    memset(&final_st, 0, sizeof(final_st));
    int st_rc = ioctl(g_fd, EDEN_AUDIO_IOC_GET_STATUS, &final_st);

    if (ioctl(g_fd, EDEN_AUDIO_IOC_STOP, &dirs) != 0) {
        printf("CHECK stream_stop FAIL errno=%d\n", errno);
        fails++;
    } else {
        printf("CHECK stream_stop PASS\n");
    }

    uint64_t total_status_ops = 0;
    uint64_t total_status_errs = 0;
    uint64_t max_status_us = 0;
    for (int i = 0; i < NUM_STATUS_THREADS; i++) {
        total_status_ops += status_st[i].ops;
        total_status_errs += status_st[i].errs;
        if (status_st[i].max_us > max_status_us) {
            max_status_us = status_st[i].max_us;
        }
    }

    if (total_status_ops == 0 || total_status_errs != 0) {
        printf("CHECK stress_status_ioctls FAIL ops=%llu errs=%llu max_us=%llu\n",
               (unsigned long long)total_status_ops, (unsigned long long)total_status_errs,
               (unsigned long long)max_status_us);
        fails++;
    } else {
        printf("CHECK stress_status_ioctls PASS ops=%llu errs=0 max_us=%llu\n",
               (unsigned long long)total_status_ops, (unsigned long long)max_status_us);
    }

    if (write_st.ops == 0 || write_st.errs != 0) {
        printf("CHECK stress_write_calls FAIL ops=%llu errs=%llu max_us=%llu\n",
               (unsigned long long)write_st.ops, (unsigned long long)write_st.errs,
               (unsigned long long)write_st.max_us);
        fails++;
    } else {
        printf("CHECK stress_write_calls PASS ops=%llu errs=0 max_us=%llu\n",
               (unsigned long long)write_st.ops, (unsigned long long)write_st.max_us);
    }

    if (info_st.ops == 0 || info_st.errs != 0) {
        printf("CHECK stress_info_ioctls FAIL ops=%llu errs=%llu max_us=%llu\n",
               (unsigned long long)info_st.ops, (unsigned long long)info_st.errs,
               (unsigned long long)info_st.max_us);
        fails++;
    } else {
        printf("CHECK stress_info_ioctls PASS ops=%llu errs=0 max_us=%llu\n",
               (unsigned long long)info_st.ops, (unsigned long long)info_st.max_us);
    }

    if (st_rc != 0 || (final_st.play_irq_count == 0 && final_st.play_total_bytes == 0)) {
        printf("CHECK hda_dma_progress FAIL rc=%d irqs=%llu play_bytes=%llu\n", st_rc,
               (unsigned long long)final_st.play_irq_count,
               (unsigned long long)final_st.play_total_bytes);
        fails++;
    } else {
        printf("CHECK hda_dma_progress PASS irqs=%llu play_bytes=%llu cap_bytes=%llu\n",
               (unsigned long long)final_st.play_irq_count,
               (unsigned long long)final_st.play_total_bytes,
               (unsigned long long)final_st.cap_total_bytes);
    }

    close(g_fd);
    printf("FAILS=%d\n", fails);
    printf("P1-LIVE-58-STRESS-DONE\n");
    return fails == 0 ? 0 : 1;
}
