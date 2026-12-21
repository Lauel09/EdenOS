/* SPDX-License-Identifier: MPL-2.0 */
/*
 * P8-MEDIA-2-coreaudiod-probe.c -- Host macOS + EdenOS dual-arch verification
 * probe for P8-MEDIA-2 (multi-client RT coreaudiod, Mach IPC CoreAudio.framework,
 * speexdsp RT polyphase SRC, 2nd-order PLL clock stability, RT-safety audit,
 * and asynchronous property listeners).
 */

#include <CoreAudio/CoreAudio.h>
#include <CoreFoundation/CoreFoundation.h>

#include <dlfcn.h>
#include <errno.h>
#include <fcntl.h>
#include <math.h>
#include <pthread.h>
#include <signal.h>

static volatile sig_atomic_t g_worker_stop = 0;
static void on_worker_sig(int s) { (void)s; g_worker_stop = 1; }
#include <stdatomic.h>
#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/mman.h>
#include <sys/wait.h>
#include <unistd.h>

#if defined(EDEN_GUEST_PROBE)
#include "coreaudiod_proto.h"
#endif

static int g_fails = 0;

static void check(int cond, const char *desc) {
    if (cond) {
        printf("  [PASS] %s\n", desc);
    } else {
        printf("  [FAIL] %s\n", desc);
        g_fails++;
    }
    fflush(stdout);
}

/* ---- Optional RT-Safety Audit Hooks (provided by libca_rt_audit.dylib when loaded) ---- */
typedef void (*rt_audit_set_fn)(pthread_t tid, int active);
typedef void (*rt_audit_get_fn)(uint64_t *out_malloc, uint64_t *out_free, uint64_t *out_mutex);

static rt_audit_set_fn g_audit_set = NULL;
static rt_audit_get_fn g_audit_get = NULL;

/* ---- Sine Wave Worker IOProc (STRICT ZERO-ALLOC / ZERO-LOCK) ---- */
typedef struct {
    double           freq_hz;
    double           sample_rate;
    double           phase;
    double           amp;
    _Atomic uint64_t callbacks;
    _Atomic uint64_t last_host;
    _Atomic int      mono_ok;
    int              audit_enabled;
    int              audit_started;
} sine_ctx_t;

static OSStatus sine_ioproc(AudioObjectID inDevice,
                            const AudioTimeStamp *inNow,
                            const AudioBufferList *inInputData,
                            const AudioTimeStamp *inInputTime,
                            AudioBufferList *outOutputData,
                            const AudioTimeStamp *inOutputTime,
                            void *inClientData) {
    (void)inDevice; (void)inInputData; (void)inInputTime; (void)inOutputTime;
    sine_ctx_t *ctx = (sine_ctx_t *)inClientData;

    uint64_t cb = atomic_fetch_add_explicit(&ctx->callbacks, 1ULL, memory_order_relaxed) + 1ULL;
    if (ctx->audit_enabled && g_audit_set) {
        if (cb == 2ULL && !ctx->audit_started) {
            ctx->audit_started = 1;
            g_audit_set(pthread_self(), 1);
        } else if (cb == 35ULL && ctx->audit_started) {
            ctx->audit_started = 0;
            g_audit_set(pthread_self(), 0);
        }
    }

    if (inNow && (inNow->mFlags & kAudioTimeStampHostTimeValid)) {
        uint64_t prev = atomic_exchange_explicit(&ctx->last_host, inNow->mHostTime, memory_order_relaxed);
        if (prev > 0 && inNow->mHostTime < prev) {
            atomic_store_explicit(&ctx->mono_ok, 0, memory_order_relaxed);
        }
    }

    if (outOutputData && outOutputData->mNumberBuffers > 0 && outOutputData->mBuffers[0].mData) {
        float *buf = (float *)outOutputData->mBuffers[0].mData;
        UInt32 ch  = outOutputData->mBuffers[0].mNumberChannels;
        if (ch == 0) ch = 2;
        UInt32 frames = outOutputData->mBuffers[0].mDataByteSize / (ch * (UInt32)sizeof(float));
        const double inc = 2.0 * 3.14159265358979323846 * ctx->freq_hz / ctx->sample_rate;
        double ph = ctx->phase;
        float amp = (float)ctx->amp;
        for (UInt32 f = 0; f < frames; f++) {
            float s = amp * (float)sin(ph);
            ph += inc;
            if (ph >= 6.28318530717958647692) ph -= 6.28318530717958647692;
            for (UInt32 c = 0; c < ch; c++) {
                buf[f * ch + c] = s;
            }
        }
        ctx->phase = ph;
    }
    return kAudioHardwareNoError;
}

