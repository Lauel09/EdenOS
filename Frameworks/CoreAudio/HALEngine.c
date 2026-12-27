/* SPDX-License-Identifier: MPL-2.0 */
/*
 * HALEngine.c -- Real-time lock-free SPSC shared-memory client IOProc engine.
 *
 * Connects to coreaudiod over Mach IPC on AudioDeviceStart(), maps the
 * per-client CoreAudioClientRing + read-only CoreAudioClockSnapshot, and
 * drives AudioDeviceIOProc callbacks on a THREAD_TIME_CONSTRAINT_POLICY
 * thread woken by coreaudiod's Mach semaphore.
 *
 * STRICT RT INVARIANT: Inside io_thread_main(), ZERO malloc/calloc/realloc/free,
 * ZERO pthread_mutex_lock, ZERO file I/O, ZERO blocking Mach control RPCs.
 */

#include "CoreAudio.h"
#include "coreaudiod_proto.h"

#include <fcntl.h>
#include <mach/mach.h>
#include <mach/mach_time.h>
#include <mach/semaphore.h>
#include <mach/thread_policy.h>
#include <pthread.h>
#include <stdatomic.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/mman.h>
#include <unistd.h>

#if defined(__BLOCKS__)
#include <Block.h>
#endif

/* ---- Internal links to AudioHardware.c ---- */

typedef struct os_workgroup_s *ca_workgroup_t;
typedef struct os_workgroup_join_token_opaque_s *ca_wg_token_t;
typedef struct os_workgroup_interval_data_opaque_s *ca_wg_interval_data_t;

extern int  os_workgroup_join(ca_workgroup_t wg, ca_wg_token_t token_out)
    __attribute__((weak_import));
extern void os_workgroup_leave(ca_workgroup_t wg, ca_wg_token_t token)
    __attribute__((weak_import));
extern int  os_workgroup_interval_start(ca_workgroup_t wg, uint64_t start, uint64_t deadline, ca_wg_interval_data_t data)
    __attribute__((weak_import));
extern int  os_workgroup_interval_finish(ca_workgroup_t wg, ca_wg_interval_data_t data)
    __attribute__((weak_import));

extern void ca_hal_get_config_atomic(uint32_t *out_rate, uint32_t *out_frames);
extern void ca_hal_set_running(UInt32 running);
extern bool ca_hal_is_valid_device(AudioObjectID dev_id);
extern ca_workgroup_t ca_hal_get_workgroup(void);
extern ca_workgroup_t ca_hal_peek_workgroup(void);
extern const CoreAudioClockSnapshot *ca_hal_get_clock_snapshot(void);
extern bool ca_ipc_rpc(const ca_mach_req_t *in_req, ca_mach_rep_t *out_rep);
extern bool ca_ipc_port_rpc(uint32_t msg_id, uint32_t op, uint32_t dev_id,
                            uint32_t a0, uint32_t a1, uint32_t a2,
                            mach_port_t send_port, ca_mach_rep_t *out_rep);

#define CA_MAX_IOPROCS 16U
#define CA_CHANNELS    2U
#define CA_MAX_RT_BUF  4096U

typedef struct {
    bool              in_use;
    _Atomic uint32_t  running; /* read lock-free by RT thread */
    AudioDeviceIOProc proc;
    void             *client_data;
#if defined(__BLOCKS__)
    AudioDeviceIOBlock block;
#endif
} ca_ioproc_slot_t;

typedef struct {
    pthread_mutex_t   ctrl_lock; /* control-plane ONLY — NEVER locked on RT thread */
    ca_ioproc_slot_t  slots[CA_MAX_IOPROCS];
    bool              thread_running;
    _Atomic uint32_t  rt_stop;
    pthread_t         thread;
    AudioObjectID     active_device_id;

    /* Daemon client session (allocated on AudioDeviceStart, torn down on AudioDeviceStop) */
    uint32_t                     client_id;
    mach_port_t                  liveness_port;
    semaphore_t                  wakeup_sem;
    int                          ring_fd;
    CoreAudioClientRing         *ring;
    int                          clock_fd;
    const CoreAudioClockSnapshot *clock_snap;

    /* Pre-allocated RT scratch buffers (zero heap ops inside RT loop) */
    float            *mix_buf;
    float            *proc_buf;
    float            *in_buf;

    /* Atomic telemetry for AudioDeviceGetCurrentTime */
    _Atomic uint64_t  sample_cursor;
    _Atomic uint64_t  last_host_time;
    _Atomic uint64_t  last_rate_bits;
} ca_engine_t;

