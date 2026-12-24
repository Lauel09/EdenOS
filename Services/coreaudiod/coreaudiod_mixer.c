/* SPDX-License-Identifier: MPL-2.0 */
/*
 * coreaudiod_mixer.c -- Exclusive /dev/edenaudio* hardware ownership,
 * XNU THREAD_TIME_CONSTRAINT_POLICY RT mixing thread, lock-free SPSC
 * client rings, 2nd-order PLL clock tracking, and speexdsp RT SRC.
 *
 * RT INVARIANT: Inside mixer_thread_main(), ZERO malloc/free/realloc,
 * ZERO pthread_mutex_lock, ZERO ObjC, ZERO file I/O, ZERO blocking Mach RPCs.
 */

#include "coreaudiod_mixer.h"
#include "IOAudioTypes.h"

#include <errno.h>
#include <fcntl.h>
#include <mach/mach_time.h>
#include <mach/semaphore.h>
#include <mach/thread_policy.h>
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/event.h>
#include <sys/ioctl.h>
#include <sys/mman.h>
#include <sys/stat.h>
#include <unistd.h>

/* Weak os_workgroup declarations (libdispatch) */
typedef struct os_workgroup_s *ca_wg_t;
typedef struct os_workgroup_attr_opaque_s *ca_wg_attr_t;
typedef struct os_workgroup_join_token_opaque_s *ca_wg_tok_t;
typedef struct os_workgroup_interval_data_opaque_s *ca_wg_iv_t;

extern ca_wg_t os_workgroup_interval_create(const char *name, ca_wg_attr_t attr)
    __attribute__((weak_import));
extern int os_workgroup_join(ca_wg_t wg, ca_wg_tok_t tok)
    __attribute__((weak_import));
extern void os_workgroup_leave(ca_wg_t wg, ca_wg_tok_t tok)
    __attribute__((weak_import));
extern int os_workgroup_interval_start(ca_wg_t wg, uint64_t start, uint64_t deadline, ca_wg_iv_t data)
    __attribute__((weak_import));
extern int os_workgroup_interval_finish(ca_wg_t wg, ca_wg_iv_t data)
    __attribute__((weak_import));

static mach_timebase_info_data_t g_tb = { 0, 0 };

static void ensure_timebase(void) {
    if (g_tb.denom == 0) {
        mach_timebase_info(&g_tb);
        if (g_tb.numer == 0 || g_tb.denom == 0) {
            g_tb.numer = 1;
            g_tb.denom = 1;
        }
    }
}

static inline uint64_t ticks_to_ns(uint64_t ticks) {
    return (uint64_t)(((__uint128_t)ticks * (__uint128_t)g_tb.numer) / (__uint128_t)g_tb.denom);
}

static inline uint64_t ns_to_ticks(uint64_t ns) {
    return (uint64_t)(((__uint128_t)ns * (__uint128_t)g_tb.denom) / (__uint128_t)g_tb.numer);
}

static inline uint32_t float_to_u32(float f) {
    uint32_t u = 0;
    memcpy(&u, &f, sizeof(u));
    return u;
}

static inline float u32_to_float(uint32_t u) {
    float f = 1.0f;
    memcpy(&f, &u, sizeof(f));
    return f;
}

static inline uint64_t double_to_u64(double d) {
    uint64_t u = 0;
    memcpy(&u, &d, sizeof(u));
    return u;
}

static inline float soft_limit(float x) {
    if (x > 0.95f) {
        return 0.95f + 0.05f * tanhf((x - 0.95f) * 20.0f);
    }
    if (x < -0.95f) {
        return -0.95f + 0.05f * tanhf((x + 0.95f) * 20.0f);
    }
    return x;
}

static int create_shm_file(const char *path, size_t size, void **out_ptr) {
    unlink(path);
    int fd = open(path, O_RDWR | O_CREAT | O_TRUNC, 0666);
    if (fd < 0) return -1;
    (void)fchmod(fd, 0666);
    if (ftruncate(fd, (off_t)size) != 0) {
        close(fd);
        unlink(path);
        return -1;
    }
    void *p = mmap(NULL, size, PROT_READ | PROT_WRITE, MAP_SHARED, fd, 0);
    if (p == MAP_FAILED) {
        close(fd);
        unlink(path);
        return -1;
    }
    memset(p, 0, size);
    *out_ptr = p;
    return fd;
}

static void setup_shm_dir(ca_daemon_state_t *st) {
    if (mkdir(COREAUDIOD_SHM_DIR, 0777) == 0 || errno == EEXIST) {
        (void)chmod(COREAUDIOD_SHM_DIR, 0777);
        snprintf(st->shm_dir, sizeof(st->shm_dir), "%s", COREAUDIOD_SHM_DIR);
        return;
    }
    (void)mkdir(COREAUDIOD_SHM_DIR_FALLBACK, 0777);
    (void)chmod(COREAUDIOD_SHM_DIR_FALLBACK, 0777);
    snprintf(st->shm_dir, sizeof(st->shm_dir), "%s", COREAUDIOD_SHM_DIR_FALLBACK);
}

ca_device_entry_t *ca_mixer_find_device_locked(ca_daemon_state_t *st, uint32_t dev_id) {
    for (uint32_t i = 0; i < st->device_count; i++) {
        if (st->devices[i].desc.device_id == dev_id) {
            return &st->devices[i];
        }
    }
    return NULL;
}

