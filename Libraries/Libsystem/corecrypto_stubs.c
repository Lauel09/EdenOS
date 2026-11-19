/*
 * corecrypto_stubs.c - user-space corecrypto digest shims for libSystem.
 *
 * dyld (libdyld.dylib) binds cc_clear, ccdigest_init, ccdigest_update and the
 * ccsha{1,256,384}_di accessors from libSystem.  On macOS these live in
 * libcorecrypto.dylib and are re-exported by libSystem.B; ravynOS has no
 * libcorecrypto.dylib, so provide them here with Apple's exact ABI:
 *   - struct ccdigest_info / ccdigest_ctx layout from xnu's ccdigest.h
 *   - state stored big-endian, like Apple's ccsha*_ltc_compress + *_final
 *
 * Apple: xnu EXTERNAL_HEADERS/corecrypto/ccdigest.h, osfmk/corecrypto/
 *        ccdigest/src/ccdigest_init.c, ccdigest_update.c,
 *        ccsha1/src/ccdigest_final_64be.c, ccsha2/src/ccsha256_ltc_*.
 */
#include <stddef.h>
#include <stdint.h>
#include <string.h>
#include <corecrypto/ccdigest.h>

/* ---- byte order helpers ------------------------------------------------ */
static uint32_t load_be32(const unsigned char *p) {
    return ((uint32_t)p[0] << 24) | ((uint32_t)p[1] << 16) |
           ((uint32_t)p[2] << 8) | (uint32_t)p[3];
}
static void store_be32(unsigned char *p, uint32_t v) {
    p[0] = (unsigned char)(v >> 24); p[1] = (unsigned char)(v >> 16);
    p[2] = (unsigned char)(v >> 8);  p[3] = (unsigned char)v;
}
static uint64_t load_be64(const unsigned char *p) {
    uint64_t v = 0; int i;
    for (i = 0; i < 8; i++) v = (v << 8) | p[i];
    return v;
}
static void store_be64(unsigned char *p, uint64_t v) {
    int i; for (i = 7; i >= 0; i--) { p[i] = (unsigned char)v; v >>= 8; }
}
static uint32_t rol32(uint32_t x, int n) { return (x << n) | (x >> (32 - n)); }
static uint32_t ror32(uint32_t x, int n) { return (x >> n) | (x << (32 - n)); }
static uint64_t ror64(uint64_t x, int n) { return (x >> n) | (x << (64 - n)); }

/* ---- ccdigest context accessors (mirror Apple's ccdigest.h macros) ----- */
#define NBITS(ctx)  (*(uint64_t *)(void *)(ctx))
#define STATE(ctx)  ((unsigned char *)(ctx) + sizeof(uint64_t))
#define BUF(di,ctx) (STATE(ctx) + (di)->state_size)
#define NUM(di,ctx) (*(unsigned int *)(void *)(BUF(di, ctx) + (di)->block_size))

void cc_clear(size_t len, void *dst) {
    volatile unsigned char *p = (volatile unsigned char *)dst;
    while (len--) *p++ = 0;
}

void ccdigest_init(const struct ccdigest_info *di, ccdigest_ctx_t ctx) {
    cc_clear(di->state_size + sizeof(uint64_t) + di->block_size + sizeof(unsigned int), ctx);
    memcpy(STATE(ctx), di->initial_state, di->state_size);
    NBITS(ctx) = 0;
    NUM(di, ctx) = 0;
}

void ccdigest_update(const struct ccdigest_info *di, ccdigest_ctx_t ctx,
                     size_t len, const void *data) {
    const unsigned char *p = (const unsigned char *)data;
    /* Apple's ccdigest_update: recover from a corrupted ctx. */
    if (NUM(di, ctx) >= di->block_size) NUM(di, ctx) = 0;
    while (len) {
        size_t room = di->block_size - NUM(di, ctx);
        size_t n = len < room ? len : room;
        memcpy(BUF(di, ctx) + NUM(di, ctx), p, n);
        NUM(di, ctx) += (unsigned int)n;
        p += n; len -= n;
        if (NUM(di, ctx) == di->block_size) {
            di->compress((ccdigest_state_t)STATE(ctx), 1, BUF(di, ctx));
            NBITS(ctx) += (uint64_t)di->block_size * 8;
            NUM(di, ctx) = 0;
        }
    }
}

/* ---- generic final callbacks ------------------------------------------ */
/* Apple keeps the chaining state in NATIVE byte order (ccdigest_state_u32 /
 * _u64) and writes it big-endian only in ccdigest_final_XXbe().  NBITS counts
 * full blocks; the remaining NUM bytes must be added before padding. */
