// SPDX-License-Identifier: MPL-2.0
//
// HB-P8-IMG-2-pdfkit-probe.m — Dual-arch & macOS host verification probe + live GUI viewer
// for EdenOS P8-IMG-2 (PDFKit.framework over PDFium)
// Copyright (C) 2026 EdenOS Contributors

#import <Foundation/Foundation.h>
#import <CoreGraphics/CoreGraphics.h>
#import <AppKit/AppKit.h>
#import <PDFKit/PDFKit.h>
#import <math.h>
#import <stdint.h>
#import <stdio.h>
#import <stdlib.h>
#import <string.h>

@protocol _PDFViewTileDiag
- (NSUInteger)_tileCacheMemoryUsage;
- (NSUInteger)_tileCacheByteLimit;
@end

/* ============================================================================
 * Minimal self-contained MD5 + RC4 for deterministic PDF Standard Security
 * Handler (V=2, R=3, 128-bit RC4) encrypted fixture generation.
 * ============================================================================ */

typedef struct {
    uint32_t s[4];
    uint64_t bits;
    uint8_t buf[64];
    size_t idx;
} MiniMD5;

static inline uint32_t md5_rol(uint32_t x, unsigned n) {
    return (x << n) | (x >> (32 - n));
}

static void md5_block(MiniMD5 *ctx, const uint8_t b[64]) {
    static const uint32_t K[64] = {
        0xd76aa478,0xe8c7b756,0x242070db,0xc1bdceee,0xf57c0faf,0x4787c62a,0xa8304613,0xfd469501,
        0x698098d8,0x8b44f7af,0xffff5bb1,0x895cd7be,0x6b901122,0xfd987193,0xa679438e,0x49b40821,
        0xf61e2562,0xc040b340,0x265e5a51,0xe9b6c7aa,0xd62f105d,0x02441453,0xd8a1e681,0xe7d3fbc8,
        0x21e1cde6,0xc33707d6,0xf4d50d87,0x455a14ed,0xa9e3e905,0xfcefa3f8,0x676f02d9,0x8d2a4c8a,
        0xfffa3942,0x8771f681,0x6d9d6122,0xfde5380c,0xa4beea44,0x4bdecfa9,0xf6bb4b60,0xbebfbc70,
        0x289b7ec6,0xeaa127fa,0xd4ef3085,0x04881d05,0xd9d4d039,0xe6db99e5,0x1fa27cf8,0xc4ac5665,
        0xf4292244,0x432aff97,0xab9423a7,0xfc93a039,0x655b59c3,0x8f0ccc92,0xffeff47d,0x85845dd1,
        0x6fa87e4f,0xfe2ce6e0,0xa3014314,0x4e0811a1,0xf7537e82,0xbd3af235,0x2ad7d2bb,0xeb86d391
    };
    static const unsigned S[64] = {
        7,12,17,22,7,12,17,22,7,12,17,22,7,12,17,22,
        5,9,14,20,5,9,14,20,5,9,14,20,5,9,14,20,
        4,11,16,23,4,11,16,23,4,11,16,23,4,11,16,23,
        6,10,15,21,6,10,15,21,6,10,15,21,6,10,15,21
    };
    uint32_t M[16];
    for (int i = 0; i < 16; i++) {
        M[i] = (uint32_t)b[i*4] | ((uint32_t)b[i*4+1] << 8) | ((uint32_t)b[i*4+2] << 16) | ((uint32_t)b[i*4+3] << 24);
    }
    uint32_t a = ctx->s[0], bb = ctx->s[1], c = ctx->s[2], d = ctx->s[3];
    for (int i = 0; i < 64; i++) {
        uint32_t f, g;
        if (i < 16) { f = (bb & c) | ((~bb) & d); g = (uint32_t)i; }
        else if (i < 32) { f = (d & bb) | ((~d) & c); g = (uint32_t)((5*i + 1) & 15); }
        else if (i < 48) { f = bb ^ c ^ d; g = (uint32_t)((3*i + 5) & 15); }
        else { f = c ^ (bb | (~d)); g = (uint32_t)((7*i) & 15); }
        uint32_t tmp = d;
        d = c; c = bb;
        bb = bb + md5_rol(a + f + K[i] + M[g], S[i]);
        a = tmp;
    }
    ctx->s[0] += a; ctx->s[1] += bb; ctx->s[2] += c; ctx->s[3] += d;
}

static void md5_init(MiniMD5 *ctx) {
    ctx->s[0] = 0x67452301; ctx->s[1] = 0xefcdab89;
    ctx->s[2] = 0x98badcfe; ctx->s[3] = 0x10325476;
    ctx->bits = 0; ctx->idx = 0;
}

static void md5_update(MiniMD5 *ctx, const uint8_t *data, size_t len) {
    ctx->bits += (uint64_t)len * 8;
    for (size_t i = 0; i < len; i++) {
        ctx->buf[ctx->idx++] = data[i];
        if (ctx->idx == 64) {
            md5_block(ctx, ctx->buf);
            ctx->idx = 0;
        }
    }
}

static void md5_final(MiniMD5 *ctx, uint8_t out[16]) {
    uint64_t bits = ctx->bits;
    uint8_t pad = 0x80;
    md5_update(ctx, &pad, 1);
    uint8_t zero = 0;
    while (ctx->idx != 56) md5_update(ctx, &zero, 1);
    uint8_t lenb[8];
    for (int i = 0; i < 8; i++) lenb[i] = (uint8_t)((bits >> (i * 8)) & 0xff);
    md5_update(ctx, lenb, 8);
    for (int i = 0; i < 4; i++) {
        out[i*4+0] = (uint8_t)(ctx->s[i] & 0xff);
        out[i*4+1] = (uint8_t)((ctx->s[i] >> 8) & 0xff);
        out[i*4+2] = (uint8_t)((ctx->s[i] >> 16) & 0xff);
        out[i*4+3] = (uint8_t)((ctx->s[i] >> 24) & 0xff);
    }
}

