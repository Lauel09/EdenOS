/* SPDX-License-Identifier: MPL-2.0 */
/*
 * app_shared_audiotoolbox_test.c -- Host/EdenOS differential parity probe
 * for APP-SHARED-AUDIOTOOLBOX-1 (Firefox, VSCodium, VLC):
 *   - AudioConverterNew / Dispose / Reset
 *   - AudioConverterGetPropertyInfo / GetProperty / SetProperty
 *   - AudioConverterConvertBuffer / FillComplexBuffer
 *   - AudioFormatGetPropertyInfo / GetProperty
 */

#include <AudioToolbox/AudioToolbox.h>
#include <CoreAudio/CoreAudio.h>
#include <CoreFoundation/CoreFoundation.h>

#include <math.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static int g_checks = 0;
static int g_fails = 0;

static void check_ll(const char *key, long long got) {
    g_checks++;
    printf("CHECK %s: %lld\n", key, got);
}

static void check_eq_ll(const char *key, long long got, long long expect) {
    g_checks++;
    printf("CHECK %s: %lld\n", key, got);
    if (got != expect) {
        fprintf(stderr, "FAIL %s: got=%lld expect=%lld\n", key, got, expect);
        g_fails++;
    }
}

static void check_str(const char *key, const char *got) {
    g_checks++;
    printf("CHECK %s: %s\n", key, got ? got : "(null)");
}

static AudioStreamBasicDescription make_lpcm_f32(double sr, UInt32 ch, int non_interleaved) {
    AudioStreamBasicDescription fmt;
    memset(&fmt, 0, sizeof(fmt));
    fmt.mSampleRate = sr;
    fmt.mFormatID = kAudioFormatLinearPCM;
    fmt.mFormatFlags = kAudioFormatFlagIsFloat | kAudioFormatFlagIsPacked;
    if (non_interleaved) {
        fmt.mFormatFlags |= kAudioFormatFlagIsNonInterleaved;
    }
    fmt.mFramesPerPacket = 1;
    fmt.mChannelsPerFrame = ch;
    fmt.mBitsPerChannel = 32;
    fmt.mBytesPerFrame = non_interleaved ? 4U : (4U * ch);
    fmt.mBytesPerPacket = fmt.mBytesPerFrame;
    return fmt;
}

static AudioStreamBasicDescription make_lpcm_i16(double sr, UInt32 ch, int non_interleaved) {
    AudioStreamBasicDescription fmt;
    memset(&fmt, 0, sizeof(fmt));
    fmt.mSampleRate = sr;
    fmt.mFormatID = kAudioFormatLinearPCM;
    fmt.mFormatFlags = kAudioFormatFlagIsSignedInteger | kAudioFormatFlagIsPacked;
    if (non_interleaved) {
        fmt.mFormatFlags |= kAudioFormatFlagIsNonInterleaved;
    }
    fmt.mFramesPerPacket = 1;
    fmt.mChannelsPerFrame = ch;
    fmt.mBitsPerChannel = 16;
    fmt.mBytesPerFrame = non_interleaved ? 2U : (2U * ch);
    fmt.mBytesPerPacket = fmt.mBytesPerFrame;
    return fmt;
}

/* ---- Input callback helpers ---- */

typedef struct {
    const void *buf0;
    const void *buf1;
    UInt32 total_frames;
    UInt32 offset_frames;
    UInt32 frame_stride;
    UInt32 channels;
    int non_interleaved;
    int eof_calls;
} pcm_feed_ctx_t;

static OSStatus pcm_feed_proc(AudioConverterRef inAudioConverter, UInt32 *ioNumberDataPackets,
                              AudioBufferList *ioData,
                              AudioStreamPacketDescription **outDataPacketDescription,
                              void *inUserData) {
    (void)inAudioConverter;
    (void)outDataPacketDescription;
    pcm_feed_ctx_t *ctx = (pcm_feed_ctx_t *)inUserData;
    if (ctx->offset_frames >= ctx->total_frames) {
        ctx->eof_calls++;
        *ioNumberDataPackets = 0;
        for (UInt32 i = 0; i < ioData->mNumberBuffers; i++) {
            ioData->mBuffers[i].mData = NULL;
            ioData->mBuffers[i].mDataByteSize = 0;
        }
        return noErr;
    }
    UInt32 avail = ctx->total_frames - ctx->offset_frames;
    UInt32 give = (*ioNumberDataPackets < avail) ? *ioNumberDataPackets : avail;
    *ioNumberDataPackets = give;
    if (ctx->non_interleaved) {
        ioData->mBuffers[0].mNumberChannels = 1;
        ioData->mBuffers[0].mData =
            (uint8_t *)ctx->buf0 + (size_t)ctx->offset_frames * ctx->frame_stride;
        ioData->mBuffers[0].mDataByteSize = give * ctx->frame_stride;
        if (ctx->channels >= 2 && ioData->mNumberBuffers >= 2) {
            ioData->mBuffers[1].mNumberChannels = 1;
            ioData->mBuffers[1].mData =
                (uint8_t *)ctx->buf1 + (size_t)ctx->offset_frames * ctx->frame_stride;
            ioData->mBuffers[1].mDataByteSize = give * ctx->frame_stride;
        }
    } else {
        ioData->mBuffers[0].mNumberChannels = ctx->channels;
        ioData->mBuffers[0].mData =
            (uint8_t *)ctx->buf0 + (size_t)ctx->offset_frames * ctx->frame_stride;
        ioData->mBuffers[0].mDataByteSize = give * ctx->frame_stride;
    }
    ctx->offset_frames += give;
    return noErr;
}

