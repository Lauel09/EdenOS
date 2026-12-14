/* SPDX-License-Identifier: MPL-2.0 */
/*
 * P3-audiotoolbox-probe.c -- Deterministic (<2s) host-vs-guest differential
 * probe for AudioToolbox.framework:
 *   1. AudioFile WAV + CAF read/write, AudioFileOpenWithCallbacks, trailing kuki & pakt.
 *   2. AudioConverter LPCM format/interleaving/channel-map + sample-rate conversion.
 *   3. ALAC decode bit-exactness + ExtAudioFileSeek across packet boundaries.
 *   4. AudioComponent + MultiChannelMixer + DefaultOutput/HALOutput render -> WAV sink.
 */

#include <AudioToolbox/AudioToolbox.h>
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

#ifndef M_PI
#define M_PI 3.14159265358979323846
#endif

/* ---- In-memory AudioFile callbacks for trailing kuki/pakt test ---- */

typedef struct {
    const uint8_t *data;
    size_t         size;
} mem_af_t;

static OSStatus mem_read_proc(void *ctx, SInt64 pos, UInt32 req, void *buf, UInt32 *act) {
    mem_af_t *m = (mem_af_t *)ctx;
    if (!m || pos < 0 || (size_t)pos >= m->size) {
        if (act) *act = 0;
        return kAudioFileEndOfFileError;
    }
    size_t avail = m->size - (size_t)pos;
    UInt32 n = (req <= avail) ? req : (UInt32)avail;
    memcpy(buf, m->data + pos, n);
    if (act) *act = n;
    return (n < req) ? kAudioFileEndOfFileError : noErr;
}

static SInt64 mem_getsize_proc(void *ctx) {
    mem_af_t *m = (mem_af_t *)ctx;
    return m ? (SInt64)m->size : 0;
}

static void wr_be16(uint8_t *p, uint16_t v) { p[0] = (uint8_t)(v >> 8); p[1] = (uint8_t)v; }
static void wr_be32(uint8_t *p, uint32_t v) {
    p[0] = (uint8_t)(v >> 24); p[1] = (uint8_t)(v >> 16);
    p[2] = (uint8_t)(v >> 8);  p[3] = (uint8_t)v;
}
static void wr_be64(uint8_t *p, uint64_t v) {
    wr_be32(p, (uint32_t)(v >> 32));
    wr_be32(p + 4, (uint32_t)v);
}
static void wr_be_f64(uint8_t *p, double d) {
    uint64_t b = 0;
    memcpy(&b, &d, 8);
    wr_be64(p, b);
}
static uint16_t rd_le16(const uint8_t *p) { return (uint16_t)p[0] | ((uint16_t)p[1] << 8); }
static uint32_t rd_le32(const uint8_t *p) {
    return (uint32_t)p[0] | ((uint32_t)p[1] << 8) | ((uint32_t)p[2] << 16) | ((uint32_t)p[3] << 24);
}

/* ---- Minimal ALAC escape-packet builder for self-contained ALAC CAF test ---- */

typedef struct {
    uint8_t *buf;
    size_t   cap;
    size_t   bit_pos;
} bitw_t;

static void bw_put(bitw_t *bw, uint32_t val, unsigned nbits) {
    for (int i = (int)nbits - 1; i >= 0; i--) {
        size_t byte_i = bw->bit_pos >> 3;
        unsigned bit_i = 7U - (unsigned)(bw->bit_pos & 7U);
        if (byte_i < bw->cap && ((val >> i) & 1U)) {
            bw->buf[byte_i] |= (uint8_t)(1U << bit_i);
        }
        bw->bit_pos++;
    }
}

static size_t build_alac_escape_packet(const int16_t *stereo, uint32_t nframes, uint8_t *out, size_t cap) {
    memset(out, 0, cap);
    bitw_t bw = { out, cap, 0 };
    bw_put(&bw, 1U, 3);       /* ID_CPE (stereo) */
    bw_put(&bw, 0U, 4);       /* elementInstanceTag */
    bw_put(&bw, 0U, 12);      /* unused */
    bw_put(&bw, 1U, 1);       /* hasSize = 1 */
    bw_put(&bw, 0U, 2);       /* unusedBytes = 0 */
    bw_put(&bw, 1U, 1);       /* escapeFlag = 1 (uncompressed) */
    bw_put(&bw, nframes, 32); /* numSamples */
    for (uint32_t i = 0; i < nframes; i++) {
        bw_put(&bw, (uint16_t)stereo[i * 2 + 0], 16);
        bw_put(&bw, (uint16_t)stereo[i * 2 + 1], 16);
    }
    bw_put(&bw, 7U, 3);       /* ID_END */
    return (bw.bit_pos + 7U) >> 3;
}

