/*
 * E7 clean-room digest implementations for the kernel corecrypto KPI.
 *
 * Written from Apple's published xnu corecrypto HEADERS only
 * (Kernel/xnu/EXTERNAL_HEADERS/corecrypto/ccdigest.h, ccmode* et al.,
 * APSL) for the struct layouts and context accessors, plus the public
 * standards: RFC 1321 (MD5), FIPS 180-4 (SHA-1, SHA-224/256/384/512).
 * No Apple corecrypto source and no Darling/GPL code was read or copied.
 * Every constant below comes from those standards.
 */
#include <corecrypto/ccdigest.h>
#include <corecrypto/ccmd5.h>
#include <corecrypto/ccsha1.h>
#include <corecrypto/ccsha2.h>

/* ---- byte order (portable, no kernel/ userspace dependency) ------------- */
static uint32_t ld32le(const unsigned char *p)
{
    return (uint32_t)p[0] | ((uint32_t)p[1] << 8) | ((uint32_t)p[2] << 16) | ((uint32_t)p[3] << 24);
}
static uint32_t ld32be(const unsigned char *p)
{
    return ((uint32_t)p[0] << 24) | ((uint32_t)p[1] << 16) | ((uint32_t)p[2] << 8) | (uint32_t)p[3];
}
static uint64_t ld64be(const unsigned char *p)
{
    uint64_t v = 0;
    for (int i = 0; i < 8; i++) v = (v << 8) | p[i];
    return v;
}
static void st32le(unsigned char *p, uint32_t v)
{
    for (int i = 0; i < 4; i++) p[i] = (unsigned char)(v >> (8 * i));
}
static void st32be(unsigned char *p, uint32_t v)
{
    for (int i = 0; i < 4; i++) p[i] = (unsigned char)(v >> (8 * (3 - i)));
}
static void st64be(unsigned char *p, uint64_t v)
{
    for (int i = 0; i < 8; i++) p[i] = (unsigned char)(v >> (8 * (7 - i)));
}
#define ROTL32(x, n) (((x) << (n)) | ((x) >> (32 - (n))))
#define ROTR64(x, n) (((x) >> (n)) | ((x) << (64 - (n))))

/* ---- MD5 (RFC 1321) ----------------------------------------------------- */
/* K[i] = floor(abs(sin(i+1)) * 2^32), RFC 1321 table. */
static const uint32_t md5_k[64] = {
    0xd76aa478,0xe8c7b756,0x242070db,0xc1bdceee,0xf57c0faf,0x4787c62a,0xa8304613,0xfd469501,
    0x698098d8,0x8b44f7af,0xffff5bb1,0x895cd7be,0x6b901122,0xfd987193,0xa679438e,0x49b40821,
    0xf61e2562,0xc040b340,0x265e5a51,0xe9b6c7aa,0xd62f105d,0x02441453,0xd8a1e681,0xe7d3fbc8,
    0x21e1cde6,0xc33707d6,0xf4d50d87,0x455a14ed,0xa9e3e905,0xfcefa3f8,0x676f02d9,0x8d2a4c8a,
    0xfffa3942,0x8771f681,0x6d9d6122,0xfde5380c,0xa4beea44,0x4bdecfa9,0xf6bb4b60,0xbebfbc70,
    0x289b7ec6,0xeaa127fa,0xd4ef3085,0x04881d05,0xd9d4d039,0xe6db99e5,0x1fa27cf8,0xc4ac5665,
    0xf4292244,0x432aff97,0xab9423a7,0xfc93a039,0x655b59c3,0x8f0ccc92,0xffeff47d,0x85845dd1,
    0x6fa87e4f,0xfe2ce6e0,0xa3014314,0x4e0811a1,0xf7537e82,0xbd3af235,0x2ad7d2bb,0xeb86d391
};
static const unsigned char md5_s[64] = {
    7,12,17,22, 7,12,17,22, 7,12,17,22, 7,12,17,22,
    5, 9,14,20, 5, 9,14,20, 5, 9,14,20, 5, 9,14,20,
    4,11,16,23, 4,11,16,23, 4,11,16,23, 4,11,16,23,
    6,10,15,21, 6,10,15,21, 6,10,15,21, 6,10,15,21
};
const uint32_t eden_md5_initial_state[4] = { 0x67452301, 0xefcdab89, 0x98badcfe, 0x10325476 };

