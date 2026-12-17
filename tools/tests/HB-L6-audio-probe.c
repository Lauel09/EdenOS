/* SPDX-License-Identifier: MPL-2.0 */
/*
 * HB-L6-audio-probe.c -- End-to-end hardware audio probe for EdenOS (arm64 + amd64).
 *
 * Exercises:
 *   1. /dev/edenaudio0 hardware info & DMA status (IOAudioFamily + EdenIntelHDA)
 *   2. CoreAudio.framework device enumeration, default output, AudioDeviceCreateIOProcID/Start/Stop
 *   3. AudioToolbox.framework AudioQueueNewOutput 440 Hz PCM sine playback + callback completion
 *   4. Hardware DMA ring progression (play_written_bytes, play_total_bytes, play_lpib, play_irq_count)
 *   5. Clean teardown with zero panics
 *
 * Copyright (C) 2026 Siddharth Upadhyay.
 */

#include <AudioToolbox/AudioToolbox.h>
#include <CoreAudio/CoreAudio.h>
#include <CoreFoundation/CoreFoundation.h>
#include "IOAudioTypes.h"

#include <errno.h>
#include <fcntl.h>
#include <math.h>
#include <pthread.h>
#include <stdatomic.h>
#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/ioctl.h>
#include <unistd.h>

#ifndef M_PI
#define M_PI 3.14159265358979323846
#endif

static _Atomic uint32_t g_ioproc_calls = 0;
static double g_ioproc_phase = 0.0;

static OSStatus ca_sine_ioproc(
    AudioObjectID          inDevice,
    const AudioTimeStamp  *inNow,
    const AudioBufferList *inInputData,
    const AudioTimeStamp  *inInputTime,
    AudioBufferList       *outOutputData,
    const AudioTimeStamp  *inOutputTime,
    void                  *inClientData)
{
    (void)inDevice; (void)inNow; (void)inInputData;
    (void)inInputTime; (void)inOutputTime; (void)inClientData;

    if (outOutputData && outOutputData->mNumberBuffers > 0) {
        AudioBuffer *buf = &outOutputData->mBuffers[0];
        float *samples = (float *)buf->mData;
        UInt32 ch = buf->mNumberChannels ? buf->mNumberChannels : 2;
        UInt32 frames = buf->mDataByteSize / (sizeof(float) * ch);
        const double step = 2.0 * M_PI * 440.0 / 48000.0;
        for (UInt32 f = 0; f < frames; f++) {
            float v = (float)(0.25 * sin(g_ioproc_phase));
            g_ioproc_phase += step;
            for (UInt32 c = 0; c < ch; c++) {
                samples[f * ch + c] = v;
            }
        }
    }
    atomic_fetch_add(&g_ioproc_calls, 1);
    return noErr;
}

typedef struct aq_ctx {
    _Atomic uint32_t completions;
    _Atomic uint32_t target_completions;
    _Atomic bool     stopping;
    double           phase;
} aq_ctx_t;

static void fill_s16_sine(AudioQueueBufferRef buf, double *phase)
{
    int16_t *pcm = (int16_t *)buf->mAudioData;
    UInt32 frames = buf->mAudioDataBytesCapacity / (2 * sizeof(int16_t));
    const double step = 2.0 * M_PI * 440.0 / 48000.0;
    for (UInt32 f = 0; f < frames; f++) {
        int16_t s = (int16_t)(8192.0 * sin(*phase));
        *phase += step;
        pcm[f * 2 + 0] = s;
        pcm[f * 2 + 1] = s;
    }
    buf->mAudioDataByteSize = frames * 2 * sizeof(int16_t);
}

static void aq_output_cb(void *inUserData, AudioQueueRef inAQ, AudioQueueBufferRef inBuffer)
{
    aq_ctx_t *ctx = (aq_ctx_t *)inUserData;
    uint32_t done = atomic_fetch_add(&ctx->completions, 1) + 1;
    if (!atomic_load(&ctx->stopping) && done < atomic_load(&ctx->target_completions) + 3) {
        fill_s16_sine(inBuffer, &ctx->phase);
        (void)AudioQueueEnqueueBuffer(inAQ, inBuffer, 0, NULL);
    }
}