/* ---- Test 1: Error handling & unsupported formats ---- */

static void test_converter_errors(void) {
    AudioStreamBasicDescription f32 = make_lpcm_f32(48000.0, 2, 0);
    AudioConverterRef null_ac = NULL;
    AudioConverterRef conv = NULL;
    UInt32 sz = 0;
    Boolean wr = 0;
    UInt32 val = 0;

    check_eq_ll("ac_dispose_null", AudioConverterDispose(null_ac), kAudio_ParamError);
    check_eq_ll("ac_reset_null", AudioConverterReset(null_ac), kAudio_ParamError);
    check_eq_ll("ac_getpropinfo_null",
                AudioConverterGetPropertyInfo(null_ac, kAudioConverterCurrentInputStreamDescription,
                                              &sz, &wr),
                kAudio_ParamError);
    sz = sizeof(val);
    check_eq_ll(
        "ac_getprop_null_ref",
        AudioConverterGetProperty(null_ac, kAudioConverterSampleRateConverterQuality, &sz, &val),
        kAudio_ParamError);
    check_eq_ll("ac_setprop_null_ref",
                AudioConverterSetProperty(null_ac, kAudioConverterSampleRateConverterQuality,
                                          sizeof(val), &val),
                kAudio_ParamError);

    UInt32 out_sz = 16;
    uint8_t dummy_in[16] = {0};
    uint8_t dummy_out[16] = {0};
    check_eq_ll(
        "ac_convertbuf_null_ref",
        AudioConverterConvertBuffer(null_ac, sizeof(dummy_in), dummy_in, &out_sz, dummy_out),
        kAudio_ParamError);

    UInt32 pkts = 4;
    AudioBufferList abl;
    abl.mNumberBuffers = 1;
    abl.mBuffers[0].mNumberChannels = 2;
    abl.mBuffers[0].mDataByteSize = sizeof(dummy_out);
    abl.mBuffers[0].mData = dummy_out;
    check_eq_ll("ac_fillcomplex_null_ref",
                AudioConverterFillComplexBuffer(null_ac, pcm_feed_proc, NULL, &pkts, &abl, NULL),
                kAudio_ParamError);

    /* Unsupported format pair */
    AudioStreamBasicDescription bogus;
    memset(&bogus, 0, sizeof(bogus));
    bogus.mSampleRate = 48000.0;
    bogus.mFormatID = 'ZZZZ';
    bogus.mChannelsPerFrame = 2;
    check_eq_ll("ac_new_unsupported_fmt", AudioConverterNew(&bogus, &f32, &conv),
                kAudioConverterErr_FormatNotSupported);
    check_eq_ll("ac_new_unsupported_dst", AudioConverterNew(&f32, &bogus, &conv),
                kAudioConverterErr_FormatNotSupported);
}

/* ---- Test 2: Float32 <-> Int16 via ConvertBuffer & FillComplexBuffer ---- */

static void test_f32_i16_conversions(void) {
    AudioStreamBasicDescription f32 = make_lpcm_f32(48000.0, 2, 0);
    AudioStreamBasicDescription i16 = make_lpcm_i16(48000.0, 2, 0);

    AudioConverterRef c_f2i = NULL;
    check_eq_ll("f2i_new", AudioConverterNew(&f32, &i16, &c_f2i), noErr);

    /* Float32 -> Int16 via AudioConverterConvertBuffer */
    float in_f[8] = {0.0f, 0.5f, -0.5f, 0.25f, -0.25f, 0.75f, -0.75f, -1.0f};
    int16_t out_i[8] = {0};
    UInt32 out_bytes = sizeof(out_i);
    OSStatus st = AudioConverterConvertBuffer(c_f2i, sizeof(in_f), in_f, &out_bytes, out_i);
    check_eq_ll("f2i_convbuf_rc", st, noErr);
    check_eq_ll("f2i_convbuf_bytes", out_bytes, (long long)sizeof(out_i));
    /* Tolerance +/- 1 LSB for rounding differences */
    int f2i_ok = (abs(out_i[0] - 0) <= 1) && (abs(out_i[1] - 16384) <= 1) &&
                 (abs(out_i[2] - (-16384)) <= 1) && (abs(out_i[3] - 8192) <= 1) &&
                 (abs(out_i[4] - (-8192)) <= 1) && (abs(out_i[5] - 24576) <= 1) &&
                 (abs(out_i[6] - (-24576)) <= 1) && (abs(out_i[7] - (-32768)) <= 1);
    check_eq_ll("f2i_convbuf_vals_ok", f2i_ok, 1);

    /* Int16 -> Float32 via AudioConverterFillComplexBuffer */
    AudioConverterRef c_i2f = NULL;
    check_eq_ll("i2f_new", AudioConverterNew(&i16, &f32, &c_i2f), noErr);

    int16_t src_i[8] = {0, 16384, -16384, 8192, -8192, 24576, -24576, -32768};
    float dst_f[8] = {0};
    pcm_feed_ctx_t feed = {src_i, NULL, 4, 0, i16.mBytesPerFrame, 2, 0, 0};
    AudioBufferList out_abl;
    out_abl.mNumberBuffers = 1;
    out_abl.mBuffers[0].mNumberChannels = 2;
    out_abl.mBuffers[0].mDataByteSize = sizeof(dst_f);
    out_abl.mBuffers[0].mData = dst_f;
    UInt32 out_pkts = 4;
    st = AudioConverterFillComplexBuffer(c_i2f, pcm_feed_proc, &feed, &out_pkts, &out_abl, NULL);
    check_eq_ll("i2f_fill_rc", st, noErr);
    check_eq_ll("i2f_fill_pkts", out_pkts, 4);
    check_eq_ll("i2f_fill_bytes", out_abl.mBuffers[0].mDataByteSize, (long long)sizeof(dst_f));
    int i2f_ok = (fabsf(dst_f[0] - 0.0f) < 1e-4f) && (fabsf(dst_f[1] - 0.5f) < 1e-4f) &&
                 (fabsf(dst_f[2] - (-0.5f)) < 1e-4f) && (fabsf(dst_f[3] - 0.25f) < 1e-4f) &&
                 (fabsf(dst_f[4] - (-0.25f)) < 1e-4f) && (fabsf(dst_f[5] - 0.75f) < 1e-4f) &&
                 (fabsf(dst_f[6] - (-0.75f)) < 1e-4f) && (fabsf(dst_f[7] - (-1.0f)) < 1e-4f);
    check_eq_ll("i2f_fill_vals_ok", i2f_ok, 1);

    /* EOF / zero-packet callback termination */
    out_pkts = 4;
    out_abl.mBuffers[0].mDataByteSize = sizeof(dst_f);
    st = AudioConverterFillComplexBuffer(c_i2f, pcm_feed_proc, &feed, &out_pkts, &out_abl, NULL);
    check_eq_ll("i2f_eof_rc", st, noErr);
    check_eq_ll("i2f_eof_pkts", out_pkts, 0);
    check_eq_ll("i2f_eof_cb_called", feed.eof_calls >= 1 ? 1 : 0, 1);

    check_eq_ll("f2i_dispose", AudioConverterDispose(c_f2i), noErr);
    check_eq_ll("i2f_dispose", AudioConverterDispose(c_i2f), noErr);
}