static void md5_compress(ccdigest_state_t state, size_t nblocks, const void *data)
{
    uint32_t *s = (uint32_t *)state;
    const unsigned char *p = (const unsigned char *)data;
    for (size_t b = 0; b < nblocks; b++, p += 64) {
        uint32_t m[16];
        for (int i = 0; i < 16; i++) m[i] = ld32le(p + 4 * i);
        uint32_t a = s[0], bb = s[1], c = s[2], d = s[3];
        for (int i = 0; i < 64; i++) {
            uint32_t f; int g;
            if (i < 16) { f = (bb & c) | (~bb & d); g = i; }
            else if (i < 32) { f = (d & bb) | (~d & c); g = (5 * i + 1) % 16; }
            else if (i < 48) { f = bb ^ c ^ d; g = (3 * i + 5) % 16; }
            else { f = c ^ (bb | ~d); g = (7 * i) % 16; }
            uint32_t t = d;
            d = c; c = bb;
            bb = bb + ROTL32(a + f + md5_k[i] + m[g], md5_s[i]);
            a = t;
        }
        s[0] += a; s[1] += bb; s[2] += c; s[3] += d;
    }
}

/* ---- SHA-1 (FIPS 180-4) -------------------------------------------------- */
const uint32_t eden_sha1_initial_state[5] = {
    0x67452301, 0xEFCDAB89, 0x98BADCFE, 0x10325476, 0xC3D2E1F0
};

static void sha1_compress(ccdigest_state_t state, size_t nblocks, const void *data)
{
    uint32_t *s = (uint32_t *)state;
    const unsigned char *p = (const unsigned char *)data;
    for (size_t b = 0; b < nblocks; b++, p += 64) {
        uint32_t w[80];
        for (int i = 0; i < 16; i++) w[i] = ld32be(p + 4 * i);
        for (int i = 16; i < 80; i++)
            w[i] = ROTL32(w[i-3] ^ w[i-8] ^ w[i-14] ^ w[i-16], 1);
        uint32_t a = s[0], bb = s[1], c = s[2], d = s[3], e = s[4];
        for (int i = 0; i < 80; i++) {
            uint32_t f, k;
            if (i < 20) { f = (bb & c) | (~bb & d); k = 0x5A827999; }
            else if (i < 40) { f = bb ^ c ^ d; k = 0x6ED9EBA1; }
            else if (i < 60) { f = (bb & c) | (bb & d) | (c & d); k = 0x8F1BBCDC; }
            else { f = bb ^ c ^ d; k = 0xCA62C1D6; }
            uint32_t t = ROTL32(a, 5) + f + e + k + w[i];
            e = d; d = c; c = ROTL32(bb, 30); bb = a; a = t;
        }
        s[0] += a; s[1] += bb; s[2] += c; s[3] += d; s[4] += e;
    }
}