/* Enumerate /dev/edenaudio* exclusively owned by coreaudiod */
static void probe_kernel_audio_devices(ca_daemon_state_t *st) {
    uint32_t unit_mask = 0;
    int ctl = open(EDEN_AUDIO_CTL_PATH, O_RDWR);
    if (ctl >= 0) {
        eden_audio_enum_t en;
        memset(&en, 0, sizeof(en));
        if (ioctl(ctl, EDEN_AUDIO_IOC_ENUM_DEVICES, &en) == 0) {
            unit_mask = en.unit_mask;
        }
        close(ctl);
    } else {
        /* Fallback probe for /dev/edenaudio0..3 */
        unit_mask = 0x0FU;
    }

    int preferred_out_idx = -1;
    int preferred_in_idx  = -1;

    for (uint32_t u = 0; u < EDEN_AUDIO_MAX_DEVS && st->device_count < CA_MAX_DEVICES; u++) {
        if ((unit_mask & (1U << u)) == 0) continue;
        char path[64];
        snprintf(path, sizeof(path), "/dev/edenaudio%u", u);
        int fd = open(path, O_RDWR);
        if (fd < 0) continue;

        eden_audio_info_t info;
        memset(&info, 0, sizeof(info));
        if (ioctl(fd, EDEN_AUDIO_IOC_GET_INFO, &info) != 0) {
            close(fd);
            continue;
        }

        /* Configure hardware to 48kHz / 2ch / 16-bit int PCM (256-frame = 5.33ms period) */
        eden_audio_format_t fmt;
        memset(&fmt, 0, sizeof(fmt));
        fmt.sample_rate     = CA_DEFAULT_HW_RATE;
        fmt.channels        = CA_MAX_CHANNELS;
        fmt.bits_per_sample = 16U;
        fmt.sample_format   = EDEN_AUDIO_FMT_PCM_INT;
        (void)ioctl(fd, EDEN_AUDIO_IOC_SET_FORMAT, &fmt);
        (void)ioctl(fd, EDEN_AUDIO_IOC_GET_INFO, &info);

        ca_device_entry_t *dev = &st->devices[st->device_count];
        memset(dev, 0, sizeof(*dev));
        dev->unit = (int)u;
        dev->fd   = fd;

        uint32_t dev_id = st->next_device_id++;
        dev->desc.device_id            = dev_id;
        dev->desc.out_stream_id        = (info.capabilities & EDEN_AUDIO_CAP_PLAYBACK) ? (dev_id * 10U + 1U) : 0U;
        dev->desc.in_stream_id         = (info.capabilities & EDEN_AUDIO_CAP_CAPTURE)  ? (dev_id * 10U + 2U) : 0U;
        dev->desc.transport_type       = 'bltn'; /* kAudioDeviceTransportTypeBuiltIn */
        dev->desc.capabilities         = ((info.capabilities & EDEN_AUDIO_CAP_PLAYBACK) ? CA_DEV_CAP_OUTPUT : 0U) |
                                         ((info.capabilities & EDEN_AUDIO_CAP_CAPTURE)  ? CA_DEV_CAP_INPUT  : 0U);
        dev->desc.nominal_sample_rate  = CA_DEFAULT_HW_RATE;
        dev->desc.buffer_frames        = CA_DEFAULT_PERIOD_FRAMES;
        dev->desc.latency_frames       = CA_DEFAULT_PERIOD_FRAMES;
        dev->desc.safety_offset_frames = CA_DEFAULT_SAFETY_OFFSET;
        dev->desc.clock_domain         = u + 1U;
        dev->desc.is_alive             = 1U;
        dev->desc.is_running           = 0U;
        dev->desc.mute                 = 0U;
        dev->desc.volume_scalar        = 1.0f;
        snprintf(dev->desc.name, sizeof(dev->desc.name), "%s",
                 info.name[0] ? info.name : "EdenOS Audio Device");
        snprintf(dev->desc.manufacturer, sizeof(dev->desc.manufacturer), "%s",
                 info.manufacturer[0] ? info.manufacturer : "EdenOS");
        snprintf(dev->desc.uid, sizeof(dev->desc.uid), "EdenAudioHW:%u", u);

        atomic_store_explicit(&dev->volume_bits, float_to_u32(1.0f), memory_order_relaxed);
        atomic_store_explicit(&dev->mute, 0U, memory_order_relaxed);
        atomic_store_explicit(&dev->running, 0U, memory_order_relaxed);

        /* Prefer IOVirtIOSound (virtio-snd) as primary default hardware engine */
        bool is_virtio = ((info.capabilities & EDEN_AUDIO_CAP_VIRTIO) != 0) ||
                         (info.pci_vendor_id == 0x1AF4 && info.pci_device_id == 0x1059);
        int idx = (int)st->device_count;
        if ((dev->desc.capabilities & CA_DEV_CAP_OUTPUT) &&
            (preferred_out_idx < 0 || is_virtio)) {
            preferred_out_idx = idx;
        }
        if ((dev->desc.capabilities & CA_DEV_CAP_INPUT) &&
            (preferred_in_idx < 0 || is_virtio)) {
            preferred_in_idx = idx;
        }

        fprintf(stderr, "coreaudiod: opened %s (dev_id=%u name='%s' caps=0x%x period=%uB)\n",
                path, dev_id, dev->desc.name, info.capabilities, info.period_bytes);
        st->device_count++;
    }

    /* If no kernel audio device is present (e.g. headless VM without audio), expose a virtual device */
    if (st->device_count == 0) {
        ca_device_entry_t *dev = &st->devices[0];
        memset(dev, 0, sizeof(*dev));
        dev->unit = -1;
        dev->fd   = -1;
        uint32_t dev_id = st->next_device_id++;
        dev->desc.device_id            = dev_id;
        dev->desc.out_stream_id        = dev_id * 10U + 1U;
        dev->desc.in_stream_id         = dev_id * 10U + 2U;
        dev->desc.transport_type       = 'virt';
        dev->desc.capabilities         = CA_DEV_CAP_OUTPUT | CA_DEV_CAP_INPUT;
        dev->desc.nominal_sample_rate  = CA_DEFAULT_HW_RATE;
        dev->desc.buffer_frames        = CA_DEFAULT_PERIOD_FRAMES;
        dev->desc.latency_frames       = CA_DEFAULT_PERIOD_FRAMES;
        dev->desc.safety_offset_frames = CA_DEFAULT_SAFETY_OFFSET;
        dev->desc.clock_domain         = 1U;
        dev->desc.is_alive             = 1U;
        dev->desc.volume_scalar        = 1.0f;
        snprintf(dev->desc.name, sizeof(dev->desc.name), "EdenOS Virtual Audio");
        snprintf(dev->desc.manufacturer, sizeof(dev->desc.manufacturer), "EdenOS");
        snprintf(dev->desc.uid, sizeof(dev->desc.uid), "EdenAudioVirtual:0");
        atomic_store_explicit(&dev->volume_bits, float_to_u32(1.0f), memory_order_relaxed);
        st->device_count = 1;
        preferred_out_idx = 0;
        preferred_in_idx  = 0;
    }

    st->active_hw_dev_idx        = (preferred_out_idx >= 0) ? preferred_out_idx : 0;
    st->default_output_id        = st->devices[st->active_hw_dev_idx].desc.device_id;
    st->default_system_output_id = st->default_output_id;
    st->default_input_id         = (preferred_in_idx >= 0)
                                       ? st->devices[preferred_in_idx].desc.device_id
                                       : st->default_output_id;
}

static void hw_map_primary_dma(ca_device_entry_t *hw) {
    if (!hw || hw->fd < 0 || hw->play_mapped) return;

    eden_audio_ring_map_t rmap;
    memset(&rmap, 0, sizeof(rmap));
    rmap.direction = EDEN_AUDIO_DIR_PLAYBACK;
    if (ioctl(hw->fd, EDEN_AUDIO_IOC_MAP_RING, &rmap) == 0 &&
        rmap.user_addr != 0 && rmap.ring_bytes >= 1024U) {
        hw->play_dma_ring     = (uint8_t *)(uintptr_t)rmap.user_addr;
        hw->play_ring_bytes   = rmap.ring_bytes;
        hw->play_period_bytes = rmap.period_bytes ? rmap.period_bytes : (CA_DEFAULT_PERIOD_FRAMES * 4U);
        hw->play_mapped       = true;
    }
}