/* ---- Test 3: Interleaved <-> Non-Interleaved ---- */

static void test_interleaved_noninterleaved(void) {
    AudioStreamBasicDescription inter = make_lpcm_f32(48000.0, 2, 0);
    AudioStreamBasicDescription nonint = make_lpcm_f32(48000.0, 2, 1);

    /* Interleaved -> Non-Interleaved */
    AudioConverterRef c_i2n = NULL;
    check_eq_ll("i2n_new", AudioConverterNew(&inter, &nonint, &c_i2n), noErr);

    float in_inter[8] = {0.1f, -0.1f, 0.2f, -0.2f, 0.3f, -0.3f, 0.4f, -0.4f};
    float out_l[4] = {0}, out_r[4] = {0};
    pcm_feed_ctx_t feed1 = {in_inter, NULL, 4, 0, inter.mBytesPerFrame, 2, 0, 0};

    struct {
        UInt32 mNumberBuffers;
        AudioBuffer mBuffers[2];
    } abl2;
    abl2.mNumberBuffers = 2;
    abl2.mBuffers[0].mNumberChannels = 1;
    abl2.mBuffers[0].mDataByteSize = sizeof(out_l);
    abl2.mBuffers[0].mData = out_l;
    abl2.mBuffers[1].mNumberChannels = 1;
    abl2.mBuffers[1].mDataByteSize = sizeof(out_r);
    abl2.mBuffers[1].mData = out_r;

    UInt32 pkts = 4;
    OSStatus st = AudioConverterFillComplexBuffer(c_i2n, pcm_feed_proc, &feed1, &pkts,
                                                  (AudioBufferList *)&abl2, NULL);
    check_eq_ll("i2n_rc", st, noErr);
    check_eq_ll("i2n_pkts", pkts, 4);
    check_eq_ll("i2n_buf0_bytes", abl2.mBuffers[0].mDataByteSize, 16);
    check_eq_ll("i2n_buf1_bytes", abl2.mBuffers[1].mDataByteSize, 16);
    int i2n_ok = (fabsf(out_l[0] - 0.1f) < 1e-5f) && (fabsf(out_l[3] - 0.4f) < 1e-5f) &&
                 (fabsf(out_r[0] - (-0.1f)) < 1e-5f) && (fabsf(out_r[3] - (-0.4f)) < 1e-5f);
    check_eq_ll("i2n_vals_ok", i2n_ok, 1);
    check_eq_ll("i2n_dispose", AudioConverterDispose(c_i2n), noErr);

    /* Non-Interleaved -> Interleaved */
    AudioConverterRef c_n2i = NULL;
    check_eq_ll("n2i_new", AudioConverterNew(&nonint, &inter, &c_n2i), noErr);

    float out_inter[8] = {0};
    pcm_feed_ctx_t feed2 = {out_l, out_r, 4, 0, nonint.mBytesPerFrame, 2, 1, 0};
    AudioBufferList abl1;
    abl1.mNumberBuffers = 1;
    abl1.mBuffers[0].mNumberChannels = 2;
    abl1.mBuffers[0].mDataByteSize = sizeof(out_inter);
    abl1.mBuffers[0].mData = out_inter;
    pkts = 4;
    st = AudioConverterFillComplexBuffer(c_n2i, pcm_feed_proc, &feed2, &pkts, &abl1, NULL);
    check_eq_ll("n2i_rc", st, noErr);
    check_eq_ll("n2i_pkts", pkts, 4);
    check_eq_ll("n2i_bytes", abl1.mBuffers[0].mDataByteSize, 32);
    int n2i_ok = 1;
    for (int i = 0; i < 8; i++) {
        if (fabsf(out_inter[i] - in_inter[i]) > 1e-5f)
            n2i_ok = 0;
    }
    check_eq_ll("n2i_vals_ok", n2i_ok, 1);
    check_eq_ll("n2i_dispose", AudioConverterDispose(c_n2i), noErr);
}