static ca_engine_t g_eng = {
    .ctrl_lock     = PTHREAD_MUTEX_INITIALIZER,
    .liveness_port = MACH_PORT_NULL,
    .wakeup_sem    = MACH_PORT_NULL,
    .ring_fd       = -1,
    .clock_fd      = -1,
};

static inline double u64_to_double(uint64_t u) {
    double d = 1.0;
    memcpy(&d, &u, sizeof(d));
    return d;
}

static inline uint64_t double_to_u64(double d) {
    uint64_t u = 0;
    memcpy(&u, &d, sizeof(u));
    return u;
}

static void configure_realtime_thread(uint64_t period_ticks) {
    thread_time_constraint_policy_data_t policy;
    policy.period      = (uint32_t)(period_ticks > UINT32_MAX ? UINT32_MAX : period_ticks);
    policy.computation = (uint32_t)(policy.period / 2U);
    policy.constraint  = (uint32_t)((policy.period * 9U) / 10U);
    policy.preemptible = 1;
    (void)thread_policy_set(mach_thread_self(),
                            THREAD_TIME_CONSTRAINT_POLICY,
                            (thread_policy_t)&policy,
                            THREAD_TIME_CONSTRAINT_POLICY_COUNT);
}

/* ---- Strict Zero-Alloc / Zero-Lock Client RT Thread ---- */

