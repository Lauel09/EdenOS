/* SPDX-License-Identifier: MPL-2.0 */
/*
 * P3-coreaudio-probe.c -- Deterministic (<2s) host-vs-guest differential probe
 * for CoreAudio.framework HAL (device enumeration, ASBD/channel layout,
 * legacy shims, property listeners, IOThreadOSWorkgroup, IOProc execution,
 * WAV sink verification, and HostTime monotonicity).
 */

#include <CoreAudio/CoreAudio.h>
#include <CoreFoundation/CoreFoundation.h>

#include <math.h>
#include <stdatomic.h>
#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>

#if defined(__clang__)
#pragma clang diagnostic ignored "-Wdeprecated-declarations"
#endif

extern void os_release(void *object) __attribute__((weak_import));

#ifndef M_PI
#define M_PI 3.14159265358979323846
#endif

#define TARGET_CALLBACKS 10

typedef struct {
    atomic_int      callbacks;
    atomic_int      mono_ok;
    atomic_uint_fast64_t total_frames;
    double          sample_rate;
    uint64_t        sample_cursor;
    double          last_sample_time;
    uint64_t        last_host_time;
    bool            has_prev;
} probe_io_ctx_t;

static atomic_int g_listener_hits = 0;

static OSStatus probe_listener(AudioObjectID inObjectID,
                               UInt32 inNumberAddresses,
                               const AudioObjectPropertyAddress *inAddresses,
                               void *inClientData) {
    (void)inObjectID;
    (void)inClientData;
    for (UInt32 i = 0; i < inNumberAddresses; i++) {
        if (inAddresses[i].mSelector == kAudioDevicePropertyBufferFrameSize) {
            atomic_fetch_add(&g_listener_hits, 1);
        }
    }
    return kAudioHardwareNoError;
}

static OSStatus probe_ioproc(AudioObjectID inDevice,
                             const AudioTimeStamp *inNow,
                             const AudioBufferList *inInputData,
                             const AudioTimeStamp *inInputTime,
                             AudioBufferList *outOutputData,
                             const AudioTimeStamp *inOutputTime,
                             void *inClientData) {
    (void)inDevice;
    (void)inInputData;
    (void)inInputTime;

    probe_io_ctx_t *ctx = (probe_io_ctx_t *)inClientData;
    if (!ctx) return kAudioHardwareNoError;

    if (inNow && inOutputTime) {
        if (ctx->has_prev) {
            if (inNow->mHostTime < ctx->last_host_time ||
                inOutputTime->mSampleTime < ctx->last_sample_time) {
                atomic_store(&ctx->mono_ok, 0);
            }
        }
        ctx->last_host_time   = inNow->mHostTime;
        ctx->last_sample_time = inOutputTime->mSampleTime;
        ctx->has_prev         = true;
    }

    if (outOutputData && outOutputData->mNumberBuffers >= 1) {
        AudioBuffer *buf = &outOutputData->mBuffers[0];
        if (buf->mData && buf->mDataByteSize > 0 && buf->mNumberChannels >= 1) {
            UInt32 ch = buf->mNumberChannels;
            UInt32 frames = buf->mDataByteSize / (ch * sizeof(Float32));
            Float32 *samples = (Float32 *)buf->mData;
            double omega = 2.0 * M_PI * 1000.0 / (ctx->sample_rate > 0.0 ? ctx->sample_rate : 48000.0);
            for (UInt32 f = 0; f < frames; f++) {
                Float32 v = (Float32)sin(omega * (double)(ctx->sample_cursor + f));
                for (UInt32 c = 0; c < ch; c++) {
                    samples[f * ch + c] = v;
                }
            }
            ctx->sample_cursor += frames;
            atomic_fetch_add(&ctx->total_frames, frames);
        }
    }

    atomic_fetch_add(&ctx->callbacks, 1);
    return kAudioHardwareNoError;
}

static uint16_t rd_le16(const uint8_t *p) {
    return (uint16_t)p[0] | ((uint16_t)p[1] << 8);
}

static uint32_t rd_le32(const uint8_t *p) {
    return (uint32_t)p[0] | ((uint32_t)p[1] << 8) |
           ((uint32_t)p[2] << 16) | ((uint32_t)p[3] << 24);
}

