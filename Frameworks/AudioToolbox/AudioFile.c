/* SPDX-License-Identifier: MPL-2.0 */
/*
 * AudioFile.c -- Clean-room WAV and CAF container reader/writer.
 *
 * Supports AudioFileOpenURL, AudioFileOpenWithCallbacks, AudioFileCreateWithURL,
 * AudioFileInitializeWithCallbacks, AudioFileReadPacketData, AudioFileWritePackets,
 * trailing CAF kuki (magic cookie) and pakt (packet table) chunks, and VBR packet
 * descriptions.
 */

#include "AudioToolbox.h"
#include "FFmpegBridge.h"

#include <errno.h>
#include <fcntl.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <unistd.h>

/* ---- Endianness helpers (arch-neutral) ---- */

static uint16_t rd_le16(const uint8_t *p) {
    return (uint16_t)p[0] | ((uint16_t)p[1] << 8);
}

static uint32_t rd_le32(const uint8_t *p) {
    return (uint32_t)p[0] | ((uint32_t)p[1] << 8) |
           ((uint32_t)p[2] << 16) | ((uint32_t)p[3] << 24);
}

static uint16_t rd_be16(const uint8_t *p) {
    return ((uint16_t)p[0] << 8) | (uint16_t)p[1];
}

static uint32_t rd_be32(const uint8_t *p) {
    return ((uint32_t)p[0] << 24) | ((uint32_t)p[1] << 16) |
           ((uint32_t)p[2] << 8) | (uint32_t)p[3];
}

static uint64_t rd_be64(const uint8_t *p) {
    return ((uint64_t)rd_be32(p) << 32) | (uint64_t)rd_be32(p + 4);
}

static double rd_be_f64(const uint8_t *p) {
    uint64_t bits = rd_be64(p);
    double d = 0.0;
    memcpy(&d, &bits, sizeof(d));
    return d;
}

static void wr_le16(uint8_t *p, uint16_t v) {
    p[0] = (uint8_t)(v & 0xFFU);
    p[1] = (uint8_t)((v >> 8) & 0xFFU);
}

static void wr_le32(uint8_t *p, uint32_t v) {
    p[0] = (uint8_t)(v & 0xFFU);
    p[1] = (uint8_t)((v >> 8) & 0xFFU);
    p[2] = (uint8_t)((v >> 16) & 0xFFU);
    p[3] = (uint8_t)((v >> 24) & 0xFFU);
}

static void wr_be16(uint8_t *p, uint16_t v) {
    p[0] = (uint8_t)((v >> 8) & 0xFFU);
    p[1] = (uint8_t)(v & 0xFFU);
}

static void wr_be32(uint8_t *p, uint32_t v) {
    p[0] = (uint8_t)((v >> 24) & 0xFFU);
    p[1] = (uint8_t)((v >> 16) & 0xFFU);
    p[2] = (uint8_t)((v >> 8) & 0xFFU);
    p[3] = (uint8_t)(v & 0xFFU);
}

static void wr_be64(uint8_t *p, uint64_t v) {
    wr_be32(p, (uint32_t)(v >> 32));
    wr_be32(p + 4, (uint32_t)(v & 0xFFFFFFFFU));
}

static void wr_be_f64(uint8_t *p, double d) {
    uint64_t bits = 0;
    memcpy(&bits, &d, sizeof(bits));
    wr_be64(p, bits);
}

/* ---- POSIX fd callback adapter ---- */

typedef struct {
    int fd;
} af_posix_ctx_t;

static OSStatus posix_read_proc(void *ctx, SInt64 pos, UInt32 req, void *buf, UInt32 *act) {
    af_posix_ctx_t *p = (af_posix_ctx_t *)ctx;
    if (!p || p->fd < 0) return kAudioFileUnspecifiedError;
    ssize_t n = pread(p->fd, buf, req, (off_t)pos);
    if (n < 0) {
        if (act) *act = 0;
        return kAudioFileUnspecifiedError;
    }
    if (act) *act = (UInt32)n;
    return (n < (ssize_t)req) ? kAudioFileEndOfFileError : noErr;
}

static OSStatus posix_write_proc(void *ctx, SInt64 pos, UInt32 req, const void *buf, UInt32 *act) {
    af_posix_ctx_t *p = (af_posix_ctx_t *)ctx;
    if (!p || p->fd < 0) return kAudioFileUnspecifiedError;
    ssize_t n = pwrite(p->fd, buf, req, (off_t)pos);
    if (n < 0) {
        if (act) *act = 0;
        return kAudioFileUnspecifiedError;
    }
    if (act) *act = (UInt32)n;
    return noErr;
}

static SInt64 posix_getsize_proc(void *ctx) {
    af_posix_ctx_t *p = (af_posix_ctx_t *)ctx;
    if (!p || p->fd < 0) return 0;
    struct stat st;
    if (fstat(p->fd, &st) != 0) return 0;
    return (SInt64)st.st_size;
}

static OSStatus posix_setsize_proc(void *ctx, SInt64 sz) {
    af_posix_ctx_t *p = (af_posix_ctx_t *)ctx;
    if (!p || p->fd < 0) return kAudioFileUnspecifiedError;
    return (ftruncate(p->fd, (off_t)sz) == 0) ? noErr : kAudioFileUnspecifiedError;
}

/* ---- Internal AudioFile struct ---- */

struct OpaqueAudioFileID {
    void                 *io_ctx;
    bool                  owns_posix_ctx;
    AudioFile_ReadProc    read_fn;
    AudioFile_WriteProc   write_fn;
    AudioFile_GetSizeProc getsize_fn;
    AudioFile_SetSizeProc setsize_fn;

    bool                  writable;
    bool                  header_written;
    AudioFileTypeID       file_type;
    AudioStreamBasicDescription asbd;

    SInt64                data_chunk_pos;  /* offset of data chunk header */
    SInt64                data_offset;     /* offset of first audio byte */
    UInt64                data_byte_count;
    UInt64                packet_count;
    UInt32                max_packet_size;

    uint8_t              *magic_cookie;
    UInt32                magic_cookie_size;

    bool                  has_pakt;
    AudioFilePacketTableInfo pakt_info;
    SInt64               *pkt_offsets;     /* relative to data_offset */
    UInt32               *pkt_sizes;
    UInt32               *pkt_frames;
    size_t                pkt_cap;

    bool                  has_channel_layout;
    AudioChannelLayout    channel_layout;

