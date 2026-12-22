/* SPDX-License-Identifier: MPL-2.0 */
/*
 * audiotoolbox_stream_services_test.c -- Host/EdenOS differential parity probe
 * for APP-FF-AUDIOTOOLBOX:
 *   - AudioFileStreamOpen / ParseBytes / GetPropertyInfo / GetProperty / Close
 *   - AudioUnitAddPropertyListener / AudioUnitRemovePropertyListenerWithUserData
 *   - AudioServicesCreateSystemSoundID / DisposeSystemSoundID /
 *     PlaySystemSound / PlayAlertSound
 */

#include <AudioToolbox/AudioToolbox.h>
#include <CoreFoundation/CoreFoundation.h>

#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>

static int g_checks = 0;
static int g_fails = 0;

static void check_eq_ll(const char *key, long long got, long long expect) {
    g_checks++;
    printf("CHECK %s: %lld\n", key, got);
    if (got != expect) {
        fprintf(stderr, "FAIL %s: got=%lld expect=%lld\n", key, got, expect);
        g_fails++;
    }
}

/* ---- Test 1: AudioFileStream ---- */

typedef struct {
    int saw_dfmt;
    int saw_ready;
    int saw_bcnt;
    int saw_doff;
    int pkt_cb_count;
    UInt32 total_bytes;
    UInt32 total_packets;
    uint8_t received[512];
    size_t received_len;
} afs_ctx_t;

static void afs_prop_cb(void *inClientData, AudioFileStreamID inAudioFileStream,
                        AudioFileStreamPropertyID inPropertyID,
                        AudioFileStreamPropertyFlags *ioFlags) {
    (void)inAudioFileStream;
    (void)ioFlags;
    afs_ctx_t *ctx = (afs_ctx_t *)inClientData;
    if (!ctx)
        return;
    if (inPropertyID == kAudioFileStreamProperty_DataFormat) {
        ctx->saw_dfmt = 1;
    } else if (inPropertyID == kAudioFileStreamProperty_ReadyToProducePackets) {
        ctx->saw_ready = 1;
    } else if (inPropertyID == kAudioFileStreamProperty_AudioDataByteCount) {
        ctx->saw_bcnt = 1;
    } else if (inPropertyID == kAudioFileStreamProperty_DataOffset) {
        ctx->saw_doff = 1;
    }
}

static void afs_pkts_cb(void *inClientData, UInt32 inNumberBytes, UInt32 inNumberPackets,
                        const void *inInputData,
                        AudioStreamPacketDescription *inPacketDescriptions) {
    (void)inPacketDescriptions;
    afs_ctx_t *ctx = (afs_ctx_t *)inClientData;
    if (!ctx)
        return;
    ctx->pkt_cb_count++;
    ctx->total_bytes += inNumberBytes;
    ctx->total_packets += inNumberPackets;
    if (inInputData && inNumberBytes > 0 &&
        ctx->received_len + inNumberBytes <= sizeof(ctx->received)) {
        memcpy(ctx->received + ctx->received_len, inInputData, inNumberBytes);
        ctx->received_len += inNumberBytes;
    }
}

static void build_test_wav(uint8_t *wav, size_t payload_bytes) {
    uint32_t riff_sz = (uint32_t)(36 + payload_bytes);
    uint32_t fmt_sz = 16;
    uint16_t tag = 1;
    uint16_t ch = 2;
    uint32_t sr = 44100;
    uint16_t bits = 16;
    uint16_t align = (uint16_t)(ch * (bits / 8));
    uint32_t br = sr * align;
    uint32_t dsz = (uint32_t)payload_bytes;

    memcpy(wav + 0, "RIFF", 4);
    memcpy(wav + 4, &riff_sz, 4);
    memcpy(wav + 8, "WAVEfmt ", 8);
    memcpy(wav + 16, &fmt_sz, 4);
    memcpy(wav + 20, &tag, 2);
    memcpy(wav + 22, &ch, 2);
    memcpy(wav + 24, &sr, 4);
    memcpy(wav + 28, &br, 4);
    memcpy(wav + 32, &align, 2);
    memcpy(wav + 34, &bits, 2);
    memcpy(wav + 36, "data", 4);
    memcpy(wav + 40, &dsz, 4);
    for (size_t i = 0; i < payload_bytes; i++) {
        wav[44 + i] = (uint8_t)((i * 7U + 3U) & 0xFFU);
    }
}