/* Build a CAF in memory with data BEFORE trailing kuki and pakt chunks */
static size_t build_trailing_alac_caf(const int16_t *stereo, uint32_t total_frames,
                                      uint32_t pkt_frames, uint8_t *out, size_t cap) {
    uint32_t npkts = (total_frames + pkt_frames - 1U) / pkt_frames;
    uint8_t *pkt_data = (uint8_t *)calloc(1, total_frames * 4 + npkts * 32);
    uint32_t *pkt_sizes = (uint32_t *)calloc(npkts, sizeof(uint32_t));
    size_t data_len = 0;

    for (uint32_t p = 0; p < npkts; p++) {
        uint32_t off = p * pkt_frames;
        uint32_t nf  = (total_frames - off > pkt_frames) ? pkt_frames : (total_frames - off);
        size_t sz = build_alac_escape_packet(stereo + off * 2, nf, pkt_data + data_len, nf * 4 + 32);
        pkt_sizes[p] = (uint32_t)sz;
        data_len += sz;
    }

    size_t pos = 0;
    /* CAF header */
    memcpy(out + pos, "caff", 4); wr_be16(out + pos + 4, 1); wr_be16(out + pos + 6, 0); pos += 8;
    /* desc chunk */
    memcpy(out + pos, "desc", 4); wr_be64(out + pos + 4, 32); pos += 12;
    wr_be_f64(out + pos + 0, 48000.0);
    wr_be32(out + pos + 8, kAudioFormatAppleLossless);
    wr_be32(out + pos + 12, kAppleLosslessFormatFlag_16BitSourceData);
    wr_be32(out + pos + 16, 0);          /* VBR bytes per packet */
    wr_be32(out + pos + 20, pkt_frames); /* frames per packet */
    wr_be32(out + pos + 24, 2);          /* channels */
    wr_be32(out + pos + 28, 0);
    pos += 32;

    /* data chunk FIRST (before kuki and pakt!) */
    memcpy(out + pos, "data", 4); wr_be64(out + pos + 4, 4ULL + data_len); pos += 12;
    wr_be32(out + pos, 0); pos += 4;
    memcpy(out + pos, pkt_data, data_len); pos += data_len;

    /* trailing kuki chunk (24-byte ALACSpecificConfig) */
    memcpy(out + pos, "kuki", 4); wr_be64(out + pos + 4, 24); pos += 12;
    wr_be32(out + pos + 0, pkt_frames); /* frameLength */
    out[pos + 4] = 0;                   /* compatibleVersion */
    out[pos + 5] = 16;                  /* bitDepth */
    out[pos + 6] = 40;                  /* pb */
    out[pos + 7] = 10;                  /* mb */
    out[pos + 8] = 14;                  /* kb */
    out[pos + 9] = 2;                   /* numChannels */
    wr_be16(out + pos + 10, 255);       /* maxRun */
    wr_be32(out + pos + 12, pkt_frames * 4 + 32);
    wr_be32(out + pos + 16, 0);
    wr_be32(out + pos + 20, 48000);
    pos += 24;

    /* trailing pakt chunk (with priming=0, remainder=0) */
    size_t pakt_hdr_pos = pos;
    memcpy(out + pos, "pakt", 4); pos += 12;
    wr_be64(out + pos + 0, npkts);
    wr_be64(out + pos + 8, total_frames);
    wr_be32(out + pos + 16, 0); /* priming */
    wr_be32(out + pos + 20, 0); /* remainder */
    pos += 24;
    for (uint32_t p = 0; p < npkts; p++) {
        uint32_t v = pkt_sizes[p];
        uint8_t tmp[5];
        int n = 0;
        tmp[n++] = (uint8_t)(v & 0x7FU);
        v >>= 7;
        while (v > 0) { tmp[n++] = (uint8_t)((v & 0x7FU) | 0x80U); v >>= 7; }
        for (int k = n - 1; k >= 0; k--) out[pos++] = tmp[k];
    }
    wr_be64(out + pakt_hdr_pos + 4, (uint64_t)(pos - pakt_hdr_pos - 12));

    free(pkt_data);
    free(pkt_sizes);
    (void)cap;
    return pos;
}