    ff_stream_demuxer_t  *ff_stream;       /* chunked streaming demuxer when backed by FFmpeg */
};

static OSStatus af_read_exact(struct OpaqueAudioFileID *f, SInt64 pos, void *buf, UInt32 len) {
    UInt32 got = 0;
    OSStatus st = f->read_fn(f->io_ctx, pos, len, buf, &got);
    if (got != len) return (st != noErr) ? st : kAudioFileEndOfFileError;
    return noErr;
}

static OSStatus af_write_exact(struct OpaqueAudioFileID *f, SInt64 pos, const void *buf, UInt32 len) {
    if (!f->write_fn) return kAudioFilePermissionsError;
    UInt32 wrote = 0;
    OSStatus st = f->write_fn(f->io_ctx, pos, len, buf, &wrote);
    if (st != noErr || wrote != len) return (st != noErr) ? st : kAudioFileUnspecifiedError;
    return noErr;
}

static bool af_ensure_pkt_cap(struct OpaqueAudioFileID *f, size_t need) {
    if (need <= f->pkt_cap) return true;
    size_t ncap = f->pkt_cap ? f->pkt_cap * 2 : 256;
    while (ncap < need) ncap *= 2;
    SInt64 *no = (SInt64 *)realloc(f->pkt_offsets, ncap * sizeof(SInt64));
    UInt32 *ns = (UInt32 *)realloc(f->pkt_sizes, ncap * sizeof(UInt32));
    UInt32 *nf = (UInt32 *)realloc(f->pkt_frames, ncap * sizeof(UInt32));
    if (!no || !ns || !nf) {
        free(no); free(ns); free(nf);
        return false;
    }
    f->pkt_offsets = no;
    f->pkt_sizes   = ns;
    f->pkt_frames  = nf;
    f->pkt_cap     = ncap;
    return true;
}

/* ---- WAV parser ---- */

static OSStatus parse_wav(struct OpaqueAudioFileID *f, SInt64 file_size) {
    uint8_t hdr[12];
    if (af_read_exact(f, 0, hdr, 12) != noErr) return kAudioFileInvalidFileError;
    if (memcmp(hdr, "RIFF", 4) != 0 || memcmp(hdr + 8, "WAVE", 4) != 0) {
        return kAudioFileUnsupportedFileTypeError;
    }

    bool got_fmt = false;
    bool got_data = false;
    SInt64 pos = 12;

    while (pos + 8 <= file_size) {
        uint8_t chdr[8];
        if (af_read_exact(f, pos, chdr, 8) != noErr) break;
        uint32_t csize = rd_le32(chdr + 4);
        SInt64 payload = pos + 8;

        if (memcmp(chdr, "fmt ", 4) == 0 && csize >= 16) {
            uint8_t fmt[40];
            UInt32 to_read = csize > sizeof(fmt) ? (UInt32)sizeof(fmt) : csize;
            if (af_read_exact(f, payload, fmt, to_read) != noErr) return kAudioFileInvalidChunkError;

            uint16_t tag   = rd_le16(fmt + 0);
            uint16_t ch    = rd_le16(fmt + 2);
            uint32_t rate  = rd_le32(fmt + 4);
            uint16_t align = rd_le16(fmt + 12);
            uint16_t bits  = rd_le16(fmt + 14);

            bool is_float = false;
            if (tag == 1) {
                is_float = false;
            } else if (tag == 3) {
                is_float = true;
            } else if (tag == 0xFFFE && to_read >= 40) {
                uint16_t subtag = rd_le16(fmt + 24);
                if (subtag == 1) is_float = false;
                else if (subtag == 3) is_float = true;
                else return kAudioFileUnsupportedDataFormatError;
            } else {
                return kAudioFileUnsupportedDataFormatError;
            }

            if (ch == 0 || rate == 0 || bits == 0) return kAudioFileUnsupportedDataFormatError;
            if (align == 0) align = (uint16_t)(ch * ((bits + 7U) / 8U));

            memset(&f->asbd, 0, sizeof(f->asbd));
            f->asbd.mSampleRate       = (Float64)rate;
            f->asbd.mFormatID         = kAudioFormatLinearPCM;
            f->asbd.mFormatFlags      = kAudioFormatFlagIsPacked;
            if (is_float) {
                f->asbd.mFormatFlags |= kAudioFormatFlagIsFloat;
            } else if (bits > 8) {
                f->asbd.mFormatFlags |= kAudioFormatFlagIsSignedInteger;
            }
            f->asbd.mBytesPerPacket   = align;
            f->asbd.mFramesPerPacket  = 1;
            f->asbd.mBytesPerFrame    = align;
            f->asbd.mChannelsPerFrame = ch;
            f->asbd.mBitsPerChannel   = bits;
            got_fmt = true;
        } else if (memcmp(chdr, "data", 4) == 0) {
            f->data_chunk_pos = pos;
            f->data_offset    = payload;
            SInt64 avail      = file_size - payload;
            f->data_byte_count = ((SInt64)csize <= avail) ? (UInt64)csize : (UInt64)avail;
            got_data = true;
        }

        SInt64 next = payload + (SInt64)csize + ((csize & 1U) ? 1 : 0);
        if (next <= pos) break;
        pos = next;
    }

    if (!got_fmt || !got_data) return kAudioFileInvalidFileError;
    f->file_type       = kAudioFileWAVEType;
    f->max_packet_size = f->asbd.mBytesPerPacket;
    f->packet_count    = f->asbd.mBytesPerPacket ? (f->data_byte_count / f->asbd.mBytesPerPacket) : 0;
    return noErr;
}

/* ---- CAF parser (supports trailing kuki & pakt chunks) ---- */

static bool caf_read_varint(const uint8_t *buf, size_t len, size_t *pos, uint64_t *out) {
    uint64_t val = 0;
    while (*pos < len) {
        uint8_t b = buf[(*pos)++];
        val = (val << 7) | (uint64_t)(b & 0x7FU);
        if ((b & 0x80U) == 0) {
            *out = val;
            return true;
        }
    }
    return false;
}