/* ---- Property Listener Test Callback ---- */
typedef struct {
    _Atomic uint32_t vol_hits;
    _Atomic uint32_t def_hits;
} listener_ctx_t;

static OSStatus prop_listener_cb(AudioObjectID inObjectID,
                                 UInt32 inNumberAddresses,
                                 const AudioObjectPropertyAddress *inAddresses,
                                 void *inClientData) {
    (void)inObjectID;
    listener_ctx_t *lctx = (listener_ctx_t *)inClientData;
    for (UInt32 i = 0; i < inNumberAddresses; i++) {
        if (inAddresses[i].mSelector == kAudioDevicePropertyVolumeScalar ||
            inAddresses[i].mSelector == (AudioObjectPropertySelector)'vmvc') {
            atomic_fetch_add_explicit(&lctx->vol_hits, 1U, memory_order_release);
        }
        if (inAddresses[i].mSelector == kAudioHardwarePropertyDefaultOutputDevice) {
            atomic_fetch_add_explicit(&lctx->def_hits, 1U, memory_order_release);
        }
    }
    return kAudioHardwareNoError;
}

/* ---- Worker Mode: Single Client Process Streaming Sine Wave ---- */
static int run_worker(double freq_hz, double rate_hz, int duration_ms, int audit) {
    if (audit) {
        g_audit_set = (rt_audit_set_fn)dlsym(RTLD_DEFAULT, "ca_rt_audit_set");
        g_audit_get = (rt_audit_get_fn)dlsym(RTLD_DEFAULT, "ca_rt_audit_get");
    }

    AudioObjectPropertyAddress def_addr = {
        kAudioHardwarePropertyDefaultOutputDevice,
        kAudioObjectPropertyScopeGlobal,
        kAudioObjectPropertyElementMain
    };
    AudioDeviceID dev = kAudioObjectUnknown;
    UInt32 sz = sizeof(dev);
    OSStatus st = AudioObjectGetPropertyData(kAudioObjectSystemObject, &def_addr, 0, NULL, &sz, &dev);
    if (st != kAudioHardwareNoError || dev == kAudioObjectUnknown) {
        fprintf(stderr, "worker(%.0fHz): failed to get default output device (st=%d)\n", freq_hz, (int)st);
        return 1;
    }

    /* Request desired client sample rate (triggers speexdsp SRC in coreaudiod if != 48000) */
    AudioObjectPropertyAddress sr_addr = {
        kAudioDevicePropertyNominalSampleRate,
        kAudioObjectPropertyScopeGlobal,
        kAudioObjectPropertyElementMain
    };
    Float64 req_sr = rate_hz;
    (void)AudioObjectSetPropertyData(dev, &sr_addr, 0, NULL, sizeof(req_sr), &req_sr);

    sine_ctx_t ctx;
    memset(&ctx, 0, sizeof(ctx));
    ctx.freq_hz       = freq_hz;
    ctx.sample_rate   = rate_hz;
    ctx.amp           = 0.25; /* 3 clients * 0.25 = 0.75 peak (linear headroom, no clipping) */
    ctx.audit_enabled = audit;
    atomic_store(&ctx.mono_ok, 1);

    AudioDeviceIOProcID proc_id = NULL;
    st = AudioDeviceCreateIOProcID(dev, sine_ioproc, &ctx, &proc_id);
    if (st != kAudioHardwareNoError || !proc_id) {
        fprintf(stderr, "worker(%.0fHz): CreateIOProcID failed (st=%d)\n", freq_hz, (int)st);
        return 2;
    }
    st = AudioDeviceStart(dev, proc_id);
    if (st != kAudioHardwareNoError) {
        fprintf(stderr, "worker(%.0fHz): AudioDeviceStart failed (st=%d)\n", freq_hz, (int)st);
        AudioDeviceDestroyIOProcID(dev, proc_id);
        return 3;
    }

    if (duration_ms <= 0) {
        signal(SIGTERM, on_worker_sig);
        for (int wi = 0; wi < 1500 && !g_worker_stop; wi++) {
            usleep(20000);
        }
    } else {
        usleep((useconds_t)duration_ms * 1000U);
    }

    if (audit && g_audit_set) {
        g_audit_set(0, 0);
    }

    (void)AudioDeviceStop(dev, proc_id);
    (void)AudioDeviceDestroyIOProcID(dev, proc_id);

    uint64_t cbs = atomic_load(&ctx.callbacks);
    if (audit && g_audit_get) {
        uint64_t nm = 0, nf = 0, nl = 0;
        g_audit_get(&nm, &nf, &nl);
        printf("RT-AUDIT: callbacks=%llu malloc=%llu free=%llu pthread_mutex_lock=%llu\n",
               (unsigned long long)cbs, (unsigned long long)nm,
               (unsigned long long)nf, (unsigned long long)nl);
        fflush(stdout);
        return (cbs >= 15 && nm == 0 && nf == 0 && nl == 0) ? 0 : 4;
    }
    return (cbs >= 5 && atomic_load(&ctx.mono_ok)) ? 0 : 5;
}

