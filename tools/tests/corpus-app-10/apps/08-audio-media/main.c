/* SPDX-License-Identifier: MPL-2.0
 * 08-audio-media: Unmodified stock-SDK CoreAudio + AudioToolbox + CoreMedia .app.
 * Probes CoreAudio default output device, runs AudioQueueNewOutput 48kHz stereo
 * 16-bit PCM sine wave playback (with callback verification), and validates
 * CoreMedia CMTime + CMAudioFormatDescription + CMBlockBuffer CRC roundtrip.
 */
#include <AudioToolbox/AudioToolbox.h>
#include <CoreAudio/CoreAudio.h>
#include <CoreFoundation/CoreFoundation.h>
#include <CoreMedia/CoreMedia.h>
#include <math.h>
#include <stdatomic.h>
#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>

#ifndef M_PI
#define M_PI 3.14159265358979323846
#endif

static uint32_t crc32_buf(const uint8_t *data, size_t len) {
    uint32_t crc = 0xFFFFFFFFu;
    for (size_t i = 0; i < len; i++) {
        crc ^= data[i];
        for (int b = 0; b < 8; b++)
            crc = (crc >> 1) ^ (0xEDB88320u & (uint32_t)(-(int32_t)(crc & 1u)));
    }
    return ~crc;
}

typedef struct {
    _Atomic uint32_t callbacks;
    _Atomic bool stopping;
    double phase;
} AQState;

static void fill_sine(AudioQueueBufferRef buf, double *phase) {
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

static void aq_cb(void *userData, AudioQueueRef aq, AudioQueueBufferRef buf) {
    AQState *st = (AQState *)userData;
    uint32_t n = atomic_fetch_add(&st->callbacks, 1) + 1;
    if (!atomic_load(&st->stopping) && n < 5) {
        fill_sine(buf, &st->phase);
        (void)AudioQueueEnqueueBuffer(aq, buf, 0, NULL);
    }
}

int main(void) {
    /* 1. CoreAudio device discovery */
    AudioObjectPropertyAddress addr = {
        .mSelector = kAudioHardwarePropertyDevices,
        .mScope    = kAudioObjectPropertyScopeGlobal,
        .mElement  = kAudioObjectPropertyElementMain,
    };
    UInt32 sz = 0;
    int caOK = 0;
    if (AudioObjectGetPropertyDataSize(kAudioObjectSystemObject, &addr, 0, NULL, &sz) == noErr &&
        sz >= sizeof(AudioDeviceID)) {
        AudioDeviceID defOut = kAudioObjectUnknown;
        UInt32 dsz = sizeof(defOut);
        addr.mSelector = kAudioHardwarePropertyDefaultOutputDevice;
        if (AudioObjectGetPropertyData(kAudioObjectSystemObject, &addr, 0, NULL, &dsz, &defOut) == noErr &&
            defOut != kAudioObjectUnknown) {
            caOK = 1;
        }
    }

    /* 2. AudioToolbox AudioQueue 48kHz stereo PCM playback */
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

    AQState st;
    atomic_init(&st.callbacks, 0);
    atomic_init(&st.stopping, false);
    st.phase = 0.0;

    int aqOK = 0;
    AudioQueueRef aq = NULL;
    if (AudioQueueNewOutput(&fmt, aq_cb, &st, NULL, NULL, 0, &aq) == noErr && aq) {
        AudioQueueBufferRef bufs[3] = {NULL, NULL, NULL};
        int allocOK = 1;
        for (int i = 0; i < 3; i++) {
            if (AudioQueueAllocateBuffer(aq, 4096, &bufs[i]) != noErr || !bufs[i]) {
                allocOK = 0;
                break;
            }
            fill_sine(bufs[i], &st.phase);
            if (AudioQueueEnqueueBuffer(aq, bufs[i], 0, NULL) != noErr) {
                allocOK = 0;
                break;
            }
        }
        if (allocOK && AudioQueueStart(aq, NULL) == noErr) {
            for (int ms = 0; ms < 1500; ms += 20) {
                if (atomic_load(&st.callbacks) >= 3) break;
                usleep(20000);
            }
            atomic_store(&st.stopping, true);
            (void)AudioQueueStop(aq, true);
            if (atomic_load(&st.callbacks) >= 2) aqOK = 1;
        }
        (void)AudioQueueDispose(aq, true);
    }

    /* 3. CoreMedia CMTime + CMAudioFormatDescription + CMBlockBuffer roundtrip */
    int cmOK = 0;
    uint32_t cmCRC = 0;
    CMTime t1 = CMTimeMake(48000, 48000);
    CMTime t2 = CMTimeMake(24000, 48000);
    CMTime sum = CMTimeAdd(t1, t2);
    double secs = CMTimeGetSeconds(sum);

    CMAudioFormatDescriptionRef afd = NULL;
    OSStatus afdErr = CMAudioFormatDescriptionCreate(
        kCFAllocatorDefault, &fmt, 0, NULL, 0, NULL, NULL, &afd);
    const AudioStreamBasicDescription *gotAsbd =
        (afdErr == noErr && afd) ? CMAudioFormatDescriptionGetStreamBasicDescription(afd) : NULL;

    uint8_t payload[64];
    for (size_t i = 0; i < sizeof(payload); i++) payload[i] = (uint8_t)((i * 7 + 13) & 0xFF);
    CMBlockBufferRef bb = NULL;
    if (CMBlockBufferCreateWithMemoryBlock(
            kCFAllocatorDefault, payload, sizeof(payload), kCFAllocatorNull,
            NULL, 0, sizeof(payload), 0, &bb) == kCMBlockBufferNoErr && bb) {
        uint8_t out[64];
        memset(out, 0, sizeof(out));
        if (CMBlockBufferCopyDataBytes(bb, 0, sizeof(out), out) == kCMBlockBufferNoErr &&
            memcmp(payload, out, sizeof(payload)) == 0 &&
            gotAsbd && gotAsbd->mSampleRate == 48000.0 &&
            fabs(secs - 1.5) < 1e-6) {
            cmCRC = crc32_buf(out, sizeof(out));
            cmOK = 1;
        }
        CFRelease(bb);
    }
    if (afd) CFRelease(afd);

    printf("APP_RESULT 08-audio-media ca=%d aq=%d cm=%d cm_crc=0x%08x\n",
           caOK, aqOK, cmOK, cmCRC);
    fflush(stdout);
    return (caOK && aqOK && cmOK) ? 0 : 1;
}