static void *io_thread_main(void *arg) {
    (void)arg;
    uint32_t rate_u = CA_DEFAULT_HW_RATE;
    uint32_t frames = CA_DEFAULT_PERIOD_FRAMES;
    ca_hal_get_config_atomic(&rate_u, &frames);
    if (frames == 0 || frames > CA_MAX_RT_BUF) frames = CA_DEFAULT_PERIOD_FRAMES;

    uint64_t period_ns    = (uint64_t)(((double)frames * 1e9) / (double)rate_u);
    uint64_t period_ticks = AudioConvertNanosToHostTime(period_ns);
    if (period_ticks == 0) period_ticks = 1;

    ca_workgroup_t wg = ca_hal_peek_workgroup();
    configure_realtime_thread(period_ticks);

    uint8_t wg_token_buf[64];
    bool joined_wg = false;
    if (wg && os_workgroup_join) {
        memset(wg_token_buf, 0, sizeof(wg_token_buf));
        if (os_workgroup_join(wg, (ca_wg_token_t)wg_token_buf) == 0) {
            joined_wg = true;
        }
    }

    CoreAudioClientRing *ring = g_eng.ring;
    const CoreAudioClockSnapshot *clk = g_eng.clock_snap;
    semaphore_t sem = g_eng.wakeup_sem;
    float *mix_buf  = g_eng.mix_buf;
    float *proc_buf = g_eng.proc_buf;
    float *in_buf   = g_eng.in_buf;
    AudioObjectID dev_id = g_eng.active_device_id;

    uint64_t sample_pos = 0;
    uint64_t next_wake  = AudioGetCurrentHostTime();
    bool     first_cycle = true;
    /* Keep 4 periods (~21ms at 48kHz / 256 frames) buffered.  A 1-period
     * cushion left the mixer with zero frames whenever the client thread was
     * descheduled briefly, inserting silent gaps and clicks into short alert
     * sounds.  Fill this cushion immediately and then pace to the device. */
    const uint32_t target_frames = frames * 4U;

    /* === ENTERING STRICT ZERO-ALLOC / ZERO-LOCK RT LOOP === */
    while (atomic_load_explicit(&g_eng.rt_stop, memory_order_acquire) == 0U) {
        if (!first_cycle) {
            bool wait_needed = true;
            if (ring) {
                uint32_t wr = atomic_load_explicit(&ring->out_write_idx, memory_order_relaxed);
                uint32_t rd = atomic_load_explicit(&ring->out_read_idx, memory_order_acquire);
                if ((wr - rd) < target_frames) wait_needed = false;
            }
            if (wait_needed) {
                if (sem != MACH_PORT_NULL) {
                    mach_timespec_t ts = { .tv_sec = 0, .tv_nsec = 15000000 }; /* 15 ms safety timeout */
                    (void)semaphore_timedwait(sem, ts);
                } else {
                    uint64_t now_h = AudioGetCurrentHostTime();
                    if (now_h < next_wake) {
                        mach_wait_until(next_wake);
                    }
                    next_wake = AudioGetCurrentHostTime() + period_ticks;
                }
            }
        }
        first_cycle = false;

        if (atomic_load_explicit(&g_eng.rt_stop, memory_order_acquire) != 0U) {
            break;
        }

        /* Lock-free check: how many frames are buffered in our SPSC output ring? */
        if (ring) {
            uint32_t wr = atomic_load_explicit(&ring->out_write_idx, memory_order_relaxed);
            uint32_t rd = atomic_load_explicit(&ring->out_read_idx, memory_order_acquire);
            uint32_t buffered = wr - rd;
            if (buffered >= target_frames) {
                continue;
            }
        }

        uint64_t now_host = AudioGetCurrentHostTime();
        double   rate_scalar = 1.0;
        if (clk) {
            CoreAudioClockSnapshot snap;
            if (ca_clock_snapshot_read(clk, &snap)) {
                rate_scalar = snap.rate_scalar;
            }
        } else if (ring) {
            uint64_t rb = atomic_load_explicit(&ring->target_rate_bits, memory_order_relaxed);
            if (rb != 0ULL) rate_scalar = u64_to_double(rb);
        }

        uint64_t out_host = now_host + period_ticks;

        if (joined_wg && os_workgroup_interval_start) {
            (void)os_workgroup_interval_start(wg, now_host, out_host, NULL);
        }

        AudioTimeStamp ts_now, ts_in, ts_out;
        memset(&ts_now, 0, sizeof(ts_now));
        ts_now.mSampleTime = (Float64)sample_pos;
        ts_now.mHostTime   = now_host;
        ts_now.mRateScalar = rate_scalar;
        ts_now.mFlags      = kAudioTimeStampSampleTimeValid |
                             kAudioTimeStampHostTimeValid |
                             kAudioTimeStampRateScalarValid;
        ts_in  = ts_now;
        ts_out = ts_now;
        ts_out.mSampleTime = (Float64)(sample_pos + frames);
        ts_out.mHostTime   = out_host;

        UInt32 byte_size = frames * CA_CHANNELS * (UInt32)sizeof(float);
        memset(mix_buf, 0, byte_size);
        memset(in_buf, 0, byte_size);

        /* Pull duplex input frames lock-free from SPSC in_pcm ring */
        if (ring) {
            uint32_t in_wr = atomic_load_explicit(&ring->in_write_idx, memory_order_acquire);
            uint32_t in_rd = atomic_load_explicit(&ring->in_read_idx, memory_order_relaxed);
            uint32_t in_avail = in_wr - in_rd;
            if (in_avail >= frames) {
                for (uint32_t f = 0; f < frames; f++) {
                    uint32_t idx = (in_rd + f) & CA_CLIENT_RING_MASK;
                    in_buf[f * 2U + 0U] = ring->in_pcm[idx * 2U + 0U];
                    in_buf[f * 2U + 1U] = ring->in_pcm[idx * 2U + 1U];
                }
                atomic_store_explicit(&ring->in_read_idx, in_rd + frames, memory_order_release);
            }
        }

        AudioBufferList in_abl;
        in_abl.mNumberBuffers             = 1;
        in_abl.mBuffers[0].mNumberChannels = CA_CHANNELS;
        in_abl.mBuffers[0].mDataByteSize   = byte_size;
        in_abl.mBuffers[0].mData           = in_buf;

        uint32_t active_ran = 0;
        for (uint32_t i = 0; i < CA_MAX_IOPROCS; i++) {
            if (atomic_load_explicit(&g_eng.slots[i].running, memory_order_acquire) == 0U) {
                continue;
            }
            active_ran++;
            memset(proc_buf, 0, byte_size);

            AudioBufferList out_abl;
            out_abl.mNumberBuffers              = 1;
            out_abl.mBuffers[0].mNumberChannels = CA_CHANNELS;
            out_abl.mBuffers[0].mDataByteSize   = byte_size;
            out_abl.mBuffers[0].mData           = proc_buf;

            AudioDeviceIOProc fn = g_eng.slots[i].proc;
            if (fn) {
                (void)fn(dev_id, &ts_now, &in_abl, &ts_in, &out_abl, &ts_out,
                         g_eng.slots[i].client_data);
            }
#if defined(__BLOCKS__)
            else if (g_eng.slots[i].block) {
                g_eng.slots[i].block(&ts_now, &in_abl, &ts_in, &out_abl, &ts_out);
            }
#endif
            size_t nfloats = (size_t)frames * CA_CHANNELS;
            for (size_t k = 0; k < nfloats; k++) {
                mix_buf[k] += proc_buf[k];
            }
        }

        /* Push rendered Float32 PCM lock-free into SPSC out_pcm ring */
        if (ring && active_ran > 0U) {
            uint32_t wr = atomic_load_explicit(&ring->out_write_idx, memory_order_relaxed);
            uint32_t rd = atomic_load_explicit(&ring->out_read_idx, memory_order_acquire);
            uint32_t space = CA_CLIENT_RING_FRAMES - (wr - rd);
            if (space >= frames) {
                for (uint32_t f = 0; f < frames; f++) {
                    uint32_t idx = (wr + f) & CA_CLIENT_RING_MASK;
                    ring->out_pcm[idx * 2U + 0U] = mix_buf[f * 2U + 0U];
                    ring->out_pcm[idx * 2U + 1U] = mix_buf[f * 2U + 1U];
                }
                atomic_store_explicit(&ring->out_write_idx, wr + frames, memory_order_release);
            }
        }

        sample_pos += frames;
        atomic_store_explicit(&g_eng.sample_cursor, sample_pos, memory_order_release);
        atomic_store_explicit(&g_eng.last_host_time, now_host, memory_order_relaxed);
        atomic_store_explicit(&g_eng.last_rate_bits, double_to_u64(rate_scalar), memory_order_relaxed);

        if (joined_wg && os_workgroup_interval_finish) {
            (void)os_workgroup_interval_finish(wg, NULL);
        }
    }
    /* === EXITED RT LOOP === */

    if (joined_wg && os_workgroup_leave) {
        os_workgroup_leave(wg, (ca_wg_token_t)wg_token_buf);
    }
    return NULL;
}