static OSStatus parse_caf(struct OpaqueAudioFileID *f, SInt64 file_size) {
    uint8_t hdr[8];
    if (af_read_exact(f, 0, hdr, 8) != noErr) return kAudioFileInvalidFileError;
    if (memcmp(hdr, "caff", 4) != 0) return kAudioFileUnsupportedFileTypeError;
    uint16_t ver = rd_be16(hdr + 4);
    if (ver != 1) return kAudioFileUnsupportedFileTypeError;

    bool got_desc = false;
    bool got_data = false;

    uint8_t *raw_pakt = NULL;
    size_t   raw_pakt_len = 0;

    SInt64 pos = 8;
    while (pos + 12 <= file_size) {
        uint8_t chdr[12];
        if (af_read_exact(f, pos, chdr, 12) != noErr) break;
        uint32_t ctype = rd_be32(chdr + 0);
        int64_t  csize = (int64_t)rd_be64(chdr + 4);
        SInt64   payload = pos + 12;

        if (ctype == 'desc' && csize >= 32) {
            uint8_t desc[32];
            if (af_read_exact(f, payload, desc, 32) != noErr) {
                free(raw_pakt);
                return kAudioFileInvalidChunkError;
            }
            memset(&f->asbd, 0, sizeof(f->asbd));
            f->asbd.mSampleRate       = rd_be_f64(desc + 0);
            f->asbd.mFormatID         = rd_be32(desc + 8);
            UInt32 caf_flags          = rd_be32(desc + 12);
            f->asbd.mBytesPerPacket   = rd_be32(desc + 16);
            f->asbd.mFramesPerPacket  = rd_be32(desc + 20);
            f->asbd.mChannelsPerFrame = rd_be32(desc + 24);
            f->asbd.mBitsPerChannel   = rd_be32(desc + 28);

            if (f->asbd.mFormatID == kAudioFormatLinearPCM) {
                bool is_float = (caf_flags & (1U << 0)) != 0;
                bool is_le    = (caf_flags & (1U << 1)) != 0;
                f->asbd.mFormatFlags = kAudioFormatFlagIsPacked;
                if (is_float) f->asbd.mFormatFlags |= kAudioFormatFlagIsFloat;
                else          f->asbd.mFormatFlags |= kAudioFormatFlagIsSignedInteger;
                if (!is_le)   f->asbd.mFormatFlags |= kAudioFormatFlagIsBigEndian;
                if (f->asbd.mFramesPerPacket == 1) {
                    f->asbd.mBytesPerFrame = f->asbd.mBytesPerPacket;
                }
            } else {
                f->asbd.mFormatFlags = caf_flags;
            }
            got_desc = true;
        } else if (ctype == 'data') {
            f->data_chunk_pos = pos;
            f->data_offset    = payload + 4; /* skip 4-byte edit count */
            if (csize < 0) {
                f->data_byte_count = (file_size > f->data_offset) ? (UInt64)(file_size - f->data_offset) : 0;
                got_data = true;
                break; /* -1 means data extends to EOF */
            }
            f->data_byte_count = (csize >= 4) ? (UInt64)(csize - 4) : 0;
            got_data = true;
        } else if (ctype == 'kuki' && csize > 0 && csize <= 1048576) {
            free(f->magic_cookie);
            f->magic_cookie = (uint8_t *)malloc((size_t)csize);
            if (!f->magic_cookie) { free(raw_pakt); return kAudioFileUnspecifiedError; }
            if (af_read_exact(f, payload, f->magic_cookie, (UInt32)csize) != noErr) {
                free(raw_pakt);
                return kAudioFileInvalidChunkError;
            }
            f->magic_cookie_size = (UInt32)csize;
        } else if (ctype == 'pakt' && csize >= 24 && csize <= 64 * 1024 * 1024) {
            free(raw_pakt);
            raw_pakt = (uint8_t *)malloc((size_t)csize);
            if (!raw_pakt) return kAudioFileUnspecifiedError;
            if (af_read_exact(f, payload, raw_pakt, (UInt32)csize) != noErr) {
                free(raw_pakt);
                return kAudioFileInvalidChunkError;
            }
            raw_pakt_len = (size_t)csize;
        } else if (ctype == 'chan' && csize >= 12) {
            uint8_t chbuf[12];
            if (af_read_exact(f, payload, chbuf, 12) == noErr) {
                memset(&f->channel_layout, 0, sizeof(f->channel_layout));
                f->channel_layout.mChannelLayoutTag          = rd_be32(chbuf + 0);
                f->channel_layout.mChannelBitmap             = rd_be32(chbuf + 4);
                f->channel_layout.mNumberChannelDescriptions = 0;
                f->has_channel_layout = true;
            }
        }

        if (csize < 0) break;
        SInt64 next = payload + csize;
        if (next <= pos) break;
        pos = next;
    }

    if (!got_desc || !got_data) {
        free(raw_pakt);
        return kAudioFileInvalidFileError;
    }

    f->file_type = kAudioFileCAFType;

    /* Parse pakt now that desc is guaranteed to be loaded */
    if (raw_pakt && raw_pakt_len >= 24) {
        int64_t npkts = (int64_t)rd_be64(raw_pakt + 0);
        f->pakt_info.mNumberValidFrames = (SInt64)rd_be64(raw_pakt + 8);
        f->pakt_info.mPrimingFrames     = (SInt32)rd_be32(raw_pakt + 16);
        f->pakt_info.mRemainderFrames   = (SInt32)rd_be32(raw_pakt + 20);
        f->has_pakt = true;

        if (npkts > 0 && npkts <= 10000000) {
            if (!af_ensure_pkt_cap(f, (size_t)npkts)) {
                free(raw_pakt);
                return kAudioFileUnspecifiedError;
            }
            size_t off = 24;
            SInt64 cur_byte = 0;
            UInt32 max_sz = 0;
            bool var_bytes  = (f->asbd.mBytesPerPacket == 0);
            bool var_frames = (f->asbd.mFramesPerPacket == 0);

            for (int64_t i = 0; i < npkts; i++) {
                uint64_t psz = f->asbd.mBytesPerPacket;
                uint64_t pfr = f->asbd.mFramesPerPacket;
                if (var_bytes) {
                    if (!caf_read_varint(raw_pakt, raw_pakt_len, &off, &psz)) break;
                }
                if (var_frames) {
                    if (!caf_read_varint(raw_pakt, raw_pakt_len, &off, &pfr)) break;
                }
                f->pkt_offsets[i] = cur_byte;
                f->pkt_sizes[i]   = (UInt32)psz;
                f->pkt_frames[i]  = (UInt32)pfr;
                cur_byte += (SInt64)psz;
                if ((UInt32)psz > max_sz) max_sz = (UInt32)psz;
            }
            f->packet_count    = (UInt64)npkts;
            f->max_packet_size = max_sz;
        }
    } else if (f->asbd.mBytesPerPacket > 0) {
        f->max_packet_size = f->asbd.mBytesPerPacket;
        f->packet_count    = f->data_byte_count / f->asbd.mBytesPerPacket;
    }

    free(raw_pakt);
    return noErr;
}