/* ---- Test 4: Mono <-> Stereo & Channel Map ---- */

static void test_channel_map(void) {
    AudioStreamBasicDescription mono = make_lpcm_f32(48000.0, 1, 0);
    AudioStreamBasicDescription stereo = make_lpcm_f32(48000.0, 2, 0);

    /* Mono -> Stereo with channel map [0, 0] */
    AudioConverterRef c_m2s = NULL;
    check_eq_ll("m2s_new", AudioConverterNew(&mono, &stereo, &c_m2s), noErr);

    SInt32 cmap_dup[2] = {0, 0};
    check_eq_ll(
        "m2s_set_cmap",
        AudioConverterSetProperty(c_m2s, kAudioConverterChannelMap, sizeof(cmap_dup), cmap_dup),
        noErr);
    SInt32 cmap_read[2] = {-9, -9};
    UInt32 cmap_sz = sizeof(cmap_read);
    check_eq_ll("m2s_get_cmap",
                AudioConverterGetProperty(c_m2s, kAudioConverterChannelMap, &cmap_sz, cmap_read),
                noErr);
    check_eq_ll("m2s_get_cmap_sz", cmap_sz, (long long)sizeof(cmap_read));
    check_eq_ll("m2s_get_cmap_0", cmap_read[0], 0);
    check_eq_ll("m2s_get_cmap_1", cmap_read[1], 0);

    float in_m[4] = {0.25f, -0.5f, 0.75f, 1.0f};
    float out_s[8] = {0};
    UInt32 out_sz = sizeof(out_s);
    check_eq_ll("m2s_conv", AudioConverterConvertBuffer(c_m2s, sizeof(in_m), in_m, &out_sz, out_s),
                noErr);
    check_eq_ll("m2s_conv_bytes", out_sz, 32);
    int m2s_ok = (fabsf(out_s[0] - 0.25f) < 1e-5f) && (fabsf(out_s[1] - 0.25f) < 1e-5f) &&
                 (fabsf(out_s[2] - (-0.5f)) < 1e-5f) && (fabsf(out_s[3] - (-0.5f)) < 1e-5f) &&
                 (fabsf(out_s[6] - 1.0f) < 1e-5f) && (fabsf(out_s[7] - 1.0f) < 1e-5f);
    check_eq_ll("m2s_vals_ok", m2s_ok, 1);
    check_eq_ll("m2s_dispose", AudioConverterDispose(c_m2s), noErr);

    /* Stereo -> Stereo with swapped + silenced channel map [1, -1] */
    AudioConverterRef c_swap = NULL;
    check_eq_ll("swap_new", AudioConverterNew(&stereo, &stereo, &c_swap), noErr);
    SInt32 cmap_swap[2] = {1, -1};
    check_eq_ll(
        "swap_set_cmap",
        AudioConverterSetProperty(c_swap, kAudioConverterChannelMap, sizeof(cmap_swap), cmap_swap),
        noErr);
    float in_s[4] = {0.2f, 0.8f, -0.3f, -0.9f};
    float out_sw[4] = {0};
    out_sz = sizeof(out_sw);
    check_eq_ll("swap_conv",
                AudioConverterConvertBuffer(c_swap, sizeof(in_s), in_s, &out_sz, out_sw), noErr);
    int swap_ok = (fabsf(out_sw[0] - 0.8f) < 1e-5f) && (fabsf(out_sw[1] - 0.0f) < 1e-5f) &&
                  (fabsf(out_sw[2] - (-0.9f)) < 1e-5f) && (fabsf(out_sw[3] - 0.0f) < 1e-5f);
    check_eq_ll("swap_vals_ok", swap_ok, 1);
    check_eq_ll("swap_dispose", AudioConverterDispose(c_swap), noErr);

    /* Stereo -> Mono via channel map [0] */
    AudioConverterRef c_s2m = NULL;
    check_eq_ll("s2m_new", AudioConverterNew(&stereo, &mono, &c_s2m), noErr);
    SInt32 cmap_left[1] = {0};
    check_eq_ll(
        "s2m_set_cmap",
        AudioConverterSetProperty(c_s2m, kAudioConverterChannelMap, sizeof(cmap_left), cmap_left),
        noErr);
    float out_m[2] = {0};
    out_sz = sizeof(out_m);
    check_eq_ll("s2m_conv", AudioConverterConvertBuffer(c_s2m, sizeof(in_s), in_s, &out_sz, out_m),
                noErr);
    int s2m_ok = (fabsf(out_m[0] - 0.2f) < 1e-5f) && (fabsf(out_m[1] - (-0.3f)) < 1e-5f);
    check_eq_ll("s2m_vals_ok", s2m_ok, 1);
    check_eq_ll("s2m_dispose", AudioConverterDispose(c_s2m), noErr);
}

/* ---- Test 5: Sample-rate resampling (44.1 kHz -> 48 kHz) & AudioConverterReset ---- */