static void rc4_crypt(const uint8_t *key, size_t keyLen, const uint8_t *in, uint8_t *out, size_t len) {
    uint8_t S[256];
    for (int i = 0; i < 256; i++) S[i] = (uint8_t)i;
    uint8_t j = 0;
    for (int i = 0; i < 256; i++) {
        j = (uint8_t)(j + S[i] + key[i % keyLen]);
        uint8_t t = S[i]; S[i] = S[j]; S[j] = t;
    }
    uint8_t a = 0, b = 0;
    for (size_t k = 0; k < len; k++) {
        a = (uint8_t)(a + 1);
        b = (uint8_t)(b + S[a]);
        uint8_t t = S[a]; S[a] = S[b]; S[b] = t;
        out[k] = (uint8_t)(in[k] ^ S[(uint8_t)(S[a] + S[b])]);
    }
}

static NSString *HexString(const uint8_t *bytes, size_t len) {
    NSMutableString *s = [NSMutableString stringWithCapacity:len * 2];
    for (size_t i = 0; i < len; i++) [s appendFormat:@"%02X", bytes[i]];
    return s;
}

/* ============================================================================
 * Programmatic Rich 3-Page PDF Fixture Generator (Outlines, Links, Highlight,
 * Unicode metadata/text, rich typography & vector cards for GUI critique)
 * ============================================================================ */