/* ---- Host macOS Baseline Test ---- */
static int run_host_baseline(void) {
    printf("=== P8-MEDIA-2 Host macOS CoreAudio Baseline ===\n");

    AudioObjectPropertyAddress devs_addr = {
        kAudioHardwarePropertyDevices,
        kAudioObjectPropertyScopeGlobal,
        kAudioObjectPropertyElementMain
    };
    UInt32 devs_sz = 0;
    OSStatus st = AudioObjectGetPropertyDataSize(kAudioObjectSystemObject, &devs_addr, 0, NULL, &devs_sz);
    check(st == kAudioHardwareNoError, "Host AudioObjectGetPropertyDataSize(Devices)");

    AudioObjectPropertyAddress def_addr = {
        kAudioHardwarePropertyDefaultOutputDevice,
        kAudioObjectPropertyScopeGlobal,
        kAudioObjectPropertyElementMain
    };
    AudioDeviceID dev = kAudioObjectUnknown;
    UInt32 sz = sizeof(dev);
    st = AudioObjectGetPropertyData(kAudioObjectSystemObject, &def_addr, 0, NULL, &sz, &dev);
    check(st == kAudioHardwareNoError, "Host DefaultOutputDevice query");
    printf("  host default output device_id=%u (devices_bytes=%u)\n", (unsigned)dev, (unsigned)devs_sz);

    /* Property listener registration & removal */
    listener_ctx_t lctx;
    memset(&lctx, 0, sizeof(lctx));
    st = AudioObjectAddPropertyListener(kAudioObjectSystemObject, &def_addr, prop_listener_cb, &lctx);
    check(st == kAudioHardwareNoError, "Host AudioObjectAddPropertyListener");
    st = AudioObjectRemovePropertyListener(kAudioObjectSystemObject, &def_addr, prop_listener_cb, &lctx);
    check(st == kAudioHardwareNoError, "Host AudioObjectRemovePropertyListener");

    /* If host has a live output device, test IOProc lifecycle */
    if (dev != kAudioObjectUnknown) {
        AudioObjectPropertyAddress sr_addr = {
            kAudioDevicePropertyNominalSampleRate,
            kAudioObjectPropertyScopeGlobal,
            kAudioObjectPropertyElementMain
        };
        Float64 sr = 48000.0;
        sz = sizeof(sr);
        (void)AudioObjectGetPropertyData(dev, &sr_addr, 0, NULL, &sz, &sr);
        if (sr < 8000.0) sr = 48000.0;

        sine_ctx_t ctx;
        memset(&ctx, 0, sizeof(ctx));
        ctx.freq_hz     = 440.0;
        ctx.sample_rate = sr;
        ctx.amp         = 0.0; /* silent on host speaker */
        atomic_store(&ctx.mono_ok, 1);

        AudioDeviceIOProcID proc_id = NULL;
        st = AudioDeviceCreateIOProcID(dev, sine_ioproc, &ctx, &proc_id);
        check(st == kAudioHardwareNoError && proc_id != NULL, "Host AudioDeviceCreateIOProcID");
        if (st == kAudioHardwareNoError && proc_id) {
            st = AudioDeviceStart(dev, proc_id);
            check(st == kAudioHardwareNoError, "Host AudioDeviceStart");
            usleep(120000);
            st = AudioDeviceStop(dev, proc_id);
            check(st == kAudioHardwareNoError, "Host AudioDeviceStop");
            st = AudioDeviceDestroyIOProcID(dev, proc_id);
            check(st == kAudioHardwareNoError, "Host AudioDeviceDestroyIOProcID");
            printf("  host RT callbacks=%llu\n", (unsigned long long)atomic_load(&ctx.callbacks));
            check(atomic_load(&ctx.callbacks) >= 2 && atomic_load(&ctx.mono_ok) == 1,
                  "Host RT IOProc executed with monotonic timestamps");
        }
    }

    printf("HOST-BASELINE FAILS=%d\n", g_fails);
    return g_fails == 0 ? 0 : 1;
}