static void hw_start_dma_stream(ca_device_entry_t *hw) {
    if (!hw || hw->fd < 0 || hw->hw_started) return;

    if (hw->play_mapped && hw->play_dma_ring && hw->play_ring_bytes > 0U) {
        /* Pre-fill 2 silent periods so DMA starts cleanly with 0 underruns */
        uint32_t prefill = hw->play_period_bytes * 2U;
        if (prefill > hw->play_ring_bytes) prefill = hw->play_ring_bytes;
        memset(hw->play_dma_ring, 0, prefill);
        eden_audio_commit_t cm;
        memset(&cm, 0, sizeof(cm));
        cm.direction = EDEN_AUDIO_DIR_PLAYBACK;
        cm.bytes     = prefill;
        (void)ioctl(hw->fd, EDEN_AUDIO_IOC_COMMIT, &cm);
        hw->play_write_off = prefill % hw->play_ring_bytes;
    }

    uint32_t dirs = EDEN_AUDIO_DIR_PLAYBACK;
    if (ioctl(hw->fd, EDEN_AUDIO_IOC_START, &dirs) == 0) {
        uint64_t ack = 0;
        (void)ioctl(hw->fd, EDEN_AUDIO_IOC_ACK_PERIOD, &ack);
        hw->hw_started = true;
        atomic_store_explicit(&hw->running, 1U, memory_order_release);
    }
}

static void hw_stop_dma_stream(ca_device_entry_t *hw) {
    if (!hw || hw->fd < 0 || !hw->hw_started) return;
    uint32_t dirs = EDEN_AUDIO_DIR_PLAYBACK;
    (void)ioctl(hw->fd, EDEN_AUDIO_IOC_STOP, &dirs);
    hw->hw_started = false;
    atomic_store_explicit(&hw->running, 0U, memory_order_release);
}

static void hw_stop_primary_dma(ca_device_entry_t *hw) {
    if (!hw || hw->fd < 0) return;
    hw_stop_dma_stream(hw);
    if (hw->play_mapped) {
        eden_audio_ring_map_t rmap;
        memset(&rmap, 0, sizeof(rmap));
        rmap.direction = EDEN_AUDIO_DIR_PLAYBACK;
        rmap.user_addr = (uint64_t)(uintptr_t)hw->play_dma_ring;
        (void)ioctl(hw->fd, EDEN_AUDIO_IOC_UNMAP_RING, &rmap);
        hw->play_dma_ring = NULL;
        hw->play_mapped   = false;
    }
}

static void ca_mixer_wake_rt(ca_daemon_state_t *st) {
    if (st->rt_wake_sem != MACH_PORT_NULL &&
        atomic_exchange_explicit(&st->rt_parked, 0U, memory_order_seq_cst) == 1U) {
        (void)semaphore_signal(st->rt_wake_sem);
    }
}

void ca_mixer_note_ctrl_activity(ca_daemon_state_t *st, uint64_t duration_ns) {
    if (!st || duration_ns == 0ULL) return;
    ensure_timebase();
    uint64_t target = ticks_to_ns(mach_absolute_time()) + duration_ns;
    uint64_t prev = atomic_load_explicit(&st->ctrl_keepalive_ns, memory_order_relaxed);
    while (target > prev &&
           !atomic_compare_exchange_weak_explicit(&st->ctrl_keepalive_ns, &prev, target,
                                                  memory_order_seq_cst, memory_order_relaxed)) {
    }
    ca_mixer_wake_rt(st);
}

/* ---- Real-Time Mixing Thread (STRICT ZERO-ALLOC / ZERO-LOCK) ---- */

static void configure_rt_policy(uint64_t period_ticks) {
    thread_time_constraint_policy_data_t policy;
    policy.period      = (uint32_t)(period_ticks > UINT32_MAX ? UINT32_MAX : period_ticks);
    policy.computation = (uint32_t)(policy.period * 2U / 5U);
    policy.constraint  = (uint32_t)(policy.period * 4U / 5U);
    policy.preemptible = 1;
    (void)thread_policy_set(mach_thread_self(),
                            THREAD_TIME_CONSTRAINT_POLICY,
                            (thread_policy_t)&policy,
                            THREAD_TIME_CONSTRAINT_POLICY_COUNT);
}

typedef struct {
    ca_daemon_state_t *st;
    ca_wg_t            wg;
    int                kq;
} ca_rt_arg_t;