/* ---- Writer header flush helpers ---- */

static OSStatus write_wav_header(struct OpaqueAudioFileID *f) {
    uint8_t hdr[44];
    memset(hdr, 0, sizeof(hdr));
    bool is_float = (f->asbd.mFormatFlags & kAudioFormatFlagIsFloat) != 0;
    uint16_t tag  = is_float ? 3U : 1U;
    uint16_t ch   = (uint16_t)f->asbd.mChannelsPerFrame;
    uint32_t rate = (uint32_t)(f->asbd.mSampleRate + 0.5);
    uint16_t bits = (uint16_t)f->asbd.mBitsPerChannel;
    uint16_t align = (uint16_t)(f->asbd.mBytesPerFrame ? f->asbd.mBytesPerFrame : (ch * (bits / 8U)));
    uint32_t dbytes = (uint32_t)(f->data_byte_count > 0xFFFFFFFFULL ? 0xFFFFFFFFU : f->data_byte_count);

    memcpy(hdr + 0, "RIFF", 4);
    wr_le32(hdr + 4, 36U + dbytes);
    memcpy(hdr + 8, "WAVE", 4);
    memcpy(hdr + 12, "fmt ", 4);
    wr_le32(hdr + 16, 16U);
    wr_le16(hdr + 20, tag);
    wr_le16(hdr + 22, ch);
    wr_le32(hdr + 24, rate);
    wr_le32(hdr + 28, rate * align);
    wr_le16(hdr + 32, align);
    wr_le16(hdr + 34, bits);
    memcpy(hdr + 36, "data", 4);
    wr_le32(hdr + 40, dbytes);

    f->data_chunk_pos = 36;
    f->data_offset    = 44;
    return af_write_exact(f, 0, hdr, 44);
}

static size_t caf_encode_varint(uint64_t val, uint8_t out[10]) {
    uint8_t tmp[10];
    size_t n = 0;
    tmp[n++] = (uint8_t)(val & 0x7FU);
    val >>= 7;
    while (val > 0) {
        tmp[n++] = (uint8_t)((val & 0x7FU) | 0x80U);
        val >>= 7;
    }
    for (size_t i = 0; i < n; i++) {
        out[i] = tmp[n - 1 - i];
    }
    return n;
}

static OSStatus write_caf_prefix(struct OpaqueAudioFileID *f) {
    uint8_t buf[8 + 12 + 32];
    memcpy(buf + 0, "caff", 4);
    wr_be16(buf + 4, 1U);
    wr_be16(buf + 6, 0U);

    memcpy(buf + 8, "desc", 4);
    wr_be64(buf + 12, 32ULL);
    wr_be_f64(buf + 20, f->asbd.mSampleRate);
    wr_be32(buf + 28, f->asbd.mFormatID);
    UInt32 caf_flags = f->asbd.mFormatFlags;
    if (f->asbd.mFormatID == kAudioFormatLinearPCM) {
        caf_flags = 0;
        if (f->asbd.mFormatFlags & kAudioFormatFlagIsFloat) caf_flags |= 1U;
        if (!(f->asbd.mFormatFlags & kAudioFormatFlagIsBigEndian)) caf_flags |= 2U;
    }
    wr_be32(buf + 32, caf_flags);
    wr_be32(buf + 36, f->asbd.mBytesPerPacket);
    wr_be32(buf + 40, f->asbd.mFramesPerPacket);
    wr_be32(buf + 44, f->asbd.mChannelsPerFrame);
    wr_be32(buf + 48, f->asbd.mBitsPerChannel);

    OSStatus st = af_write_exact(f, 0, buf, sizeof(buf));
    if (st != noErr) return st;

    SInt64 pos = (SInt64)sizeof(buf);
    if (f->magic_cookie && f->magic_cookie_size > 0) {
        uint8_t kh[12];
        memcpy(kh, "kuki", 4);
        wr_be64(kh + 4, f->magic_cookie_size);
        st = af_write_exact(f, pos, kh, 12);
        if (st != noErr) return st;
        pos += 12;
        st = af_write_exact(f, pos, f->magic_cookie, f->magic_cookie_size);
        if (st != noErr) return st;
        pos += f->magic_cookie_size;
    }

    uint8_t dh[16];
    memcpy(dh, "data", 4);
    wr_be64(dh + 4, 4ULL + f->data_byte_count);
    wr_be32(dh + 12, 0U); /* edit count */
    st = af_write_exact(f, pos, dh, 16);
    if (st != noErr) return st;

    f->data_chunk_pos = pos;
    f->data_offset    = pos + 16;
    f->header_written = true;
    return noErr;
}

static OSStatus finalize_caf_write(struct OpaqueAudioFileID *f) {
    if (!f->header_written) {
        OSStatus st = write_caf_prefix(f);
        if (st != noErr) return st;
    }
    /* Patch data chunk size */
    uint8_t dsz[8];
    wr_be64(dsz, 4ULL + f->data_byte_count);
    OSStatus st = af_write_exact(f, f->data_chunk_pos + 4, dsz, 8);
    if (st != noErr) return st;

    /* Append trailing pakt chunk if VBR packets were recorded */
    if (f->asbd.mBytesPerPacket == 0 && f->packet_count > 0 && f->pkt_sizes) {
        size_t max_body = 24 + (size_t)f->packet_count * 10;
        uint8_t *pbuf = (uint8_t *)malloc(12 + max_body);
        if (!pbuf) return kAudioFileUnspecifiedError;

        SInt64 valid_frames = f->has_pakt ? f->pakt_info.mNumberValidFrames
                                          : (SInt64)(f->packet_count * f->asbd.mFramesPerPacket);
        SInt32 priming   = f->has_pakt ? f->pakt_info.mPrimingFrames : 0;
        SInt32 remainder = f->has_pakt ? f->pakt_info.mRemainderFrames : 0;

        memcpy(pbuf + 0, "pakt", 4);
        wr_be64(pbuf + 12, f->packet_count);
        wr_be64(pbuf + 20, (uint64_t)valid_frames);
        wr_be32(pbuf + 28, (uint32_t)priming);
        wr_be32(pbuf + 32, (uint32_t)remainder);

        size_t off = 36;
        for (UInt64 i = 0; i < f->packet_count; i++) {
            uint8_t vi[10];
            size_t n = caf_encode_varint(f->pkt_sizes[i], vi);
            memcpy(pbuf + off, vi, n);
            off += n;
        }
        wr_be64(pbuf + 4, (uint64_t)(off - 12));

        SInt64 pakt_pos = f->data_offset + (SInt64)f->data_byte_count;
        st = af_write_exact(f, pakt_pos, pbuf, (UInt32)off);
        free(pbuf);
        if (st != noErr) return st;
    }
    return noErr;
}