/* ---- Control-Plane Daemon Session Setup/Teardown ---- */

static void daemon_client_connect_locked(AudioObjectID dev_id, uint32_t rate, uint32_t frames) {
    if (g_eng.ring != NULL) return;

    mach_port_t live_port = MACH_PORT_NULL;
    if (mach_port_allocate(mach_task_self(), MACH_PORT_RIGHT_RECEIVE, &live_port) != KERN_SUCCESS) {
        return;
    }

    ca_mach_rep_t rep;
    memset(&rep, 0, sizeof(rep));
    if (!ca_ipc_port_rpc(CA_MSG_ID_CREATE_CLIENT, CA_OP_CREATE_CLIENT, dev_id,
                         rate, frames, CA_CHANNELS, live_port, &rep) ||
        rep.status != 0) {
        mach_port_mod_refs(mach_task_self(), live_port, MACH_PORT_RIGHT_RECEIVE, -1);
        return;
    }

    int rfd = open(rep.shm_path, O_RDWR);
    if (rfd < 0) {
        mach_port_mod_refs(mach_task_self(), live_port, MACH_PORT_RIGHT_RECEIVE, -1);
        if (rep.sem_port.name != MACH_PORT_NULL) {
            mach_port_deallocate(mach_task_self(), rep.sem_port.name);
        }
        return;
    }
    void *rp = mmap(NULL, sizeof(CoreAudioClientRing), PROT_READ | PROT_WRITE, MAP_SHARED, rfd, 0);
    if (rp == MAP_FAILED) {
        close(rfd);
        mach_port_mod_refs(mach_task_self(), live_port, MACH_PORT_RIGHT_RECEIVE, -1);
        if (rep.sem_port.name != MACH_PORT_NULL) {
            mach_port_deallocate(mach_task_self(), rep.sem_port.name);
        }
        return;
    }

    g_eng.client_id     = rep.u0;
    g_eng.liveness_port = live_port;
    g_eng.wakeup_sem    = rep.sem_port.name;
    g_eng.ring_fd       = rfd;
    g_eng.ring          = (CoreAudioClientRing *)rp;

    if (rep.clock_path[0]) {
        int cfd = open(rep.clock_path, O_RDONLY);
        if (cfd >= 0) {
            void *cp = mmap(NULL, 4096U, PROT_READ, MAP_SHARED, cfd, 0);
            if (cp != MAP_FAILED) {
                g_eng.clock_fd   = cfd;
                g_eng.clock_snap = (const CoreAudioClockSnapshot *)cp;
            } else {
                close(cfd);
            }
        }
    }

    ca_mach_req_t sreq;
    ca_mach_rep_t srep;
    memset(&sreq, 0, sizeof(sreq));
    sreq.op        = CA_OP_START_CLIENT;
    sreq.device_id = dev_id;
    sreq.arg0      = g_eng.client_id;
    (void)ca_ipc_rpc(&sreq, &srep);
}