static int verify_wav_file(const char *path) {
    FILE *fp = fopen(path, "rb");
    if (!fp) {
        printf("wav.open=FAIL\n");
        return 1;
    }
    uint8_t hdr[44];
    if (fread(hdr, 1, sizeof(hdr), fp) != sizeof(hdr)) {
        fclose(fp);
        printf("wav.header=FAIL\n");
        return 1;
    }

    bool riff_ok = (memcmp(hdr + 0, "RIFF", 4) == 0 &&
                    memcmp(hdr + 8, "WAVE", 4) == 0 &&
                    memcmp(hdr + 12, "fmt ", 4) == 0 &&
                    memcmp(hdr + 36, "data", 4) == 0);
    uint16_t fmt_tag   = rd_le16(hdr + 20);
    uint16_t channels  = rd_le16(hdr + 22);
    uint32_t rate      = rd_le32(hdr + 24);
    uint16_t bits      = rd_le16(hdr + 34);
    uint32_t data_size = rd_le32(hdr + 40);

    double sum_sq = 0.0;
    size_t n_samples = 0;
    float buf[1024];
    size_t rem = data_size / sizeof(float);
    while (rem > 0) {
        size_t chunk = rem > 1024 ? 1024 : rem;
        size_t got = fread(buf, sizeof(float), chunk, fp);
        if (got == 0) break;
        for (size_t i = 0; i < got; i++) {
            double s = (double)buf[i];
            sum_sq += s * s;
        }
        n_samples += got;
        rem -= got;
    }
    fclose(fp);

    double rms = (n_samples > 0) ? sqrt(sum_sq / (double)n_samples) : 0.0;
    bool ok = riff_ok && fmt_tag == 3 && channels == 2 && rate == 48000 &&
              bits == 32 && data_size > 0 && n_samples >= 512 &&
              rms >= 0.68 && rms <= 0.73;

    printf("wav.header=%s fmt_tag=%u ch=%u rate=%u bits=%u rms_ok=%s\n",
           riff_ok ? "OK" : "FAIL",
           (unsigned)fmt_tag, (unsigned)channels, (unsigned)rate, (unsigned)bits,
           (rms >= 0.68 && rms <= 0.73) ? "OK" : "FAIL");
    return ok ? 0 : 1;
}