#if defined(EDEN_GUEST_PROBE)
/* ---- DFT Magnitude (Hann-windowed) at exact target frequency ---- */
static double dft_mag_db(const float *interleaved, uint32_t frames, double sample_rate, double freq_hz) {
    double re = 0.0, im = 0.0;
    const double two_pi = 6.28318530717958647692;
    for (uint32_t n = 0; n < frames; n++) {
        double w = 0.5 * (1.0 - cos(two_pi * (double)n / (double)(frames - 1U)));
        double x = (double)interleaved[n * 2U] * w;
        double ang = two_pi * freq_hz * (double)n / sample_rate;
        re += x * cos(ang);
        im -= x * sin(ang);
    }
    double mag = (2.0 * sqrt(re * re + im * im)) / (double)frames;
    if (mag < 1e-9) mag = 1e-9;
    return 20.0 * log10(mag);
}

static const void *map_ro_shm(const char *p1, const char *p2, size_t size, int *out_fd) {
    const char *paths[2] = { p1, p2 };
    for (int i = 0; i < 2; i++) {
        int fd = open(paths[i], O_RDONLY);
        if (fd < 0) continue;
        void *p = mmap(NULL, size, PROT_READ, MAP_SHARED, fd, 0);
        if (p != MAP_FAILED) {
            *out_fd = fd;
            return p;
        }
        close(fd);
    }
    return NULL;
}