static void daemon_client_disconnect_locked(void) {
    if (g_eng.client_id != 0U) {
        ca_mach_req_t req;
        ca_mach_rep_t rep;
        memset(&req, 0, sizeof(req));
        req.op   = CA_OP_DESTROY_CLIENT;
        req.arg0 = g_eng.client_id;
        (void)ca_ipc_rpc(&req, &rep);
        g_eng.client_id = 0U;
    }
    if (g_eng.wakeup_sem != MACH_PORT_NULL) {
        mach_port_deallocate(mach_task_self(), g_eng.wakeup_sem);
        g_eng.wakeup_sem = MACH_PORT_NULL;
    }
    if (g_eng.liveness_port != MACH_PORT_NULL) {
        mach_port_mod_refs(mach_task_self(), g_eng.liveness_port, MACH_PORT_RIGHT_RECEIVE, -1);
        g_eng.liveness_port = MACH_PORT_NULL;
    }
    if (g_eng.ring) {
        munmap(g_eng.ring, sizeof(CoreAudioClientRing));
        g_eng.ring = NULL;
    }
    if (g_eng.ring_fd >= 0) {
        close(g_eng.ring_fd);
        g_eng.ring_fd = -1;
    }
    if (g_eng.clock_snap) {
        munmap((void *)g_eng.clock_snap, 4096U);
        g_eng.clock_snap = NULL;
    }
    if (g_eng.clock_fd >= 0) {
        close(g_eng.clock_fd);
        g_eng.clock_fd = -1;
    }
}

/* ---- IOProc & Device Clock Public API ---- */

OSStatus AudioDeviceCreateIOProcID(AudioObjectID inDevice,
                                   AudioDeviceIOProc inProc,
                                   void *inClientData,
                                   AudioDeviceIOProcID *outIOProcID) {
    if (!ca_hal_is_valid_device(inDevice)) return kAudioHardwareBadDeviceError;
    if (!inProc || !outIOProcID) return kAudioHardwareIllegalOperationError;

    pthread_mutex_lock(&g_eng.ctrl_lock);
    for (uint32_t i = 0; i < CA_MAX_IOPROCS; i++) {
        if (!g_eng.slots[i].in_use) {
            memset(&g_eng.slots[i], 0, sizeof(g_eng.slots[i]));
            g_eng.slots[i].in_use      = true;
            g_eng.slots[i].proc        = inProc;
            g_eng.slots[i].client_data = inClientData;
            atomic_store_explicit(&g_eng.slots[i].running, 0U, memory_order_release);
            *outIOProcID = (AudioDeviceIOProcID)&g_eng.slots[i];
            pthread_mutex_unlock(&g_eng.ctrl_lock);
            return kAudioHardwareNoError;
        }
    }
    pthread_mutex_unlock(&g_eng.ctrl_lock);
    return kAudioHardwareUnspecifiedError;
}