int main(void) {
    int fails = 0;

    /* 1. HostTime monotonicity & conversion */
    Float64 freq = AudioGetHostClockFrequency();
    UInt64 ht0 = AudioGetCurrentHostTime();
    UInt64 ns0 = AudioConvertHostTimeToNanos(ht0);
    usleep(2000);
    UInt64 ht1 = AudioGetCurrentHostTime();
    UInt64 ns1 = AudioConvertHostTimeToNanos(ht1);
    UInt64 rt_ht = AudioConvertNanosToHostTime(ns1);
    UInt64 rt_ns = AudioConvertHostTimeToNanos(rt_ht);
    int64_t rt_err = (int64_t)(rt_ns > ns1 ? rt_ns - ns1 : ns1 - rt_ns);

    bool hosttime_ok = (freq > 0.0 && ht1 > ht0 && ns1 > ns0 &&
                        (ns1 - ns0) >= 1000000ULL && rt_err < 10000);
    printf("hosttime=%s\n", hosttime_ok ? "OK" : "FAIL");
    if (!hosttime_ok) fails++;

    /* 2. Device enumeration & default output device (modern + legacy) */
    AudioObjectPropertyAddress addr_devs = {
        kAudioHardwarePropertyDevices,
        kAudioObjectPropertyScopeGlobal,
        kAudioObjectPropertyElementMain
    };
    Boolean has_devs = AudioObjectHasProperty(kAudioObjectSystemObject, &addr_devs);
    UInt32 devs_size = 0;
    OSStatus st = AudioObjectGetPropertyDataSize(kAudioObjectSystemObject, &addr_devs, 0, NULL, &devs_size);
    UInt32 dev_count = devs_size / sizeof(AudioDeviceID);
    AudioDeviceID *devs = (dev_count > 0) ? (AudioDeviceID *)calloc(dev_count, sizeof(AudioDeviceID)) : NULL;
    if (st == kAudioHardwareNoError && devs) {
        st = AudioObjectGetPropertyData(kAudioObjectSystemObject, &addr_devs, 0, NULL, &devs_size, devs);
    }

    AudioObjectPropertyAddress addr_def_out = {
        kAudioHardwarePropertyDefaultOutputDevice,
        kAudioObjectPropertyScopeGlobal,
        kAudioObjectPropertyElementMain
    };
    AudioDeviceID def_out = kAudioObjectUnknown;
    UInt32 sz = sizeof(def_out);
    OSStatus st_def = AudioObjectGetPropertyData(kAudioObjectSystemObject, &addr_def_out, 0, NULL, &sz, &def_out);

    AudioDeviceID legacy_def_out = kAudioObjectUnknown;
    UInt32 lsz = sizeof(legacy_def_out);
    OSStatus st_leg = AudioHardwareGetProperty(kAudioHardwarePropertyDefaultOutputDevice, &lsz, &legacy_def_out);

    bool def_in_list = false;
    for (UInt32 i = 0; i < dev_count; i++) {
        if (devs[i] == def_out) def_in_list = true;
    }
    free(devs);

    bool enum_ok = (has_devs && st == kAudioHardwareNoError && dev_count >= 1 &&
                    st_def == kAudioHardwareNoError && st_leg == kAudioHardwareNoError &&
                    def_out != kAudioObjectUnknown && def_out == legacy_def_out && def_in_list);
    printf("enum=%s count_ge1=%d legacy_match=%d\n",
           enum_ok ? "OK" : "FAIL", dev_count >= 1 ? 1 : 0,
           (def_out == legacy_def_out) ? 1 : 0);
    if (!enum_ok) fails++;

    if (def_out == kAudioObjectUnknown) {
        printf("RESULT=FAIL fails=%d\n", fails);
        return 1;
    }

    /* 3. ASBD, StreamFormats, StreamConfiguration, PreferredChannelLayout, SafetyOffset, BufferFrameSize */
    AudioObjectPropertyAddress addr_asbd = {
        kAudioDevicePropertyStreamFormat,
        kAudioObjectPropertyScopeOutput,
        kAudioObjectPropertyElementMain
    };
    AudioStreamBasicDescription asbd;
    memset(&asbd, 0, sizeof(asbd));
    sz = sizeof(asbd);
    OSStatus st_asbd = AudioObjectGetPropertyData(def_out, &addr_asbd, 0, NULL, &sz, &asbd);
    bool asbd_ok = (st_asbd == kAudioHardwareNoError &&
                    asbd.mFormatID == kAudioFormatLinearPCM &&
                    (asbd.mFormatFlags & kAudioFormatFlagIsFloat) != 0 &&
                    asbd.mBitsPerChannel == 32 &&
                    asbd.mChannelsPerFrame >= 2 &&
                    asbd.mSampleRate > 0.0);
    printf("asbd=%s lpcm=%d float32=%d stereo_ge2=%d\n",
           asbd_ok ? "OK" : "FAIL",
           asbd.mFormatID == kAudioFormatLinearPCM ? 1 : 0,
           ((asbd.mFormatFlags & kAudioFormatFlagIsFloat) != 0 && asbd.mBitsPerChannel == 32) ? 1 : 0,
           asbd.mChannelsPerFrame >= 2 ? 1 : 0);
    if (!asbd_ok) fails++;

    AudioObjectPropertyAddress addr_fmts = {
        kAudioDevicePropertyStreamFormats,
        kAudioObjectPropertyScopeOutput,
        kAudioObjectPropertyElementMain
    };
    UInt32 fmts_size = 0;
    OSStatus st_fmts = AudioObjectGetPropertyDataSize(def_out, &addr_fmts, 0, NULL, &fmts_size);
    bool fmts_ok = (st_fmts == kAudioHardwareNoError && fmts_size >= sizeof(AudioStreamBasicDescription));
    printf("stream_formats=%s\n", fmts_ok ? "OK" : "FAIL");
    if (!fmts_ok) fails++;

    AudioObjectPropertyAddress addr_cfg = {
        kAudioDevicePropertyStreamConfiguration,
        kAudioObjectPropertyScopeOutput,
        kAudioObjectPropertyElementMain
    };
    UInt32 cfg_size = 0;
    OSStatus st_cfg = AudioObjectGetPropertyDataSize(def_out, &addr_cfg, 0, NULL, &cfg_size);
    UInt32 total_out_ch = 0;
    if (st_cfg == kAudioHardwareNoError && cfg_size >= offsetof(AudioBufferList, mBuffers)) {
        AudioBufferList *abl = (AudioBufferList *)calloc(1, cfg_size);
        if (abl) {
            st_cfg = AudioObjectGetPropertyData(def_out, &addr_cfg, 0, NULL, &cfg_size, abl);
            if (st_cfg == kAudioHardwareNoError) {
                for (UInt32 i = 0; i < abl->mNumberBuffers; i++) {
                    total_out_ch += abl->mBuffers[i].mNumberChannels;
                }
            }
            free(abl);
        }
    }
    bool cfg_ok = (st_cfg == kAudioHardwareNoError && total_out_ch >= 2);
    printf("stream_config=%s\n", cfg_ok ? "OK" : "FAIL");
    if (!cfg_ok) fails++;

    AudioObjectPropertyAddress addr_layout = {
        kAudioDevicePropertyPreferredChannelLayout,
        kAudioObjectPropertyScopeOutput,
        kAudioObjectPropertyElementMain
    };
    UInt32 layout_size = 0;
    OSStatus st_layout = AudioObjectGetPropertyDataSize(def_out, &addr_layout, 0, NULL, &layout_size);
    bool layout_ok = false;
    if (st_layout == kAudioHardwareNoError && layout_size >= offsetof(AudioChannelLayout, mChannelDescriptions)) {
        AudioChannelLayout *acl = (AudioChannelLayout *)calloc(1, layout_size);
        if (acl) {
            st_layout = AudioObjectGetPropertyData(def_out, &addr_layout, 0, NULL, &layout_size, acl);
            layout_ok = (st_layout == kAudioHardwareNoError);
            free(acl);
        }
    }
    printf("channel_layout=%s\n", layout_ok ? "OK" : "FAIL");
    if (!layout_ok) fails++;

    AudioObjectPropertyAddress addr_saft = {
        kAudioDevicePropertySafetyOffset,
        kAudioObjectPropertyScopeOutput,
        kAudioObjectPropertyElementMain
    };
    UInt32 saft = 0;
    sz = sizeof(saft);
    OSStatus st_saft = AudioObjectGetPropertyData(def_out, &addr_saft, 0, NULL, &sz, &saft);
    bool saft_ok = (st_saft == kAudioHardwareNoError);
    printf("safety_offset=%s\n", saft_ok ? "OK" : "FAIL");
    if (!saft_ok) fails++;

    AudioObjectPropertyAddress addr_fsiz = {
        kAudioDevicePropertyBufferFrameSize,
        kAudioObjectPropertyScopeOutput,
        kAudioObjectPropertyElementMain
    };
    UInt32 fsiz = 0, leg_fsiz = 0;
    sz = sizeof(fsiz);
    OSStatus st_fsiz = AudioObjectGetPropertyData(def_out, &addr_fsiz, 0, NULL, &sz, &fsiz);
    lsz = sizeof(leg_fsiz);
    OSStatus st_lfsiz = AudioDeviceGetProperty(def_out, 0, 0, kAudioDevicePropertyBufferFrameSize, &lsz, &leg_fsiz);
    bool fsiz_ok = (st_fsiz == kAudioHardwareNoError && st_lfsiz == kAudioHardwareNoError &&
                    fsiz > 0 && fsiz == leg_fsiz);
    printf("buffer_frames=%s legacy_match=%d\n", fsiz_ok ? "OK" : "FAIL", (fsiz == leg_fsiz) ? 1 : 0);
    if (!fsiz_ok) fails++;

    AudioObjectPropertyAddress addr_wg = {
        kAudioDevicePropertyIOThreadOSWorkgroup,
        kAudioObjectPropertyScopeGlobal,
        kAudioObjectPropertyElementMain
    };
    void *wg = NULL;
    sz = sizeof(wg);
    OSStatus st_wg = AudioObjectGetPropertyData(def_out, &addr_wg, 0, NULL, &sz, &wg);
    bool wg_ok = (st_wg == kAudioHardwareNoError && wg != NULL);
    if (wg && os_release) {
        os_release(wg);
    }
    printf("workgroup=%s\n", wg_ok ? "OK" : "FAIL");
    if (!wg_ok) fails++;

    /* 4. Property listener + SetPropertyData round-trip */
    OSStatus st_addl = AudioObjectAddPropertyListener(def_out, &addr_fsiz, probe_listener, NULL);
    UInt32 new_fsiz = (fsiz == 256U) ? 512U : 256U;
    OSStatus st_set  = AudioObjectSetPropertyData(def_out, &addr_fsiz, 0, NULL, sizeof(new_fsiz), &new_fsiz);
    for (int wait_ms = 0; wait_ms < 500 && atomic_load(&g_listener_hits) < 1; wait_ms += 5) usleep(5000);
    UInt32 check_fsiz = 0;
    sz = sizeof(check_fsiz);
    AudioObjectGetPropertyData(def_out, &addr_fsiz, 0, NULL, &sz, &check_fsiz);
    /* Restore original frame size */
    AudioObjectSetPropertyData(def_out, &addr_fsiz, 0, NULL, sizeof(fsiz), &fsiz);
    OSStatus st_rmvl = AudioObjectRemovePropertyListener(def_out, &addr_fsiz, probe_listener, NULL);
    bool listener_ok = (st_addl == kAudioHardwareNoError && st_set == kAudioHardwareNoError &&
                        check_fsiz == new_fsiz && st_rmvl == kAudioHardwareNoError);
    printf("listener=%s\n", listener_ok ? "OK" : "FAIL");
    if (!listener_ok) fails++;

    /* 5. IOProc execution & timestamp monotonicity */
    probe_io_ctx_t ctx;
    memset(&ctx, 0, sizeof(ctx));
    atomic_init(&ctx.callbacks, 0);
    atomic_init(&ctx.mono_ok, 1);
    atomic_init(&ctx.total_frames, 0);
    ctx.sample_rate = asbd.mSampleRate;

    AudioDeviceIOProcID proc_id = NULL;
    OSStatus st_cr = AudioDeviceCreateIOProcID(def_out, probe_ioproc, &ctx, &proc_id);
    OSStatus st_st = (st_cr == kAudioHardwareNoError) ? AudioDeviceStart(def_out, proc_id) : st_cr;

    if (st_st == kAudioHardwareNoError) {
        for (int wait_ms = 0; wait_ms < 1200; wait_ms += 5) {
            if (atomic_load(&ctx.callbacks) >= TARGET_CALLBACKS) break;
            usleep(5000);
        }
    }

    OSStatus st_sp = (st_st == kAudioHardwareNoError) ? AudioDeviceStop(def_out, proc_id) : kAudioHardwareNoError;
    OSStatus st_ds = (st_cr == kAudioHardwareNoError) ? AudioDeviceDestroyIOProcID(def_out, proc_id) : kAudioHardwareNoError;

    int cbs = atomic_load(&ctx.callbacks);
    bool io_ok = (st_cr == kAudioHardwareNoError && st_st == kAudioHardwareNoError &&
                  st_sp == kAudioHardwareNoError && st_ds == kAudioHardwareNoError &&
                  cbs >= TARGET_CALLBACKS && atomic_load(&ctx.mono_ok) == 1 &&
                  atomic_load(&ctx.total_frames) > 0);
    printf("ioproc=%s callbacks=%d mono=%d\n",
           io_ok ? "OK" : "FAIL", cbs >= TARGET_CALLBACKS ? 1 : 0, atomic_load(&ctx.mono_ok));
    if (!io_ok) fails++;

    /* 6. Optional WAV sink verification (EdenOS EDEN_AUDIO_WAV_OUT) */
    const char *wav_path = getenv("EDEN_AUDIO_WAV_OUT");
    if (wav_path && wav_path[0] != '\0') {
        bool wav_ok = (verify_wav_file(wav_path) == 0);
        printf("wav_sink=%s\n", wav_ok ? "OK" : "FAIL");
        if (!wav_ok) fails++;
    } else {
        printf("wav_sink=SKIP\n");
    }

    printf("RESULT=%s fails=%d\n", fails == 0 ? "PASS" : "FAIL", fails);
    return fails == 0 ? 0 : 1;
}