static void test_resampling_and_reset(void) {
    AudioStreamBasicDescription src_fmt = make_lpcm_f32(44100.0, 1, 0);
    AudioStreamBasicDescription dst_fmt = make_lpcm_f32(48000.0, 1, 0);

    AudioConverterRef ac = NULL;
    check_eq_ll("src_new", AudioConverterNew(&src_fmt, &dst_fmt, &ac), noErr);

    /* Generate 4410 frames (0.1s) of 440 Hz sine wave */
    const UInt32 in_frames = 4410;
    float *in_buf = (float *)calloc(in_frames, sizeof(float));
    const UInt32 out_cap = 6000;
    float *out_buf = (float *)calloc(out_cap, sizeof(float));
    float *out_buf2 = (float *)calloc(out_cap, sizeof(float));
    if (!in_buf || !out_buf || !out_buf2) {
        free(in_buf);
        free(out_buf);
        free(out_buf2);
        AudioConverterDispose(ac);
        check_eq_ll("src_alloc_ok", 0, 1);
        return;
    }
    for (UInt32 i = 0; i < in_frames; i++) {
        in_buf[i] = 0.5f * sinf(2.0f * 3.14159265358979323846f * 440.0f * (float)i / 44100.0f);
    }

    pcm_feed_ctx_t feed = {in_buf, NULL, in_frames, 0, src_fmt.mBytesPerFrame, 1, 0, 0};

    UInt32 total_out = 0;
    while (total_out < out_cap) {
        UInt32 want = 512;
        if (total_out + want > out_cap)
            want = out_cap - total_out;
        AudioBufferList abl;
        abl.mNumberBuffers = 1;
        abl.mBuffers[0].mNumberChannels = 1;
        abl.mBuffers[0].mDataByteSize = want * sizeof(float);
        abl.mBuffers[0].mData = out_buf + total_out;
        OSStatus st = AudioConverterFillComplexBuffer(ac, pcm_feed_proc, &feed, &want, &abl, NULL);
        if (st != noErr || want == 0)
            break;
        total_out += want;
    }

    /* Expected output is ~4800 frames (4410 * 48000 / 44100 = 4800); allow filter tail/latency margin */
    int count_ok = (total_out >= 4600 && total_out <= 5000);
    check_eq_ll("src_out_count_ok", count_ok, 1);

    /* Check RMS energy in steady-state middle region [500..4000) is close to 0.5 / sqrt(2) ~= 0.3536 */
    double sum_sq = 0.0;
    UInt32 n_eval = 0;
    for (UInt32 i = 500; i < 4000 && i < total_out; i++) {
        sum_sq += (double)out_buf[i] * (double)out_buf[i];
        n_eval++;
    }
    double rms = (n_eval > 0) ? sqrt(sum_sq / (double)n_eval) : 0.0;
    int rms_ok = (rms > 0.30 && rms < 0.40);
    check_eq_ll("src_rms_ok", rms_ok, 1);

    /* Reset converter and re-run on identical input -> should produce identical output */
    check_eq_ll("src_reset_rc", AudioConverterReset(ac), noErr);

    pcm_feed_ctx_t feed2 = {in_buf, NULL, in_frames, 0, src_fmt.mBytesPerFrame, 1, 0, 0};
    UInt32 total_out2 = 0;
    while (total_out2 < out_cap) {
        UInt32 want = 512;
        if (total_out2 + want > out_cap)
            want = out_cap - total_out2;
        AudioBufferList abl;
        abl.mNumberBuffers = 1;
        abl.mBuffers[0].mNumberChannels = 1;
        abl.mBuffers[0].mDataByteSize = want * sizeof(float);
        abl.mBuffers[0].mData = out_buf2 + total_out2;
        OSStatus st = AudioConverterFillComplexBuffer(ac, pcm_feed_proc, &feed2, &want, &abl, NULL);
        if (st != noErr || want == 0)
            break;
        total_out2 += want;
    }
    check_eq_ll("src_reset_same_count", total_out2 == total_out ? 1 : 0, 1);
    int reset_match = (total_out2 == total_out);
    for (UInt32 i = 0; i < total_out && reset_match; i++) {
        if (fabsf(out_buf[i] - out_buf2[i]) > 1e-5f)
            reset_match = 0;
    }
    check_eq_ll("src_reset_deterministic", reset_match, 1);

    free(in_buf);
    free(out_buf);
    free(out_buf2);
    check_eq_ll("src_dispose", AudioConverterDispose(ac), noErr);
}

/* ---- Test 6: AudioConverter Properties ---- */