static void final_len(const struct ccdigest_info *di, ccdigest_ctx_t ctx,
                      unsigned char *digest, size_t lenbytes, int wordsize) {
    unsigned char *buf = BUF(di, ctx);
    unsigned int num = NUM(di, ctx);
    uint64_t bits;
    if (num >= di->block_size) num = 0;   /* Apple's final_XXbe sanity check */
    bits = NBITS(ctx) + (uint64_t)num * 8;
    buf[num++] = 0x80;
    if (num > di->block_size - lenbytes) {
        memset(buf + num, 0, di->block_size - num);
        di->compress((ccdigest_state_t)STATE(ctx), 1, buf);
        num = 0;
    }
    memset(buf + num, 0, di->block_size - lenbytes - num);
    if (lenbytes == 8) {
        store_be64(buf + di->block_size - 8, bits);
    } else {
        memset(buf + di->block_size - 16, 0, 8);
        store_be64(buf + di->block_size - 8, bits);
    }
    di->compress((ccdigest_state_t)STATE(ctx), 1, buf);
    if (wordsize == 4) {
        const uint32_t *st = (const uint32_t *)(const void *)STATE(ctx);
        unsigned int i;
        for (i = 0; i < di->output_size / 4; i++) store_be32(digest + 4 * i, st[i]);
    } else {
        const uint64_t *st = (const uint64_t *)(const void *)STATE(ctx);
        unsigned int i;
        for (i = 0; i < di->output_size / 8; i++) store_be64(digest + 8 * i, st[i]);
    }
    cc_clear(di->state_size + sizeof(uint64_t) + di->block_size + sizeof(unsigned int), ctx);
}
static void final_64be(const struct ccdigest_info *di, ccdigest_ctx_t ctx, unsigned char *digest) {
    final_len(di, ctx, digest, 8, 4);
}
static void final_128be(const struct ccdigest_info *di, ccdigest_ctx_t ctx, unsigned char *digest) {
    final_len(di, ctx, digest, 16, 8);
}

/* ---- SHA-1 ------------------------------------------------------------- */
static void sha1_compress(ccdigest_state_t state, size_t nblocks, const void *data) {
    const unsigned char *p = data;
    unsigned char st[20];
    memcpy(st, state, 20);
    while (nblocks--) {
        uint32_t w[80], a, b, c, d, e; int i;
        uint32_t *s = (uint32_t *)(void *)st;
        for (i = 0; i < 16; i++) w[i] = load_be32(p + 4 * i);
        for (i = 16; i < 80; i++) w[i] = rol32(w[i-3] ^ w[i-8] ^ w[i-14] ^ w[i-16], 1);
        a = s[0]; b = s[1]; c = s[2]; d = s[3]; e = s[4];
        for (i = 0; i < 80; i++) {
            uint32_t f, k, t;
            if (i < 20) { f = (b & c) | ((~b) & d); k = 0x5A827999; }
            else if (i < 40) { f = b ^ c ^ d; k = 0x6ED9EBA1; }
            else if (i < 60) { f = (b & c) | (b & d) | (c & d); k = 0x8F1BBCDC; }
            else { f = b ^ c ^ d; k = 0xCA62C1D6; }
            t = rol32(a, 5) + f + e + k + w[i];
            e = d; d = c; c = rol32(b, 30); b = a; a = t;
        }
        s[0] += a; s[1] += b; s[2] += c; s[3] += d; s[4] += e;
        p += 64;
    }
    memcpy(state, st, 20);
}
static const uint32_t sha1_initial[5] = {
    0x67452301, 0xEFCDAB89, 0x98BADCFE, 0x10325476, 0xC3D2E1F0
};