#if defined(__BLOCKS__)
OSStatus AudioDeviceCreateIOProcIDWithBlock(AudioDeviceIOProcID *outIOProcID,
                                            AudioObjectID inDevice,
                                            void *inDispatchQueue,
                                            AudioDeviceIOBlock inIOBlock) {
    (void)inDispatchQueue;
    if (!ca_hal_is_valid_device(inDevice)) return kAudioHardwareBadDeviceError;
    if (!outIOProcID || !inIOBlock) return kAudioHardwareIllegalOperationError;

    pthread_mutex_lock(&g_eng.ctrl_lock);
    for (uint32_t i = 0; i < CA_MAX_IOPROCS; i++) {
        if (!g_eng.slots[i].in_use) {
            memset(&g_eng.slots[i], 0, sizeof(g_eng.slots[i]));
            g_eng.slots[i].in_use = true;
            g_eng.slots[i].block  = Block_copy(inIOBlock);
            atomic_store_explicit(&g_eng.slots[i].running, 0U, memory_order_release);
            *outIOProcID = (AudioDeviceIOProcID)&g_eng.slots[i];
            pthread_mutex_unlock(&g_eng.ctrl_lock);
            return kAudioHardwareNoError;
        }
    }
    pthread_mutex_unlock(&g_eng.ctrl_lock);
    return kAudioHardwareUnspecifiedError;
}
#endif

static ca_ioproc_slot_t *find_slot_locked(AudioDeviceIOProcID id) {
    for (uint32_t i = 0; i < CA_MAX_IOPROCS; i++) {
        if (g_eng.slots[i].in_use && (AudioDeviceIOProcID)&g_eng.slots[i] == id) {
            return &g_eng.slots[i];
        }
    }
    return NULL;
}

OSStatus AudioDeviceDestroyIOProcID(AudioObjectID inDevice,
                                    AudioDeviceIOProcID inIOProcID) {
    if (!ca_hal_is_valid_device(inDevice)) return kAudioHardwareBadDeviceError;
    if (!inIOProcID) return kAudioHardwareIllegalOperationError;

    (void)AudioDeviceStop(inDevice, inIOProcID);

    pthread_mutex_lock(&g_eng.ctrl_lock);
    ca_ioproc_slot_t *slot = find_slot_locked(inIOProcID);
    if (!slot) {
        pthread_mutex_unlock(&g_eng.ctrl_lock);
        return kAudioHardwareIllegalOperationError;
    }
    atomic_store_explicit(&slot->running, 0U, memory_order_release);
#if defined(__BLOCKS__)
    if (slot->block) {
        Block_release(slot->block);
        slot->block = NULL;
    }
#endif
    slot->in_use = false;
    pthread_mutex_unlock(&g_eng.ctrl_lock);
    return kAudioHardwareNoError;
}