static void test_converter_properties(void) {
    AudioStreamBasicDescription src_fmt = make_lpcm_f32(44100.0, 2, 0);
    AudioStreamBasicDescription dst_fmt = make_lpcm_i16(48000.0, 2, 0);
    AudioConverterRef ac = NULL;
    check_eq_ll("prop_new", AudioConverterNew(&src_fmt, &dst_fmt, &ac), noErr);

    UInt32 sz = 0;
    Boolean wr = 0;

    /* CurrentInputStreamDescription */
    check_eq_ll(
        "prop_acid_info_rc",
        AudioConverterGetPropertyInfo(ac, kAudioConverterCurrentInputStreamDescription, &sz, &wr),
        noErr);
    check_eq_ll("prop_acid_info_sz", sz, (long long)sizeof(AudioStreamBasicDescription));
    check_ll("prop_acid_info_wr", wr ? 1 : 0);

    AudioStreamBasicDescription got_src;
    memset(&got_src, 0, sizeof(got_src));
    sz = sizeof(got_src);
    check_eq_ll(
        "prop_acid_get_rc",
        AudioConverterGetProperty(ac, kAudioConverterCurrentInputStreamDescription, &sz, &got_src),
        noErr);
    check_eq_ll("prop_acid_sr", (long long)got_src.mSampleRate, 44100);
    check_eq_ll("prop_acid_ch", got_src.mChannelsPerFrame, 2);
    check_eq_ll("prop_acid_bits", got_src.mBitsPerChannel, 32);

    /* CurrentOutputStreamDescription */
    check_eq_ll(
        "prop_acod_info_rc",
        AudioConverterGetPropertyInfo(ac, kAudioConverterCurrentOutputStreamDescription, &sz, &wr),
        noErr);
    check_eq_ll("prop_acod_info_sz", sz, (long long)sizeof(AudioStreamBasicDescription));
    check_ll("prop_acod_info_wr", wr ? 1 : 0);

    AudioStreamBasicDescription got_dst;
    memset(&got_dst, 0, sizeof(got_dst));
    sz = sizeof(got_dst);
    check_eq_ll(
        "prop_acod_get_rc",
        AudioConverterGetProperty(ac, kAudioConverterCurrentOutputStreamDescription, &sz, &got_dst),
        noErr);
    check_eq_ll("prop_acod_sr", (long long)got_dst.mSampleRate, 48000);
    check_eq_ll("prop_acod_ch", got_dst.mChannelsPerFrame, 2);
    check_eq_ll("prop_acod_bits", got_dst.mBitsPerChannel, 16);

    /* MaximumOutputPacketSize */
    check_eq_ll(
        "prop_xops_info_rc",
        AudioConverterGetPropertyInfo(ac, kAudioConverterPropertyMaximumOutputPacketSize, &sz, &wr),
        noErr);
    check_eq_ll("prop_xops_info_sz", sz, (long long)sizeof(UInt32));
    check_ll("prop_xops_info_wr", wr ? 1 : 0);

    UInt32 max_pkt = 0;
    sz = sizeof(max_pkt);
    check_eq_ll("prop_xops_get_rc",
                AudioConverterGetProperty(ac, kAudioConverterPropertyMaximumOutputPacketSize, &sz,
                                          &max_pkt),
                noErr);
    check_eq_ll("prop_xops_val", max_pkt, 4);

    /* SampleRateConverterQuality */
    check_eq_ll(
        "prop_srcq_info_rc",
        AudioConverterGetPropertyInfo(ac, kAudioConverterSampleRateConverterQuality, &sz, &wr),
        noErr);
    check_eq_ll("prop_srcq_info_sz", sz, (long long)sizeof(UInt32));
    check_ll("prop_srcq_info_wr", wr ? 1 : 0);

    UInt32 srcq_def = 0;
    sz = sizeof(srcq_def);
    check_eq_ll(
        "prop_srcq_get_def_rc",
        AudioConverterGetProperty(ac, kAudioConverterSampleRateConverterQuality, &sz, &srcq_def),
        noErr);
    check_ll("prop_srcq_def_val", srcq_def);

    UInt32 srcq_hi = kAudioConverterQuality_High;
    check_eq_ll("prop_srcq_set_rc",
                AudioConverterSetProperty(ac, kAudioConverterSampleRateConverterQuality,
                                          sizeof(srcq_hi), &srcq_hi),
                noErr);
    UInt32 srcq_got = 0;
    sz = sizeof(srcq_got);
    check_eq_ll(
        "prop_srcq_get_hi_rc",
        AudioConverterGetProperty(ac, kAudioConverterSampleRateConverterQuality, &sz, &srcq_got),
        noErr);
    check_eq_ll("prop_srcq_hi_val", srcq_got, kAudioConverterQuality_High);

    /* ChannelMap default info & get */
    sz = 0;
    wr = 0;
    check_eq_ll("prop_chmp_info_rc",
                AudioConverterGetPropertyInfo(ac, kAudioConverterChannelMap, &sz, &wr), noErr);
    check_ll("prop_chmp_info_sz", sz);
    check_ll("prop_chmp_info_wr", wr ? 1 : 0);

    SInt32 cmap_def[2] = {-9, -9};
    sz = sizeof(cmap_def);
    check_eq_ll("prop_chmp_get_def_rc",
                AudioConverterGetProperty(ac, kAudioConverterChannelMap, &sz, cmap_def), noErr);
    check_ll("prop_chmp_get_def_sz", sz);
    check_ll("prop_chmp_def_0", cmap_def[0]);
    check_ll("prop_chmp_def_1", cmap_def[1]);

    /* Buffer-too-small, unknown property, wrong set size */
    const AudioConverterPropertyID unknown_prop = 0x78787878U;
    UInt32 small_sz = 2;
    check_eq_ll("prop_get_small_buf",
                AudioConverterGetProperty(ac, kAudioConverterCurrentInputStreamDescription,
                                          &small_sz, &got_src),
                kAudioConverterErr_BadPropertySizeError);
    check_eq_ll("prop_info_unknown", AudioConverterGetPropertyInfo(ac, unknown_prop, &sz, &wr),
                kAudioConverterErr_PropertyNotSupported);
    check_eq_ll("prop_get_unknown", AudioConverterGetProperty(ac, unknown_prop, &sz, &max_pkt),
                kAudioConverterErr_PropertyNotSupported);
    check_eq_ll("prop_set_unknown",
                AudioConverterSetProperty(ac, unknown_prop, sizeof(max_pkt), &max_pkt),
                kAudioConverterErr_PropertyNotSupported);
    check_eq_ll(
        "prop_set_small_srcq",
        AudioConverterSetProperty(ac, kAudioConverterSampleRateConverterQuality, 2, &srcq_hi),
        kAudioConverterErr_BadPropertySizeError);
    SInt32 bad_cmap[3] = {0, 1, 0};
    check_eq_ll(
        "prop_set_bad_chmp",
        AudioConverterSetProperty(ac, kAudioConverterChannelMap, sizeof(bad_cmap), bad_cmap),
        kAudioConverterErr_BadPropertySizeError);

    /* NULL pointer checks with valid handle */
    void *null_ptr = NULL;
    sz = sizeof(max_pkt);
    check_eq_ll("prop_get_null_data",
                AudioConverterGetProperty(ac, kAudioConverterPropertyMaximumOutputPacketSize, &sz,
                                          null_ptr),
                kAudio_ParamError);
    check_eq_ll("prop_set_null_data",
                AudioConverterSetProperty(ac, kAudioConverterSampleRateConverterQuality,
                                          sizeof(srcq_hi), null_ptr),
                kAudio_ParamError);

    check_eq_ll("prop_dispose", AudioConverterDispose(ac), noErr);
}