/* ---- SHA-256 ----------------------------------------------------------- */
static const uint32_t K256[64] = {
    0x428a2f98,0x71374491,0xb5c0fbcf,0xe9b5dba5,0x3956c25b,0x59f111f1,0x923f82a4,0xab1c5ed5,
    0xd807aa98,0x12835b01,0x243185be,0x550c7dc3,0x72be5d74,0x80deb1fe,0x9bdc06a7,0xc19bf174,
    0xe49b69c1,0xefbe4786,0x0fc19dc6,0x240ca1cc,0x2de92c6f,0x4a7484aa,0x5cb0a9dc,0x76f988da,
    0x983e5152,0xa831c66d,0xb00327c8,0xbf597fc7,0xc6e00bf3,0xd5a79147,0x06ca6351,0x14292967,
    0x27b70a85,0x2e1b2138,0x4d2c6dfc,0x53380d13,0x650a7354,0x766a0abb,0x81c2c92e,0x92722c85,
    0xa2bfe8a1,0xa81a664b,0xc24b8b70,0xc76c51a3,0xd192e819,0xd6990624,0xf40e3585,0x106aa070,
    0x19a4c116,0x1e376c08,0x2748774c,0x34b0bcb5,0x391c0cb3,0x4ed8aa4a,0x5b9cca4f,0x682e6ff3,
    0x748f82ee,0x78a5636f,0x84c87814,0x8cc70208,0x90befffa,0xa4506ceb,0xbef9a3f7,0xc67178f2
};
static void sha256_compress(ccdigest_state_t state, size_t nblocks, const void *data) {
    const unsigned char *p = data;
    unsigned char st[32];
    memcpy(st, state, 32);
    while (nblocks--) {
        uint32_t w[64], a, b, c, d, e, f, g, h; int i;
        uint32_t *s = (uint32_t *)(void *)st;
        for (i = 0; i < 16; i++) w[i] = load_be32(p + 4 * i);
        for (i = 16; i < 64; i++) {
            uint32_t s0 = ror32(w[i-15],7) ^ ror32(w[i-15],18) ^ (w[i-15] >> 3);
            uint32_t s1 = ror32(w[i-2],17) ^ ror32(w[i-2],19) ^ (w[i-2] >> 10);
            w[i] = w[i-16] + s0 + w[i-7] + s1;
        }
        a=s[0]; b=s[1]; c=s[2]; d=s[3]; e=s[4]; f=s[5]; g=s[6]; h=s[7];
        for (i = 0; i < 64; i++) {
            uint32_t S1 = ror32(e,6)^ror32(e,11)^ror32(e,25);
            uint32_t ch = (e & f) ^ ((~e) & g);
            uint32_t t1 = h + S1 + ch + K256[i] + w[i];
            uint32_t S0 = ror32(a,2)^ror32(a,13)^ror32(a,22);
            uint32_t maj = (a & b) ^ (a & c) ^ (b & c);
            uint32_t t2 = S0 + maj;
            h=g; g=f; f=e; e=d+t1; d=c; c=b; b=a; a=t1+t2;
        }
        s[0]+=a; s[1]+=b; s[2]+=c; s[3]+=d; s[4]+=e; s[5]+=f; s[6]+=g; s[7]+=h;
        p += 64;
    }
    memcpy(state, st, 32);
}
static const uint32_t sha256_initial[8] = {
    0x6A09E667,0xBB67AE85,0x3C6EF372,0xA54FF53A,
    0x510E527F,0x9B05688C,0x1F83D9AB,0x5BE0CD19
};

