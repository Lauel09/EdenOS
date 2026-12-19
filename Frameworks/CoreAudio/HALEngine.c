/* SPDX-License-Identifier: MPL-2.0 */
/*
 * HALEngine.c -- Clean-room CoreAudio real-time IOProc engine and
 * deterministic IEEE-float WAV sink (EDEN_AUDIO_WAV_OUT=<path>).
 *
 * Drives registered AudioDeviceIOProcIDs on a THREAD_TIME_CONSTRAINT_POLICY
 * pthread joined to the device's os_workgroup_interval_t, paced by
 * mach_wait_until() for strictly monotonic mSampleTime and mHostTime.
 */

#include "CoreAudio.h"
#include "IOAudioTypes.h"

#include <fcntl.h>
#include <mach/mach.h>
#include <mach/mach_time.h>
#include <mach/thread_policy.h>
#include <pthread.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/ioctl.h>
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

extern void           ca_hal_get_config(Float64 *out_rate, UInt32 *out_frames);
extern void           ca_hal_set_running(UInt32 running);
extern float          ca_hal_get_effective_gain(void);
extern ca_workgroup_t ca_hal_get_workgroup(void);
extern ca_workgroup_t ca_hal_peek_workgroup(void);

#define CA_DEV_OUTPUT_ID  ((AudioDeviceID)2)
#define CA_DEV_INPUT_ID   ((AudioDeviceID)4)
#define CA_MAX_IOPROCS    16
#define CA_CHANNELS       2U

typedef struct {
    bool              in_use;
    bool              running;
    AudioDeviceIOProc proc;
    void             *client_data;
#if defined(__BLOCKS__)
    AudioDeviceIOBlock block;
#endif
} ca_ioproc_slot_t;

typedef struct {
    pthread_mutex_t  lock;
    ca_ioproc_slot_t slots[CA_MAX_IOPROCS];
    bool             thread_running;
    bool             stop_requested;
    pthread_t        thread;
    uint64_t         sample_cursor;
    uint64_t         last_host_time;

    /* Live kernel audio device fd (/dev/edenaudio0) */
    int              hw_fd;

    /* Optional deterministic IEEE-float WAV sink (EDEN_AUDIO_WAV_OUT) */
    FILE            *wav_fp;
    uint32_t         wav_data_bytes;
    uint32_t         wav_sample_rate;
} ca_engine_t;

static ca_engine_t g_eng = {
    .lock  = PTHREAD_MUTEX_INITIALIZER,
    .hw_fd = -1,
};

static void hw_open_and_start(Float64 sample_rate) {
    if (g_eng.hw_fd >= 0) return;
    int fd = open(EDEN_AUDIO_DEV_PATH, O_RDWR);
    if (fd < 0) return;
    eden_audio_format_t fmt;
    memset(&fmt, 0, sizeof(fmt));
    fmt.sample_rate     = (uint32_t)sample_rate;
    fmt.channels        = CA_CHANNELS;
    fmt.bits_per_sample = 16U;
    (void)ioctl(fd, EDEN_AUDIO_IOC_SET_FORMAT, &fmt);
    uint32_t dirs = EDEN_AUDIO_DIR_PLAYBACK;
    if (ioctl(fd, EDEN_AUDIO_IOC_START, &dirs) != 0) {
        close(fd);
        return;
    }
    g_eng.hw_fd = fd;
}

static void hw_write_frames(const float *samples, UInt32 frames) {
    int fd = g_eng.hw_fd;
    if (fd < 0 || !samples || frames == 0) return;
    int16_t pcm[1024 * CA_CHANNELS];
    UInt32 done = 0;
    while (done < frames) {
        UInt32 chunk = frames - done;
        if (chunk > 1024U) chunk = 1024U;
        size_t n = (size_t)chunk * CA_CHANNELS;
        const float *src = samples + (size_t)done * CA_CHANNELS;
        for (size_t i = 0; i < n; i++) {
            float v = src[i];
            if (v > 1.0f) v = 1.0f;
            else if (v < -1.0f) v = -1.0f;
            pcm[i] = (int16_t)(v * 32767.0f);
        }
        (void)write(fd, pcm, n * sizeof(int16_t));
        done += chunk;
    }
}