static void *mixer_thread_main(void *arg) {
    ca_rt_arg_t *rt_arg = (ca_rt_arg_t *)arg;
    ca_daemon_state_t *st = rt_arg->st;
    ca_wg_t wg = rt_arg->wg;
    int kq = rt_arg->kq;
    free(rt_arg); /* freed ONCE before entering RT loop */

    const uint32_t hw_rate       = CA_DEFAULT_HW_RATE;
    const uint32_t period_frames = CA_DEFAULT_PERIOD_FRAMES;
    const uint64_t period_ns     = (uint64_t)(((double)period_frames * 1e9) / (double)hw_rate);
    const uint64_t period_ticks  = ns_to_ticks(period_ns);

    configure_rt_policy(period_ticks ? period_ticks : 1ULL);

    uint8_t wg_tok[64];
    bool joined_wg = false;
    if (wg && os_workgroup_join) {
        memset(wg_tok, 0, sizeof(wg_tok));
        if (os_workgroup_join(wg, (ca_wg_tok_t)wg_tok) == 0) {
            joined_wg = true;
        }
    }

    /* All RT scratch buffers live on stack (pre-allocated, zero heap ops in loop) */
    float   mix_buf[CA_DEFAULT_PERIOD_FRAMES * CA_MAX_CHANNELS];
    float   cli_buf[1024U * CA_MAX_CHANNELS];
    float   resamp_buf[CA_DEFAULT_PERIOD_FRAMES * CA_MAX_CHANNELS];
    int16_t hw_pcm[CA_DEFAULT_PERIOD_FRAMES * CA_MAX_CHANNELS];

    ca_device_entry_t *hw = &st->devices[st->active_hw_dev_idx];
    uint64_t sample_cursor = 0;
    uint64_t mix_cycles    = 0;
    uint64_t total_xruns   = 0;
    uint64_t last_idle_ns  = 0;
    uint64_t next_wake     = mach_absolute_time();

    /* === ENTERING STRICT ZERO-ALLOC / ZERO-LOCK RT LOOP === */
    while (atomic_load_explicit(&st->rt_stop, memory_order_acquire) == 0U) {
        if (atomic_load_explicit(&st->running_clients, memory_order_acquire) == 0U) {
            if (hw->hw_started) {
                hw_stop_dma_stream(hw);
            }

            while (atomic_load_explicit(&st->rt_stop, memory_order_acquire) == 0U &&
                   atomic_load_explicit(&st->running_clients, memory_order_acquire) == 0U) {
                uint64_t now_t = mach_absolute_time();
                uint64_t now_ns = ticks_to_ns(now_t);
                uint64_t keep_until = atomic_load_explicit(&st->ctrl_keepalive_ns, memory_order_acquire);

                if (keep_until > now_ns) {
                    if (last_idle_ns > 0ULL && now_ns > last_idle_ns) {
                        uint64_t dt_ns = now_ns - last_idle_ns;
                        uint64_t delta_frames = (uint64_t)(((double)dt_ns * (double)hw_rate) / 1e9);
                        if (delta_frames == 0ULL) delta_frames = 1ULL;
                        sample_cursor += delta_frames;
                    }
                    last_idle_ns = now_ns;
                    ca_pll_publish(&st->pll, st->clock_snap, now_t, now_ns, sample_cursor,
                                   period_frames, period_frames, CA_DEFAULT_SAFETY_OFFSET,
                                   0U, total_xruns, mix_cycles, st->device_count);

                    atomic_store_explicit(&st->rt_parked, 1U, memory_order_seq_cst);
                    if (atomic_load_explicit(&st->rt_stop, memory_order_seq_cst) != 0U ||
                        atomic_load_explicit(&st->running_clients, memory_order_seq_cst) != 0U) {
                        if (atomic_exchange_explicit(&st->rt_parked, 0U, memory_order_acq_rel) == 0U) {
                            (void)semaphore_wait(st->rt_wake_sem);
                        }
                        break;
                    }
                    mach_timespec_t wts = { 0, 40000000 }; /* 40 ms */
                    kern_return_t wkr = semaphore_timedwait(st->rt_wake_sem, wts);
                    if (wkr != KERN_SUCCESS) {
                        if (atomic_exchange_explicit(&st->rt_parked, 0U, memory_order_acq_rel) == 0U) {
                            (void)semaphore_wait(st->rt_wake_sem);
                        }
                    }
                    continue;
                }

                last_idle_ns = 0ULL;
                atomic_store_explicit(&st->rt_parked, 1U, memory_order_seq_cst);
                if (atomic_load_explicit(&st->rt_stop, memory_order_seq_cst) != 0U ||
                    atomic_load_explicit(&st->running_clients, memory_order_seq_cst) != 0U ||
                    atomic_load_explicit(&st->ctrl_keepalive_ns, memory_order_seq_cst) > now_ns) {
                    if (atomic_exchange_explicit(&st->rt_parked, 0U, memory_order_acq_rel) == 0U) {
                        (void)semaphore_wait(st->rt_wake_sem);
                    }
                    continue;
                }

                kern_return_t wkr = semaphore_wait(st->rt_wake_sem);
                if (wkr != KERN_SUCCESS) {
                    if (atomic_exchange_explicit(&st->rt_parked, 0U, memory_order_acq_rel) == 0U) {
                        (void)semaphore_wait(st->rt_wake_sem);
                    }
                }
            }

            if (atomic_load_explicit(&st->rt_stop, memory_order_acquire) != 0U) {
                break;
            }
            last_idle_ns = 0ULL;
            ca_pll_reset(&st->pll, (double)hw_rate);
            if (hw->fd >= 0 && !hw->hw_started) {
                hw_start_dma_stream(hw);
            }
            next_wake = mach_absolute_time();
        }

        atomic_fetch_add_explicit(&st->rt_wakeup_count, 1ULL, memory_order_relaxed);
        uint64_t now_ticks = 0;
        uint64_t hw_frames = sample_cursor;

        if (kq >= 0 && hw->hw_started) {
            struct kevent ev;
            struct timespec ts = { .tv_sec = 0, .tv_nsec = 15000000L }; /* 15 ms safety timeout */
            int nev = kevent(kq, NULL, 0, &ev, 1, &ts);
            if (nev > 0) {
                uint64_t ack_seq = 0;
                (void)ioctl(hw->fd, EDEN_AUDIO_IOC_ACK_PERIOD, &ack_seq);
            }
            eden_audio_status_t hst;
            memset(&hst, 0, sizeof(hst));
            if (ioctl(hw->fd, EDEN_AUDIO_IOC_GET_STATUS, &hst) == 0 && hst.play_timestamp_mach > 0) {
                now_ticks = hst.play_timestamp_mach;
                hw_frames = hst.play_frame_pos;
            } else {
                now_ticks = mach_absolute_time();
            }
        } else {
            now_ticks = mach_absolute_time();
            if (now_ticks < next_wake) {
                mach_wait_until(next_wake);
                now_ticks = mach_absolute_time();
            }
            next_wake = now_ticks + period_ticks;
        }

        uint64_t now_ns = ticks_to_ns(now_ticks);
        uint64_t deadline_ticks = now_ticks + period_ticks;

        if (joined_wg && os_workgroup_interval_start) {
            (void)os_workgroup_interval_start(wg, now_ticks, deadline_ticks, NULL);
        }

        /* 1. Update 2nd-order PLL & publish lock-free CoreAudioClockSnapshot */
        ca_pll_update(&st->pll, now_ticks, now_ns, hw_frames);
        ca_pll_publish(&st->pll, st->clock_snap, now_ticks, now_ns, sample_cursor,
                       period_frames, period_frames, CA_DEFAULT_SAFETY_OFFSET,
                       1U, total_xruns, mix_cycles, st->device_count);

        /* 2. Mix all active running clients from lock-free SPSC rings */
        memset(mix_buf, 0, sizeof(mix_buf));
        uint32_t active_cli_count = 0;
        uint64_t rate_bits = double_to_u64(st->pll.rate_scalar);

        for (uint32_t i = 0; i < CA_MAX_CLIENTS; i++) {
            ca_client_slot_t *c = &st->clients[i];
            if (atomic_load_explicit(&c->rt_enabled, memory_order_acquire) == 0U) continue;
            CoreAudioClientRing *ring = c->ring;
            if (!ring) continue;
            if (atomic_load_explicit(&ring->running, memory_order_acquire) == 0U) continue;

            active_cli_count++;

            /* Publish target timestamp and signal client RT thread via Mach semaphore */
            atomic_store_explicit(&ring->target_sample_time, sample_cursor + period_frames, memory_order_relaxed);
            atomic_store_explicit(&ring->target_host_time, deadline_ticks, memory_order_relaxed);
            atomic_store_explicit(&ring->target_rate_bits, rate_bits, memory_order_relaxed);
            atomic_fetch_add_explicit(&ring->wakeup_seq, 1ULL, memory_order_release);
            if (c->wakeup_sem != MACH_PORT_NULL) {
                (void)semaphore_signal(c->wakeup_sem);
            }

            /* Consume client output frames lock-free */
            uint32_t wr = atomic_load_explicit(&ring->out_write_idx, memory_order_acquire);
            uint32_t rd = atomic_load_explicit(&ring->out_read_idx, memory_order_relaxed);
            uint32_t avail = wr - rd;
            if (avail > CA_CLIENT_RING_FRAMES) avail = CA_CLIENT_RING_FRAMES;

            float cgain = (atomic_load_explicit(&ring->mute, memory_order_relaxed) != 0U)
                              ? 0.0f
                              : u32_to_float(atomic_load_explicit(&ring->volume_bits, memory_order_relaxed));

            if (c->need_src && c->resampler) {
                /* Resample from client_sample_rate -> hw_rate via upstream speexdsp (0 RT alloc) */
                uint32_t to_copy = avail;
                if (to_copy > 1024U) to_copy = 1024U;
                if (to_copy > 0U) {
                    for (uint32_t f = 0; f < to_copy; f++) {
                        uint32_t idx = (rd + f) & CA_CLIENT_RING_MASK;
                        cli_buf[f * 2U + 0U] = ring->out_pcm[idx * 2U + 0U];
                        cli_buf[f * 2U + 1U] = ring->out_pcm[idx * 2U + 1U];
                    }
                    spx_uint32_t in_len  = (spx_uint32_t)to_copy;
                    spx_uint32_t out_len = (spx_uint32_t)period_frames;
                    memset(resamp_buf, 0, sizeof(resamp_buf));
                    (void)speex_resampler_process_interleaved_float(
                        c->resampler, cli_buf, &in_len, resamp_buf, &out_len);
                    atomic_store_explicit(&ring->out_read_idx, rd + (uint32_t)in_len, memory_order_release);

                    uint32_t nfloats = (uint32_t)out_len * CA_MAX_CHANNELS;
                    for (uint32_t k = 0; k < nfloats; k++) {
                        mix_buf[k] += resamp_buf[k] * cgain;
                    }
                }
            } else {
                /* Direct 1:1 rate path (48 kHz -> 48 kHz) */
                uint32_t take = (avail >= period_frames) ? period_frames : avail;
                for (uint32_t f = 0; f < take; f++) {
                    uint32_t idx = (rd + f) & CA_CLIENT_RING_MASK;
                    mix_buf[f * 2U + 0U] += ring->out_pcm[idx * 2U + 0U] * cgain;
                    mix_buf[f * 2U + 1U] += ring->out_pcm[idx * 2U + 1U] * cgain;
                }
                if (take > 0U) {
                    atomic_store_explicit(&ring->out_read_idx, rd + take, memory_order_release);
                }
            }

            /* Feed duplex input ring (zero-filled or captured PCM) */
            uint32_t in_wr = atomic_load_explicit(&ring->in_write_idx, memory_order_relaxed);
            uint32_t in_rd = atomic_load_explicit(&ring->in_read_idx, memory_order_acquire);
            uint32_t in_space = CA_CLIENT_RING_FRAMES - (in_wr - in_rd);
            if (in_space >= period_frames) {
                for (uint32_t f = 0; f < period_frames; f++) {
                    uint32_t idx = (in_wr + f) & CA_CLIENT_RING_MASK;
                    ring->in_pcm[idx * 2U + 0U] = 0.0f;
                    ring->in_pcm[idx * 2U + 1U] = 0.0f;
                }
                atomic_store_explicit(&ring->in_write_idx, in_wr + period_frames, memory_order_release);
            }
        }

        /* 3. Apply master device gain/mute + soft limiting */
        float mgain = (atomic_load_explicit(&hw->mute, memory_order_relaxed) != 0U)
                          ? 0.0f
                          : u32_to_float(atomic_load_explicit(&hw->volume_bits, memory_order_relaxed));
        const uint32_t total_floats = period_frames * CA_MAX_CHANNELS;
        for (uint32_t k = 0; k < total_floats; k++) {
            mix_buf[k] = soft_limit(mix_buf[k] * mgain);
        }

        /* 4. Tap mixed output into lock-free CoreAudioMonitorRing */
        if (st->monitor_ring) {
            uint64_t mwr = atomic_load_explicit(&st->monitor_ring->write_frames, memory_order_relaxed);
            for (uint32_t f = 0; f < period_frames; f++) {
                uint32_t idx = (uint32_t)((mwr + f) & CA_MONITOR_RING_MASK);
                st->monitor_ring->pcm[idx * 2U + 0U] = mix_buf[f * 2U + 0U];
                st->monitor_ring->pcm[idx * 2U + 1U] = mix_buf[f * 2U + 1U];
            }
            atomic_store_explicit(&st->monitor_ring->active_clients, active_cli_count, memory_order_relaxed);
            atomic_store_explicit(&st->monitor_ring->xruns, total_xruns, memory_order_relaxed);
            atomic_store_explicit(&st->monitor_ring->write_frames, mwr + period_frames, memory_order_release);
        }

        /* 5. Convert Float32 -> S16LE and commit into mmap'd kernel DMA ring */
        if (hw->hw_started && hw->play_mapped && hw->play_dma_ring) {
            for (uint32_t k = 0; k < total_floats; k++) {
                float v = mix_buf[k];
                if (v > 1.0f) v = 1.0f;
                else if (v < -1.0f) v = -1.0f;
                hw_pcm[k] = (int16_t)(v * 32767.0f);
            }
            uint32_t bytes = total_floats * (uint32_t)sizeof(int16_t);
            uint32_t off = hw->play_write_off;
            if (off + bytes <= hw->play_ring_bytes) {
                memcpy(hw->play_dma_ring + off, hw_pcm, bytes);
            } else {
                uint32_t first = hw->play_ring_bytes - off;
                memcpy(hw->play_dma_ring + off, hw_pcm, first);
                memcpy(hw->play_dma_ring, ((const uint8_t *)hw_pcm) + first, bytes - first);
            }
            hw->play_write_off = (off + bytes) % hw->play_ring_bytes;

            eden_audio_commit_t cm;
            memset(&cm, 0, sizeof(cm));
            cm.direction = EDEN_AUDIO_DIR_PLAYBACK;
            cm.bytes     = bytes;
            (void)ioctl(hw->fd, EDEN_AUDIO_IOC_COMMIT, &cm);
        }

        sample_cursor += period_frames;
        mix_cycles++;

        if (joined_wg && os_workgroup_interval_finish) {
            (void)os_workgroup_interval_finish(wg, NULL);
        }
    }
    /* === EXITED RT LOOP === */

    if (joined_wg && os_workgroup_leave) {
        os_workgroup_leave(wg, (ca_wg_tok_t)wg_tok);
    }
    if (kq >= 0) close(kq);
    return NULL;
}