/* ---- SHA-224/256 (FIPS 180-4) ------------------------------------------- */
static const uint32_t k256[64] = {
    0x428a2f98,0x71374491,0xb5c0fbcf,0xe9b5dba5,0x3956c25b,0x59f111f1,0x923f82a4,0xab1c5ed5,
    0xd807aa98,0x12835b01,0x243185be,0x550c7dc3,0x72be5d74,0x80deb1fe,0x9bdc06a7,0xc19bf174,
    0xe49b69c1,0xefbe4786,0x0fc19dc6,0x240ca1cc,0x2de92c6f,0x4a7484aa,0x5cb0a9dc,0x76f988da,
    0x983e5152,0xa831c66d,0xb00327c8,0xbf597fc7,0xc6e00bf3,0xd5a79147,0x06ca6351,0x14292967,
    0x27b70a85,0x2e1b2138,0x4d2c6dfc,0x53380d13,0x650a7354,0x766a0abb,0x81c2c92e,0x92722c85,
    0xa2bfe8a1,0xa81a664b,0xc24b8b70,0xc76c51a3,0xd192e819,0xd6990624,0xf40e3585,0x106aa070,
    0x19a4c116,0x1e376c08,0x2748774c,0x34b0bcb5,0x391c0cb3,0x4ed8aa4a,0x5b9cca4f,0x682e6ff3,
    0x748f82ee,0x78a5636f,0x84c87814,0x8cc70208,0x90befffa,0xa4506ceb,0xbef9a3f7,0xc67178f2
};
static uint32_t sha256_initial[8] = {
    0x6a09e667,0xbb67ae85,0x3c6ef372,0xa54ff53a,0x510e527f,0x9b05688c,0x1f83d9ab,0x5be0cd19
};
static uint32_t sha224_initial[8] = {
    0xc1059ed8,0x367cd507,0x3070dd17,0xf70e5939,0xffc00b31,0x68581511,0x64f98fa7,0xbefa4fa4
};
#define S0(x) (ROTR32(x,2) ^ ROTR32(x,13) ^ ROTR32(x,22))
#define S1(x) (ROTR32(x,6) ^ ROTR32(x,11) ^ ROTR32(x,25))
#define s0(x) (ROTR32(x,7) ^ ROTR32(x,18) ^ ((x) >> 3))
#define s1(x) (ROTR32(x,17) ^ ROTR32(x,19) ^ ((x) >> 10))
#define ROTR32(x,n) (((x) >> (n)) | ((x) << (32 - (n))))
static void sha256_compress(ccdigest_state_t state, size_t nblocks, const void *data)
{
    uint32_t *s = (uint32_t *)state;
    const unsigned char *p = (const unsigned char *)data;
    for (size_t b = 0; b < nblocks; b++, p += 64) {
        uint32_t w[64];
        for (int i = 0; i < 16; i++) w[i] = ld32be(p + 4 * i);
        for (int i = 16; i < 64; i++) w[i] = s1(w[i-2]) + w[i-7] + s0(w[i-15]) + w[i-16];
        uint32_t a=s[0],bb=s[1],c=s[2],d=s[3],e=s[4],f=s[5],g=s[6],h=s[7];
        for (int i = 0; i < 64; i++) {
            uint32_t t1 = h + S1(e) + ((e & f) ^ (~e & g)) + k256[i] + w[i];
            uint32_t t2 = S0(a) + ((a & bb) ^ (a & c) ^ (bb & c));
            h=g; g=f; f=e; e=d+t1; d=c; c=bb; bb=a; a=t1+t2;
        }
        s[0]+=a; s[1]+=bb; s[2]+=c; s[3]+=d; s[4]+=e; s[5]+=f; s[6]+=g; s[7]+=h;
    }
}