/* ---- AudioConverter input provider for LPCM & SRC tests ---- */

typedef struct {
    const void *buf;
    UInt32      total_frames;
    UInt32      cursor;
    UInt32      bpf;
} conv_feed_t;

static OSStatus conv_feed_proc(AudioConverterRef ac,
                               UInt32 *ioPackets,
                               AudioBufferList *ioData,
                               AudioStreamPacketDescription **outDesc,
                               void *userData) {
    (void)ac;
    (void)outDesc;
    conv_feed_t *f = (conv_feed_t *)userData;
    if (f->cursor >= f->total_frames) {
        *ioPackets = 0;
        ioData->mBuffers[0].mData = NULL;
        ioData->mBuffers[0].mDataByteSize = 0;
        return noErr;
    }
    UInt32 avail = f->total_frames - f->cursor;
    UInt32 give  = (*ioPackets < avail) ? *ioPackets : avail;
    ioData->mBuffers[0].mData         = (uint8_t *)f->buf + (size_t)f->cursor * f->bpf;
    ioData->mBuffers[0].mDataByteSize = give * f->bpf;
    f->cursor += give;
    *ioPackets = give;
    return noErr;
}

/* ---- AudioUnit Mixer + Output render callbacks ---- */

typedef struct {
    atomic_int callbacks;
    uint64_t   cursor;
    double     freq;
    double     rate;
} sine_cb_ctx_t;

static OSStatus sine_render_cb(void *inRefCon,
                               AudioUnitRenderActionFlags *ioActionFlags,
                               const AudioTimeStamp *inTimeStamp,
                               UInt32 inBusNumber,
                               UInt32 inNumberFrames,
                               AudioBufferList *ioData) {
    (void)ioActionFlags;
    (void)inTimeStamp;
    (void)inBusNumber;
    sine_cb_ctx_t *ctx = (sine_cb_ctx_t *)inRefCon;
    double omega = 2.0 * M_PI * ctx->freq / ctx->rate;
    for (UInt32 f = 0; f < inNumberFrames; f++) {
        float v = (float)sin(omega * (double)(ctx->cursor + f));
        if (ioData->mNumberBuffers >= 2) {
            ((float *)ioData->mBuffers[0].mData)[f] = v;
            ((float *)ioData->mBuffers[1].mData)[f] = v;
        } else if (ioData->mNumberBuffers == 1) {
            float *p = (float *)ioData->mBuffers[0].mData;
            p[f * 2 + 0] = v;
            p[f * 2 + 1] = v;
        }
    }
    ctx->cursor += inNumberFrames;
    atomic_fetch_add(&ctx->callbacks, 1);
    return noErr;
}

static int verify_wav_out(const char *path) {
    FILE *fp = fopen(path, "rb");
    if (!fp) return 1;
    uint8_t hdr[44];
    if (fread(hdr, 1, 44, fp) != 44) { fclose(fp); return 1; }
    bool ok_hdr = (memcmp(hdr, "RIFF", 4) == 0 && memcmp(hdr + 8, "WAVE", 4) == 0 &&
                   rd_le16(hdr + 20) == 3 && rd_le16(hdr + 22) == 2 &&
                   rd_le32(hdr + 24) == 48000 && rd_le16(hdr + 34) == 32);
    uint32_t dsz = rd_le32(hdr + 40);
    double sum_sq = 0.0;
    size_t n = 0;
    float buf[1024];
    size_t rem = dsz / sizeof(float);
    while (rem > 0) {
        size_t chunk = rem > 1024 ? 1024 : rem;
        size_t got = fread(buf, sizeof(float), chunk, fp);
        if (got == 0) break;
        for (size_t i = 0; i < got; i++) sum_sq += (double)buf[i] * (double)buf[i];
        n += got;
        rem -= got;
    }
    fclose(fp);
    double rms = (n > 0) ? sqrt(sum_sq / (double)n) : 0.0;
    return (ok_hdr && n >= 512 && rms >= 0.68 && rms <= 0.73) ? 0 : 1;
}