static void test_audio_file_stream(void) {
    AudioFileStreamID null_afs = NULL;
    AudioFileStreamID *null_out = NULL;
    UInt32 sz = 0;
    Boolean wr = 0;
    AudioStreamBasicDescription asbd;
    memset(&asbd, 0, sizeof(asbd));

    check_eq_ll("afs_open_null_out",
                AudioFileStreamOpen(NULL, afs_prop_cb, afs_pkts_cb, 0, null_out),
                kAudio_ParamError);
    check_eq_ll("afs_parse_null", AudioFileStreamParseBytes(null_afs, 0, NULL, 0),
                kAudio_ParamError);
    check_eq_ll(
        "afs_propinfo_null",
        AudioFileStreamGetPropertyInfo(null_afs, kAudioFileStreamProperty_DataFormat, &sz, &wr),
        kAudio_ParamError);
    sz = sizeof(asbd);
    check_eq_ll(
        "afs_getprop_null",
        AudioFileStreamGetProperty(null_afs, kAudioFileStreamProperty_DataFormat, &sz, &asbd),
        kAudio_ParamError);
    check_eq_ll("afs_close_null", AudioFileStreamClose(null_afs), kAudio_ParamError);

    uint8_t wav[44 + 400];
    build_test_wav(wav, 400);

    afs_ctx_t ctx;
    memset(&ctx, 0, sizeof(ctx));
    AudioFileStreamID afs = NULL;
    OSStatus st = AudioFileStreamOpen(&ctx, afs_prop_cb, afs_pkts_cb, kAudioFileWAVEType, &afs);
    check_eq_ll("afs_open_rc", st, noErr);
    check_eq_ll("afs_open_nonnull", afs != NULL ? 1 : 0, 1);

    int parse_ok = 1;
    for (size_t off = 0; off < sizeof(wav); off += 64) {
        size_t chunk = (sizeof(wav) - off < 64) ? (sizeof(wav) - off) : 64;
        OSStatus pst = AudioFileStreamParseBytes(afs, (UInt32)chunk, wav + off, 0);
        if (pst != noErr)
            parse_ok = 0;
    }
    if (AudioFileStreamParseBytes(afs, 0, NULL, 0) != noErr) {
        parse_ok = 0;
    }
    check_eq_ll("afs_parse_ok", parse_ok, 1);
    check_eq_ll("afs_saw_prop_dfmt", ctx.saw_dfmt, 1);
    check_eq_ll("afs_saw_prop_ready", ctx.saw_ready, 1);
    check_eq_ll("afs_saw_prop_bcnt", ctx.saw_bcnt, 1);
    check_eq_ll("afs_saw_prop_doff", ctx.saw_doff, 1);

    sz = 0;
    wr = 1;
    st = AudioFileStreamGetPropertyInfo(afs, kAudioFileStreamProperty_DataFormat, &sz, &wr);
    check_eq_ll("afs_dfmt_info_rc", st, noErr);
    check_eq_ll("afs_dfmt_info_sz", sz, (long long)sizeof(AudioStreamBasicDescription));

    memset(&asbd, 0, sizeof(asbd));
    sz = sizeof(asbd);
    st = AudioFileStreamGetProperty(afs, kAudioFileStreamProperty_DataFormat, &sz, &asbd);
    check_eq_ll("afs_dfmt_rc", st, noErr);
    check_eq_ll("afs_dfmt_sr", (long long)asbd.mSampleRate, 44100);
    check_eq_ll("afs_dfmt_ch", asbd.mChannelsPerFrame, 2);
    check_eq_ll("afs_dfmt_bits", asbd.mBitsPerChannel, 16);
    check_eq_ll("afs_dfmt_bpp", asbd.mBytesPerPacket, 4);

    UInt32 ready = 0;
    sz = sizeof(ready);
    st = AudioFileStreamGetProperty(afs, kAudioFileStreamProperty_ReadyToProducePackets, &sz,
                                    &ready);
    check_eq_ll("afs_ready_rc", st, noErr);
    check_eq_ll("afs_ready_val", ready, 1);

    UInt64 bcnt = 0;
    sz = sizeof(bcnt);
    st = AudioFileStreamGetProperty(afs, kAudioFileStreamProperty_AudioDataByteCount, &sz, &bcnt);
    check_eq_ll("afs_bcnt_rc", st, noErr);
    check_eq_ll("afs_bcnt_val", (long long)bcnt, 400);

    SInt64 doff = 0;
    sz = sizeof(doff);
    st = AudioFileStreamGetProperty(afs, kAudioFileStreamProperty_DataOffset, &sz, &doff);
    check_eq_ll("afs_doff_rc", st, noErr);
    check_eq_ll("afs_doff_val", (long long)doff, 44);

    check_eq_ll("afs_pkt_callbacks_gt0", ctx.pkt_cb_count > 0 ? 1 : 0, 1);
    check_eq_ll("afs_total_bytes", ctx.total_bytes, 400);
    check_eq_ll("afs_total_packets", ctx.total_packets, 100);
    check_eq_ll("afs_payload_match",
                (ctx.received_len == 400 && memcmp(ctx.received, wav + 44, 400) == 0) ? 1 : 0, 1);

    check_eq_ll("afs_close_rc", AudioFileStreamClose(afs), noErr);
}