static void hw_stop_and_close(void) {
    if (g_eng.hw_fd < 0) return;
    uint32_t dirs = EDEN_AUDIO_DIR_PLAYBACK;
    (void)ioctl(g_eng.hw_fd, EDEN_AUDIO_IOC_STOP, &dirs);
    close(g_eng.hw_fd);
    g_eng.hw_fd = -1;
}

/* ---- Deterministic IEEE-Float RIFF/WAVE Sink ---- */

static void write_le16(uint8_t *p, uint16_t v) {
    p[0] = (uint8_t)(v & 0xFFU);
    p[1] = (uint8_t)((v >> 8) & 0xFFU);
}

static void write_le32(uint8_t *p, uint32_t v) {
    p[0] = (uint8_t)(v & 0xFFU);
    p[1] = (uint8_t)((v >> 8) & 0xFFU);
    p[2] = (uint8_t)((v >> 16) & 0xFFU);
    p[3] = (uint8_t)((v >> 24) & 0xFFU);
}

static void wav_write_header(FILE *fp, uint32_t sample_rate, uint32_t data_bytes) {
    /* 44-byte RIFF/WAVE IEEE-float (format tag 0x0003), stereo, 32-bit float */
    uint8_t hdr[44];
    uint16_t channels = (uint16_t)CA_CHANNELS;
    uint16_t bits = 32;
    uint16_t block_align = (uint16_t)(channels * (bits / 8));
    uint32_t byte_rate = sample_rate * (uint32_t)block_align;

    memcpy(hdr + 0,  "RIFF", 4);
    write_le32(hdr + 4,  36U + data_bytes);
    memcpy(hdr + 8,  "WAVE", 4);
    memcpy(hdr + 12, "fmt ", 4);
    write_le32(hdr + 16, 16U);
    write_le16(hdr + 20, 0x0003U); /* WAVE_FORMAT_IEEE_FLOAT */
    write_le16(hdr + 22, channels);
    write_le32(hdr + 24, sample_rate);
    write_le32(hdr + 28, byte_rate);
    write_le16(hdr + 32, block_align);
    write_le16(hdr + 34, bits);
    memcpy(hdr + 36, "data", 4);
    write_le32(hdr + 40, data_bytes);

    fseek(fp, 0, SEEK_SET);
    (void)fwrite(hdr, 1, sizeof(hdr), fp);
}

static void wav_open_if_requested(Float64 sample_rate) {
    const char *path = getenv("EDEN_AUDIO_WAV_OUT");
    if (!path || !path[0]) return;
    FILE *fp = fopen(path, "wb");
    if (!fp) return;
    g_eng.wav_fp = fp;
    g_eng.wav_data_bytes = 0;
    g_eng.wav_sample_rate = (uint32_t)(sample_rate + 0.5);
    wav_write_header(fp, g_eng.wav_sample_rate, 0);
}

static void wav_append_frames(const float *samples, UInt32 frames) {
    if (!g_eng.wav_fp || !samples || frames == 0) return;
    size_t nfloats = (size_t)frames * CA_CHANNELS;
    size_t written = fwrite(samples, sizeof(float), nfloats, g_eng.wav_fp);
    g_eng.wav_data_bytes += (uint32_t)(written * sizeof(float));
}

static void wav_close(void) {
    if (!g_eng.wav_fp) return;
    wav_write_header(g_eng.wav_fp, g_eng.wav_sample_rate, g_eng.wav_data_bytes);
    fflush(g_eng.wav_fp);
    fclose(g_eng.wav_fp);
    g_eng.wav_fp = NULL;
}

/* ---- Real-Time IOProc Thread ---- */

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