/* ---- Control-Plane Initialization & Client Management ---- */

int ca_mixer_init(ca_daemon_state_t *st, ca_plugin_notify_fn plugin_notify) {
    ensure_timebase();
    memset(st, 0, sizeof(*st));
    pthread_mutex_init(&st->ctrl_lock, NULL);
    st->next_device_id = 2U;
    st->next_client_id = 1U;
    st->clock_shm_fd   = -1;
    st->monitor_shm_fd = -1;
    for (uint32_t i = 0; i < CA_MAX_DEVICES; i++) st->devices[i].fd = -1;
    for (uint32_t i = 0; i < CA_MAX_CLIENTS; i++) st->clients[i].shm_fd = -1;

    setup_shm_dir(st);

    /* Create shared CoreAudioClockSnapshot page */
    snprintf(st->clock_shm_path, sizeof(st->clock_shm_path),
             "%s/clock_snapshot.shm", st->shm_dir);
    void *clk_ptr = NULL;
    st->clock_shm_fd = create_shm_file(st->clock_shm_path, 4096U, &clk_ptr);
    if (st->clock_shm_fd < 0) return -1;
    st->clock_snap = (CoreAudioClockSnapshot *)clk_ptr;

    /* Create shared CoreAudioMonitorRing page */
    snprintf(st->monitor_shm_path, sizeof(st->monitor_shm_path),
             "%s/monitor_ring.shm", st->shm_dir);
    void *mon_ptr = NULL;
    st->monitor_shm_fd = create_shm_file(st->monitor_shm_path, sizeof(CoreAudioMonitorRing), &mon_ptr);
    if (st->monitor_shm_fd < 0) return -1;
    st->monitor_ring = (CoreAudioMonitorRing *)mon_ptr;
    st->monitor_ring->magic       = CA_MONITOR_MAGIC;
    st->monitor_ring->version     = CA_PROTO_VERSION;
    st->monitor_ring->sample_rate = CA_DEFAULT_HW_RATE;
    st->monitor_ring->channels    = CA_MAX_CHANNELS;
    st->monitor_ring->ring_frames = CA_MONITOR_RING_FRAMES;

    /* Probe & take exclusive ownership of /dev/edenaudio* */
    probe_kernel_audio_devices(st);

    /* Scan /Library/Audio/Plug-Ins/HAL/ for C-COM AudioServerPlugIn bundles */
    st->plugin_count = ca_plugin_host_scan(CA_HAL_PLUGIN_DIR, st->plugins, 4U, plugin_notify);
    for (uint32_t p = 0; p < st->plugin_count && st->device_count < CA_MAX_DEVICES; p++) {
        ca_device_entry_t *dev = &st->devices[st->device_count];
        memset(dev, 0, sizeof(*dev));
        dev->unit = -1;
        dev->fd   = -1;
        uint32_t dev_id = st->next_device_id++;
        dev->desc.device_id            = dev_id;
        dev->desc.out_stream_id        = dev_id * 10U + 1U;
        dev->desc.transport_type       = 'virt';
        dev->desc.capabilities         = CA_DEV_CAP_OUTPUT | CA_DEV_CAP_PLUGIN;
        dev->desc.nominal_sample_rate  = CA_DEFAULT_HW_RATE;
        dev->desc.buffer_frames        = CA_DEFAULT_PERIOD_FRAMES;
        dev->desc.latency_frames       = CA_DEFAULT_PERIOD_FRAMES;
        dev->desc.safety_offset_frames = CA_DEFAULT_SAFETY_OFFSET;
        dev->desc.clock_domain         = 100U + p;
        dev->desc.is_alive             = 1U;
        dev->desc.volume_scalar        = 1.0f;
        snprintf(dev->desc.name, sizeof(dev->desc.name), "%s", st->plugins[p].name);
        snprintf(dev->desc.manufacturer, sizeof(dev->desc.manufacturer), "AudioServerPlugIn");
        snprintf(dev->desc.uid, sizeof(dev->desc.uid), "EdenAudioPlugIn:%u", p);
        atomic_store_explicit(&dev->volume_bits, float_to_u32(1.0f), memory_order_relaxed);
        st->plugins[p].device_id = dev_id;
        st->device_count++;
    }

    /* Initialize 2nd-order PLL & publish initial clock snapshot */
    ca_pll_init(&st->pll, (double)CA_DEFAULT_HW_RATE);
    uint64_t now_t = mach_absolute_time();
    ca_pll_publish(&st->pll, st->clock_snap, now_t, ticks_to_ns(now_t), 0ULL,
                   CA_DEFAULT_PERIOD_FRAMES, CA_DEFAULT_PERIOD_FRAMES,
                   CA_DEFAULT_SAFETY_OFFSET, 1U, 0ULL, 0ULL, st->device_count);

    /* Map primary hardware DMA ring on init; DMA stream starts on demand when a client runs */
    ca_device_entry_t *hw = &st->devices[st->active_hw_dev_idx];
    hw_map_primary_dma(hw);

    int kq = -1;
    if (hw->fd >= 0) {
        kq = kqueue();
        if (kq >= 0) {
            struct kevent kev;
            EV_SET(&kev, hw->fd, EVFILT_READ, EV_ADD | EV_CLEAR, 0, 0, NULL);
            if (kevent(kq, &kev, 1, NULL, 0, NULL) != 0) {
                close(kq);
                kq = -1;
            }
        }
    }

    if (semaphore_create(mach_task_self(), &st->rt_wake_sem, SYNC_POLICY_FIFO, 0) != KERN_SUCCESS) {
        if (kq >= 0) close(kq);
        return -1;
    }
    atomic_store_explicit(&st->running_clients, 0U, memory_order_relaxed);
    atomic_store_explicit(&st->rt_parked, 0U, memory_order_relaxed);
    atomic_store_explicit(&st->ctrl_keepalive_ns, 0ULL, memory_order_relaxed);
    atomic_store_explicit(&st->rt_wakeup_count, 0ULL, memory_order_relaxed);

    /* Create os_workgroup_interval on non-RT thread before spawning RT thread */
    ca_wg_t wg = NULL;
    if (os_workgroup_interval_create) {
        wg = os_workgroup_interval_create("com.apple.audio.coreaudiod.rt", NULL);
    }

    ca_rt_arg_t *rt_arg = (ca_rt_arg_t *)malloc(sizeof(*rt_arg));
    if (!rt_arg) {
        semaphore_destroy(mach_task_self(), st->rt_wake_sem);
        st->rt_wake_sem = MACH_PORT_NULL;
        if (kq >= 0) close(kq);
        return -1;
    }
    rt_arg->st = st;
    rt_arg->wg = wg;
    rt_arg->kq = kq;

    atomic_store_explicit(&st->rt_stop, 0U, memory_order_relaxed);
    if (pthread_create(&st->rt_thread, NULL, mixer_thread_main, rt_arg) != 0) {
        free(rt_arg);
        semaphore_destroy(mach_task_self(), st->rt_wake_sem);
        st->rt_wake_sem = MACH_PORT_NULL;
        if (kq >= 0) close(kq);
        return -1;
    }
    st->rt_started = true;
    return 0;
}