/* ---- Public AudioFile API ---- */

OSStatus AudioFileOpenWithCallbacks(void *inClientData,
                                    AudioFile_ReadProc inReadFunc,
                                    AudioFile_WriteProc inWriteFunc,
                                    AudioFile_GetSizeProc inGetSizeFunc,
                                    AudioFile_SetSizeProc inSetSizeFunc,
                                    AudioFileTypeID inFileTypeHint,
                                    AudioFileID *outAudioFile) {
    (void)inFileTypeHint;
    if (!inReadFunc || !inGetSizeFunc || !outAudioFile) return kAudioFileUnspecifiedError;
    *outAudioFile = NULL;

    struct OpaqueAudioFileID *f = (struct OpaqueAudioFileID *)calloc(1, sizeof(*f));
    if (!f) return kAudioFileUnspecifiedError;

    f->io_ctx     = inClientData;
    f->read_fn    = inReadFunc;
    f->write_fn   = inWriteFunc;
    f->getsize_fn = inGetSizeFunc;
    f->setsize_fn = inSetSizeFunc;
    f->writable   = (inWriteFunc != NULL);

    SInt64 sz = inGetSizeFunc(inClientData);
    if (sz < 8) {
        free(f);
        return kAudioFileInvalidFileError;
    }

    uint8_t magic[4];
    OSStatus st = af_read_exact(f, 0, magic, 4);
    if (st != noErr) {
        free(f);
        return kAudioFileInvalidFileError;
    }

    if (memcmp(magic, "RIFF", 4) == 0) {
        st = parse_wav(f, sz);
    } else if (memcmp(magic, "caff", 4) == 0) {
        st = parse_caf(f, sz);
    } else {
        st = kAudioFileUnsupportedFileTypeError;
    }

    if (st != noErr) {
        /* Fall back to upstream LGPL FFmpeg chunked streaming demuxer (M4A/MP4/MOV/MKV/OGG/MP3/FLAC/AAC/AIFF) */
        ff_stream_info_t info;
        memset(&info, 0, sizeof(info));
        ff_stream_demuxer_t *sd = ff_stream_demux_open(f->io_ctx, f->read_fn, f->getsize_fn, &info);
        if (sd) {
            free(f->magic_cookie);
            f->file_type         = info.file_type;
            f->asbd              = info.asbd;
            f->magic_cookie      = info.magic_cookie;
            f->magic_cookie_size = info.magic_cookie_size;
            f->has_pakt          = info.has_pakt;
            f->pakt_info         = info.pakt_info;
            f->ff_stream         = sd;
            f->data_offset       = 0;
            f->data_byte_count   = info.data_byte_count;
            f->packet_count      = info.packet_count;
            f->max_packet_size   = info.max_packet_size;
            st = noErr;
        }
    }

    if (st != noErr) {
        free(f->magic_cookie);
        free(f->pkt_offsets);
        free(f->pkt_sizes);
        free(f->pkt_frames);
        if (f->ff_stream) ff_stream_demux_close(f->ff_stream);
        free(f);
        return st;
    }

    *outAudioFile = f;
    return noErr;
}

OSStatus AudioFileOpenURL(CFURLRef inFileRef,
                          AudioFilePermissions inPermissions,
                          AudioFileTypeID inFileTypeHint,
                          AudioFileID *outAudioFile) {
    if (!inFileRef || !outAudioFile) return kAudioFileUnspecifiedError;
    *outAudioFile = NULL;

    char path[4096];
    if (!CFURLGetFileSystemRepresentation(inFileRef, true, (UInt8 *)path, sizeof(path))) {
        return kAudioFileFileNotFoundError;
    }

    int oflags = (inPermissions == kAudioFileReadPermission) ? O_RDONLY : O_RDWR;
    int fd = open(path, oflags);
    if (fd < 0) return kAudioFileFileNotFoundError;

    af_posix_ctx_t *pctx = (af_posix_ctx_t *)calloc(1, sizeof(*pctx));
    if (!pctx) {
        close(fd);
        return kAudioFileUnspecifiedError;
    }
    pctx->fd = fd;

    AudioFile_WriteProc wfn = (inPermissions == kAudioFileReadPermission) ? NULL : posix_write_proc;
    AudioFile_SetSizeProc sfn = (inPermissions == kAudioFileReadPermission) ? NULL : posix_setsize_proc;

    OSStatus st = AudioFileOpenWithCallbacks(pctx, posix_read_proc, wfn,
                                             posix_getsize_proc, sfn,
                                             inFileTypeHint, outAudioFile);
    if (st != noErr) {
        close(fd);
        free(pctx);
        return st;
    }
    (*outAudioFile)->owns_posix_ctx = true;
    return noErr;
}