static NSData *BuildRichTestPDF(BOOL encrypt, NSString *userPass) {
    NSMutableData *pdf = [[NSMutableData alloc] init];
    [pdf appendBytes:"%PDF-1.4\n%\xE2\xE3\xCF\xD3\n" length:15];

    NSMutableArray<NSNumber *> *offsets = [[NSMutableArray alloc] init];
    [offsets addObject:@(0)];

    void (^addObj)(int, NSString *) = ^(int objNum, NSString *body) {
        while ((int)offsets.count <= objNum) [offsets addObject:@(0)];
        offsets[objNum] = @(pdf.length);
        NSString *full = [NSString stringWithFormat:@"%d 0 obj\n%@\nendobj\n", objNum, body];
        NSData *d = [full dataUsingEncoding:NSUTF8StringEncoding];
        [pdf appendData:d];
    };

    /* Page 1 rich content stream */
    NSString *s1 =
        @"q 0.122 0.478 0.388 rg 48 696 516 56 re f Q\n"
        @"q 1 1 1 rg BT /F2 22 Tf 68 724 Td (EdenOS Harmony Architecture) Tj ET Q\n"
        @"q 0.86 0.95 0.92 rg BT /F1 11 Tf 68 706 Td (Phase 8.0 Document Rendering & PDFKit Specification) Tj ET Q\n"
        @"q 0.12 0.14 0.13 rg BT /F2 15 Tf 48 654 Td (1. Executive Overview) Tj ET Q\n"
        @"q 0.22 0.25 0.24 rg BT /F1 11.5 Tf 48 630 Td (EdenOS delivers native Apple-ABI PDFKit rendering backed by upstream PDFium.) Tj ET Q\n"
        @"q 0.22 0.25 0.24 rg BT /F1 11.5 Tf 48 612 Td (Harmony combines warm alabaster light surfaces with crisp 2x Retina typography.) Tj ET Q\n"
        @"q 0.22 0.25 0.24 rg BT /F1 11.5 Tf 48 594 Td (Unicode sample: Caf\\351, R\\351sum\\351, na\\357ve, and \\334ber-fast tile caching.) Tj ET Q\n"
        @"q 0.95 0.97 0.96 rg 48 500 516 74 re f Q\n"
        @"q 0.122 0.478 0.388 rg 48 500 4 74 re f Q\n"
        @"q 0.12 0.14 0.13 rg BT /F2 12 Tf 64 550 Td (Key Design Principles) Tj ET Q\n"
        @"q 0.22 0.25 0.24 rg BT /F1 11 Tf 64 532 Td (- Zero copyleft: BSD-3-Clause / Apache-2.0 PDFium with dynamic linkage) Tj ET Q\n"
        @"q 0.22 0.25 0.24 rg BT /F1 11 Tf 64 514 Td (- Bounded 512x512 LRU tile cache capped at 32 MiB for lean memory) Tj ET Q\n"
        @"q 0.122 0.478 0.388 rg BT /F2 11.5 Tf 48 456 Td (Jump to Chapter 2: Rendering Pipeline ->) Tj ET Q\n"
        @"q 0.122 0.478 0.388 rg 48 452 240 1 re f Q\n"
        @"q 0.10 0.38 0.62 rg BT /F1 11.5 Tf 48 424 Td (Visit Documentation: example.org/docs) Tj ET Q\n"
        @"q 0.10 0.38 0.62 rg 48 420 240 1 re f Q\n"
        @"q 0.15 0.17 0.16 rg BT /F1 11.5 Tf 48 370 Td (Important Harmony Note: Heavy backdrop blur remains strictly OFF by default.) Tj ET Q\n"
        @"q 0.45 0.48 0.47 rg 48 60 516 0.6 re f Q\n"
        @"q 0.45 0.48 0.47 rg BT /F1 9.5 Tf 48 42 Td (EdenOS Technical Manual  |  Harmony Design System) Tj 460 0 Td (Page 1 of 3) Tj ET Q\n";

    NSString *s2 =
        @"q 0.122 0.478 0.388 rg 48 720 516 32 re f Q\n"
        @"q 1 1 1 rg BT /F2 16 Tf 64 731 Td (2. Tiled 2x Retina Rendering Pipeline) Tj ET Q\n"
        @"q 0.15 0.17 0.16 rg BT /F1 11.5 Tf 48 674 Td (PDFView partitions each page into 512x512 backing pixel tiles rendered on a) Tj ET Q\n"
        @"q 0.15 0.17 0.16 rg BT /F1 11.5 Tf 48 656 Td (serial PDFium queue. Harmony ensures crisp glyph edges on 2560x1600@2x.) Tj ET Q\n"
        @"q 0.15 0.17 0.16 rg BT /F1 11.5 Tf 48 624 Td (Search match target: Harmony multi-page search verification on page two.) Tj ET Q\n"
        @"q 0.94 0.95 0.93 rg 48 480 516 110 re f Q\n"
        @"q 0.122 0.478 0.388 rg 72 500 84 64 re f Q\n"
        @"q 0.204 0.702 0.569 rg 180 500 84 64 re f Q\n"
        @"q 0.96 0.77 0.24 rg 288 500 84 64 re f Q\n"
        @"q 0.078 0.090 0.086 rg 396 500 84 64 re f Q\n"
        @"q 0.45 0.48 0.47 rg BT /F1 9.5 Tf 48 42 Td (EdenOS Technical Manual  |  Harmony Design System) Tj 460 0 Td (Page 2 of 3) Tj ET Q\n";

    NSString *s3 =
        @"q 0.122 0.478 0.388 rg 48 720 516 32 re f Q\n"
        @"q 1 1 1 rg BT /F2 16 Tf 64 731 Td (3. Dual-Arch Verification & Parity) Tj ET Q\n"
        @"q 0.15 0.17 0.16 rg BT /F1 11.5 Tf 48 674 Td (Every PDFKit API is validated on macOS host, arm64 HVF, and amd64 Penryn TCG.) Tj ET Q\n"
        @"q 0.15 0.17 0.16 rg BT /F1 11.5 Tf 48 656 Td (Final Harmony keyword check on page three for multi-page search parity.) Tj ET Q\n"
        @"q 0.45 0.48 0.47 rg BT /F1 9.5 Tf 48 42 Td (EdenOS Technical Manual  |  Harmony Design System) Tj 460 0 Td (Page 3 of 3) Tj ET Q\n";

    if (!encrypt) {
        addObj(1, @"<< /Type /Catalog /Pages 2 0 R /Outlines 11 0 R >>");
        addObj(2, @"<< /Type /Pages /Kids [3 0 R 4 0 R 5 0 R] /Count 3 >>");
        addObj(3, @"<< /Type /Page /Parent 2 0 R /MediaBox [0 0 612 792] /Resources << /Font << /F1 6 0 R /F2 7 0 R >> >> /Contents 8 0 R /Annots [16 0 R 17 0 R 18 0 R] >>");
        addObj(4, @"<< /Type /Page /Parent 2 0 R /MediaBox [0 0 612 792] /Resources << /Font << /F1 6 0 R /F2 7 0 R >> >> /Contents 9 0 R >>");
        addObj(5, @"<< /Type /Page /Parent 2 0 R /MediaBox [0 0 612 792] /Resources << /Font << /F1 6 0 R /F2 7 0 R >> >> /Contents 10 0 R >>");
        addObj(6, @"<< /Type /Font /Subtype /Type1 /BaseFont /Helvetica /Encoding /WinAnsiEncoding >>");
        addObj(7, @"<< /Type /Font /Subtype /Type1 /BaseFont /Helvetica-Bold /Encoding /WinAnsiEncoding >>");

        NSData *d1 = [s1 dataUsingEncoding:NSUTF8StringEncoding];
        NSData *d2 = [s2 dataUsingEncoding:NSUTF8StringEncoding];
        NSData *d3 = [s3 dataUsingEncoding:NSUTF8StringEncoding];
        addObj(8, [NSString stringWithFormat:@"<< /Length %lu >>\nstream\n%@\nendstream", (unsigned long)d1.length, s1]);
        addObj(9, [NSString stringWithFormat:@"<< /Length %lu >>\nstream\n%@\nendstream", (unsigned long)d2.length, s2]);
        addObj(10, [NSString stringWithFormat:@"<< /Length %lu >>\nstream\n%@\nendstream", (unsigned long)d3.length, s3]);

        addObj(11, @"<< /Type /Outlines /First 12 0 R /Last 14 0 R /Count 4 >>");
        addObj(12, @"<< /Title (Chapter 1: Overview) /Parent 11 0 R /Next 13 0 R /First 15 0 R /Last 15 0 R /Count 1 /Dest [3 0 R /XYZ 48 750 0] >>");
        addObj(13, @"<< /Title (Chapter 2: Rendering) /Parent 11 0 R /Prev 12 0 R /Next 14 0 R /Dest [4 0 R /XYZ 48 750 0] >>");
        addObj(14, @"<< /Title (Chapter 3: Verification) /Parent 11 0 R /Prev 13 0 R /Dest [5 0 R /XYZ 48 750 0] >>");
        addObj(15, @"<< /Title (Section 1.1: Harmony) /Parent 12 0 R /Dest [3 0 R /XYZ 48 560 0] >>");

        addObj(16, @"<< /Type /Annot /Subtype /Link /Rect [48 446 300 472] /Border [0 0 0] /A << /S /GoTo /D [4 0 R /XYZ 48 750 0] >> >>");
        addObj(17, @"<< /Type /Annot /Subtype /Link /Rect [48 414 300 440] /Border [0 0 0] /A << /S /URI /URI (https://example.org/docs) >> >>");
        addObj(18, @"<< /Type /Annot /Subtype /Highlight /Rect [48 364 460 384] /C [1.0 0.92 0.30] /Contents (Important Harmony Note) >>");

        addObj(19, @"<< /Title (EdenOS Harmony Guide) /Author (EdenOS Contributors) /Subject (PDFKit Verification) /Creator (EdenOS Probe) /Producer (EdenOS PDFGen) /CreationDate (D:20261221120000Z) /ModDate (D:20261221120000Z) /Keywords (EdenOS, Harmony, PDFKit) >>");

        NSUInteger xrefPos = pdf.length;
        NSMutableString *xref = [NSMutableString stringWithFormat:@"xref\n0 %lu\n0000000000 65535 f \n", (unsigned long)offsets.count];
        for (NSUInteger i = 1; i < offsets.count; i++) {
            [xref appendFormat:@"%010lu 00000 n \n", (unsigned long)[offsets[i] unsignedIntegerValue]];
        }
        [xref appendFormat:@"trailer\n<< /Size %lu /Root 1 0 R /Info 19 0 R >>\nstartxref\n%lu\n%%%%EOF\n",
         (unsigned long)offsets.count, (unsigned long)xrefPos];
        [pdf appendData:[xref dataUsingEncoding:NSUTF8StringEncoding]];
        return pdf;
    }

    /* Encrypted 1-page PDF (PDF 1.4 Standard V=2 R=3 128-bit RC4) */
    static const uint8_t kPad[32] = {
        0x28,0xBF,0x4E,0x5E,0x4E,0x75,0x8A,0x41,0x64,0x00,0x4E,0x56,0xFF,0xFA,0x01,0x08,
        0x2E,0x2E,0x00,0xB6,0xD0,0x68,0x3E,0x80,0x2F,0x0C,0xA9,0xFE,0x64,0x53,0x69,0x7A
    };
    uint8_t fileId[16] = {0x11,0x22,0x33,0x44,0x55,0x66,0x77,0x88,0x99,0xAA,0xBB,0xCC,0xDD,0xEE,0xFF,0x01};
    int32_t P = -4;

    uint8_t uPad[32], oPad[32];
    const char *uStr = userPass ? userPass.UTF8String : "eden2026";
    const char *oStr = "owner2026";
    size_t uLen = strlen(uStr); if (uLen > 32) uLen = 32;
    size_t oLen = strlen(oStr); if (oLen > 32) oLen = 32;
    memcpy(uPad, uStr, uLen); memcpy(uPad + uLen, kPad, 32 - uLen);
    memcpy(oPad, oStr, oLen); memcpy(oPad + oLen, kPad, 32 - oLen);

    uint8_t oKey[16];
    MiniMD5 m;
    md5_init(&m); md5_update(&m, oPad, 32); md5_final(&m, oKey);
    for (int i = 0; i < 50; i++) {
        md5_init(&m); md5_update(&m, oKey, 16); md5_final(&m, oKey);
    }
    uint8_t O[32];
    memcpy(O, uPad, 32);
    for (int i = 0; i < 20; i++) {
        uint8_t tk[16];
        for (int k = 0; k < 16; k++) tk[k] = (uint8_t)(oKey[k] ^ i);
        rc4_crypt(tk, 16, O, O, 32);
    }

    uint8_t encKey[16];
    uint8_t pBytes[4] = {
        (uint8_t)(P & 0xff), (uint8_t)((P >> 8) & 0xff),
        (uint8_t)((P >> 16) & 0xff), (uint8_t)((P >> 24) & 0xff)
    };
    md5_init(&m);
    md5_update(&m, uPad, 32);
    md5_update(&m, O, 32);
    md5_update(&m, pBytes, 4);
    md5_update(&m, fileId, 16);
    md5_final(&m, encKey);
    for (int i = 0; i < 50; i++) {
        md5_init(&m); md5_update(&m, encKey, 16); md5_final(&m, encKey);
    }

    uint8_t uHash[16];
    md5_init(&m);
    md5_update(&m, kPad, 32);
    md5_update(&m, fileId, 16);
    md5_final(&m, uHash);
    uint8_t U[32];
    memset(U, 0, 32);
    memcpy(U, uHash, 16);
    for (int i = 0; i < 20; i++) {
        uint8_t tk[16];
        for (int k = 0; k < 16; k++) tk[k] = (uint8_t)(encKey[k] ^ i);
        rc4_crypt(tk, 16, U, U, 16);
    }

    NSString *plainStream = @"BT /F1 14 Tf 72 700 Td (Unlocked EdenOS Secret Document) Tj ET\n";
    NSData *plainData = [plainStream dataUsingEncoding:NSUTF8StringEncoding];
    uint8_t objKeyIn[21];
    memcpy(objKeyIn, encKey, 16);
    objKeyIn[16] = 5; objKeyIn[17] = 0; objKeyIn[18] = 0; objKeyIn[19] = 0; objKeyIn[20] = 0;
    uint8_t objKey[16];
    md5_init(&m); md5_update(&m, objKeyIn, 21); md5_final(&m, objKey);
    NSMutableData *encStream = [NSMutableData dataWithLength:plainData.length];
    rc4_crypt(objKey, 16, plainData.bytes, encStream.mutableBytes, plainData.length);

    addObj(1, @"<< /Type /Catalog /Pages 2 0 R >>");
    addObj(2, @"<< /Type /Pages /Kids [3 0 R] /Count 1 >>");
    addObj(3, @"<< /Type /Page /Parent 2 0 R /MediaBox [0 0 612 792] /Resources << /Font << /F1 4 0 R >> >> /Contents 5 0 R >>");
    addObj(4, @"<< /Type /Font /Subtype /Type1 /BaseFont /Helvetica >>");

    while (offsets.count <= 5) [offsets addObject:@(0)];
    offsets[5] = @(pdf.length);
    NSString *hdr5 = [NSString stringWithFormat:@"5 0 obj\n<< /Length %lu >>\nstream\n", (unsigned long)encStream.length];
    [pdf appendData:[hdr5 dataUsingEncoding:NSUTF8StringEncoding]];
    [pdf appendData:encStream];
    [pdf appendData:[@"\nendstream\nendobj\n" dataUsingEncoding:NSUTF8StringEncoding]];

    addObj(6, [NSString stringWithFormat:@"<< /Filter /Standard /V 2 /R 3 /Length 128 /P %d /O <%@> /U <%@> >>",
               P, HexString(O, 32), HexString(U, 32)]);

    NSUInteger xrefPos = pdf.length;
    NSMutableString *xref = [NSMutableString stringWithFormat:@"xref\n0 %lu\n0000000000 65535 f \n", (unsigned long)offsets.count];
    for (NSUInteger i = 1; i < offsets.count; i++) {
        [xref appendFormat:@"%010lu 00000 n \n", (unsigned long)[offsets[i] unsignedIntegerValue]];
    }
    [xref appendFormat:@"trailer\n<< /Size %lu /Root 1 0 R /Encrypt 6 0 R /ID [<%@> <%@>] >>\nstartxref\n%lu\n%%%%EOF\n",
     (unsigned long)offsets.count, HexString(fileId, 16), HexString(fileId, 16), (unsigned long)xrefPos];
    [pdf appendData:[xref dataUsingEncoding:NSUTF8StringEncoding]];
    return pdf;
}