static void *io_thread_main(void *arg) {
    (void)arg;
    Float64 rate = 48000.0;
    UInt32  frames = 512U;
    ca_hal_get_config(&rate, &frames);

    uint64_t period_ns    = (uint64_t)(((double)frames * 1e9) / rate);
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

    size_t buf_cap = 4096U * CA_CHANNELS;
    float *mix_buf  = (float *)calloc(buf_cap, sizeof(float));
    float *proc_buf = (float *)calloc(buf_cap, sizeof(float));
    float *in_buf   = (float *)calloc(buf_cap, sizeof(float));

    uint64_t next_wake = AudioGetCurrentHostTime();

    while (1) {
        pthread_mutex_lock(&g_eng.lock);
        bool stop = g_eng.stop_requested;
        ca_ioproc_slot_t active[CA_MAX_IOPROCS];
        size_t nactive = 0;
        for (size_t i = 0; i < CA_MAX_IOPROCS; i++) {
            if (g_eng.slots[i].in_use && g_eng.slots[i].running) {
                active[nactive++] = g_eng.slots[i];
            }
        }
        uint64_t sample_pos = g_eng.sample_cursor;
        pthread_mutex_unlock(&g_eng.lock);

        if (stop || nactive == 0) break;

        ca_hal_get_config(&rate, &frames);
        if (frames > 4096U) frames = 4096U;
        period_ns    = (uint64_t)(((double)frames * 1e9) / rate);
        period_ticks = AudioConvertNanosToHostTime(period_ns);
        if (period_ticks == 0) period_ticks = 1;

        uint64_t now_host = AudioGetCurrentHostTime();
        if (now_host < next_wake) {
            mach_wait_until(next_wake);
            now_host = AudioGetCurrentHostTime();
        }
        uint64_t out_host = now_host + period_ticks;

        if (joined_wg && os_workgroup_interval_start) {
            (void)os_workgroup_interval_start(wg, now_host, out_host, NULL);
        }

        AudioTimeStamp ts_now, ts_in, ts_out;
        memset(&ts_now, 0, sizeof(ts_now));
        ts_now.mSampleTime = (Float64)sample_pos;
        ts_now.mHostTime   = now_host;
        ts_now.mRateScalar = 1.0;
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

        AudioBufferList in_abl;
        in_abl.mNumberBuffers = 1;
        in_abl.mBuffers[0].mNumberChannels = CA_CHANNELS;
        in_abl.mBuffers[0].mDataByteSize   = byte_size;
        in_abl.mBuffers[0].mData           = in_buf;

        for (size_t i = 0; i < nactive; i++) {
            memset(proc_buf, 0, byte_size);
            AudioBufferList out_abl;
            out_abl.mNumberBuffers = 1;
            out_abl.mBuffers[0].mNumberChannels = CA_CHANNELS;
            out_abl.mBuffers[0].mDataByteSize   = byte_size;
            out_abl.mBuffers[0].mData           = proc_buf;

            if (active[i].proc) {
                (void)active[i].proc(CA_DEV_OUTPUT_ID, &ts_now, &in_abl, &ts_in,
                                     &out_abl, &ts_out, active[i].client_data);
            }
#if defined(__BLOCKS__)
            else if (active[i].block) {
                active[i].block(&ts_now, &in_abl, &ts_in, &out_abl, &ts_out);
            }
#endif
            size_t nfloats = (size_t)frames * CA_CHANNELS;
            for (size_t k = 0; k < nfloats; k++) {
                mix_buf[k] += proc_buf[k];
            }
        }

        {
            float gain = ca_hal_get_effective_gain();
            size_t total_floats = (size_t)frames * CA_CHANNELS;
            if (gain == 0.0f) {
                memset(mix_buf, 0, total_floats * sizeof(float));
            } else if (gain != 1.0f) {
                for (size_t k = 0; k < total_floats; k++) {
                    mix_buf[k] *= gain;
                }
            }
        }

        hw_write_frames(mix_buf, frames);
        wav_append_frames(mix_buf, frames);

        if (joined_wg && os_workgroup_interval_finish) {
            (void)os_workgroup_interval_finish(wg, NULL);
        }

        pthread_mutex_lock(&g_eng.lock);
        g_eng.sample_cursor  = sample_pos + frames;
        g_eng.last_host_time = now_host;
        pthread_mutex_unlock(&g_eng.lock);

        next_wake = out_host;
    }

    if (joined_wg && os_workgroup_leave) {
        os_workgroup_leave(wg, (ca_wg_token_t)wg_token_buf);
    }

    free(mix_buf);
    free(proc_buf);
    free(in_buf);
    return NULL;
}

/* ---- IOProc & Device Clock Public API ---- */

static bool valid_device(AudioObjectID dev) {
    return (dev == CA_DEV_OUTPUT_ID || dev == CA_DEV_INPUT_ID);
}