OSStatus AudioFileInitializeWithCallbacks(void *inClientData,
                                          AudioFile_ReadProc inReadFunc,
                                          AudioFile_WriteProc inWriteFunc,
                                          AudioFile_GetSizeProc inGetSizeFunc,
                                          AudioFile_SetSizeProc inSetSizeFunc,
                                          AudioFileTypeID inFileType,
                                          const AudioStreamBasicDescription *inFormat,
                                          AudioFileFlags inFlags,
                                          AudioFileID *outAudioFile) {
    (void)inFlags;
    if (!inWriteFunc || !inFormat || !outAudioFile) return kAudioFileUnspecifiedError;
    if (inFileType != kAudioFileWAVEType && inFileType != kAudioFileCAFType) {
        return kAudioFileUnsupportedFileTypeError;
    }
    *outAudioFile = NULL;

    struct OpaqueAudioFileID *f = (struct OpaqueAudioFileID *)calloc(1, sizeof(*f));
    if (!f) return kAudioFileUnspecifiedError;

    f->io_ctx     = inClientData;
    f->read_fn    = inReadFunc;
    f->write_fn   = inWriteFunc;
    f->getsize_fn = inGetSizeFunc;
    f->setsize_fn = inSetSizeFunc;
    f->writable   = true;
    f->file_type  = inFileType;
    f->asbd       = *inFormat;

    if (f->asbd.mFormatID == kAudioFormatLinearPCM) {
        if (f->asbd.mFramesPerPacket == 0) f->asbd.mFramesPerPacket = 1;
        if (f->asbd.mBytesPerFrame == 0 && f->asbd.mChannelsPerFrame > 0 && f->asbd.mBitsPerChannel > 0) {
            f->asbd.mBytesPerFrame = f->asbd.mChannelsPerFrame * ((f->asbd.mBitsPerChannel + 7U) / 8U);
        }
        if (f->asbd.mBytesPerPacket == 0) {
            f->asbd.mBytesPerPacket = f->asbd.mBytesPerFrame * f->asbd.mFramesPerPacket;
        }
    }
    f->max_packet_size = f->asbd.mBytesPerPacket;

    if (inFileType == kAudioFileWAVEType) {
        OSStatus st = write_wav_header(f);
        if (st != noErr) { free(f); return st; }
        f->header_written = true;
    }

    *outAudioFile = f;
    return noErr;
}

OSStatus AudioFileCreateWithURL(CFURLRef inFileRef,
                                AudioFileTypeID inFileType,
                                const AudioStreamBasicDescription *inFormat,
                                AudioFileFlags inFlags,
                                AudioFileID *outAudioFile) {
    if (!inFileRef || !inFormat || !outAudioFile) return kAudioFileUnspecifiedError;
    *outAudioFile = NULL;

    char path[4096];
    if (!CFURLGetFileSystemRepresentation(inFileRef, true, (UInt8 *)path, sizeof(path))) {
        return kAudioFileFileNotFoundError;
    }

    int oflags = O_RDWR | O_CREAT | ((inFlags & kAudioFileFlags_EraseFile) ? O_TRUNC : O_EXCL);
    int fd = open(path, oflags, 0644);
    if (fd < 0) return kAudioFilePermissionsError;

    af_posix_ctx_t *pctx = (af_posix_ctx_t *)calloc(1, sizeof(*pctx));
    if (!pctx) { close(fd); return kAudioFileUnspecifiedError; }
    pctx->fd = fd;

    OSStatus st = AudioFileInitializeWithCallbacks(pctx, posix_read_proc, posix_write_proc,
                                                   posix_getsize_proc, posix_setsize_proc,
                                                   inFileType, inFormat, inFlags, outAudioFile);
    if (st != noErr) {
        close(fd);
        free(pctx);
        return st;
    }
    (*outAudioFile)->owns_posix_ctx = true;
    return noErr;
}

OSStatus AudioFileClose(AudioFileID inAudioFile) {
    if (!inAudioFile) return kAudioFileUnspecifiedError;
    struct OpaqueAudioFileID *f = inAudioFile;
    OSStatus st = noErr;

    if (f->writable) {
        if (f->file_type == kAudioFileWAVEType) {
            st = write_wav_header(f);
        } else if (f->file_type == kAudioFileCAFType) {
            st = finalize_caf_write(f);
        }
    }

    if (f->ff_stream) {
        ff_stream_demux_close(f->ff_stream);
        f->ff_stream = NULL;
    }
    if (f->owns_posix_ctx && f->io_ctx) {
        af_posix_ctx_t *pctx = (af_posix_ctx_t *)f->io_ctx;
        if (pctx->fd >= 0) close(pctx->fd);
        free(pctx);
    }
    free(f->magic_cookie);
    free(f->pkt_offsets);
    free(f->pkt_sizes);
    free(f->pkt_frames);
    free(f);
    return st;
}

OSStatus AudioFileGetPropertyInfo(AudioFileID inAudioFile,
                                  AudioFilePropertyID inPropertyID,
                                  UInt32 *outDataSize,
                                  UInt32 *isWritable) {
    if (!inAudioFile) return kAudioFileUnspecifiedError;
    struct OpaqueAudioFileID *f = inAudioFile;
    UInt32 sz = 0;
    UInt32 wr = 0;

    switch (inPropertyID) {
        case kAudioFilePropertyFileFormat:           sz = sizeof(AudioFileTypeID); break;
        case kAudioFilePropertyDataFormat:           sz = sizeof(AudioStreamBasicDescription); break;
        case kAudioFilePropertyAudioDataByteCount:   sz = sizeof(UInt64); break;
        case kAudioFilePropertyAudioDataPacketCount: sz = sizeof(UInt64); break;
        case kAudioFilePropertyMaximumPacketSize:
        case kAudioFilePropertyPacketSizeUpperBound: sz = sizeof(UInt32); break;
        case kAudioFilePropertyDataOffset:           sz = sizeof(SInt64); break;
        case kAudioFilePropertyIsOptimized:          sz = sizeof(UInt32); break;
        case kAudioFilePropertyMagicCookieData:
            if (!f->magic_cookie || f->magic_cookie_size == 0) return kAudioFileUnsupportedPropertyError;
            sz = f->magic_cookie_size;
            wr = f->writable ? 1U : 0U;
            break;
        case kAudioFilePropertyPacketTableInfo:
            if (!f->has_pakt) return kAudioFileUnsupportedPropertyError;
            sz = sizeof(AudioFilePacketTableInfo);
            wr = f->writable ? 1U : 0U;
            break;
        case kAudioFilePropertyChannelLayout:
            if (!f->has_channel_layout) return kAudioFileUnsupportedPropertyError;
            sz = sizeof(AudioChannelLayout);
            break;
        default:
            return kAudioFileUnsupportedPropertyError;
    }

    if (outDataSize) *outDataSize = sz;
    if (isWritable)  *isWritable  = wr;
    return noErr;
}