OSStatus AudioDeviceStart(AudioObjectID inDevice,
                          AudioDeviceIOProcID inProcID) {
    if (!ca_hal_is_valid_device(inDevice)) return kAudioHardwareBadDeviceError;

    (void)ca_hal_get_workgroup();

    pthread_mutex_lock(&g_eng.ctrl_lock);
    if (inProcID) {
        ca_ioproc_slot_t *slot = find_slot_locked(inProcID);
        if (!slot) {
            pthread_mutex_unlock(&g_eng.ctrl_lock);
            return kAudioHardwareIllegalOperationError;
        }
        atomic_store_explicit(&slot->running, 1U, memory_order_release);
    }

    bool need_spawn = !g_eng.thread_running;
    if (need_spawn) {
        uint32_t rate_u = CA_DEFAULT_HW_RATE;
        uint32_t frames = CA_DEFAULT_PERIOD_FRAMES;
        ca_hal_get_config_atomic(&rate_u, &frames);

        /* Pre-allocate RT scratch buffers BEFORE spawning RT thread (0 RT allocs) */
        size_t cap = CA_MAX_RT_BUF * CA_CHANNELS;
        g_eng.mix_buf  = (float *)calloc(cap, sizeof(float));
        g_eng.proc_buf = (float *)calloc(cap, sizeof(float));
        g_eng.in_buf   = (float *)calloc(cap, sizeof(float));
        if (!g_eng.mix_buf || !g_eng.proc_buf || !g_eng.in_buf) {
            free(g_eng.mix_buf);  g_eng.mix_buf  = NULL;
            free(g_eng.proc_buf); g_eng.proc_buf = NULL;
            free(g_eng.in_buf);   g_eng.in_buf   = NULL;
            pthread_mutex_unlock(&g_eng.ctrl_lock);
            return kAudioHardwareUnspecifiedError;
        }

        g_eng.active_device_id = inDevice;
        atomic_store_explicit(&g_eng.rt_stop, 0U, memory_order_relaxed);
        atomic_store_explicit(&g_eng.sample_cursor, 0ULL, memory_order_relaxed);
        atomic_store_explicit(&g_eng.last_host_time, AudioGetCurrentHostTime(), memory_order_relaxed);
        atomic_store_explicit(&g_eng.last_rate_bits, double_to_u64(1.0), memory_order_relaxed);

        daemon_client_connect_locked(inDevice, rate_u, frames);

        if (pthread_create(&g_eng.thread, NULL, io_thread_main, NULL) != 0) {
            daemon_client_disconnect_locked();
            free(g_eng.mix_buf);  g_eng.mix_buf  = NULL;
            free(g_eng.proc_buf); g_eng.proc_buf = NULL;
            free(g_eng.in_buf);   g_eng.in_buf   = NULL;
            pthread_mutex_unlock(&g_eng.ctrl_lock);
            return kAudioHardwareUnspecifiedError;
        }
        g_eng.thread_running = true;
    }
    pthread_mutex_unlock(&g_eng.ctrl_lock);

    if (need_spawn) ca_hal_set_running(1U);
    return kAudioHardwareNoError;
}

OSStatus AudioDeviceStop(AudioObjectID inDevice,
                         AudioDeviceIOProcID inProcID) {
    if (!ca_hal_is_valid_device(inDevice)) return kAudioHardwareBadDeviceError;

    pthread_t join_tid;
    bool need_join = false;

    pthread_mutex_lock(&g_eng.ctrl_lock);
    if (inProcID) {
        ca_ioproc_slot_t *slot = find_slot_locked(inProcID);
        if (slot) atomic_store_explicit(&slot->running, 0U, memory_order_release);
    } else {
        for (uint32_t i = 0; i < CA_MAX_IOPROCS; i++) {
            atomic_store_explicit(&g_eng.slots[i].running, 0U, memory_order_release);
        }
    }

    bool any_running = false;
    for (uint32_t i = 0; i < CA_MAX_IOPROCS; i++) {
        if (g_eng.slots[i].in_use &&
            atomic_load_explicit(&g_eng.slots[i].running, memory_order_acquire) != 0U) {
            any_running = true;
            break;
        }
    }

    if (!any_running && g_eng.thread_running) {
        atomic_store_explicit(&g_eng.rt_stop, 1U, memory_order_release);
        if (g_eng.wakeup_sem != MACH_PORT_NULL) {
            (void)semaphore_signal(g_eng.wakeup_sem);
        }
        join_tid = g_eng.thread;
        g_eng.thread_running = false;
        need_join = true;
    }
    pthread_mutex_unlock(&g_eng.ctrl_lock);

    if (need_join) {
        pthread_join(join_tid, NULL);
        pthread_mutex_lock(&g_eng.ctrl_lock);
        daemon_client_disconnect_locked();
        free(g_eng.mix_buf);  g_eng.mix_buf  = NULL;
        free(g_eng.proc_buf); g_eng.proc_buf = NULL;
        free(g_eng.in_buf);   g_eng.in_buf   = NULL;
        pthread_mutex_unlock(&g_eng.ctrl_lock);
        ca_hal_set_running(0U);
    }
    return kAudioHardwareNoError;
}