OSStatus AudioDeviceCreateIOProcID(AudioObjectID inDevice,
                                   AudioDeviceIOProc inProc,
                                   void *inClientData,
                                   AudioDeviceIOProcID *outIOProcID) {
    if (!valid_device(inDevice)) return kAudioHardwareBadDeviceError;
    if (!inProc || !outIOProcID) return kAudioHardwareIllegalOperationError;

    pthread_mutex_lock(&g_eng.lock);
    for (size_t i = 0; i < CA_MAX_IOPROCS; i++) {
        if (!g_eng.slots[i].in_use) {
            memset(&g_eng.slots[i], 0, sizeof(g_eng.slots[i]));
            g_eng.slots[i].in_use      = true;
            g_eng.slots[i].running     = false;
            g_eng.slots[i].proc        = inProc;
            g_eng.slots[i].client_data = inClientData;
            *outIOProcID = (AudioDeviceIOProcID)&g_eng.slots[i];
            pthread_mutex_unlock(&g_eng.lock);
            return kAudioHardwareNoError;
        }
    }
    pthread_mutex_unlock(&g_eng.lock);
    return kAudioHardwareUnspecifiedError;
}

#if defined(__BLOCKS__)
OSStatus AudioDeviceCreateIOProcIDWithBlock(AudioDeviceIOProcID *outIOProcID,
                                            AudioObjectID inDevice,
                                            void *inDispatchQueue,
                                            AudioDeviceIOBlock inIOBlock) {
    (void)inDispatchQueue;
    if (!valid_device(inDevice)) return kAudioHardwareBadDeviceError;
    if (!outIOProcID || !inIOBlock) return kAudioHardwareIllegalOperationError;

    pthread_mutex_lock(&g_eng.lock);
    for (size_t i = 0; i < CA_MAX_IOPROCS; i++) {
        if (!g_eng.slots[i].in_use) {
            memset(&g_eng.slots[i], 0, sizeof(g_eng.slots[i]));
            g_eng.slots[i].in_use  = true;
            g_eng.slots[i].running = false;
            g_eng.slots[i].block   = Block_copy(inIOBlock);
            *outIOProcID = (AudioDeviceIOProcID)&g_eng.slots[i];
            pthread_mutex_unlock(&g_eng.lock);
            return kAudioHardwareNoError;
        }
    }
    pthread_mutex_unlock(&g_eng.lock);
    return kAudioHardwareUnspecifiedError;
}
#endif

static ca_ioproc_slot_t *find_slot(AudioDeviceIOProcID id) {
    for (size_t i = 0; i < CA_MAX_IOPROCS; i++) {
        if (g_eng.slots[i].in_use && (AudioDeviceIOProcID)&g_eng.slots[i] == id) {
            return &g_eng.slots[i];
        }
    }
    return NULL;
}

OSStatus AudioDeviceDestroyIOProcID(AudioObjectID inDevice,
                                    AudioDeviceIOProcID inIOProcID) {
    if (!valid_device(inDevice)) return kAudioHardwareBadDeviceError;
    if (!inIOProcID) return kAudioHardwareIllegalOperationError;

    (void)AudioDeviceStop(inDevice, inIOProcID);

    pthread_mutex_lock(&g_eng.lock);
    ca_ioproc_slot_t *slot = find_slot(inIOProcID);
    if (!slot) {
        pthread_mutex_unlock(&g_eng.lock);
        return kAudioHardwareIllegalOperationError;
    }
#if defined(__BLOCKS__)
    if (slot->block) {
        Block_release(slot->block);
        slot->block = NULL;
    }
#endif
    slot->in_use  = false;
    slot->running = false;
    pthread_mutex_unlock(&g_eng.lock);
    return kAudioHardwareNoError;
}