int main(void) {
    int fails = 0;

    /* 1. AudioFile WAV + CAF round-trip & trailing kuki/pakt callbacks */
    const uint32_t N = 1024;
    int16_t src_pcm[1024 * 2];
    for (uint32_t i = 0; i < N; i++) {
        src_pcm[i * 2 + 0] = (int16_t)lround(16000.0 * sin(2.0 * M_PI * 440.0 * i / 48000.0));
        src_pcm[i * 2 + 1] = (int16_t)lround(16000.0 * sin(2.0 * M_PI * 880.0 * i / 48000.0));
    }

    AudioStreamBasicDescription pcm16 = { 0 };
    pcm16.mSampleRate       = 48000.0;
    pcm16.mFormatID         = kAudioFormatLinearPCM;
    pcm16.mFormatFlags      = kAudioFormatFlagIsSignedInteger | kAudioFormatFlagIsPacked;
    pcm16.mBytesPerPacket   = 4;
    pcm16.mFramesPerPacket  = 1;
    pcm16.mBytesPerFrame    = 4;
    pcm16.mChannelsPerFrame = 2;
    pcm16.mBitsPerChannel   = 16;

    char wav_tmp[128], caf_tmp[128];
    snprintf(wav_tmp, sizeof(wav_tmp), "/tmp/p3_at_test_%d.wav", (int)getpid());
    snprintf(caf_tmp, sizeof(caf_tmp), "/tmp/p3_at_test_%d.caf", (int)getpid());

    bool wav_ok = false, caf_ok = false;
    for (int t = 0; t < 2; t++) {
        const char *p = (t == 0) ? wav_tmp : caf_tmp;
        AudioFileTypeID ftype = (t == 0) ? kAudioFileWAVEType : kAudioFileCAFType;
        CFURLRef url = CFURLCreateFromFileSystemRepresentation(
            kCFAllocatorDefault, (const UInt8 *)p, (CFIndex)strlen(p), false);
        AudioFileID af = NULL;
        OSStatus st = AudioFileCreateWithURL(url, ftype, &pcm16, kAudioFileFlags_EraseFile, &af);
        if (st == noErr) {
            UInt32 np = N;
            st = AudioFileWritePackets(af, false, N * 4, NULL, 0, &np, src_pcm);
            AudioFileClose(af);
        }
        if (st == noErr) {
            st = AudioFileOpenURL(url, kAudioFileReadPermission, 0, &af);
            if (st == noErr) {
                int16_t rd_pcm[1024 * 2];
                UInt32 rb = sizeof(rd_pcm), rp = N;
                st = AudioFileReadPacketData(af, false, &rb, NULL, 0, &rp, rd_pcm);
                AudioFileClose(af);
                if (st == noErr && rp == N && memcmp(src_pcm, rd_pcm, sizeof(src_pcm)) == 0) {
                    if (t == 0) wav_ok = true; else caf_ok = true;
                }
            }
        }
        CFRelease(url);
        unlink(p);
    }
    printf("audiofile_wav=%s audiofile_caf=%s\n", wav_ok ? "OK" : "FAIL", caf_ok ? "OK" : "FAIL");
    if (!wav_ok) fails++;
    if (!caf_ok) fails++;

    /* Trailing kuki + pakt CAF via AudioFileOpenWithCallbacks + ExtAudioFile ALAC decode & seek */
    uint8_t *alac_caf_buf = (uint8_t *)calloc(1, 32768);
    size_t alac_caf_len = build_trailing_alac_caf(src_pcm, N, 256, alac_caf_buf, 32768);
    mem_af_t maf = { alac_caf_buf, alac_caf_len };
    AudioFileID cb_af = NULL;
    OSStatus st_cb = AudioFileOpenWithCallbacks(&maf, mem_read_proc, NULL, mem_getsize_proc, NULL, kAudioFileCAFType, &cb_af);
    bool trailing_ok = false, alac_ok = false, seek_ok = false;

    if (st_cb == noErr) {
        UInt32 kuki_sz = 0;
        AudioFilePacketTableInfo pti = { 0, 0, 0 };
        UInt32 pti_sz = sizeof(pti);
        OSStatus st_k = AudioFileGetPropertyInfo(cb_af, kAudioFilePropertyMagicCookieData, &kuki_sz, NULL);
        OSStatus st_p = AudioFileGetProperty(cb_af, kAudioFilePropertyPacketTableInfo, &pti_sz, &pti);
        trailing_ok = (st_k == noErr && kuki_sz == 24 && st_p == noErr && pti.mNumberValidFrames == (SInt64)N);

        ExtAudioFileRef ef = NULL;
        if (ExtAudioFileWrapAudioFileID(cb_af, false, &ef) == noErr) {
            if (ExtAudioFileSetProperty(ef, kExtAudioFileProperty_ClientDataFormat, sizeof(pcm16), &pcm16) == noErr) {
                int16_t dec_pcm[1024 * 2];
                AudioBufferList abl;
                abl.mNumberBuffers = 1;
                abl.mBuffers[0].mNumberChannels = 2;
                abl.mBuffers[0].mDataByteSize   = sizeof(dec_pcm);
                abl.mBuffers[0].mData           = dec_pcm;
                UInt32 got = N;
                if (ExtAudioFileRead(ef, &got, &abl) == noErr && got == N &&
                    memcmp(dec_pcm, src_pcm, sizeof(src_pcm)) == 0) {
                    alac_ok = true;
                }

                /* Mid-packet seek to frame 300 (inside packet 1 of 256-frame packets) */
                SInt64 seek_pos = 300;
                if (ExtAudioFileSeek(ef, seek_pos) == noErr) {
                    int16_t sk_pcm[400 * 2];
                    abl.mBuffers[0].mDataByteSize = sizeof(sk_pcm);
                    abl.mBuffers[0].mData         = sk_pcm;
                    UInt32 sk_got = 400;
                    if (ExtAudioFileRead(ef, &sk_got, &abl) == noErr && sk_got == 400 &&
                        memcmp(sk_pcm, src_pcm + seek_pos * 2, sizeof(sk_pcm)) == 0) {
                        seek_ok = true;
                    }
                }
            }
            ExtAudioFileDispose(ef);
        }
        AudioFileClose(cb_af);
    }
    free(alac_caf_buf);
    printf("caf_trailing=%s alac_self=%s alac_seek=%s\n",
           trailing_ok ? "OK" : "FAIL", alac_ok ? "OK" : "FAIL", seek_ok ? "OK" : "FAIL");
    if (!trailing_ok) fails++;
    if (!alac_ok) fails++;
    if (!seek_ok) fails++;

    /* Optional external real Apple-encoded ALAC CAF bit-exactness + seek check */
    const char *ext_alac = getenv("EDEN_ALAC_CAF");
    const char *ext_ref  = getenv("EDEN_ALAC_REF_WAV");
    if (ext_alac && ext_ref && ext_alac[0] && ext_ref[0]) {
        bool ext_ok = false, ext_seek_ok = false;
        CFURLRef u_alac = CFURLCreateFromFileSystemRepresentation(
            kCFAllocatorDefault, (const UInt8 *)ext_alac, (CFIndex)strlen(ext_alac), false);
        CFURLRef u_ref = CFURLCreateFromFileSystemRepresentation(
            kCFAllocatorDefault, (const UInt8 *)ext_ref, (CFIndex)strlen(ext_ref), false);
        ExtAudioFileRef ef_a = NULL, ef_r = NULL;
        if (ExtAudioFileOpenURL(u_alac, &ef_a) == noErr && ExtAudioFileOpenURL(u_ref, &ef_r) == noErr) {
            SInt64 len_a = 0, len_r = 0;
            UInt32 sz = sizeof(SInt64);
            ExtAudioFileGetProperty(ef_a, kExtAudioFileProperty_FileLengthFrames, &sz, &len_a);
            ExtAudioFileGetProperty(ef_r, kExtAudioFileProperty_FileLengthFrames, &sz, &len_r);
            ExtAudioFileSetProperty(ef_a, kExtAudioFileProperty_ClientDataFormat, sizeof(pcm16), &pcm16);
            ExtAudioFileSetProperty(ef_r, kExtAudioFileProperty_ClientDataFormat, sizeof(pcm16), &pcm16);
            if (len_a > 0 && len_a == len_r) {
                int16_t *ba = (int16_t *)calloc((size_t)len_a * 2, sizeof(int16_t));
                int16_t *br = (int16_t *)calloc((size_t)len_r * 2, sizeof(int16_t));
                AudioBufferList abla = { 1, {{ 2, (UInt32)(len_a * 4), ba }} };
                AudioBufferList ablr = { 1, {{ 2, (UInt32)(len_r * 4), br }} };
                UInt32 ga = (UInt32)len_a, gr = (UInt32)len_r;
                if (ExtAudioFileRead(ef_a, &ga, &abla) == noErr &&
                    ExtAudioFileRead(ef_r, &gr, &ablr) == noErr &&
                    ga == (UInt32)len_a && gr == (UInt32)len_r &&
                    memcmp(ba, br, (size_t)len_a * 4) == 0) {
                    ext_ok = true;
                }
                /* Seek past first 4096-frame ALAC packet boundary to frame 5000 */
                if (len_a > 5512 && ExtAudioFileSeek(ef_a, 5000) == noErr) {
                    int16_t sk[512 * 2];
                    AudioBufferList abls = { 1, {{ 2, sizeof(sk), sk }} };
                    UInt32 gs = 512;
                    if (ExtAudioFileRead(ef_a, &gs, &abls) == noErr && gs == 512 &&
                        memcmp(sk, br + 5000 * 2, sizeof(sk)) == 0) {
                        ext_seek_ok = true;
                    }
                }
                free(ba); free(br);
            }
        }
        if (ef_a) ExtAudioFileDispose(ef_a);
        if (ef_r) ExtAudioFileDispose(ef_r);
        CFRelease(u_alac);
        CFRelease(u_ref);
        printf("alac_real=%s alac_real_seek=%s\n", ext_ok ? "OK" : "FAIL", ext_seek_ok ? "OK" : "FAIL");
        if (!ext_ok) fails++;
        if (!ext_seek_ok) fails++;
    }

    /* 2. AudioConverter: LPCM + non-interleaved + channel map [1, 0] + SRC 48k -> 24k */
    AudioStreamBasicDescription f32_ni = { 0 };
    f32_ni.mSampleRate       = 48000.0;
    f32_ni.mFormatID         = kAudioFormatLinearPCM;
    f32_ni.mFormatFlags      = kAudioFormatFlagsNativeFloatPacked | kAudioFormatFlagIsNonInterleaved;
    f32_ni.mBytesPerPacket   = 4;
    f32_ni.mFramesPerPacket  = 1;
    f32_ni.mBytesPerFrame    = 4;
    f32_ni.mChannelsPerFrame = 2;
    f32_ni.mBitsPerChannel   = 32;

    bool conv_lpcm_ok = false;
    AudioConverterRef ac = NULL;
    if (AudioConverterNew(&pcm16, &f32_ni, &ac) == noErr) {
        SInt32 chmap[2] = { 1, 0 }; /* swap L and R */
        AudioConverterSetProperty(ac, kAudioConverterChannelMap, sizeof(chmap), chmap);
        float outL[1024], outR[1024];
        uint8_t abl_mem[sizeof(AudioBufferList) + sizeof(AudioBuffer)];
        AudioBufferList *abl = (AudioBufferList *)abl_mem;
        abl->mNumberBuffers = 2;
        abl->mBuffers[0].mNumberChannels = 1; abl->mBuffers[0].mDataByteSize = sizeof(outL); abl->mBuffers[0].mData = outL;
        abl->mBuffers[1].mNumberChannels = 1; abl->mBuffers[1].mDataByteSize = sizeof(outR); abl->mBuffers[1].mData = outR;
        conv_feed_t feed = { src_pcm, N, 0, 4 };
        UInt32 out_fr = N;
        if (AudioConverterFillComplexBuffer(ac, conv_feed_proc, &feed, &out_fr, abl, NULL) == noErr && out_fr == N) {
            double max_err = 0.0;
            for (uint32_t i = 0; i < N; i++) {
                double e0 = fabs((double)outL[i] - (double)src_pcm[i * 2 + 1] / 32768.0);
                double e1 = fabs((double)outR[i] - (double)src_pcm[i * 2 + 0] / 32768.0);
                if (e0 > max_err) max_err = e0;
                if (e1 > max_err) max_err = e1;
            }
            conv_lpcm_ok = (max_err < 1e-5);
        }
        AudioConverterDispose(ac);
    }

    /* Resample 48kHz -> 24kHz 1000Hz Float32 sine */
    AudioStreamBasicDescription f32_48 = { 0 };
    f32_48.mSampleRate = 48000.0; f32_48.mFormatID = kAudioFormatLinearPCM;
    f32_48.mFormatFlags = kAudioFormatFlagsNativeFloatPacked;
    f32_48.mBytesPerPacket = 8; f32_48.mFramesPerPacket = 1; f32_48.mBytesPerFrame = 8;
    f32_48.mChannelsPerFrame = 2; f32_48.mBitsPerChannel = 32;
    AudioStreamBasicDescription f32_24 = f32_48;
    f32_24.mSampleRate = 24000.0;

    bool conv_src_ok = false;
    float sine48[2048 * 2];
    for (uint32_t i = 0; i < 2048; i++) {
        float v = (float)sin(2.0 * M_PI * 1000.0 * i / 48000.0);
        sine48[i * 2 + 0] = v;
        sine48[i * 2 + 1] = v;
    }
    if (AudioConverterNew(&f32_48, &f32_24, &ac) == noErr) {
        float out24[1024 * 2];
        AudioBufferList abl = { 1, {{ 2, sizeof(out24), out24 }} };
        conv_feed_t feed = { sine48, 2048, 0, 8 };
        UInt32 out_fr = 1024;
        if (AudioConverterFillComplexBuffer(ac, conv_feed_proc, &feed, &out_fr, &abl, NULL) == noErr && out_fr >= 960) {
            double sq = 0.0;
            for (UInt32 i = 32; i < out_fr - 32; i++) sq += (double)out24[i * 2] * (double)out24[i * 2];
            double rms = sqrt(sq / (double)(out_fr - 64));
            conv_src_ok = (rms >= 0.68 && rms <= 0.73);
        }
        AudioConverterDispose(ac);
    }
    printf("conv_lpcm_chmap=%s conv_src=%s\n", conv_lpcm_ok ? "OK" : "FAIL", conv_src_ok ? "OK" : "FAIL");
    if (!conv_lpcm_ok) fails++;
    if (!conv_src_ok) fails++;

    /* 3. AudioComponent + MultiChannelMixer offline render */
    AudioComponentDescription mixer_desc = {
        kAudioUnitType_Mixer, kAudioUnitSubType_MultiChannelMixer, kAudioUnitManufacturer_Apple, 0, 0
    };
    AudioComponent mixer_comp = AudioComponentFindNext(NULL, &mixer_desc);
    AudioUnit mixer_au = NULL;
    bool mixer_ok = false;
    sine_cb_ctx_t bus0_ctx = { 0, 0, 1000.0, 48000.0 };
    sine_cb_ctx_t bus1_ctx = { 0, 0, 1000.0, 48000.0 };

    if (mixer_comp && AudioComponentInstanceNew(mixer_comp, &mixer_au) == noErr) {
        UInt32 nbuses = 2;
        AudioUnitSetProperty(mixer_au, kAudioUnitProperty_ElementCount, kAudioUnitScope_Input, 0, &nbuses, sizeof(nbuses));
        AudioUnitSetProperty(mixer_au, kAudioUnitProperty_StreamFormat, kAudioUnitScope_Input, 0, &f32_ni, sizeof(f32_ni));
        AudioUnitSetProperty(mixer_au, kAudioUnitProperty_StreamFormat, kAudioUnitScope_Input, 1, &f32_ni, sizeof(f32_ni));
        AudioUnitSetProperty(mixer_au, kAudioUnitProperty_StreamFormat, kAudioUnitScope_Output, 0, &f32_ni, sizeof(f32_ni));

        AURenderCallbackStruct cb0 = { sine_render_cb, &bus0_ctx };
        AURenderCallbackStruct cb1 = { sine_render_cb, &bus1_ctx };
        AudioUnitSetProperty(mixer_au, kAudioUnitProperty_SetRenderCallback, kAudioUnitScope_Input, 0, &cb0, sizeof(cb0));
        AudioUnitSetProperty(mixer_au, kAudioUnitProperty_SetRenderCallback, kAudioUnitScope_Input, 1, &cb1, sizeof(cb1));
        AudioUnitSetParameter(mixer_au, kMultiChannelMixerParam_Volume, kAudioUnitScope_Input, 0, 0.5f, 0);
        AudioUnitSetParameter(mixer_au, kMultiChannelMixerParam_Volume, kAudioUnitScope_Input, 1, 0.5f, 0);

        if (AudioUnitInitialize(mixer_au) == noErr) {
            float mL[256], mR[256];
            uint8_t abl_mem[sizeof(AudioBufferList) + sizeof(AudioBuffer)];
            AudioBufferList *mabl = (AudioBufferList *)abl_mem;
            mabl->mNumberBuffers = 2;
            mabl->mBuffers[0].mNumberChannels = 1; mabl->mBuffers[0].mDataByteSize = sizeof(mL); mabl->mBuffers[0].mData = mL;
            mabl->mBuffers[1].mNumberChannels = 1; mabl->mBuffers[1].mDataByteSize = sizeof(mR); mabl->mBuffers[1].mData = mR;
            AudioUnitRenderActionFlags flags = 0;
            AudioTimeStamp ts = { 0 };
            ts.mFlags = kAudioTimeStampSampleTimeValid;
            if (AudioUnitRender(mixer_au, &flags, &ts, 0, 256, mabl) == noErr) {
                double sq = 0.0;
                for (int i = 0; i < 256; i++) sq += (double)mL[i] * (double)mL[i];
                double rms = sqrt(sq / 256.0);
                mixer_ok = (rms >= 0.68 && rms <= 0.73);
            }
        }
    }
    printf("au_mixer=%s\n", mixer_ok ? "OK" : "FAIL");
    if (!mixer_ok) fails++;

    /* 4. DefaultOutput / HALOutput connected to MultiChannelMixer -> CoreAudio IOProc + WAV */
    AudioComponentDescription out_desc = {
        kAudioUnitType_Output, kAudioUnitSubType_DefaultOutput, kAudioUnitManufacturer_Apple, 0, 0
    };
    AudioComponent out_comp = AudioComponentFindNext(NULL, &out_desc);
    AudioUnit out_au = NULL;
    bool out_comp_ok = (out_comp != NULL);

    const char *wav_out = getenv("EDEN_AUDIO_WAV_OUT");
    if (out_comp && mixer_au && wav_out && wav_out[0] != '\0') {
        bool au_hal_ok = false;
        if (AudioComponentInstanceNew(out_comp, &out_au) == noErr) {
            AudioUnitSetProperty(out_au, kAudioUnitProperty_StreamFormat, kAudioUnitScope_Input, 0, &f32_ni, sizeof(f32_ni));
            AudioUnitConnection conn = { mixer_au, 0, 0 };
            AudioUnitSetProperty(out_au, kAudioUnitProperty_MakeConnection, kAudioUnitScope_Input, 0, &conn, sizeof(conn));
            atomic_store(&bus0_ctx.callbacks, 0);
            bus0_ctx.cursor = 0;
            bus1_ctx.cursor = 0;
            if (AudioUnitInitialize(out_au) == noErr && AudioOutputUnitStart(out_au) == noErr) {
                for (int ms = 0; ms < 1200; ms += 5) {
                    if (atomic_load(&bus0_ctx.callbacks) >= 6) break;
                    usleep(5000);
                }
                AudioOutputUnitStop(out_au);
                au_hal_ok = (atomic_load(&bus0_ctx.callbacks) >= 6 && verify_wav_out(wav_out) == 0);
            }
            AudioComponentInstanceDispose(out_au);
        }
        printf("au_hal_wav=%s\n", au_hal_ok ? "OK" : "FAIL");
        if (!au_hal_ok) fails++;
    } else {
        printf("au_out_comp=%s\n", out_comp_ok ? "OK" : "FAIL");
        if (!out_comp_ok) fails++;
    }

    if (mixer_au) AudioComponentInstanceDispose(mixer_au);

    printf("RESULT=%s fails=%d\n", fails == 0 ? "PASS" : "FAIL", fails);
    return fails == 0 ? 0 : 1;
}