OSStatus AudioDeviceGetCurrentTime(AudioObjectID inDevice,
                                   AudioTimeStamp *outTime) {
    if (!ca_hal_is_valid_device(inDevice)) return kAudioHardwareBadDeviceError;
    if (!outTime) return kAudioHardwareIllegalOperationError;

    /* Prefer lock-free CoreAudioClockSnapshot from coreaudiod */
    const CoreAudioClockSnapshot *clk = g_eng.clock_snap ? g_eng.clock_snap : ca_hal_get_clock_snapshot();
    if (clk) {
        CoreAudioClockSnapshot snap;
        if (ca_clock_snapshot_read(clk, &snap) && snap.hw_running) {
            memset(outTime, 0, sizeof(*outTime));
            outTime->mSampleTime = (Float64)snap.sample_time;
            outTime->mHostTime   = snap.host_time_ticks ? snap.host_time_ticks : AudioGetCurrentHostTime();
            outTime->mRateScalar = snap.rate_scalar;
            outTime->mFlags      = kAudioTimeStampSampleTimeValid |
                                   kAudioTimeStampHostTimeValid |
                                   kAudioTimeStampRateScalarValid;
            return kAudioHardwareNoError;
        }
    }

    if (!g_eng.thread_running) return kAudioHardwareNotRunningError;

    memset(outTime, 0, sizeof(*outTime));
    outTime->mSampleTime = (Float64)atomic_load_explicit(&g_eng.sample_cursor, memory_order_acquire);
    outTime->mHostTime   = AudioGetCurrentHostTime();
    outTime->mRateScalar = u64_to_double(atomic_load_explicit(&g_eng.last_rate_bits, memory_order_relaxed));
    outTime->mFlags      = kAudioTimeStampSampleTimeValid |
                           kAudioTimeStampHostTimeValid |
                           kAudioTimeStampRateScalarValid;
    return kAudioHardwareNoError;
}

OSStatus AudioDeviceTranslateTime(AudioObjectID inDevice,
                                  const AudioTimeStamp *inTime,
                                  AudioTimeStamp *outTime) {
    if (!ca_hal_is_valid_device(inDevice)) return kAudioHardwareBadDeviceError;
    if (!inTime || !outTime) return kAudioHardwareIllegalOperationError;

    uint32_t rate_u = CA_DEFAULT_HW_RATE;
    ca_hal_get_config_atomic(&rate_u, NULL);
    double rate = (double)rate_u;

    AudioTimeStamp cur;
    OSStatus st = AudioDeviceGetCurrentTime(inDevice, &cur);
    if (st != kAudioHardwareNoError) return st;

    double eff_rate = rate * ((cur.mRateScalar > 0.5) ? cur.mRateScalar : 1.0);
    *outTime = *inTime;
    if ((inTime->mFlags & kAudioTimeStampSampleTimeValid) &&
        !(inTime->mFlags & kAudioTimeStampHostTimeValid)) {
        double dt_s = (inTime->mSampleTime - cur.mSampleTime) / eff_rate;
        int64_t dt_ns = (int64_t)(dt_s * 1e9);
        uint64_t cur_ns = AudioConvertHostTimeToNanos(cur.mHostTime);
        uint64_t tgt_ns = (dt_ns >= 0) ? (cur_ns + (uint64_t)dt_ns)
                                       : (cur_ns > (uint64_t)(-dt_ns) ? cur_ns - (uint64_t)(-dt_ns) : 0);
        outTime->mHostTime = AudioConvertNanosToHostTime(tgt_ns);
        outTime->mFlags |= kAudioTimeStampHostTimeValid;
    } else if ((inTime->mFlags & kAudioTimeStampHostTimeValid) &&
               !(inTime->mFlags & kAudioTimeStampSampleTimeValid)) {
        uint64_t in_ns  = AudioConvertHostTimeToNanos(inTime->mHostTime);
        uint64_t cur_ns = AudioConvertHostTimeToNanos(cur.mHostTime);
        double dt_s = ((double)in_ns - (double)cur_ns) * 1e-9;
        outTime->mSampleTime = cur.mSampleTime + dt_s * eff_rate;
        outTime->mFlags |= kAudioTimeStampSampleTimeValid;
    }
    return kAudioHardwareNoError;
}