static int query_hw_status(int fd, eden_audio_status_t *st)
{
    memset(st, 0, sizeof(*st));
    if (ioctl(fd, EDEN_AUDIO_IOC_GET_STATUS, st) != 0) {
        fprintf(stderr, "[probe] FAIL: EDEN_AUDIO_IOC_GET_STATUS errno=%d\n", errno);
        return -1;
    }
    return 0;
}

int main(void)
{
    setvbuf(stdout, NULL, _IOLBF, 0);
    setvbuf(stderr, NULL, _IOLBF, 0);

    printf("[probe] HB-L6-audio-probe starting\n");

    /* 1. Direct kernel device check (/dev/edenaudio0) */
    int hwfd = open(EDEN_AUDIO_DEV_PATH, O_RDWR);
    if (hwfd < 0) {
        fprintf(stderr, "[probe] FAIL: open(%s) failed errno=%d (%s)\n",
                EDEN_AUDIO_DEV_PATH, errno, strerror(errno));
        return 1;
    }

    eden_audio_info_t info;
    memset(&info, 0, sizeof(info));
    if (ioctl(hwfd, EDEN_AUDIO_IOC_GET_INFO, &info) != 0) {
        fprintf(stderr, "[probe] FAIL: EDEN_AUDIO_IOC_GET_INFO errno=%d\n", errno);
        close(hwfd);
        return 2;
    }
    printf("[probe] HW: name='%s' mfg='%s' pci=%04x:%04x codec=0x%08x rate=%u ch=%u bits=%u ring=%u caps=0x%x\n",
           info.name, info.manufacturer, info.pci_vendor_id, info.pci_device_id,
           info.codec_vendor_id, info.sample_rate, info.channels,
           info.bits_per_sample, info.buffer_bytes, info.capabilities);

    if (info.pci_vendor_id != 0x8086 || info.buffer_bytes == 0) {
        fprintf(stderr, "[probe] FAIL: unexpected PCI vendor 0x%04x or ring 0\n",
                info.pci_vendor_id);
        close(hwfd);
        return 3;
    }

    eden_audio_status_t st0;
    if (query_hw_status(hwfd, &st0) != 0) {
        close(hwfd);
        return 4;
    }
    printf("[probe] HW baseline: play_written=%llu play_total=%llu lpib=%u irqs=%llu\n",
           (unsigned long long)st0.play_written_bytes,
           (unsigned long long)st0.play_total_bytes,
           st0.play_lpib,
           (unsigned long long)st0.play_irq_count);

    /* 2. CoreAudio device discovery & properties */
    AudioObjectPropertyAddress addr = {
        .mSelector = kAudioHardwarePropertyDevices,
        .mScope    = kAudioObjectPropertyScopeGlobal,
        .mElement  = kAudioObjectPropertyElementMain
    };
    UInt32 propSize = 0;
    OSStatus os = AudioObjectGetPropertyDataSize(kAudioObjectSystemObject, &addr, 0, NULL, &propSize);
    if (os != noErr || propSize < sizeof(AudioDeviceID)) {
        fprintf(stderr, "[probe] FAIL: kAudioHardwarePropertyDevices size err=%d size=%u\n",
                (int)os, (unsigned)propSize);
        close(hwfd);
        return 5;
    }
    UInt32 numDevs = propSize / sizeof(AudioDeviceID);
    AudioDeviceID devs[8];
    if (numDevs > 8) numDevs = 8;
    propSize = numDevs * sizeof(AudioDeviceID);
    os = AudioObjectGetPropertyData(kAudioObjectSystemObject, &addr, 0, NULL, &propSize, devs);
    if (os != noErr || numDevs == 0) {
        fprintf(stderr, "[probe] FAIL: kAudioHardwarePropertyDevices err=%d\n", (int)os);
        close(hwfd);
        return 6;
    }

    AudioDeviceID defOut = kAudioObjectUnknown;
    propSize = sizeof(defOut);
    addr.mSelector = kAudioHardwarePropertyDefaultOutputDevice;
    os = AudioObjectGetPropertyData(kAudioObjectSystemObject, &addr, 0, NULL, &propSize, &defOut);
    if (os != noErr || defOut == kAudioObjectUnknown) {
        fprintf(stderr, "[probe] FAIL: DefaultOutputDevice err=%d id=%u\n",
                (int)os, (unsigned)defOut);
        close(hwfd);
        return 7;
    }

    CFStringRef devName = NULL;
    propSize = sizeof(devName);
    addr.mSelector = kAudioObjectPropertyName;
    os = AudioObjectGetPropertyData(defOut, &addr, 0, NULL, &propSize, &devName);
    char nameBuf[128] = "unknown";
    if (os == noErr && devName) {
        CFStringGetCString(devName, nameBuf, sizeof(nameBuf), kCFStringEncodingUTF8);
        CFRelease(devName);
    }

    Float64 rate = 0.0;
    propSize = sizeof(rate);
    addr.mSelector = kAudioDevicePropertyNominalSampleRate;
    (void)AudioObjectGetPropertyData(defOut, &addr, 0, NULL, &propSize, &rate);
    printf("[probe] CoreAudio: devices=%u defaultOut=%u name='%s' rate=%.0f\n",
           (unsigned)numDevs, (unsigned)defOut, nameBuf, rate);

    /* 3. CoreAudio IOProc playback (440 Hz sine) */
    AudioDeviceIOProcID ioProcID = NULL;
    os = AudioDeviceCreateIOProcID(defOut, ca_sine_ioproc, NULL, &ioProcID);
    if (os != noErr || !ioProcID) {
        fprintf(stderr, "[probe] FAIL: AudioDeviceCreateIOProcID err=%d\n", (int)os);
        close(hwfd);
        return 8;
    }
    os = AudioDeviceStart(defOut, ioProcID);
    if (os != noErr) {
        fprintf(stderr, "[probe] FAIL: AudioDeviceStart err=%d\n", (int)os);
        close(hwfd);
        return 9;
    }
    usleep(180000);
    os = AudioDeviceStop(defOut, ioProcID);
    if (os != noErr) {
        fprintf(stderr, "[probe] FAIL: AudioDeviceStop err=%d\n", (int)os);
        close(hwfd);
        return 10;
    }
    os = AudioDeviceDestroyIOProcID(defOut, ioProcID);
    if (os != noErr) {
        fprintf(stderr, "[probe] FAIL: AudioDeviceDestroyIOProcID err=%d\n", (int)os);
        close(hwfd);
        return 11;
    }

    uint32_t ioCalls = atomic_load(&g_ioproc_calls);
    eden_audio_status_t st1;
    if (query_hw_status(hwfd, &st1) != 0) {
        close(hwfd);
        return 12;
    }
    printf("[probe] CoreAudio IOProc: calls=%u play_written=%llu play_total=%llu lpib=%u irqs=%llu\n",
           ioCalls,
           (unsigned long long)st1.play_written_bytes,
           (unsigned long long)st1.play_total_bytes,
           st1.play_lpib,
           (unsigned long long)st1.play_irq_count);

    if (ioCalls < 2 || st1.play_written_bytes <= st0.play_written_bytes) {
        fprintf(stderr, "[probe] FAIL: CoreAudio IOProc did not advance (calls=%u written=%llu->%llu)\n",
                ioCalls,
                (unsigned long long)st0.play_written_bytes,
                (unsigned long long)st1.play_written_bytes);
        close(hwfd);
        return 13;
    }

    /* 4. AudioToolbox AudioQueue 440 Hz PCM sine playback */
    AudioStreamBasicDescription fmt;
    memset(&fmt, 0, sizeof(fmt));
    fmt.mSampleRate       = 48000.0;
    fmt.mFormatID         = kAudioFormatLinearPCM;
    fmt.mFormatFlags      = kAudioFormatFlagIsSignedInteger | kAudioFormatFlagIsPacked;
    fmt.mBitsPerChannel   = 16;
    fmt.mChannelsPerFrame = 2;
    fmt.mFramesPerPacket  = 1;
    fmt.mBytesPerFrame    = 4;
    fmt.mBytesPerPacket   = 4;

    aq_ctx_t aqCtx;
    atomic_init(&aqCtx.completions, 0);
    atomic_init(&aqCtx.target_completions, 6);
    atomic_init(&aqCtx.stopping, false);
    aqCtx.phase = 0.0;

    AudioQueueRef aq = NULL;
    os = AudioQueueNewOutput(&fmt, aq_output_cb, &aqCtx, NULL, NULL, 0, &aq);
    if (os != noErr || !aq) {
        fprintf(stderr, "[probe] FAIL: AudioQueueNewOutput err=%d\n", (int)os);
        close(hwfd);
        return 14;
    }

    AudioQueueBufferRef bufs[3] = { NULL, NULL, NULL };
    for (int i = 0; i < 3; i++) {
        os = AudioQueueAllocateBuffer(aq, 4096, &bufs[i]);
        if (os != noErr || !bufs[i]) {
            fprintf(stderr, "[probe] FAIL: AudioQueueAllocateBuffer[%d] err=%d\n", i, (int)os);
            close(hwfd);
            return 15;
        }
        fill_s16_sine(bufs[i], &aqCtx.phase);
        os = AudioQueueEnqueueBuffer(aq, bufs[i], 0, NULL);
        if (os != noErr) {
            fprintf(stderr, "[probe] FAIL: AudioQueueEnqueueBuffer[%d] err=%d\n", i, (int)os);
            close(hwfd);
            return 16;
        }
    }

    os = AudioQueueStart(aq, NULL);
    if (os != noErr) {
        fprintf(stderr, "[probe] FAIL: AudioQueueStart err=%d\n", (int)os);
        close(hwfd);
        return 17;
    }

    for (int wait_ms = 0; wait_ms < 2000; wait_ms += 20) {
        if (atomic_load(&aqCtx.completions) >= 6) break;
        usleep(20000);
    }

    atomic_store(&aqCtx.stopping, true);
    os = AudioQueueStop(aq, true);
    if (os != noErr) {
        fprintf(stderr, "[probe] FAIL: AudioQueueStop err=%d\n", (int)os);
        close(hwfd);
        return 18;
    }
    os = AudioQueueDispose(aq, true);
    if (os != noErr) {
        fprintf(stderr, "[probe] FAIL: AudioQueueDispose err=%d\n", (int)os);
        close(hwfd);
        return 19;
    }

    uint32_t aqDone = atomic_load(&aqCtx.completions);
    eden_audio_status_t st2;
    if (query_hw_status(hwfd, &st2) != 0) {
        close(hwfd);
        return 20;
    }
    printf("[probe] AudioQueue: callbacks=%u play_written=%llu play_total=%llu lpib=%u irqs=%llu\n",
           aqDone,
           (unsigned long long)st2.play_written_bytes,
           (unsigned long long)st2.play_total_bytes,
           st2.play_lpib,
           (unsigned long long)st2.play_irq_count);

    if (aqDone < 4) {
        fprintf(stderr, "[probe] FAIL: AudioQueue callbacks too few (%u < 4)\n", aqDone);
        close(hwfd);
        return 21;
    }
    if (st2.play_written_bytes <= st1.play_written_bytes) {
        fprintf(stderr, "[probe] FAIL: AudioQueue did not write to kernel DMA ring\n");
        close(hwfd);
        return 22;
    }
    if (st2.play_total_bytes == 0 && st2.play_lpib == 0) {
        fprintf(stderr, "[probe] FAIL: Intel HDA DMA ring did not progress (total=0 lpib=0)\n");
        close(hwfd);
        return 23;
    }

    /* 5. Brief capture stream check */
    uint32_t capDir = EDEN_AUDIO_DIR_CAPTURE;
    if (ioctl(hwfd, EDEN_AUDIO_IOC_START, &capDir) == 0) {
        usleep(60000);
        uint8_t capBuf[1024];
        ssize_t nread = read(hwfd, capBuf, sizeof(capBuf));
        (void)ioctl(hwfd, EDEN_AUDIO_IOC_STOP, &capDir);
        eden_audio_status_t st3;
        if (query_hw_status(hwfd, &st3) == 0) {
            printf("[probe] Capture: read=%zd cap_total=%llu cap_lpib=%u cap_irqs=%llu\n",
                   nread,
                   (unsigned long long)st3.cap_total_bytes,
                   st3.cap_lpib,
                   (unsigned long long)st3.cap_irq_count);
        }
    }

    close(hwfd);
    printf("HB-L6-AUDIO-PROBE-PASS\n");
    return 0;
}