/* ---- Test 7: AudioFormatGetPropertyInfo & AudioFormatGetProperty ---- */

static void test_audio_format(void) {
    UInt32 sz = 0;

    /* FormatInfo */
    AudioStreamBasicDescription partial;
    memset(&partial, 0, sizeof(partial));
    partial.mSampleRate = 48000.0;
    partial.mFormatID = kAudioFormatLinearPCM;
    partial.mFormatFlags = kAudioFormatFlagIsSignedInteger | kAudioFormatFlagIsPacked;
    partial.mChannelsPerFrame = 2;
    partial.mBitsPerChannel = 16;

    check_eq_ll("af_fmti_info_rc",
                AudioFormatGetPropertyInfo(kAudioFormatProperty_FormatInfo, 0, NULL, &sz), noErr);
    check_eq_ll("af_fmti_info_sz", sz, (long long)sizeof(AudioStreamBasicDescription));

    sz = sizeof(partial);
    check_eq_ll("af_fmti_get_rc",
                AudioFormatGetProperty(kAudioFormatProperty_FormatInfo, 0, NULL, &sz, &partial),
                noErr);
    check_eq_ll("af_fmti_fpp", partial.mFramesPerPacket, 1);
    check_eq_ll("af_fmti_bpf", partial.mBytesPerFrame, 4);
    check_eq_ll("af_fmti_bpp", partial.mBytesPerPacket, 4);

    /* FormatName */
    AudioStreamBasicDescription lpcm_fmt = make_lpcm_f32(48000.0, 2, 0);
    check_eq_ll("af_fnam_info_rc",
                AudioFormatGetPropertyInfo(kAudioFormatProperty_FormatName, sizeof(lpcm_fmt),
                                           &lpcm_fmt, &sz),
                noErr);
    check_eq_ll("af_fnam_info_sz", sz, (long long)sizeof(CFStringRef));

    CFStringRef name_ref = NULL;
    sz = sizeof(name_ref);
    check_eq_ll("af_fnam_get_rc",
                AudioFormatGetProperty(kAudioFormatProperty_FormatName, sizeof(lpcm_fmt), &lpcm_fmt,
                                       &sz, &name_ref),
                noErr);
    check_eq_ll("af_fnam_nonnull", name_ref != NULL ? 1 : 0, 1);
    if (name_ref) {
        char buf[128] = {0};
        Boolean ok = CFStringGetCString(name_ref, buf, sizeof(buf), kCFStringEncodingUTF8);
        check_eq_ll("af_fnam_utf8_ok", ok ? 1 : 0, 1);
        check_eq_ll("af_fnam_nonempty", buf[0] != '\0' ? 1 : 0, 1);
        check_str("af_fnam_lpcm_str", buf);
        CFRelease(name_ref);
    }

    /* ChannelLayoutForTag: Stereo */
    AudioChannelLayoutTag stereo_tag = kAudioChannelLayoutTag_Stereo;
    sz = 0;
    check_eq_ll("af_cmpl_stereo_info_rc",
                AudioFormatGetPropertyInfo(kAudioFormatProperty_ChannelLayoutForTag,
                                           sizeof(stereo_tag), &stereo_tag, &sz),
                noErr);
    check_ll("af_cmpl_stereo_info_sz", sz);

    uint8_t acl_buf[256];
    memset(acl_buf, 0, sizeof(acl_buf));
    UInt32 acl_sz = sz;
    check_eq_ll("af_cmpl_stereo_get_rc",
                AudioFormatGetProperty(kAudioFormatProperty_ChannelLayoutForTag, sizeof(stereo_tag),
                                       &stereo_tag, &acl_sz, acl_buf),
                noErr);
    const AudioChannelLayout *acl = (const AudioChannelLayout *)acl_buf;
    check_ll("af_cmpl_stereo_tag", (long long)acl->mChannelLayoutTag);
    check_ll("af_cmpl_stereo_nch", acl->mNumberChannelDescriptions);
    if (acl->mNumberChannelDescriptions >= 2) {
        check_ll("af_cmpl_stereo_lbl0", acl->mChannelDescriptions[0].mChannelLabel);
        check_ll("af_cmpl_stereo_lbl1", acl->mChannelDescriptions[1].mChannelLabel);
    }

    /* NumberOfChannelsForLayout: tag, bitmap, descriptions */
    AudioChannelLayout tag_acl;
    memset(&tag_acl, 0, sizeof(tag_acl));
    tag_acl.mChannelLayoutTag = kAudioChannelLayoutTag_MPEG_5_1_A;
    UInt32 nch = 0;
    sz = sizeof(nch);
    check_eq_ll("af_nchm_51_info_rc",
                AudioFormatGetPropertyInfo(kAudioFormatProperty_NumberOfChannelsForLayout,
                                           sizeof(tag_acl), &tag_acl, &sz),
                noErr);
    check_eq_ll("af_nchm_51_info_sz", sz, (long long)sizeof(UInt32));
    sz = sizeof(nch);
    check_eq_ll("af_nchm_51_get_rc",
                AudioFormatGetProperty(kAudioFormatProperty_NumberOfChannelsForLayout,
                                       sizeof(tag_acl), &tag_acl, &sz, &nch),
                noErr);
    check_eq_ll("af_nchm_51_val", nch, 6);

    AudioChannelLayout bmp_acl;
    memset(&bmp_acl, 0, sizeof(bmp_acl));
    bmp_acl.mChannelLayoutTag = kAudioChannelLayoutTag_UseChannelBitmap;
    bmp_acl.mChannelBitmap =
        kAudioChannelBit_Left | kAudioChannelBit_Right | kAudioChannelBit_Center;
    nch = 0;
    sz = sizeof(nch);
    check_eq_ll("af_nchm_bmp_get_rc",
                AudioFormatGetProperty(kAudioFormatProperty_NumberOfChannelsForLayout,
                                       sizeof(bmp_acl), &bmp_acl, &sz, &nch),
                noErr);
    check_eq_ll("af_nchm_bmp_val", nch, 3);

    /* BitmapForLayoutTag: Stereo & MPEG_5_1_A */
    UInt32 bmp = 0;
    sz = sizeof(bmp);
    check_eq_ll("af_bmtg_stereo_info_rc",
                AudioFormatGetPropertyInfo(kAudioFormatProperty_BitmapForLayoutTag,
                                           sizeof(stereo_tag), &stereo_tag, &sz),
                noErr);
    check_eq_ll("af_bmtg_stereo_info_sz", sz, (long long)sizeof(UInt32));
    sz = sizeof(bmp);
    check_eq_ll("af_bmtg_stereo_get_rc",
                AudioFormatGetProperty(kAudioFormatProperty_BitmapForLayoutTag, sizeof(stereo_tag),
                                       &stereo_tag, &sz, &bmp),
                noErr);
    check_eq_ll("af_bmtg_stereo_val", bmp, kAudioChannelBit_Left | kAudioChannelBit_Right);

    AudioChannelLayoutTag tag51 = kAudioChannelLayoutTag_MPEG_5_1_A;
    bmp = 0;
    sz = sizeof(bmp);
    check_eq_ll("af_bmtg_51_get_rc",
                AudioFormatGetProperty(kAudioFormatProperty_BitmapForLayoutTag, sizeof(tag51),
                                       &tag51, &sz, &bmp),
                noErr);
    check_eq_ll("af_bmtg_51_val", bmp,
                kAudioChannelBit_Left | kAudioChannelBit_Right | kAudioChannelBit_Center |
                    kAudioChannelBit_LFEScreen | kAudioChannelBit_LeftSurround |
                    kAudioChannelBit_RightSurround);

    /* Invalid / NULL error returns */
    const AudioFormatPropertyID unknown_af_prop = 0x78787878U;
    UInt32 *null_u32 = NULL;
    check_eq_ll("af_info_null_outsz",
                AudioFormatGetPropertyInfo(kAudioFormatProperty_FormatInfo, 0, NULL, null_u32),
                kAudio_ParamError);
    check_eq_ll(
        "af_get_null_iosz",
        AudioFormatGetProperty(kAudioFormatProperty_FormatInfo, 0, NULL, null_u32, &partial),
        kAudio_ParamError);
    check_eq_ll("af_info_unknown_prop", AudioFormatGetPropertyInfo(unknown_af_prop, 0, NULL, &sz),
                kAudioFormatUnsupportedPropertyError);
    check_eq_ll("af_get_unknown_prop", AudioFormatGetProperty(unknown_af_prop, 0, NULL, &sz, &bmp),
                kAudioFormatUnsupportedPropertyError);
    sz = sizeof(bmp);
    check_eq_ll(
        "af_bmtg_bad_spec_sz",
        AudioFormatGetProperty(kAudioFormatProperty_BitmapForLayoutTag, 2, &stereo_tag, &sz, &bmp),
        kAudioFormatBadSpecifierSizeError);
    UInt32 tiny = 2;
    check_eq_ll("af_bmtg_bad_prop_sz",
                AudioFormatGetProperty(kAudioFormatProperty_BitmapForLayoutTag, sizeof(stereo_tag),
                                       &stereo_tag, &tiny, &bmp),
                kAudioFormatBadPropertySizeError);
}

int main(void) {
    test_converter_errors();
    test_f32_i16_conversions();
    test_interleaved_noninterleaved();
    test_channel_map();
    test_resampling_and_reset();
    test_converter_properties();
    test_audio_format();

    printf("CHECKS=%d\n", g_checks);
    printf("FAILS=%d\n", g_fails);
    printf("HB-APP-SHARED-AUDIOTOOLBOX-PROBE-DONE\n");
    return (g_fails == 0) ? 0 : 1;
}