@interface ProbeFindDelegate : NSObject <PDFDocumentDelegate>
@property (nonatomic) BOOL began;
@property (nonatomic) BOOL ended;
@property (nonatomic) NSInteger matchCount;
@end

@implementation ProbeFindDelegate
- (void)documentDidBeginDocumentFind:(NSNotification *)n { (void)n; _began = YES; }
- (void)documentDidFindMatch:(NSNotification *)n { (void)n; _matchCount++; }
- (void)documentDidEndDocumentFind:(NSNotification *)n { (void)n; _ended = YES; }
@end

static NSUInteger CountNonWhitePixelsInBitmap(const uint8_t *buf, size_t w, size_t h, size_t stride) {
    NSUInteger nonWhite = 0;
    for (size_t y = 0; y < h; y++) {
        const uint8_t *row = buf + y * stride;
        for (size_t x = 0; x < w; x++) {
            uint8_t c0 = row[x * 4 + 0];
            uint8_t c1 = row[x * 4 + 1];
            uint8_t c2 = row[x * 4 + 2];
            if (c0 < 245 || c1 < 245 || c2 < 245) nonWhite++;
        }
    }
    return nonWhite;
}

static int RunLiveGUIViewer(BOOL startDark) {
    @autoreleasepool {
        [NSApplication sharedApplication];
        [NSApp setActivationPolicy:NSApplicationActivationPolicyRegular];

        NSData *pdfData = BuildRichTestPDF(NO, nil);
        PDFDocument *doc = [[PDFDocument alloc] initWithData:pdfData];
        if (!doc || doc.pageCount == 0) {
            fprintf(stderr, "GUI_ERR: failed to load PDF fixture\n");
            return 1;
        }

        NSRect winRect = NSMakeRect(120, 102, 1040, 616);
        NSWindowStyleMask style = NSWindowStyleMaskTitled | NSWindowStyleMaskClosable |
                                  NSWindowStyleMaskMiniaturizable | NSWindowStyleMaskResizable;
        NSWindow *win = [[NSWindow alloc] initWithContentRect:winRect
                                                    styleMask:style
                                                      backing:NSBackingStoreBuffered
                                                        defer:NO];
        [win setTitle:@"EdenOS PDF Viewer — Harmony Architecture.pdf"];
        if (startDark) {
            [win setAppearance:[NSAppearance appearanceNamed:NSAppearanceNameDarkAqua]];
        }

        NSView *content = [win contentView];
        CGFloat sidebarW = 176.0;
        NSRect thumbFrame = NSMakeRect(0, 0, sidebarW, winRect.size.height);
        NSRect pdfFrame = NSMakeRect(sidebarW, 0, winRect.size.width - sidebarW, winRect.size.height);

        PDFView *pdfView = [[PDFView alloc] initWithFrame:pdfFrame];
        [pdfView setAutoresizingMask:(NSViewWidthSizable | NSViewHeightSizable)];
        [pdfView setDocument:doc];
        [pdfView setDisplayMode:kPDFDisplaySinglePageContinuous];
        [pdfView setAutoScales:YES];

        NSArray<PDFSelection *> *searchMatches = [doc findString:@"Harmony" withOptions:NSCaseInsensitiveSearch];
        [pdfView setHighlightedSelections:searchMatches];
        NSArray<PDFSelection *> *selMatches = [doc findString:@"native Apple-ABI PDFKit" withOptions:0];
        if (selMatches.count > 0) {
            [pdfView setCurrentSelection:selMatches.firstObject animate:NO];
        }

        PDFThumbnailView *thumbView = [[PDFThumbnailView alloc] initWithFrame:thumbFrame];
        [thumbView setAutoresizingMask:NSViewHeightSizable];
        [thumbView setThumbnailSize:NSMakeSize(112, 146)];
        [thumbView setPDFView:pdfView];

        [content addSubview:thumbView];
        [content addSubview:pdfView];

        [win makeKeyAndOrderFront:nil];
        [NSApp activateIgnoringOtherApps:YES];

        printf("PDFKIT_GUI_READY pages=%lu matches=%lu\n",
               (unsigned long)doc.pageCount, (unsigned long)searchMatches.count);
        fflush(stdout);

        [NSApp run];
    }
    return 0;
}