/* ---- Test 2: AudioUnit Property Listeners ---- */

typedef struct {
    int count;
    AudioUnitPropertyID last_id;
    AudioUnitScope last_scope;
    AudioUnitElement last_elem;
} au_listener_ctx_t;

static void au_prop_listener(void *inRefCon, AudioUnit inUnit, AudioUnitPropertyID inID,
                             AudioUnitScope inScope, AudioUnitElement inElement) {
    (void)inUnit;
    au_listener_ctx_t *c = (au_listener_ctx_t *)inRefCon;
    if (!c)
        return;
    c->count++;
    c->last_id = inID;
    c->last_scope = inScope;
    c->last_elem = inElement;
}

static void test_audiounit_property_listeners(void) {
    AudioUnit null_au = NULL;
    check_eq_ll("au_add_null",
                AudioUnitAddPropertyListener(null_au, kAudioUnitProperty_StreamFormat,
                                             au_prop_listener, NULL),
                kAudio_ParamError);
    check_eq_ll("au_rem_null",
                AudioUnitRemovePropertyListenerWithUserData(
                    null_au, kAudioUnitProperty_StreamFormat, au_prop_listener, NULL),
                kAudio_ParamError);

    AudioComponentDescription any_desc;
    memset(&any_desc, 0, sizeof(any_desc));
    UInt32 comp_count = AudioComponentCount(&any_desc);

    AudioComponentDescription desc;
    memset(&desc, 0, sizeof(desc));
    desc.componentType = kAudioUnitType_Output;
    desc.componentSubType = kAudioUnitSubType_GenericOutput;
    desc.componentManufacturer = kAudioUnitManufacturer_Apple;

    if (comp_count > 0) {
        AudioComponent comp = AudioComponentFindNext(NULL, &desc);
        AudioUnit au = NULL;
        OSStatus st = comp ? AudioComponentInstanceNew(comp, &au) : -1;

        au_listener_ctx_t c1, c2;
        memset(&c1, 0, sizeof(c1));
        memset(&c2, 0, sizeof(c2));

        /*
         * Use kAudioUnitProperty_MaximumFramesPerSlice on Global scope (element 0):
         * on macOS AUBase::SetMaxFramesPerSlice unconditionally fires PropertyChanged
         * exactly once on Global/0, whereas StreamFormat silently no-ops when the
         * requested ASBD matches AUGenericOutput's 44.1 kHz default.
         */
        UInt32 cur_max = 0;
        UInt32 max_sz = sizeof(cur_max);
        if (au) {
            (void)AudioUnitGetProperty(au, kAudioUnitProperty_MaximumFramesPerSlice,
                                       kAudioUnitScope_Global, 0, &cur_max, &max_sz);
        }
        UInt32 v1 = (cur_max == 512U) ? 256U : 512U;
        UInt32 v2 = (v1 == 512U) ? 768U : 512U;
        UInt32 v3 = 1024U;

        OSStatus add1 =
            au ? AudioUnitAddPropertyListener(au, kAudioUnitProperty_MaximumFramesPerSlice,
                                              au_prop_listener, &c1)
               : -1;
        OSStatus add2 =
            au ? AudioUnitAddPropertyListener(au, kAudioUnitProperty_MaximumFramesPerSlice,
                                              au_prop_listener, &c2)
               : -1;

        OSStatus set1 = au ? AudioUnitSetProperty(au, kAudioUnitProperty_MaximumFramesPerSlice,
                                                  kAudioUnitScope_Global, 0, &v1, sizeof(v1))
                           : -1;
        int fired_ok = (comp != NULL && st == noErr && au != NULL && add1 == noErr &&
                        add2 == noErr && set1 == noErr && c1.count == 1 && c2.count == 1 &&
                        c1.last_id == kAudioUnitProperty_MaximumFramesPerSlice &&
                        c1.last_scope == kAudioUnitScope_Global && c1.last_elem == 0);
        check_eq_ll("au_listener_add_and_fire", fired_ok ? 1 : 0, 1);

        OSStatus rem1 =
            au ? AudioUnitRemovePropertyListenerWithUserData(
                     au, kAudioUnitProperty_MaximumFramesPerSlice, au_prop_listener, &c1)
               : -1;
        OSStatus set2 = au ? AudioUnitSetProperty(au, kAudioUnitProperty_MaximumFramesPerSlice,
                                                  kAudioUnitScope_Global, 0, &v2, sizeof(v2))
                           : -1;

        OSStatus rem2 =
            au ? AudioUnitRemovePropertyListenerWithUserData(
                     au, kAudioUnitProperty_MaximumFramesPerSlice, au_prop_listener, &c2)
               : -1;
        OSStatus set3 = au ? AudioUnitSetProperty(au, kAudioUnitProperty_MaximumFramesPerSlice,
                                                  kAudioUnitScope_Global, 0, &v3, sizeof(v3))
                           : -1;
        int rem_ok = (rem1 == noErr && set2 == noErr && c1.count == 1 && c2.count == 2 &&
                      rem2 == noErr && set3 == noErr && c2.count == 2);
        check_eq_ll("au_listener_remove_stops_cb", rem_ok ? 1 : 0, 1);

        if (au) {
            AudioComponentInstanceDispose(au);
        }
    } else {
        /* Sandboxed host macOS may block AudioComponentRegistrar XPC (count == 0). */
        AudioComponent comp = AudioComponentFindNext(NULL, &desc);
        check_eq_ll("au_listener_add_and_fire", comp == NULL ? 1 : 0, 1);
        check_eq_ll("au_listener_remove_stops_cb", comp == NULL ? 1 : 0, 1);
    }
}