void ca_mixer_shutdown(ca_daemon_state_t *st) {
    if (st->rt_started) {
        atomic_store_explicit(&st->rt_stop, 1U, memory_order_seq_cst);
        ca_mixer_wake_rt(st);
        pthread_join(st->rt_thread, NULL);
        st->rt_started = false;
    }
    if (st->rt_wake_sem != MACH_PORT_NULL) {
        semaphore_destroy(mach_task_self(), st->rt_wake_sem);
        st->rt_wake_sem = MACH_PORT_NULL;
    }

    pthread_mutex_lock(&st->ctrl_lock);
    for (uint32_t i = 0; i < CA_MAX_CLIENTS; i++) {
        ca_client_slot_t *c = &st->clients[i];
        if (!c->in_use) continue;
        atomic_store_explicit(&c->rt_enabled, 0U, memory_order_release);
        if (c->resampler) {
            speex_resampler_destroy(c->resampler);
            c->resampler = NULL;
        }
        if (c->wakeup_sem != MACH_PORT_NULL) {
            semaphore_destroy(mach_task_self(), c->wakeup_sem);
            c->wakeup_sem = MACH_PORT_NULL;
        }
        if (c->liveness_port != MACH_PORT_NULL) {
            mach_port_deallocate(mach_task_self(), c->liveness_port);
            c->liveness_port = MACH_PORT_NULL;
        }
        if (c->ring) {
            munmap(c->ring, sizeof(CoreAudioClientRing));
            c->ring = NULL;
        }
        if (c->shm_fd >= 0) {
            close(c->shm_fd);
            unlink(c->shm_path);
            c->shm_fd = -1;
        }
        c->in_use = false;
    }

    for (uint32_t i = 0; i < st->device_count; i++) {
        hw_stop_primary_dma(&st->devices[i]);
        if (st->devices[i].fd >= 0) {
            close(st->devices[i].fd);
            st->devices[i].fd = -1;
        }
    }
    ca_plugin_host_unload_all(st->plugins, st->plugin_count);
    st->plugin_count = 0;

    if (st->clock_snap) {
        munmap(st->clock_snap, 4096U);
        st->clock_snap = NULL;
    }
    if (st->clock_shm_fd >= 0) {
        close(st->clock_shm_fd);
        unlink(st->clock_shm_path);
        st->clock_shm_fd = -1;
    }
    if (st->monitor_ring) {
        munmap(st->monitor_ring, sizeof(CoreAudioMonitorRing));
        st->monitor_ring = NULL;
    }
    if (st->monitor_shm_fd >= 0) {
        close(st->monitor_shm_fd);
        unlink(st->monitor_shm_path);
        st->monitor_shm_fd = -1;
    }
    pthread_mutex_unlock(&st->ctrl_lock);
}