static int run_guest_suite(const char *self_path) {
    printf("=== P8-MEDIA-2 EdenOS Guest coreaudiod + CoreAudio Probe ===\n");

    /* 1. Device enumeration & defaults over Mach IPC */
    AudioObjectPropertyAddress devs_addr = {
        kAudioHardwarePropertyDevices,
        kAudioObjectPropertyScopeGlobal,
        kAudioObjectPropertyElementMain
    };
    UInt32 devs_sz = 0;
    OSStatus st = AudioObjectGetPropertyDataSize(kAudioObjectSystemObject, &devs_addr, 0, NULL, &devs_sz);
    uint32_t ndevs = devs_sz / (UInt32)sizeof(AudioDeviceID);
    AudioDeviceID devs[16];
    memset(devs, 0, sizeof(devs));
    if (devs_sz > sizeof(devs)) devs_sz = sizeof(devs);
    st = AudioObjectGetPropertyData(kAudioObjectSystemObject, &devs_addr, 0, NULL, &devs_sz, devs);
    printf("  enumerated %u CoreAudio device(s)\n", ndevs);
    check(st == kAudioHardwareNoError && ndevs >= 2, "Mach IPC AudioObject enumerated >= 2 devices");

    AudioObjectPropertyAddress def_out_addr = {
        kAudioHardwarePropertyDefaultOutputDevice,
        kAudioObjectPropertyScopeGlobal,
        kAudioObjectPropertyElementMain
    };
    AudioDeviceID def_out = kAudioObjectUnknown;
    UInt32 sz = sizeof(def_out);
    st = AudioObjectGetPropertyData(kAudioObjectSystemObject, &def_out_addr, 0, NULL, &sz, &def_out);
    check(st == kAudioHardwareNoError && def_out != kAudioObjectUnknown, "DefaultOutputDevice valid");

    /* 2. Aggregate Device synthesis */
    AudioObjectID agg_id = kAudioObjectUnknown;
    st = AudioHardwareCreateAggregateDevice(NULL, &agg_id);
    check(st == kAudioHardwareNoError && agg_id != kAudioObjectUnknown, "AudioHardwareCreateAggregateDevice");
    if (agg_id != kAudioObjectUnknown) {
        st = AudioHardwareDestroyAggregateDevice(agg_id);
        check(st == kAudioHardwareNoError, "AudioHardwareDestroyAggregateDevice");
    }

    /* 3. Property Listeners (Volume + Default Output Device via Mach IPC) */
    listener_ctx_t lctx;
    memset(&lctx, 0, sizeof(lctx));
    AudioObjectPropertyAddress vol_addr = {
        kAudioDevicePropertyVolumeScalar,
        kAudioObjectPropertyScopeOutput,
        kAudioObjectPropertyElementMain
    };
    check(AudioObjectAddPropertyListener(def_out, &vol_addr, prop_listener_cb, &lctx) == kAudioHardwareNoError,
          "AddPropertyListener(VolumeScalar)");
    check(AudioObjectAddPropertyListener(kAudioObjectSystemObject, &def_out_addr, prop_listener_cb, &lctx) == kAudioHardwareNoError,
          "AddPropertyListener(DefaultOutputDevice)");

    Float32 v75 = 0.75f, v100 = 1.0f;
    (void)AudioObjectSetPropertyData(def_out, &vol_addr, 0, NULL, sizeof(v75), &v75);
    (void)AudioObjectSetPropertyData(kAudioObjectSystemObject, &def_out_addr, 0, NULL, sizeof(def_out), &def_out);
    usleep(80000);
    (void)AudioObjectSetPropertyData(def_out, &vol_addr, 0, NULL, sizeof(v100), &v100);
    usleep(40000);

    uint32_t vhits = atomic_load(&lctx.vol_hits);
    uint32_t dhits = atomic_load(&lctx.def_hits);
    printf("  property listener hits: volume=%u default_dev=%u\n", vhits, dhits);
    check(vhits >= 1 && dhits >= 1, "Mach IPC PropertyListener delivered volume & default-device notifications");
    (void)AudioObjectRemovePropertyListener(def_out, &vol_addr, prop_listener_cb, &lctx);
    (void)AudioObjectRemovePropertyListener(kAudioObjectSystemObject, &def_out_addr, prop_listener_cb, &lctx);

    /* 4. CoreAudioClockSnapshot & Latency Check */
    int clk_fd = -1;
    const CoreAudioClockSnapshot *clk = (const CoreAudioClockSnapshot *)map_ro_shm(
        "/var/run/coreaudiod/clock_snapshot.shm", "/tmp/coreaudiod/clock_snapshot.shm", 4096U, &clk_fd);
    check(clk != NULL, "mapped read-only CoreAudioClockSnapshot");
    if (clk) {
        CoreAudioClockSnapshot s1, s2;
        bool ok1 = ca_clock_snapshot_read(clk, &s1);
        usleep(120000);
        bool ok2 = ca_clock_snapshot_read(clk, &s2);
        double latency_ms = ((double)(s2.period_frames + s2.device_latency_frames) /
                             (s2.nominal_sample_rate > 0 ? s2.nominal_sample_rate : 48000.0)) * 1000.0;
        printf("  clock: s1=%llu s2=%llu rate_scalar=%.6f period=%u latency=%.2fms cycles=%llu xruns=%llu\n",
               (unsigned long long)s1.sample_time, (unsigned long long)s2.sample_time,
               s2.rate_scalar, s2.period_frames, latency_ms,
               (unsigned long long)s2.mix_cycles, (unsigned long long)s2.xrun_count);
        check(ok1 && ok2 && s2.sample_time > s1.sample_time && s2.host_time_ticks > s1.host_time_ticks,
              "CoreAudioClockSnapshot monotonic sample_time & host_time");
        check(s2.rate_scalar >= 0.99 && s2.rate_scalar <= 1.01,
              "2nd-order PLL mRateScalar within [0.99, 1.01]");
        check(latency_ms < 15.0, "End-to-end buffer latency < 15 ms");
        munmap((void *)clk, 4096U);
        close(clk_fd);
    }

    /* 5. 3-Client Concurrent Multi-Rate Mix (440Hz@48k, 660Hz@44.1k speexdsp SRC, 880Hz@48k) */
    int mon_fd = -1;
    const CoreAudioMonitorRing *mon = (const CoreAudioMonitorRing *)map_ro_shm(
        "/var/run/coreaudiod/monitor_ring.shm", "/tmp/coreaudiod/monitor_ring.shm",
        sizeof(CoreAudioMonitorRing), &mon_fd);
    check(mon != NULL && mon->magic == CA_MONITOR_MAGIC, "mapped CoreAudioMonitorRing");

    if (mon) {
        uint64_t xruns_before = atomic_load_explicit(&mon->xruns, memory_order_acquire);
        /* Spawn 3 concurrent client processes (duration=0 => stream cleanly until SIGTERM) */
        pid_t p1 = fork();
        if (p1 == 0) {
            execl(self_path, self_path, "--worker", "440", "48000", "0", NULL);
            _exit(127);
        }
        pid_t p2 = fork();
        if (p2 == 0) {
            execl(self_path, self_path, "--worker", "660", "44100", "0", NULL);
            _exit(127);
        }
        pid_t p3 = fork();
        if (p3 == 0) {
            execl(self_path, self_path, "--worker", "880", "48000", "0", NULL);
            _exit(127);
        }

        /* Wait until all 3 clients are actively streaming into the mixer (up to 15s for TCG) */
        for (int wait_i = 0; wait_i < 600; wait_i++) {
            if (atomic_load_explicit(&mon->active_clients, memory_order_acquire) >= 3U) break;
            usleep(25000);
        }
        /* Wait for >= 12288 mixed frames (> 8192 DFT window) with all 3 clients active */
        uint64_t mix_start = atomic_load_explicit(&mon->write_frames, memory_order_acquire);
        for (int wait_i = 0; wait_i < 200; wait_i++) {
            if (atomic_load_explicit(&mon->write_frames, memory_order_acquire) >= mix_start + 12288ULL) break;
            usleep(25000);
        }

        const uint32_t N = 8192U;
        float *cap = (float *)calloc(N * 2U, sizeof(float));
        uint64_t wr_now = atomic_load_explicit(&mon->write_frames, memory_order_acquire);
        uint32_t act_now = atomic_load_explicit(&mon->active_clients, memory_order_relaxed);
        uint64_t start_f = (wr_now > N) ? (wr_now - N) : 0ULL;
        for (uint32_t i = 0; i < N; i++) {
            uint32_t idx = (uint32_t)((start_f + i) & CA_MONITOR_RING_MASK);
            cap[i * 2U + 0U] = mon->pcm[idx * 2U + 0U];
            cap[i * 2U + 1U] = mon->pcm[idx * 2U + 1U];
        }

        double db440 = dft_mag_db(cap, N, 48000.0, 440.0);
        double db660 = dft_mag_db(cap, N, 48000.0, 660.0);
        double db880 = dft_mag_db(cap, N, 48000.0, 880.0);
        double db550 = dft_mag_db(cap, N, 48000.0, 550.0);
        double db770 = dft_mag_db(cap, N, 48000.0, 770.0);
        double floor_db = (db550 > db770) ? db550 : db770;
        uint64_t xruns_mid = atomic_load_explicit(&mon->xruns, memory_order_acquire) - xruns_before;

        printf("  3-client mix (active=%u xruns=%llu): 440Hz=%.1fdB 660Hz(SRC)=%.1fdB 880Hz=%.1fdB floor=%.1fdB\n",
               act_now, (unsigned long long)xruns_mid, db440, db660, db880, floor_db);
        check(db440 > floor_db + 20.0, "Spectral peak 440 Hz (48 kHz client 1) > +20 dB above noise floor");
        check(db660 > floor_db + 20.0, "Spectral peak 660 Hz (44.1 kHz speexdsp SRC client 2) > +20 dB above noise floor");
        check(db880 > floor_db + 20.0, "Spectral peak 880 Hz (48 kHz client 3) > +20 dB above noise floor");
        check(xruns_mid == 0ULL, "0 xruns during 3-client concurrent multi-rate mix");

        /* Stop client 3 mid-stream while clients 1 & 2 continue */
        kill(p3, SIGTERM);
        int st3 = 0;
        waitpid(p3, &st3, 0);
        uint64_t post_start = atomic_load_explicit(&mon->write_frames, memory_order_acquire);
        for (int wait_i = 0; wait_i < 200; wait_i++) {
            if (atomic_load_explicit(&mon->write_frames, memory_order_acquire) >= post_start + 12288ULL) break;
            usleep(25000);
        }

        wr_now = atomic_load_explicit(&mon->write_frames, memory_order_acquire);
        start_f = (wr_now > N) ? (wr_now - N) : 0ULL;
        for (uint32_t i = 0; i < N; i++) {
            uint32_t idx = (uint32_t)((start_f + i) & CA_MONITOR_RING_MASK);
            cap[i * 2U + 0U] = mon->pcm[idx * 2U + 0U];
            cap[i * 2U + 1U] = mon->pcm[idx * 2U + 1U];
        }
        double post440 = dft_mag_db(cap, N, 48000.0, 440.0);
        double post660 = dft_mag_db(cap, N, 48000.0, 660.0);
        double post880 = dft_mag_db(cap, N, 48000.0, 880.0);
        uint64_t xruns_after = atomic_load_explicit(&mon->xruns, memory_order_acquire) - xruns_before;
        printf("  post-client3-exit (xruns=%llu): 440Hz=%.1fdB 660Hz=%.1fdB 880Hz=%.1fdB\n",
               (unsigned long long)xruns_after, post440, post660, post880);
        check(post440 > -35.0 && post660 > -35.0 && post880 < post440 - 15.0 && xruns_after == 0ULL,
              "Clean mid-stream client teardown (440+660 continue, 880 drops, 0 xruns)");

        kill(p1, SIGTERM);
        kill(p2, SIGTERM);
        int st1 = 0, st2 = 0;
        waitpid(p1, &st1, 0);
        waitpid(p2, &st2, 0);
        check(WIFEXITED(st1) && WEXITSTATUS(st1) == 0 &&
              WIFEXITED(st2) && WEXITSTATUS(st2) == 0 &&
              WIFEXITED(st3) && WEXITSTATUS(st3) == 0,
              "All 3 concurrent client processes exited cleanly (rc=0)");

        free(cap);
        munmap((void *)mon, sizeof(CoreAudioMonitorRing));
        close(mon_fd);
    }

    if (g_fails == 0) {
        printf("\nP8-MEDIA-2-PROBE-PASS\n");
        return 0;
    }
    printf("\nP8-MEDIA-2-PROBE-FAIL (fails=%d)\n", g_fails);
    return 1;
}
#endif /* EDEN_GUEST_PROBE */

int main(int argc, char **argv) {
    if (argc >= 5 && strcmp(argv[1], "--worker") == 0) {
        double freq = atof(argv[2]);
        double rate = atof(argv[3]);
        int dur_ms  = atoi(argv[4]);
        int audit   = (argc >= 6 && strcmp(argv[5], "--rt-audit") == 0) ? 1 : 0;
        return run_worker(freq, rate, dur_ms, audit);
    }
    if (argc >= 2 && strcmp(argv[1], "--host") == 0) {
        return run_host_baseline();
    }
#if defined(EDEN_GUEST_PROBE)
    return run_guest_suite(argv[0]);
#else
    return run_host_baseline();
#endif
}