/* ---- SHA-384/512 (FIPS 180-4) ------------------------------------------- */
static const uint64_t k512[80] = {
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
static uint64_t sha512_initial[8] = {
    0x6a09e667f3bcc908ULL,0xbb67ae8584caa73bULL,0x3c6ef372fe94f82bULL,0xa54ff53a5f1d36f1ULL,
    0x510e527fade682d1ULL,0x9b05688c2b3e6c1fULL,0x1f83d9abfb41bd6bULL,0x5be0cd19137e2179ULL
};
static uint64_t sha384_initial[8] = {
    0xcbbb9d5dc1059ed8ULL,0x629a292a367cd507ULL,0x9159015a3070dd17ULL,0x152fecd8f70e5939ULL,
    0x67332667ffc00b31ULL,0x8eb44a8768581511ULL,0xdb0c2e0d64f98fa7ULL,0x47b5481dbefa4fa4ULL
};
#define ROTR64(x,n) (((x) >> (n)) | ((x) << (64 - (n))))
#define B0(x) (ROTR64(x,28) ^ ROTR64(x,34) ^ ROTR64(x,39))
#define B1(x) (ROTR64(x,14) ^ ROTR64(x,18) ^ ROTR64(x,41))
#define b0(x) (ROTR64(x,1) ^ ROTR64(x,8) ^ ((x) >> 7))
#define b1(x) (ROTR64(x,19) ^ ROTR64(x,61) ^ ((x) >> 6))
static void sha512_compress(ccdigest_state_t state, size_t nblocks, const void *data)
{
    uint64_t *s = (uint64_t *)state;
    const unsigned char *p = (const unsigned char *)data;
    for (size_t b = 0; b < nblocks; b++, p += 128) {
        uint64_t w[80];
        for (int i = 0; i < 16; i++) w[i] = ld64be(p + 8 * i);
        for (int i = 16; i < 80; i++)
            w[i] = b1(w[i-2]) + w[i-7] + b0(w[i-15]) + w[i-16];
        uint64_t a=s[0],bb=s[1],c=s[2],d=s[3],e=s[4],f=s[5],g=s[6],h=s[7];
        for (int i = 0; i < 80; i++) {
            uint64_t t1 = h + B1(e) + ((e & f) ^ (~e & g)) + k512[i] + w[i];
            uint64_t t2 = B0(a) + ((a & bb) ^ (a & c) ^ (bb & c));
            h=g; g=f; f=e; e=d+t1; d=c; c=bb; bb=a; a=t1+t2;
        }
        s[0]+=a; s[1]+=bb; s[2]+=c; s[3]+=d; s[4]+=e; s[5]+=f; s[6]+=g; s[7]+=h;
    }
}

/* ---- generic KPI driver -------------------------------------------------- */
void cc_clear(size_t len, void *dst);

void ccdigest_init(const struct ccdigest_info *di, ccdigest_ctx_t ctx)
{
    unsigned char *c = (unsigned char *)ctx;
    cc_clear(ccdigest_di_size(di), c);
    unsigned char *st = (unsigned char *)ccdigest_state(di, ctx);
    for (size_t i = 0; i < di->state_size; i++) st[i] = ((const unsigned char *)di->initial_state)[i];
}

void ccdigest_update(const struct ccdigest_info *di, ccdigest_ctx_t ctx,
                     size_t len, const void *data)
{
    if (len == 0) return;  /* an empty update must preserve pending state */
    const unsigned char *p = (const unsigned char *)data;
    size_t bs = di->block_size;
    unsigned int num = ccdigest_num(di, ctx);
    unsigned char *buf = (unsigned char *)ccdigest_data(di, ctx);
    if (num) {
        size_t need = bs - num;
        if (need > len) need = len;
        for (size_t i = 0; i < need; i++) buf[num + i] = p[i];
        num += (unsigned int)need; p += need; len -= need;
        if (num == bs) {
            di->compress(ccdigest_state(di, ctx), 1, buf);
            ccdigest_nbits(di, ctx) += (uint64_t)bs * 8;
            num = 0;
        }
    }
    if (len >= bs) {
        size_t nb = len / bs;
        di->compress(ccdigest_state(di, ctx), nb, p);
        ccdigest_nbits(di, ctx) += (uint64_t)nb * bs * 8;
        p += nb * bs; len -= nb * bs;
    }
    for (size_t i = 0; i < len; i++) buf[i] = p[i];
    ccdigest_num(di, ctx) = (unsigned int)(num + len);
}

/* length field: 0 = 64-bit little endian (MD5), 1 = 64-bit big endian,
 * 2 = 128-bit big endian (SHA-384/512). */
static void e7_final(const struct ccdigest_info *di, ccdigest_ctx_t ctx,
                     unsigned char *digest, int lenstyle)
{
    size_t bs = di->block_size;
    unsigned int num = ccdigest_num(di, ctx);
    const unsigned char *buf = (const unsigned char *)ccdigest_data(di, ctx);
    size_t lsz = (lenstyle == 2) ? 16 : 8;
    unsigned char pad[256];
    /* Total padded length: one block if the 0x80 byte and the length field
     * fit, otherwise two.  It must be a multiple of block_size. */
    size_t need = (num + 1 + lsz <= bs) ? bs : 2 * bs;
    for (size_t i = 0; i < num; i++) pad[i] = buf[i];
    pad[num] = 0x80;
    for (size_t i = num + 1; i < need; i++) pad[i] = 0;
    uint64_t bits = ccdigest_nbits(di, ctx) + (uint64_t)num * 8;
    if (lenstyle == 0) {
        for (int i = 0; i < 8; i++) pad[need - 8 + i] = (unsigned char)(bits >> (8 * i));
    } else if (lenstyle == 1) {
        st64be(pad + need - 8, bits);
    } else {
        for (int i = 0; i < 8; i++) pad[need - 16 + i] = 0;
        st64be(pad + need - 8, bits);
    }
    di->compress(ccdigest_state(di, ctx), need / bs, pad);
    unsigned char *st = (unsigned char *)ccdigest_state(di, ctx);
    if (lenstyle == 0) {
        for (size_t i = 0; i < di->output_size; i++) digest[i] = st[i];
    } else if (di->state_size == 64) {
        for (size_t i = 0; i < di->output_size / 8; i++)
            st64be(digest + 8 * i, ((uint64_t *)st)[i]);
    } else {
        for (size_t i = 0; i < di->output_size / 4; i++)
            st32be(digest + 4 * i, ((uint32_t *)st)[i]);
    }
}

void eden_digest_final_64le(const struct ccdigest_info *di, ccdigest_ctx_t ctx, unsigned char *digest)
{
    e7_final(di, ctx, digest, 0);
}
void eden_digest_final_64be(const struct ccdigest_info *di, ccdigest_ctx_t ctx, unsigned char *digest)
{
    e7_final(di, ctx, digest, 1);
}
static void e7_final_128be(const struct ccdigest_info *di, ccdigest_ctx_t ctx, unsigned char *digest)
{
    e7_final(di, ctx, digest, 2);
}
void eden_digest_final_fn(const struct ccdigest_info *di, ccdigest_ctx_t ctx, void *digest)
{
    di->final(di, ctx, (unsigned char *)digest);
}
void eden_digest_fn(const struct ccdigest_info *di, size_t len, const void *data, void *digest)
{
    ccdigest_di_decl(di, ctx);
    ccdigest_init(di, ctx);
    ccdigest_update(di, ctx, len, data);
    di->final(di, ctx, (unsigned char *)digest);
}
void eden_md5_compress(ccdigest_state_t state, size_t nblocks, const void *data)
{
    md5_compress(state, nblocks, data);
}
void eden_sha1_compress(ccdigest_state_t state, size_t nblocks, const void *data)
{
    sha1_compress(state, nblocks, data);
}

/* ---- digest_info tables (layout from xnu ccdigest.h) -------------------- */
const struct ccdigest_info eden_md5_di = {
    CCMD5_OUTPUT_SIZE, CCMD5_STATE_SIZE, CCMD5_BLOCK_SIZE, 10,
    CC_DIGEST_OID_MD5, eden_md5_initial_state, md5_compress, eden_digest_final_64le
};
const struct ccdigest_info ccsha1_ltc_di = {
    CCSHA1_OUTPUT_SIZE, CCSHA1_STATE_SIZE, CCSHA1_BLOCK_SIZE, 7,
    CC_DIGEST_OID_SHA1, eden_sha1_initial_state, sha1_compress, eden_digest_final_64be
};
const struct ccdigest_info ccsha1_eay_di = {
    CCSHA1_OUTPUT_SIZE, CCSHA1_STATE_SIZE, CCSHA1_BLOCK_SIZE, 7,
    CC_DIGEST_OID_SHA1, eden_sha1_initial_state, sha1_compress, eden_digest_final_64be
};
const struct ccdigest_info ccsha256_ltc_di = {
    CCSHA256_OUTPUT_SIZE, CCSHA256_STATE_SIZE, CCSHA256_BLOCK_SIZE, 11,
    CC_DIGEST_OID_SHA256, sha256_initial, sha256_compress, eden_digest_final_64be
};
static const struct ccdigest_info e7_sha224 = {
    CCSHA224_OUTPUT_SIZE, CCSHA256_STATE_SIZE, CCSHA256_BLOCK_SIZE, 11,
    CC_DIGEST_OID_SHA224, sha224_initial, sha256_compress, eden_digest_final_64be
};
const struct ccdigest_info ccsha384_ltc_di = {
    CCSHA384_OUTPUT_SIZE, CCSHA512_STATE_SIZE, CCSHA512_BLOCK_SIZE, 11,
    CC_DIGEST_OID_SHA384, sha384_initial, sha512_compress, e7_final_128be
};
const struct ccdigest_info ccsha512_ltc_di = {
    CCSHA512_OUTPUT_SIZE, CCSHA512_STATE_SIZE, CCSHA512_BLOCK_SIZE, 11,
    CC_DIGEST_OID_SHA512, sha512_initial, sha512_compress, e7_final_128be
};

const struct ccdigest_info *ccmd5_di(void) { return &eden_md5_di; }
const struct ccdigest_info *ccsha1_di(void) { return &ccsha1_ltc_di; }
const struct ccdigest_info *ccsha224_di(void) { return &e7_sha224; }
const struct ccdigest_info *ccsha256_di(void) { return &ccsha256_ltc_di; }
const struct ccdigest_info *ccsha384_di(void) { return &ccsha384_ltc_di; }
const struct ccdigest_info *ccsha512_di(void) { return &ccsha512_ltc_di; }