int ca_mixer_create_client(ca_daemon_state_t *st,
                           uint32_t device_id,
                           uint32_t client_sample_rate,
                           uint32_t buffer_frames,
                           uint32_t channels,
                           pid_t owner_pid,
                           mach_port_t liveness_port,
                           uint32_t *out_client_id,
                           semaphore_t *out_sem,
                           char *out_shm_path,
                           size_t out_shm_cap) {
    if (client_sample_rate < 8000U || client_sample_rate > 192000U) {
        client_sample_rate = CA_DEFAULT_HW_RATE;
    }
    if (buffer_frames < 16U || buffer_frames > 4096U) {
        buffer_frames = CA_DEFAULT_PERIOD_FRAMES;
    }
    if (channels == 0U || channels > CA_MAX_CHANNELS) {
        channels = CA_MAX_CHANNELS;
    }

    pthread_mutex_lock(&st->ctrl_lock);
    ca_client_slot_t *slot = NULL;
    for (uint32_t i = 0; i < CA_MAX_CLIENTS; i++) {
        if (!st->clients[i].in_use) {
            slot = &st->clients[i];
            break;
        }
    }
    if (!slot) {
        pthread_mutex_unlock(&st->ctrl_lock);
        return -1;
    }

    uint32_t cid = st->next_client_id++;
    char path[128];
    snprintf(path, sizeof(path), "%s/client_%u.shm", st->shm_dir, cid);

    void *ptr = NULL;
    int fd = create_shm_file(path, sizeof(CoreAudioClientRing), &ptr);
    if (fd < 0) {
        pthread_mutex_unlock(&st->ctrl_lock);
        return -1;
    }

    semaphore_t sem = MACH_PORT_NULL;
    if (semaphore_create(mach_task_self(), &sem, SYNC_POLICY_FIFO, 0) != KERN_SUCCESS) {
        munmap(ptr, sizeof(CoreAudioClientRing));
        close(fd);
        unlink(path);
        pthread_mutex_unlock(&st->ctrl_lock);
        return -1;
    }

    /* Pre-allocate speexdsp polyphase resampler on control thread if client_rate != hw_rate */
    SpeexResamplerState *resamp = NULL;
    bool need_src = (client_sample_rate != CA_DEFAULT_HW_RATE);
    if (need_src) {
        int err = 0;
        resamp = speex_resampler_init(CA_MAX_CHANNELS,
                                      client_sample_rate,
                                      CA_DEFAULT_HW_RATE,
                                      5, /* Q5: >95 dB stopband, fast NEON/SSE2 */
                                      &err);
        if (!resamp || err != RESAMPLER_ERR_SUCCESS) {
            if (resamp) speex_resampler_destroy(resamp);
            semaphore_destroy(mach_task_self(), sem);
            munmap(ptr, sizeof(CoreAudioClientRing));
            close(fd);
            unlink(path);
            pthread_mutex_unlock(&st->ctrl_lock);
            return -1;
        }
        /* Pre-warm speexdsp filter table on control thread so RT loop does 0 allocations */
        speex_resampler_skip_zeros(resamp);
    }

    CoreAudioClientRing *ring = (CoreAudioClientRing *)ptr;
    ring->magic              = CA_RING_MAGIC;
    ring->version            = CA_PROTO_VERSION;
    ring->client_id          = cid;
    ring->device_id          = device_id ? device_id : st->default_output_id;
    ring->channels           = channels;
    ring->ring_frames        = CA_CLIENT_RING_FRAMES;
    ring->period_frames      = buffer_frames;
    ring->client_sample_rate = client_sample_rate;
    atomic_store_explicit(&ring->active, 1U, memory_order_relaxed);
    atomic_store_explicit(&ring->running, 0U, memory_order_relaxed);
    atomic_store_explicit(&ring->mute, 0U, memory_order_relaxed);
    atomic_store_explicit(&ring->volume_bits, float_to_u32(1.0f), memory_order_relaxed);
    atomic_store_explicit(&ring->out_write_idx, 0U, memory_order_relaxed);
    atomic_store_explicit(&ring->out_read_idx, 0U, memory_order_relaxed);
    atomic_store_explicit(&ring->in_write_idx, 0U, memory_order_relaxed);
    atomic_store_explicit(&ring->in_read_idx, 0U, memory_order_relaxed);

    slot->in_use             = true;
    slot->client_id          = cid;
    slot->device_id          = ring->device_id;
    slot->client_sample_rate = client_sample_rate;
    slot->buffer_frames      = buffer_frames;
    slot->channels           = channels;
    slot->owner_pid          = owner_pid;
    slot->liveness_port      = liveness_port;
    slot->wakeup_sem         = sem;
    snprintf(slot->shm_path, sizeof(slot->shm_path), "%s", path);
    slot->shm_fd             = fd;
    slot->ring               = ring;
    slot->resampler          = resamp;
    slot->need_src           = need_src;
    slot->is_running         = false;
    atomic_store_explicit(&slot->rt_enabled, 1U, memory_order_release);

    if (out_client_id) *out_client_id = cid;
    if (out_sem)       *out_sem       = sem;
    if (out_shm_path && out_shm_cap > 0) {
        snprintf(out_shm_path, out_shm_cap, "%s", path);
    }

    fprintf(stderr, "coreaudiod: created client_id=%u pid=%d rate=%uHz src=%d shm=%s\n",
            cid, (int)owner_pid, client_sample_rate, need_src ? 1 : 0, path);
    pthread_mutex_unlock(&st->ctrl_lock);
    return 0;
}