OSStatus AudioDeviceStart(AudioObjectID inDevice,
                          AudioDeviceIOProcID inProcID) {
    if (!valid_device(inDevice)) return kAudioHardwareBadDeviceError;

    /* Create the device workgroup here, on the caller thread: host
       libdispatch faults creating one from the RT-constrained IO thread. */
    (void)ca_hal_get_workgroup();

    pthread_mutex_lock(&g_eng.lock);
    if (inProcID) {
        ca_ioproc_slot_t *slot = find_slot(inProcID);
        if (!slot) {
            pthread_mutex_unlock(&g_eng.lock);
            return kAudioHardwareIllegalOperationError;
        }
        slot->running = true;
    }

    bool need_spawn = !g_eng.thread_running;
    if (need_spawn) {
        Float64 rate = 48000.0;
        ca_hal_get_config(&rate, NULL);
        g_eng.stop_requested = false;
        g_eng.sample_cursor  = 0;
        g_eng.last_host_time = AudioGetCurrentHostTime();
        hw_open_and_start(rate);
        wav_open_if_requested(rate);
        if (pthread_create(&g_eng.thread, NULL, io_thread_main, NULL) != 0) {
            hw_stop_and_close();
            wav_close();
            pthread_mutex_unlock(&g_eng.lock);
            return kAudioHardwareUnspecifiedError;
        }
        g_eng.thread_running = true;
    }
    pthread_mutex_unlock(&g_eng.lock);

    if (need_spawn) ca_hal_set_running(1U);
    return kAudioHardwareNoError;
}

OSStatus AudioDeviceStop(AudioObjectID inDevice,
                         AudioDeviceIOProcID inProcID) {
    if (!valid_device(inDevice)) return kAudioHardwareBadDeviceError;

    pthread_t join_tid;
    bool need_join = false;

    pthread_mutex_lock(&g_eng.lock);
    if (inProcID) {
        ca_ioproc_slot_t *slot = find_slot(inProcID);
        if (slot) slot->running = false;
    } else {
        for (size_t i = 0; i < CA_MAX_IOPROCS; i++) {
            g_eng.slots[i].running = false;
        }
    }

    bool any_running = false;
    for (size_t i = 0; i < CA_MAX_IOPROCS; i++) {
        if (g_eng.slots[i].in_use && g_eng.slots[i].running) {
            any_running = true;
            break;
        }
    }
    if (!any_running && g_eng.thread_running) {
        g_eng.stop_requested = true;
        join_tid = g_eng.thread;
        g_eng.thread_running = false;
        need_join = true;
    }
    pthread_mutex_unlock(&g_eng.lock);

    if (need_join) {
        pthread_join(join_tid, NULL);
        pthread_mutex_lock(&g_eng.lock);
        hw_stop_and_close();
        wav_close();
        pthread_mutex_unlock(&g_eng.lock);
        ca_hal_set_running(0U);
    }
    return kAudioHardwareNoError;
}

OSStatus AudioDeviceGetCurrentTime(AudioObjectID inDevice,
                                   AudioTimeStamp *outTime) {
    if (!valid_device(inDevice)) return kAudioHardwareBadDeviceError;
    if (!outTime) return kAudioHardwareIllegalOperationError;

    pthread_mutex_lock(&g_eng.lock);
    bool running = g_eng.thread_running;
    uint64_t sc  = g_eng.sample_cursor;
    pthread_mutex_unlock(&g_eng.lock);

    if (!running) return kAudioHardwareNotRunningError;

    memset(outTime, 0, sizeof(*outTime));
    outTime->mSampleTime = (Float64)sc;
    outTime->mHostTime   = AudioGetCurrentHostTime();
    outTime->mRateScalar = 1.0;
    outTime->mFlags      = kAudioTimeStampSampleTimeValid |
                           kAudioTimeStampHostTimeValid |
                           kAudioTimeStampRateScalarValid;
    return kAudioHardwareNoError;
}

OSStatus AudioDeviceTranslateTime(AudioObjectID inDevice,
                                  const AudioTimeStamp *inTime,
                                  AudioTimeStamp *outTime) {
    if (!valid_device(inDevice)) return kAudioHardwareBadDeviceError;
    if (!inTime || !outTime) return kAudioHardwareIllegalOperationError;

    Float64 rate = 48000.0;
    ca_hal_get_config(&rate, NULL);

    AudioTimeStamp cur;
    OSStatus st = AudioDeviceGetCurrentTime(inDevice, &cur);
    if (st != kAudioHardwareNoError) return st;

    *outTime = *inTime;
    if ((inTime->mFlags & kAudioTimeStampSampleTimeValid) &&
        !(inTime->mFlags & kAudioTimeStampHostTimeValid)) {
        double dt_s = (inTime->mSampleTime - cur.mSampleTime) / rate;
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
        outTime->mSampleTime = cur.mSampleTime + dt_s * rate;
        outTime->mFlags |= kAudioTimeStampSampleTimeValid;
    }
    return kAudioHardwareNoError;
}