static int gFails = 0;

static void ReportCheck(const char *name, BOOL ok, const char *detail) {
    if (ok) {
        printf("CHECK %s: PASS (%s)\n", name, detail);
    } else {
        printf("CHECK %s: FAIL (%s)\n", name, detail);
        gFails++;
    }
    fflush(stdout);
}

int main(int argc, const char *argv[]) {
    for (int i = 1; i < argc; i++) {
        if (strcmp(argv[i], "--gui") == 0) {
            BOOL dark = NO;
            for (int j = 1; j < argc; j++) {
                if (strcmp(argv[j], "--dark") == 0) dark = YES;
            }
            return RunLiveGUIViewer(dark);
        }
    }

    @autoreleasepool {
        printf("=== HB-P8-IMG-2-PDFKIT-PROBE START ===\n");
        fflush(stdout);

        NSString *tmpDir = [NSTemporaryDirectory() stringByAppendingPathComponent:@"hb-p8-img2-probe"];
        [[NSFileManager defaultManager] createDirectoryAtPath:tmpDir withIntermediateDirectories:YES attributes:nil error:nil];
        NSString *mainPath = [tmpDir stringByAppendingPathComponent:@"harmony.pdf"];
        NSString *encPath = [tmpDir stringByAppendingPathComponent:@"encrypted.pdf"];
        NSString *rtPath = [tmpDir stringByAppendingPathComponent:@"roundtrip.pdf"];

        NSData *mainData = BuildRichTestPDF(NO, nil);
        NSData *encData = BuildRichTestPDF(YES, @"eden2026");
        [mainData writeToFile:mainPath atomically:YES];
        [encData writeToFile:encPath atomically:YES];

        /* 1. PDFDocument load (data + URL) */
        PDFDocument *docData = [[PDFDocument alloc] initWithData:mainData];
        PDFDocument *docURL = [[PDFDocument alloc] initWithURL:[NSURL fileURLWithPath:mainPath]];
        BOOL c1 = (docData != nil && docURL != nil &&
                   docData.pageCount == 3 && docURL.pageCount == 3 &&
                   docURL.documentURL != nil &&
                   docURL.majorVersion == 1 && docURL.minorVersion >= 4 &&
                   docURL.documentRef != NULL);
        char d1[160];
        snprintf(d1, sizeof(d1), "pages=%lu ver=%ld.%ld ref=%s",
                 (unsigned long)docURL.pageCount, (long)docURL.majorVersion, (long)docURL.minorVersion,
                 docURL.documentRef ? "ok" : "null");
        ReportCheck("PDFDOCUMENT_LOAD_URL_AND_DATA", c1, d1);

        /* 2. PDFDocument metadata attributes */
        NSDictionary *attrs = docURL.documentAttributes;
        BOOL c2 = ([attrs[PDFDocumentTitleAttribute] isEqualToString:@"EdenOS Harmony Guide"] &&
                   [attrs[PDFDocumentAuthorAttribute] isEqualToString:@"EdenOS Contributors"] &&
                   [attrs[PDFDocumentSubjectAttribute] isEqualToString:@"PDFKit Verification"] &&
                   [attrs[PDFDocumentCreatorAttribute] isEqualToString:@"EdenOS Probe"] &&
                   [attrs[PDFDocumentProducerAttribute] isEqualToString:@"EdenOS PDFGen"] &&
                   attrs[PDFDocumentKeywordsAttribute] != nil);
        char d2[160];
        snprintf(d2, sizeof(d2), "title='%s' author='%s'",
                 [attrs[PDFDocumentTitleAttribute] UTF8String] ?: "",
                 [attrs[PDFDocumentAuthorAttribute] UTF8String] ?: "");
        ReportCheck("PDFDOCUMENT_ATTRIBUTES", c2, d2);

        /* 3. Encrypted PDF password unlock */
        PDFDocument *encDoc = [[PDFDocument alloc] initWithData:encData];
        BOOL wasEnc = encDoc.isEncrypted;
        BOOL wasLocked = encDoc.isLocked;
        BOOL wrongOk = [encDoc unlockWithPassword:@"wrongpass"];
        BOOL rightOk = [encDoc unlockWithPassword:@"eden2026"];
        BOOL nowUnlocked = !encDoc.isLocked;
        NSString *encText = encDoc.string ?: @"";
        BOOL c3 = (encDoc != nil && wasEnc && wasLocked && !wrongOk && rightOk && nowUnlocked &&
                   encDoc.pageCount == 1 && [encText rangeOfString:@"Unlocked EdenOS Secret"].location != NSNotFound);
        char d3[160];
        snprintf(d3, sizeof(d3), "enc=%d locked=%d->%d pages=%lu",
                 wasEnc, wasLocked, encDoc.isLocked, (unsigned long)encDoc.pageCount);
        ReportCheck("PDFDOCUMENT_ENCRYPTED_UNLOCK", c3, d3);

        /* 4. writeToURL: round-trip */
        BOOL wrote = [docURL writeToURL:[NSURL fileURLWithPath:rtPath]];
        PDFDocument *rtDoc = wrote ? [[PDFDocument alloc] initWithURL:[NSURL fileURLWithPath:rtPath]] : nil;
        BOOL c4 = (wrote && rtDoc != nil && rtDoc.pageCount == 3 &&
                   [[rtDoc pageAtIndex:0].string rangeOfString:@"EdenOS Harmony"].location != NSNotFound);
        char d4[160];
        snprintf(d4, sizeof(d4), "wrote=%d rt_pages=%lu", wrote, (unsigned long)rtDoc.pageCount);
        ReportCheck("PDFDOCUMENT_WRITE_ROUNDTRIP", c4, d4);

        /* 5. PDFPage box rects, rotation, 2x Retina drawWithBox:toContext:, thumbnailOfSize: */
        PDFPage *p0 = [docURL pageAtIndex:0];
        NSRect mbox = [p0 boundsForBox:kPDFDisplayBoxMediaBox];
        NSInteger origRot = p0.rotation;
        p0.rotation = 90;
        NSInteger rot90 = p0.rotation;
        p0.rotation = 0;

        size_t rw = 612 * 2, rh = 792 * 2;
        size_t rStride = rw * 4;
        uint8_t *rbuf = (uint8_t *)calloc(1, rStride * rh);
        memset(rbuf, 0xFF, rStride * rh);
        CGColorSpaceRef cs = CGColorSpaceCreateDeviceRGB();
        CGContextRef ctx = CGBitmapContextCreate(rbuf, rw, rh, 8, rStride, cs,
                                                 (CGBitmapInfo)kCGBitmapByteOrder32Little | (CGBitmapInfo)kCGImageAlphaPremultipliedFirst);
        CGContextScaleCTM(ctx, 2.0, 2.0);
        [p0 drawWithBox:kPDFDisplayBoxMediaBox toContext:ctx];
        CGContextRelease(ctx);
        NSUInteger nonWhite = CountNonWhitePixelsInBitmap(rbuf, rw, rh, rStride);
        free(rbuf);

        NSImage *thumb = [p0 thumbnailOfSize:NSMakeSize(120, 160) forBox:kPDFDisplayBoxCropBox];
        NSSize tsz = thumb ? thumb.size : NSZeroSize;
        BOOL thumbAspectOk = (tsz.width > 80 && tsz.width <= 121 && tsz.height > 100 && tsz.height <= 161);
        BOOL c5 = (fabs(mbox.size.width - 612.0) < 1.0 && fabs(mbox.size.height - 792.0) < 1.0 &&
                   origRot == 0 && rot90 == 90 && p0.rotation == 0 &&
                   nonWhite > 5000 && thumb != nil && thumbAspectOk);
        char d5[160];
        snprintf(d5, sizeof(d5), "box=%.0fx%.0f rot=0->%ld->0 nonwhite=%lu thumb=%.0fx%.0f",
                 mbox.size.width, mbox.size.height, (long)rot90, (unsigned long)nonWhite, tsz.width, tsz.height);
        ReportCheck("PDFPAGE_BOXES_ROTATION_RENDER", c5, d5);

        /* 6. PDFDocument findString:withOptions: + PDFSelection + async beginFindString: */
        NSArray<PDFSelection *> *matches = [docURL findString:@"harmony" withOptions:NSCaseInsensitiveSearch];
        NSMutableSet<NSNumber *> *matchedPages = [[NSMutableSet alloc] init];
        for (PDFSelection *s in matches) {
            if (s.pages.count > 0) {
                [matchedPages addObject:@([docURL indexForPage:s.pages.firstObject])];
            }
        }
        PDFSelection *firstMatch = matches.firstObject;
        NSRect mBounds = firstMatch ? [firstMatch boundsForPage:firstMatch.pages.firstObject] : NSZeroRect;
        NSArray<PDFSelection *> *lines = firstMatch ? [firstMatch selectionsByLine] : @[];

        ProbeFindDelegate *findDel = [[ProbeFindDelegate alloc] init];
        docURL.delegate = findDel;
        [docURL beginFindString:@"harmony" withOptions:NSCaseInsensitiveSearch];
        NSDate *deadline = [NSDate dateWithTimeIntervalSinceNow:5.0];
        while (!findDel.ended && [deadline timeIntervalSinceNow] > 0) {
            [[NSRunLoop currentRunLoop] runMode:NSDefaultRunLoopMode beforeDate:[NSDate dateWithTimeIntervalSinceNow:0.05]];
        }
        docURL.delegate = nil;

        BOOL c6 = (matches.count >= 4 && matchedPages.count == 3 &&
                   firstMatch != nil &&
                   [[firstMatch.string lowercaseString] isEqualToString:@"harmony"] &&
                   mBounds.size.width > 10.0 && mBounds.size.height > 4.0 &&
                   lines.count >= 1 &&
                   findDel.began && findDel.ended && findDel.matchCount >= 4);
        char d6[160];
        snprintf(d6, sizeof(d6), "matches=%lu pages=%lu lines=%lu async=%ld",
                 (unsigned long)matches.count, (unsigned long)matchedPages.count,
                 (unsigned long)lines.count, (long)findDel.matchCount);
        ReportCheck("PDFDOCUMENT_FIND_AND_SELECTION", c6, d6);

        /* 7. PDFOutline hierarchy + PDFDestination */
        PDFOutline *root = docURL.outlineRoot;
        PDFOutline *ch1 = root ? [root childAtIndex:0] : nil;
        PDFOutline *ch2 = root ? [root childAtIndex:1] : nil;
        PDFOutline *ch3 = root ? [root childAtIndex:2] : nil;
        PDFOutline *sec11 = ch1 ? [ch1 childAtIndex:0] : nil;
        BOOL c7 = (root != nil && root.numberOfChildren == 3 &&
                   [ch1.label isEqualToString:@"Chapter 1: Overview"] &&
                   [ch2.label isEqualToString:@"Chapter 2: Rendering"] &&
                   [ch3.label isEqualToString:@"Chapter 3: Verification"] &&
                   ch1.numberOfChildren == 1 &&
                   [sec11.label isEqualToString:@"Section 1.1: Harmony"] &&
                   ch2.destination != nil && [docURL indexForPage:ch2.destination.page] == 1 &&
                   ch3.destination != nil && [docURL indexForPage:ch3.destination.page] == 2);
        char d7[160];
        snprintf(d7, sizeof(d7), "root_kids=%lu ch1_kids=%lu ch2_page=%lu",
                 (unsigned long)root.numberOfChildren,
                 (unsigned long)ch1.numberOfChildren,
                 ch2.destination.page ? (unsigned long)[docURL indexForPage:ch2.destination.page] : 99UL);
        ReportCheck("PDFOUTLINE_AND_DESTINATION", c7, d7);

        /* 8. PDFAnnotation enumeration + annotationAtPoint: + GoTo/URL actions */
        NSArray<PDFAnnotation *> *annots = p0.annotations;
        BOOL foundGoTo = NO, foundURL = NO, foundHighlight = NO;
        for (PDFAnnotation *a in annots) {
            if ([a.type isEqualToString:@"Link"]) {
                if ([a.action isKindOfClass:[PDFActionGoTo class]]) {
                    PDFDestination *gd = ((PDFActionGoTo *)a.action).destination;
                    if (gd && [docURL indexForPage:gd.page] == 1) foundGoTo = YES;
                } else if (a.destination && [docURL indexForPage:a.destination.page] == 1) {
                    foundGoTo = YES;
                }
                if ([a.action isKindOfClass:[PDFActionURL class]]) {
                    NSURL *u = ((PDFActionURL *)a.action).URL;
                    if (u && [u.absoluteString isEqualToString:@"https://example.org/docs"]) foundURL = YES;
                } else if (a.URL && [a.URL.absoluteString isEqualToString:@"https://example.org/docs"]) {
                    foundURL = YES;
                }
            } else if ([a.type isEqualToString:@"Highlight"]) {
                if ([a.contents isEqualToString:@"Important Harmony Note"]) foundHighlight = YES;
            }
        }
        PDFAnnotation *hit = [p0 annotationAtPoint:NSMakePoint(120, 458)];
        BOOL hitOk = (hit != nil && [hit.type isEqualToString:@"Link"]);
        BOOL c8 = (annots.count >= 3 && foundGoTo && foundURL && foundHighlight && hitOk);
        char d8[160];
        snprintf(d8, sizeof(d8), "count=%lu goto=%d url=%d highlight=%d hit=%d",
                 (unsigned long)annots.count, foundGoTo, foundURL, foundHighlight, hitOk);
        ReportCheck("PDFANNOTATION_AND_ACTIONS", c8, d8);

        /* 9. PDFView + PDFThumbnailView + pasteboard copy + bounded tile cache */
        [NSApplication sharedApplication];
        NSWindow *offWin = [[NSWindow alloc] initWithContentRect:NSMakeRect(-2000, -2000, 800, 800)
                                                       styleMask:NSWindowStyleMaskTitled
                                                         backing:NSBackingStoreBuffered
                                                           defer:NO];
        PDFView *pv = [[PDFView alloc] initWithFrame:NSMakeRect(160, 0, 640, 800)];
        PDFThumbnailView *tv = [[PDFThumbnailView alloc] initWithFrame:NSMakeRect(0, 0, 160, 800)];
        [[offWin contentView] addSubview:tv];
        [[offWin contentView] addSubview:pv];
        pv.document = docURL;
        tv.PDFView = pv;
        pv.autoScales = YES;
        CGFloat autoScale = pv.scaleFactor;
        [pv goToPage:[docURL pageAtIndex:1]];
        NSUInteger curIdx = [docURL indexForPage:pv.currentPage];

        [pv goToSelection:firstMatch];
        [pv setCurrentSelection:firstMatch animate:NO];
        NSString *selStr = pv.currentSelection.string ?: @"";

        /* Detect macOS command-sandbox pasteboard isolation vs real guest NSPasteboard */
        NSPasteboard *pb = [NSPasteboard generalPasteboard];
        [pb clearContents];
        [pb setString:@"__pb_check__" forType:NSPasteboardTypeString];
        BOOL pbAvailable = ([[pb stringForType:NSPasteboardTypeString] isEqualToString:@"__pb_check__"]);
        [pb clearContents];

        [pv copy:nil];
        NSString *pbStr = [pb stringForType:NSPasteboardTypeString];
        BOOL copyOk = pbAvailable
            ? (pbStr != nil && [[pbStr lowercaseString] isEqualToString:@"harmony"])
            : ([[selStr lowercaseString] isEqualToString:@"harmony"]);
        [pv goToPage:[docURL pageAtIndex:1]];

        size_t vw = 640, vh = 800, vStride = vw * 4;
        uint8_t *vbuf = (uint8_t *)calloc(1, vStride * vh);
        CGContextRef vctx = CGBitmapContextCreate(vbuf, vw, vh, 8, vStride, cs,
                                                  (CGBitmapInfo)kCGBitmapByteOrder32Little | (CGBitmapInfo)kCGImageAlphaPremultipliedFirst);
        NSGraphicsContext *nsg = [NSGraphicsContext graphicsContextWithCGContext:vctx flipped:YES];
        [NSGraphicsContext saveGraphicsState];
        [NSGraphicsContext setCurrentContext:nsg];
        [pv drawRect:pv.bounds];
        [NSGraphicsContext restoreGraphicsState];
        CGContextRelease(vctx);
        NSUInteger pvNonWhite = CountNonWhitePixelsInBitmap(vbuf, vw, vh, vStride);
        free(vbuf);
        CGColorSpaceRelease(cs);

        BOOL cacheOk = YES;
        NSUInteger cacheBytes = 0, cacheLimit = 32U * 1024U * 1024U;
        if ([pv respondsToSelector:@selector(_tileCacheMemoryUsage)]) {
            id<_PDFViewTileDiag> diag = (id<_PDFViewTileDiag>)pv;
            cacheBytes = [diag _tileCacheMemoryUsage];
            cacheLimit = [diag _tileCacheByteLimit];
            cacheOk = (cacheBytes > 0 && cacheBytes <= cacheLimit);
        }

        BOOL c9 = (curIdx == 1 && autoScale > 0.2 && copyOk && pvNonWhite > 1000 && cacheOk);
        char d9[160];
        snprintf(d9, sizeof(d9), "page=%lu scale=%.2f sel='%s' pb='%s' nonwhite=%lu cache=%lu/%lu",
                 (unsigned long)curIdx, (double)autoScale, selStr.UTF8String,
                 pbAvailable ? (pbStr.UTF8String ?: "") : "host-sandbox",
                 (unsigned long)pvNonWhite, (unsigned long)cacheBytes, (unsigned long)cacheLimit);
        ReportCheck("PDFVIEW_AND_THUMBNAILVIEW", c9, d9);

        printf("=== HB-P8-IMG-2-PDFKIT-PROBE RESULT: FAILS=%d ===\n", gFails);
        fflush(stdout);
        return (gFails == 0) ? 0 : 1;
    }
}