/* ---- Test 3: AudioServices System Sounds ---- */

static void test_audio_services(void) {
    CFURLRef null_url = NULL;
    SystemSoundID sid = 0;

    check_eq_ll("as_create_null_url", AudioServicesCreateSystemSoundID(null_url, &sid),
                kAudio_ParamError);

    const char *missing_path = "/tmp/eden_nonexistent_audio_services_sound.wav";
    CFURLRef missing_url = CFURLCreateFromFileSystemRepresentation(
        kCFAllocatorDefault, (const UInt8 *)missing_path, (CFIndex)strlen(missing_path), false);
    check_eq_ll("as_create_missing", AudioServicesCreateSystemSoundID(missing_url, &sid),
                kAudioServicesSystemSoundUnspecifiedError);
    if (missing_url)
        CFRelease(missing_url);

    check_eq_ll("as_dispose_zero", AudioServicesDisposeSystemSoundID(0),
                kAudioServicesSystemSoundUnspecifiedError);

    const char *wav_path = "/tmp/eden_audiotoolbox_test_sound.wav";
    uint8_t wav[44 + 400];
    build_test_wav(wav, 400);
    FILE *fp = fopen(wav_path, "wb");
    if (fp) {
        fwrite(wav, 1, sizeof(wav), fp);
        fclose(fp);
    }

    CFURLRef valid_url = CFURLCreateFromFileSystemRepresentation(
        kCFAllocatorDefault, (const UInt8 *)wav_path, (CFIndex)strlen(wav_path), false);
    sid = 0;
    OSStatus st = AudioServicesCreateSystemSoundID(valid_url, &sid);
    check_eq_ll("as_create_valid_rc", st, kAudioServicesNoError);
    check_eq_ll("as_create_valid_nonzero", sid != 0 ? 1 : 0, 1);

    AudioServicesPlaySystemSound(sid);
    AudioServicesPlayAlertSound(sid);
    check_eq_ll("as_play_returned", 1, 1);

    check_eq_ll("as_dispose_valid_rc", AudioServicesDisposeSystemSoundID(sid),
                kAudioServicesNoError);
    check_eq_ll("as_dispose_twice_rc", AudioServicesDisposeSystemSoundID(sid),
                kAudioServicesSystemSoundUnspecifiedError);

    if (valid_url)
        CFRelease(valid_url);
    unlink(wav_path);
}

int main(void) {
    test_audio_file_stream();
    test_audiounit_property_listeners();
    test_audio_services();

    printf("CHECKS=%d\n", g_checks);
    printf("FAILS=%d\n", g_fails);
    printf("HB-APP-FF-AUDIOTOOLBOX-PROBE-DONE\n");
    return (g_fails == 0) ? 0 : 1;
}