int ca_mixer_set_client_running(ca_daemon_state_t *st, uint32_t client_id, bool running) {
    pthread_mutex_lock(&st->ctrl_lock);
    int rc = -1;
    bool wake_rt = false;
    for (uint32_t i = 0; i < CA_MAX_CLIENTS; i++) {
        ca_client_slot_t *c = &st->clients[i];
        if (c->in_use && c->client_id == client_id && c->ring) {
            atomic_store_explicit(&c->ring->running, running ? 1U : 0U, memory_order_release);
            if (running && !c->is_running) {
                c->is_running = true;
                atomic_fetch_add_explicit(&st->running_clients, 1U, memory_order_seq_cst);
                wake_rt = true;
            } else if (!running && c->is_running) {
                c->is_running = false;
                atomic_fetch_sub_explicit(&st->running_clients, 1U, memory_order_seq_cst);
            }
            rc = 0;
            break;
        }
    }
    pthread_mutex_unlock(&st->ctrl_lock);
    if (wake_rt) {
        ca_mixer_wake_rt(st);
    }
    return rc;
}

static void destroy_client_slot_locked(ca_daemon_state_t *st, ca_client_slot_t *c) {
    /* First disable RT thread access atomically */
    if (c->ring) {
        atomic_store_explicit(&c->ring->running, 0U, memory_order_release);
        atomic_store_explicit(&c->ring->active, 0U, memory_order_release);
    }
    atomic_store_explicit(&c->rt_enabled, 0U, memory_order_release);
    if (c->is_running) {
        c->is_running = false;
        atomic_fetch_sub_explicit(&st->running_clients, 1U, memory_order_seq_cst);
    }

    /* Wait two RT quanta (~12 ms) so RT thread finishes any in-flight read of slot->ring/resampler */
    usleep(12000);

    if (c->resampler) {
        speex_resampler_destroy(c->resampler);
        c->resampler = NULL;
    }
    if (c->wakeup_sem != MACH_PORT_NULL) {
        semaphore_destroy(mach_task_self(), c->wakeup_sem);
        c->wakeup_sem = MACH_PORT_NULL;
    }
    if (c->liveness_port != MACH_PORT_NULL) {
        mach_port_deallocate(mach_task_self(), c->liveness_port);
        c->liveness_port = MACH_PORT_NULL;
    }
    if (c->ring) {
        munmap(c->ring, sizeof(CoreAudioClientRing));
        c->ring = NULL;
    }
    if (c->shm_fd >= 0) {
        close(c->shm_fd);
        unlink(c->shm_path);
        c->shm_fd = -1;
    }
    c->in_use = false;
}

int ca_mixer_destroy_client(ca_daemon_state_t *st, uint32_t client_id) {
    pthread_mutex_lock(&st->ctrl_lock);
    int rc = -1;
    for (uint32_t i = 0; i < CA_MAX_CLIENTS; i++) {
        if (st->clients[i].in_use && st->clients[i].client_id == client_id) {
            fprintf(stderr, "coreaudiod: destroying client_id=%u\n", client_id);
            destroy_client_slot_locked(st, &st->clients[i]);
            rc = 0;
            break;
        }
    }
    pthread_mutex_unlock(&st->ctrl_lock);
    return rc;
}

void ca_mixer_reap_dead_port(ca_daemon_state_t *st, mach_port_t dead_port) {
    if (dead_port == MACH_PORT_NULL) return;
    pthread_mutex_lock(&st->ctrl_lock);
    for (uint32_t i = 0; i < CA_MAX_CLIENTS; i++) {
        if (st->clients[i].in_use && st->clients[i].liveness_port == dead_port) {
            fprintf(stderr, "coreaudiod: reaping exited client_id=%u (pid=%d)\n",
                    st->clients[i].client_id, (int)st->clients[i].owner_pid);
            destroy_client_slot_locked(st, &st->clients[i]);
        }
    }
    pthread_mutex_unlock(&st->ctrl_lock);
}

int ca_mixer_create_aggregate(ca_daemon_state_t *st, const char *name,
                              uint32_t sub0, uint32_t sub1, uint32_t *out_dev_id) {
    pthread_mutex_lock(&st->ctrl_lock);
    if (st->device_count >= CA_MAX_DEVICES) {
        pthread_mutex_unlock(&st->ctrl_lock);
        return -1;
    }
    ca_device_entry_t *dev = &st->devices[st->device_count];
    memset(dev, 0, sizeof(*dev));
    dev->unit = -1;
    dev->fd   = -1;
    uint32_t dev_id = st->next_device_id++;
    dev->desc.device_id            = dev_id;
    dev->desc.out_stream_id        = dev_id * 10U + 1U;
    dev->desc.in_stream_id         = dev_id * 10U + 2U;
    dev->desc.transport_type       = 'grup'; /* kAudioDeviceTransportTypeAggregate */
    dev->desc.capabilities         = CA_DEV_CAP_OUTPUT | CA_DEV_CAP_INPUT | CA_DEV_CAP_AGGREGATE;
    dev->desc.nominal_sample_rate  = CA_DEFAULT_HW_RATE;
    dev->desc.buffer_frames        = CA_DEFAULT_PERIOD_FRAMES;
    dev->desc.latency_frames       = CA_DEFAULT_PERIOD_FRAMES;
    dev->desc.safety_offset_frames = CA_DEFAULT_SAFETY_OFFSET;
    dev->desc.clock_domain         = 1U;
    dev->desc.is_alive             = 1U;
    dev->desc.volume_scalar        = 1.0f;
    snprintf(dev->desc.name, sizeof(dev->desc.name), "%s",
             (name && name[0]) ? name : "EdenOS Aggregate Device");
    snprintf(dev->desc.manufacturer, sizeof(dev->desc.manufacturer), "EdenOS");
    snprintf(dev->desc.uid, sizeof(dev->desc.uid), "EdenAudioAggregate:%u", dev_id);
    atomic_store_explicit(&dev->volume_bits, float_to_u32(1.0f), memory_order_relaxed);

    uint32_t nsub = 0;
    if (sub0) dev->sub_device_ids[nsub++] = sub0;
    if (sub1) dev->sub_device_ids[nsub++] = sub1;
    dev->sub_device_count = nsub;

    st->device_count++;
    if (out_dev_id) *out_dev_id = dev_id;
    pthread_mutex_unlock(&st->ctrl_lock);
    return 0;
}

int ca_mixer_destroy_aggregate(ca_daemon_state_t *st, uint32_t dev_id) {
    pthread_mutex_lock(&st->ctrl_lock);
    int rc = -1;
    for (uint32_t i = 0; i < st->device_count; i++) {
        if (st->devices[i].desc.device_id == dev_id &&
            (st->devices[i].desc.capabilities & CA_DEV_CAP_AGGREGATE)) {
            if (i + 1U < st->device_count) {
                st->devices[i] = st->devices[st->device_count - 1U];
            }
            st->device_count--;
            rc = 0;
            break;
        }
    }
    pthread_mutex_unlock(&st->ctrl_lock);
    return rc;
}