OSStatus AudioFileGetProperty(AudioFileID inAudioFile,
                              AudioFilePropertyID inPropertyID,
                              UInt32 *ioDataSize,
                              void *outPropertyData) {
    if (!inAudioFile || !ioDataSize || !outPropertyData) return kAudioFileUnspecifiedError;
    struct OpaqueAudioFileID *f = inAudioFile;

    UInt32 need = 0;
    OSStatus st = AudioFileGetPropertyInfo(f, inPropertyID, &need, NULL);
    if (st != noErr) return st;
    if (*ioDataSize < need) return kAudioFileBadPropertySizeError;

    switch (inPropertyID) {
        case kAudioFilePropertyFileFormat:
            *(AudioFileTypeID *)outPropertyData = f->file_type;
            break;
        case kAudioFilePropertyDataFormat:
            *(AudioStreamBasicDescription *)outPropertyData = f->asbd;
            break;
        case kAudioFilePropertyAudioDataByteCount:
            *(UInt64 *)outPropertyData = f->data_byte_count;
            break;
        case kAudioFilePropertyAudioDataPacketCount:
            *(UInt64 *)outPropertyData = f->packet_count;
            break;
        case kAudioFilePropertyMaximumPacketSize:
        case kAudioFilePropertyPacketSizeUpperBound:
            *(UInt32 *)outPropertyData = f->max_packet_size;
            break;
        case kAudioFilePropertyDataOffset:
            *(SInt64 *)outPropertyData = f->data_offset;
            break;
        case kAudioFilePropertyIsOptimized:
            *(UInt32 *)outPropertyData = 1U;
            break;
        case kAudioFilePropertyMagicCookieData:
            memcpy(outPropertyData, f->magic_cookie, f->magic_cookie_size);
            break;
        case kAudioFilePropertyPacketTableInfo:
            *(AudioFilePacketTableInfo *)outPropertyData = f->pakt_info;
            break;
        case kAudioFilePropertyChannelLayout:
            *(AudioChannelLayout *)outPropertyData = f->channel_layout;
            break;
        default:
            return kAudioFileUnsupportedPropertyError;
    }
    *ioDataSize = need;
    return noErr;
}

OSStatus AudioFileSetProperty(AudioFileID inAudioFile,
                              AudioFilePropertyID inPropertyID,
                              UInt32 inDataSize,
                              const void *inPropertyData) {
    if (!inAudioFile || !inPropertyData) return kAudioFileUnspecifiedError;
    struct OpaqueAudioFileID *f = inAudioFile;
    if (!f->writable) return kAudioFilePermissionsError;

    if (inPropertyID == kAudioFilePropertyMagicCookieData) {
        free(f->magic_cookie);
        f->magic_cookie = (uint8_t *)malloc(inDataSize);
        if (!f->magic_cookie && inDataSize > 0) return kAudioFileUnspecifiedError;
        if (inDataSize > 0) memcpy(f->magic_cookie, inPropertyData, inDataSize);
        f->magic_cookie_size = inDataSize;
        return noErr;
    }
    if (inPropertyID == kAudioFilePropertyPacketTableInfo) {
        if (inDataSize < sizeof(AudioFilePacketTableInfo)) return kAudioFileBadPropertySizeError;
        f->pakt_info = *(const AudioFilePacketTableInfo *)inPropertyData;
        f->has_pakt  = true;
        return noErr;
    }
    return kAudioFileUnsupportedPropertyError;
}

OSStatus AudioFileReadBytes(AudioFileID inAudioFile,
                            Boolean inUseCache,
                            SInt64 inStartingByte,
                            UInt32 *ioNumBytes,
                            void *outBuffer) {
    (void)inUseCache;
    if (!inAudioFile || !ioNumBytes || !outBuffer) return kAudioFileUnspecifiedError;
    struct OpaqueAudioFileID *f = inAudioFile;
    if (inStartingByte < 0) return kAudioFilePositionError;
    if ((UInt64)inStartingByte >= f->data_byte_count) {
        *ioNumBytes = 0;
        return kAudioFileEndOfFileError;
    }
    UInt64 rem = f->data_byte_count - (UInt64)inStartingByte;
    UInt32 req = (*ioNumBytes <= rem) ? *ioNumBytes : (UInt32)rem;
    if (f->ff_stream) {
        *ioNumBytes = 0;
        return kAudioFileOperationNotSupportedError;
    }
    UInt32 got = 0;
    OSStatus st = f->read_fn(f->io_ctx, f->data_offset + inStartingByte, req, outBuffer, &got);
    *ioNumBytes = got;
    if (st != noErr && st != kAudioFileEndOfFileError) return st;
    return (got < req) ? kAudioFileEndOfFileError : noErr;
}

OSStatus AudioFileWriteBytes(AudioFileID inAudioFile,
                             Boolean inUseCache,
                             SInt64 inStartingByte,
                             UInt32 *ioNumBytes,
                             const void *inBuffer) {
    (void)inUseCache;
    if (!inAudioFile || !ioNumBytes || !inBuffer) return kAudioFileUnspecifiedError;
    struct OpaqueAudioFileID *f = inAudioFile;
    if (!f->writable) return kAudioFilePermissionsError;
    if (!f->header_written && f->file_type == kAudioFileCAFType) {
        OSStatus hst = write_caf_prefix(f);
        if (hst != noErr) return hst;
    }
    UInt32 req = *ioNumBytes;
    OSStatus st = af_write_exact(f, f->data_offset + inStartingByte, inBuffer, req);
    if (st != noErr) { *ioNumBytes = 0; return st; }
    UInt64 end = (UInt64)inStartingByte + req;
    if (end > f->data_byte_count) f->data_byte_count = end;
    if (f->asbd.mBytesPerPacket > 0) {
        f->packet_count = f->data_byte_count / f->asbd.mBytesPerPacket;
    }
    return noErr;
}

