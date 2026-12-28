/*
 * SPDX-License-Identifier: MPL-2.0
 * Contributor name: Siddharth Upadhyay
 * Contributor email: siddharthu333@gmail.com
 * Year: 2026
 */
/* Issue #183 AudioToolbox parity probe: AudioServices property get/set. */
#include <AudioToolbox/AudioToolbox.h>
#include <CoreFoundation/CoreFoundation.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>
#include <unistd.h>

static void put32le(unsigned char *p, uint32_t v) {
    p[0] = (unsigned char)v;
    p[1] = (unsigned char)(v >> 8);
    p[2] = (unsigned char)(v >> 16);
    p[3] = (unsigned char)(v >> 24);
}
static void put16le(unsigned char *p, uint16_t v) {
    p[0] = (unsigned char)v;
    p[1] = (unsigned char)(v >> 8);
}

static int write_wav(const char *path) {
    unsigned char h[44];
    memset(h, 0, sizeof(h));
    memcpy(h, "RIFF", 4);
    put32le(h + 4, 36 + 800);
    memcpy(h + 8, "WAVE", 4);
    memcpy(h + 12, "fmt ", 4);
    put32le(h + 16, 16);
    put16le(h + 20, 1);      /* PCM */
    put16le(h + 22, 1);      /* mono */
    put32le(h + 24, 8000);   /* sample rate */
    put32le(h + 28, 8000);   /* byte rate */
    put16le(h + 32, 1);      /* block align */
    put16le(h + 34, 8);      /* bits per sample */
    memcpy(h + 36, "data", 4);
    put32le(h + 40, 800);
    FILE *f = fopen(path, "wb");
    if (!f) return -1;
    int ok = fwrite(h, 1, sizeof(h), f) == sizeof(h);
    unsigned char silence[800];
    memset(silence, 0x80, sizeof(silence));
    if (ok) ok = fwrite(silence, 1, sizeof(silence), f) == sizeof(silence);
    fclose(f);
    return ok ? 0 : -1;
}

int main(void) {
    setbuf(stdout, NULL);
    char wav_path[128];
    snprintf(wav_path, sizeof(wav_path), "/tmp/behistun183-sound-%d.wav", (int)getpid());
    int wav_ok = write_wav(wav_path) == 0;
    CFURLRef url = CFURLCreateFromFileSystemRepresentation(
        NULL, (const UInt8 *)wav_path, (CFIndex)strlen(wav_path), false);
    SystemSoundID sid = 0;
    OSStatus e = url ? AudioServicesCreateSystemSoundID(url, &sid)
                     : kAudioServicesSystemSoundUnspecifiedError;
    printf("CHECK create: e=%d id_pos=%d\n", (int)e, wav_ok && sid != 0);
    if (url) CFRelease(url);
    UInt32 spec = sid, out = 0, io = 4;
    io = 4; out = 99;
    e = AudioServicesGetProperty(kAudioServicesPropertyIsUISound, 4, &spec, &io, &out);
    printf("CHECK get_uisound: e=%d size=%u val=%u\n", (int)e, (unsigned)io, (unsigned)out);
    io = 4; out = 99;
    e = AudioServicesGetProperty(kAudioServicesPropertyCompletePlaybackIfAppDies, 4,
                                 &spec, &io, &out);
    printf("CHECK get_complete: e=%d size=%u val=%u\n", (int)e, (unsigned)io, (unsigned)out);
    UInt32 zero = 0, one = 1;
    e = AudioServicesSetProperty(kAudioServicesPropertyIsUISound, 4, &spec, 4, &zero);
    printf("CHECK set_ui0: e=%d\n", (int)e);
    io = 4; out = 99;
    e = AudioServicesGetProperty(kAudioServicesPropertyIsUISound, 4, &spec, &io, &out);
    printf("CHECK get_ui_after0: e=%d val=%u\n", (int)e, (unsigned)out);
    e = AudioServicesSetProperty(kAudioServicesPropertyIsUISound, 4, &spec, 4, &one);
    printf("CHECK set_ui1: e=%d\n", (int)e);
    e = AudioServicesSetProperty(kAudioServicesPropertyCompletePlaybackIfAppDies, 4,
                                 &spec, 4, &one);
    printf("CHECK set_complete1: e=%d\n", (int)e);
    io = 4; out = 99;
    e = AudioServicesGetProperty(kAudioServicesPropertyCompletePlaybackIfAppDies, 4,
                                 &spec, &io, &out);
    printf("CHECK get_complete_after1: e=%d val=%u\n", (int)e, (unsigned)out);
    io = 2;
    e = AudioServicesGetProperty(kAudioServicesPropertyIsUISound, 4, &spec, &io, NULL);
    printf("CHECK get_null_out: e=%d size=%u\n", (int)e, (unsigned)io);
    io = 2; out = 99;
    e = AudioServicesGetProperty(kAudioServicesPropertyIsUISound, 4, &spec, &io, &out);
    printf("CHECK get_smallbuf: e=%d size=%u val=%u\n", (int)e, (unsigned)io, (unsigned)out);
    e = AudioServicesGetProperty(0x12345678, 4, &spec, &io, &out);
    printf("CHECK get_badprop: e=%d\n", (int)e);
    e = AudioServicesGetProperty(kAudioServicesPropertyIsUISound, 2, &spec, &io, &out);
    printf("CHECK get_badspecsize: e=%d\n", (int)e);
    e = AudioServicesSetProperty(kAudioServicesPropertyIsUISound, 4, &spec, 2, &one);
    printf("CHECK set_baddatasize: e=%d\n", (int)e);
    e = AudioServicesSetProperty(kAudioServicesPropertyIsUISound, 4, &spec, 4, NULL);
    printf("CHECK set_nulldata: e=%d\n", (int)e);
    UInt32 badspec = 0xdeadbeef;
    io = 4; out = 99;
    e = AudioServicesGetProperty(kAudioServicesPropertyIsUISound, 4, &badspec, &io, &out);
    printf("CHECK get_badspec: e=%d\n", (int)e);
    UInt32 sz = 0; Boolean wr = 0;
    e = AudioServicesGetPropertyInfo(kAudioServicesPropertyIsUISound, 4, &spec, &sz, &wr);
    printf("CHECK info: e=%d size=%u wr=%d\n", (int)e, (unsigned)sz, wr ? 1 : 0);
    printf("CHECK dispose: e=%d\n", (int)AudioServicesDisposeSystemSoundID(sid));
    io = 4; out = 99;
    e = AudioServicesGetProperty(kAudioServicesPropertyIsUISound, 4, &spec, &io, &out);
    printf("CHECK get_after_dispose: e=%d\n", (int)e);
    unlink(wav_path);
    printf("FAILS=0\n");
    printf("BEHISTUN-ISSUE183-AUDIOTOOLBOX-DONE\n");
    return 0;
}