/* ---- SHA-384 (SHA-512 core, truncated) -------------------------------- */
static const uint64_t K512[80] = {
    0x428a2f98d728ae22ULL,0x7137449123ef65cdULL,0xb5c0fbcfec4d3b2fULL,0xe9b5dba58189dbbcULL,
    0x3956c25bf348b538ULL,0x59f111f1b605d019ULL,0x923f82a4af194f9bULL,0xab1c5ed5da6d8118ULL,
    0xd807aa98a3030242ULL,0x12835b0145706fbeULL,0x243185be4ee4b28cULL,0x550c7dc3d5ffb4e2ULL,
    0x72be5d74f27b896fULL,0x80deb1fe3b1696b1ULL,0x9bdc06a725c71235ULL,0xc19bf174cf692694ULL,
    0xe49b69c19ef14ad2ULL,0xefbe4786384f25e3ULL,0x0fc19dc68b8cd5b5ULL,0x240ca1cc77ac9c65ULL,
    0x2de92c6f592b0275ULL,0x4a7484aa6ea6e483ULL,0x5cb0a9dcbd41fbd4ULL,0x76f988da831153b5ULL,
    0x983e5152ee66dfabULL,0xa831c66d2db43210ULL,0xb00327c898fb213fULL,0xbf597fc7beef0ee4ULL,
    0xc6e00bf33da88fc2ULL,0xd5a79147930aa725ULL,0x06ca6351e003826fULL,0x142929670a0e6e70ULL,
    0x27b70a8546d22ffcULL,0x2e1b21385c26c926ULL,0x4d2c6dfc5ac42aedULL,0x53380d139d95b3dfULL,
    0x650a73548baf63deULL,0x766a0abb3c77b2a8ULL,0x81c2c92e47edaee6ULL,0x92722c851482353bULL,
    0xa2bfe8a14cf10364ULL,0xa81a664bbc423001ULL,0xc24b8b70d0f89791ULL,0xc76c51a30654be30ULL,
    0xd192e819d6ef5218ULL,0xd69906245565a910ULL,0xf40e35855771202aULL,0x106aa07032bbd1b8ULL,
    0x19a4c116b8d2d0c8ULL,0x1e376c085141ab53ULL,0x2748774cdf8eeb99ULL,0x34b0bcb5e19b48a8ULL,
    0x391c0cb3c5c95a63ULL,0x4ed8aa4ae3418acbULL,0x5b9cca4f7763e373ULL,0x682e6ff3d6b2b8a3ULL,
    0x748f82ee5defb2fcULL,0x78a5636f43172f60ULL,0x84c87814a1f0ab72ULL,0x8cc702081a6439ecULL,
    0x90befffa23631e28ULL,0xa4506cebde82bde9ULL,0xbef9a3f7b2c67915ULL,0xc67178f2e372532bULL,
    0xca273eceea26619cULL,0xd186b8c721c0c207ULL,0xeada7dd6cde0eb1eULL,0xf57d4f7fee6ed178ULL,
    0x06f067aa72176fbaULL,0x0a637dc5a2c898a6ULL,0x113f9804bef90daeULL,0x1b710b35131c471bULL,
    0x28db77f523047d84ULL,0x32caab7b40c72493ULL,0x3c9ebe0a15c9bebcULL,0x431d67c49c100d4cULL,
    0x4cc5d4becb3e42b6ULL,0x597f299cfc657e2aULL,0x5fcb6fab3ad6faecULL,0x6c44198c4a475817ULL
};
static void sha512_compress(ccdigest_state_t state, size_t nblocks, const void *data) {
    const unsigned char *p = data;
    unsigned char st[64];
    memcpy(st, state, 64);
    while (nblocks--) {
        uint64_t w[80], a, b, c, d, e, f, g, h; int i;
        uint64_t *s = (uint64_t *)(void *)st;
        for (i = 0; i < 16; i++) w[i] = load_be64(p + 8 * i);
        for (i = 16; i < 80; i++) {
            uint64_t s0 = ror64(w[i-15],1)^ror64(w[i-15],8)^(w[i-15]>>7);
            uint64_t s1 = ror64(w[i-2],19)^ror64(w[i-2],61)^(w[i-2]>>6);
            w[i] = w[i-16] + s0 + w[i-7] + s1;
        }
        a=s[0]; b=s[1]; c=s[2]; d=s[3]; e=s[4]; f=s[5]; g=s[6]; h=s[7];
        for (i = 0; i < 80; i++) {
            uint64_t S1 = ror64(e,14)^ror64(e,18)^ror64(e,41);
            uint64_t ch = (e & f) ^ ((~e) & g);
            uint64_t t1 = h + S1 + ch + K512[i] + w[i];
            uint64_t S0 = ror64(a,28)^ror64(a,34)^ror64(a,39);
            uint64_t maj = (a & b) ^ (a & c) ^ (b & c);
            uint64_t t2 = S0 + maj;
            h=g; g=f; f=e; e=d+t1; d=c; c=b; b=a; a=t1+t2;
        }
        s[0]+=a; s[1]+=b; s[2]+=c; s[3]+=d; s[4]+=e; s[5]+=f; s[6]+=g; s[7]+=h;
        p += 128;
    }
    memcpy(state, st, 64);
}
static const uint64_t sha384_initial[8] = {
    0xcbbb9d5dc1059ed8ULL,0x629a292a367cd507ULL,0x9159015a3070dd17ULL,0x152fecd8f70e5939ULL,
    0x67332667ffc00b31ULL,0x8eb44a8768581511ULL,0xdb0c2e0d64f98fa7ULL,0x47b5481dbefa4fa4ULL
};

/* ---- digest_info objects (Apple layout / constants) ------------------- */
#define OID_SHA1  ((const unsigned char *)"\x06\x05\x2b\x0e\x03\x02\x1a")
#define OID_SHA256 ((const unsigned char *)"\x06\x09\x60\x86\x48\x01\x65\x03\x04\x02\x01")
#define OID_SHA384 ((const unsigned char *)"\x06\x09\x60\x86\x48\x01\x65\x03\x04\x02\x02")

static const struct ccdigest_info di_sha1 = {
    20, 20, 64, 7, OID_SHA1, sha1_initial, sha1_compress, final_64be
};
static const struct ccdigest_info di_sha256 = {
    32, 32, 64, 9, OID_SHA256, sha256_initial, sha256_compress, final_64be
};
static const struct ccdigest_info di_sha384 = {
    48, 64, 128, 9, OID_SHA384, sha384_initial, sha512_compress, final_128be
};

const struct ccdigest_info *ccsha1_di(void)   { return &di_sha1; }
const struct ccdigest_info *ccsha256_di(void) { return &di_sha256; }
const struct ccdigest_info *ccsha384_di(void) { return &di_sha384; }