OSStatus AudioFileReadPacketData(AudioFileID inAudioFile,
                                 Boolean inUseCache,
                                 UInt32 *ioNumBytes,
                                 AudioStreamPacketDescription *outPacketDescriptions,
                                 SInt64 inStartingPacket,
                                 UInt32 *ioNumPackets,
                                 void *outBuffer) {
    (void)inUseCache;
    if (!inAudioFile || !ioNumBytes || !ioNumPackets || !outBuffer) return kAudioFileUnspecifiedError;
    struct OpaqueAudioFileID *f = inAudioFile;
    if (inStartingPacket < 0) return kAudioFileInvalidPacketOffsetError;
    if (f->ff_stream) {
        return ff_stream_demux_read_packets(f->ff_stream, inStartingPacket,
                                            ioNumPackets, ioNumBytes,
                                            outPacketDescriptions, outBuffer);
    }
    if ((UInt64)inStartingPacket >= f->packet_count) {
        *ioNumBytes   = 0;
        *ioNumPackets = 0;
        return noErr;
    }

    UInt32 cap_bytes = *ioNumBytes;
    UInt32 req_pkts  = *ioNumPackets;
    UInt64 avail_pkts = f->packet_count - (UInt64)inStartingPacket;
    if (req_pkts > avail_pkts) req_pkts = (UInt32)avail_pkts;

    if (f->asbd.mBytesPerPacket > 0 && !f->pkt_sizes) {
        /* Constant packet size (CBR / LPCM) */
        UInt32 bpp = f->asbd.mBytesPerPacket;
        UInt32 max_fit = cap_bytes / bpp;
        if (req_pkts > max_fit) req_pkts = max_fit;
        UInt32 total_bytes = req_pkts * bpp;
        if (total_bytes > 0) {
            UInt32 got = total_bytes;
            OSStatus st = AudioFileReadBytes(f, false, inStartingPacket * (SInt64)bpp, &got, outBuffer);
            if (st != noErr && st != kAudioFileEndOfFileError) return st;
            req_pkts    = got / bpp;
            total_bytes = req_pkts * bpp;
        }
        if (outPacketDescriptions) {
            for (UInt32 i = 0; i < req_pkts; i++) {
                outPacketDescriptions[i].mStartOffset            = (SInt64)(i * bpp);
                outPacketDescriptions[i].mVariableFramesInPacket = 0;
                outPacketDescriptions[i].mDataByteSize           = bpp;
            }
        }
        *ioNumBytes   = total_bytes;
        *ioNumPackets = req_pkts;
        return noErr;
    }

    /* Variable packet size (VBR using pakt table) */
    UInt32 used_bytes = 0;
    UInt32 out_pkts   = 0;
    uint8_t *dst = (uint8_t *)outBuffer;

    for (UInt32 i = 0; i < req_pkts; i++) {
        UInt64 idx = (UInt64)inStartingPacket + i;
        UInt32 psz = f->pkt_sizes[idx];
        if (used_bytes + psz > cap_bytes) break;
        if (psz > 0) {
            UInt32 got = psz;
            OSStatus st = AudioFileReadBytes(f, false, f->pkt_offsets[idx], &got, dst + used_bytes);
            if (st != noErr && st != kAudioFileEndOfFileError) return st;
            if (got != psz) break;
        }
        if (outPacketDescriptions) {
            outPacketDescriptions[out_pkts].mStartOffset            = (SInt64)used_bytes;
            outPacketDescriptions[out_pkts].mVariableFramesInPacket =
                (f->asbd.mFramesPerPacket == 0) ? f->pkt_frames[idx] : 0;
            outPacketDescriptions[out_pkts].mDataByteSize           = psz;
        }
        used_bytes += psz;
        out_pkts++;
    }

    *ioNumBytes   = used_bytes;
    *ioNumPackets = out_pkts;
    return noErr;
}

OSStatus AudioFileReadPackets(AudioFileID inAudioFile,
                              Boolean inUseCache,
                              UInt32 *outNumBytes,
                              AudioStreamPacketDescription *outPacketDescriptions,
                              SInt64 inStartingPacket,
                              UInt32 *ioNumPackets,
                              void *outBuffer) {
    if (!inAudioFile || !outNumBytes || !ioNumPackets) return kAudioFileUnspecifiedError;
    UInt32 cap = 0x7FFFFFFFU;
    OSStatus st = AudioFileReadPacketData(inAudioFile, inUseCache, &cap,
                                          outPacketDescriptions, inStartingPacket,
                                          ioNumPackets, outBuffer);
    *outNumBytes = cap;
    return st;
}

OSStatus AudioFileWritePackets(AudioFileID inAudioFile,
                               Boolean inUseCache,
                               UInt32 inNumBytes,
                               const AudioStreamPacketDescription *inPacketDescriptions,
                               SInt64 inStartingPacket,
                               UInt32 *ioNumPackets,
                               const void *inBuffer) {
    (void)inUseCache;
    if (!inAudioFile || !ioNumPackets || !inBuffer) return kAudioFileUnspecifiedError;
    struct OpaqueAudioFileID *f = inAudioFile;
    if (!f->writable) return kAudioFilePermissionsError;
    if (!f->header_written && f->file_type == kAudioFileCAFType) {
        OSStatus hst = write_caf_prefix(f);
        if (hst != noErr) return hst;
    }

    UInt32 npkts = *ioNumPackets;
    if (f->asbd.mBytesPerPacket > 0 && !inPacketDescriptions) {
        SInt64 byte_off = inStartingPacket * (SInt64)f->asbd.mBytesPerPacket;
        UInt32 wb = inNumBytes;
        OSStatus st = AudioFileWriteBytes(f, false, byte_off, &wb, inBuffer);
        if (st != noErr) { *ioNumPackets = 0; return st; }
        *ioNumPackets = wb / f->asbd.mBytesPerPacket;
        return noErr;
    }

    /* VBR packet write */
    if (!inPacketDescriptions) return kAudioFileUnspecifiedError;
    UInt64 end_pkt = (UInt64)inStartingPacket + npkts;
    if (!af_ensure_pkt_cap(f, (size_t)end_pkt)) return kAudioFileUnspecifiedError;

    const uint8_t *src = (const uint8_t *)inBuffer;
    for (UInt32 i = 0; i < npkts; i++) {
        UInt64 idx = (UInt64)inStartingPacket + i;
        UInt32 psz = inPacketDescriptions[i].mDataByteSize;
        SInt64 cur = (SInt64)f->data_byte_count;
        UInt32 wb  = psz;
        OSStatus st = AudioFileWriteBytes(f, false, cur, &wb, src + inPacketDescriptions[i].mStartOffset);
        if (st != noErr) { *ioNumPackets = i; return st; }
        f->pkt_offsets[idx] = cur;
        f->pkt_sizes[idx]   = psz;
        f->pkt_frames[idx]  = inPacketDescriptions[i].mVariableFramesInPacket
                              ? inPacketDescriptions[i].mVariableFramesInPacket
                              : f->asbd.mFramesPerPacket;
        if (psz > f->max_packet_size) f->max_packet_size = psz;
        if (idx + 1 > f->packet_count) f->packet_count = idx + 1;
    }
    return noErr;
}
