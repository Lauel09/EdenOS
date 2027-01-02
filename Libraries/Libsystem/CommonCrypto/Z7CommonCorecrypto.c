/*
 * Z7: corecrypto KDF + GCM SPIs used by host-built binaries.
 *
 * Apple open source: corecrypto/cchkdf.h, ccaes.h, ccmode.h, ccmode_impl.h,
 * ccdigest.h (vendored in this tree under Kernel/Extensions/corecrypto/include).
 * The algorithms are public standards: RFC 5869 (HKDF), NIST SP 800-38D (GCM),
 * FIPS 197 (AES).  Struct layouts and return codes follow Apple's headers and
 * a host probe (tools/tests/Z7-cryptoprobe.c).  License: Apple APL 2.0 for the
 * ABI definitions; the implementation below is EdenOS-original.
 */
#include <stdint.h>
#include <stdlib.h>
#include <string.h>

#include <corecrypto/ccdigest.h>
#include <corecrypto/ccmode_impl.h>

struct ccmode_gcm;
extern const struct ccmode_gcm *ccaes_gcm_encrypt_mode(void);
extern const struct ccmode_gcm *ccaes_gcm_decrypt_mode(void);

/* ------------------------------------------------------------------ HKDF -- */

static void
z7_hmac(const struct ccdigest_info *di,
        const void *key, size_t key_len,
        const void *data, size_t data_len,
        unsigned char *out)
{
    unsigned char k[128];              /* max supported digest block size */
    unsigned char ipad[128], opad[128];
    size_t bs = di->block_size, os = di->output_size;
    ccdigest_ctx_t ctx;
    unsigned char inner[64];

    if (bs > sizeof(k)) { memset(out, 0, os); return; }
    if (key_len > bs) {
        ctx = (ccdigest_ctx_t)malloc(ccdigest_di_size(di));
        ccdigest_init(di, ctx);
        ccdigest_update(di, ctx, key_len, key);
        ccdigest_final(di, ctx, k);
        free(ctx);
        key_len = os;
        memset(k + key_len, 0, bs - key_len);
    } else {
        memcpy(k, key, key_len);
        memset(k + key_len, 0, bs - key_len);
    }
    for (size_t i = 0; i < bs; i++) {
        ipad[i] = k[i] ^ 0x36;
        opad[i] = k[i] ^ 0x5c;
    }
    ctx = (ccdigest_ctx_t)malloc(ccdigest_di_size(di));
    ccdigest_init(di, ctx);
    ccdigest_update(di, ctx, bs, ipad);
    ccdigest_update(di, ctx, data_len, data);
    ccdigest_final(di, ctx, inner);
    ccdigest_init(di, ctx);
    ccdigest_update(di, ctx, bs, opad);
    ccdigest_update(di, ctx, os, inner);
    ccdigest_final(di, ctx, out);
    free(ctx);
}

int
cchkdf(const struct ccdigest_info *di, size_t ikmLen, const void *ikm,
       size_t saltLen, const void *salt, size_t infoLen, const void *info,
       size_t dkLen, void *dk)
{
    static const unsigned char zero_salt[32];
    unsigned char prk[64], t[64], block[256];
    size_t os = di->output_size;
    unsigned char *out = dk;

    if (os > sizeof(prk) || os == 0 || os > sizeof(t) ||
        (dkLen != 0 && dk == NULL))
        return -1;
    if (salt == NULL) { salt = zero_salt; saltLen = 0; }
    /* HKDF-Extract: PRK = HMAC(salt, IKM) */
    z7_hmac(di, salt, saltLen, ikm, ikmLen, prk);
    /* HKDF-Expand: T(i) = HMAC(PRK, T(i-1) | info | i) */
    size_t done = 0, i = 1;
    memset(t, 0, os);
    while (done < dkLen) {
        size_t n = 0;
        if (i > 1 && n + os <= sizeof(block)) { memcpy(block + n, t, os); n += os; }
        if (info && infoLen && n + infoLen <= sizeof(block)) {
            memcpy(block + n, info, infoLen); n += infoLen;
        }
        if (n + 1 > sizeof(block)) return -1;
        block[n++] = (unsigned char)i;
        z7_hmac(di, prk, os, block, n, t);
        size_t take = dkLen - done;
        if (take > os) take = os;
        memcpy(out + done, t, take);
        done += take;
        i++;
        if (i > 255) return -1;
    }
    return 0;
}

/* ------------------------------------------------------------------ AES --- */

static const unsigned char sbox[256] = {
0x63,0x7c,0x77,0x7b,0xf2,0x6b,0x6f,0xc5,0x30,0x01,0x67,0x2b,0xfe,0xd7,0xab,0x76,
0xca,0x82,0xc9,0x7d,0xfa,0x59,0x47,0xf0,0xad,0xd4,0xa2,0xaf,0x9c,0xa4,0x72,0xc0,
0xb7,0xfd,0x93,0x26,0x36,0x3f,0xf7,0xcc,0x34,0xa5,0xe5,0xf1,0x71,0xd8,0x31,0x15,
0x04,0xc7,0x23,0xc3,0x18,0x96,0x05,0x9a,0x07,0x12,0x80,0xe2,0xeb,0x27,0xb2,0x75,
0x09,0x83,0x2c,0x1a,0x1b,0x6e,0x5a,0xa0,0x52,0x3b,0xd6,0xb3,0x29,0xe3,0x2f,0x84,
0x53,0xd1,0x00,0xed,0x20,0xfc,0xb1,0x5b,0x6a,0xcb,0xbe,0x39,0x4a,0x4c,0x58,0xcf,
0xd0,0xef,0xaa,0xfb,0x43,0x4d,0x33,0x85,0x45,0xf9,0x02,0x7f,0x50,0x3c,0x9f,0xa8,
0x51,0xa3,0x40,0x8f,0x92,0x9d,0x38,0xf5,0xbc,0xb6,0xda,0x21,0x10,0xff,0xf3,0xd2,
0xcd,0x0c,0x13,0xec,0x5f,0x97,0x44,0x17,0xc4,0xa7,0x7e,0x3d,0x64,0x5d,0x19,0x73,
0x60,0x81,0x4f,0xdc,0x22,0x2a,0x90,0x88,0x46,0xee,0xb8,0x14,0xde,0x5e,0x0b,0xdb,
0xe0,0x32,0x3a,0x0a,0x49,0x06,0x24,0x5c,0xc2,0xd3,0xac,0x62,0x91,0x95,0xe4,0x79,
0xe7,0xc8,0x37,0x6d,0x8d,0xd5,0x4e,0xa9,0x6c,0x56,0xf4,0xea,0x65,0x7a,0xae,0x08,
0xba,0x78,0x25,0x2e,0x1c,0xa6,0xb4,0xc6,0xe8,0xdd,0x74,0x1f,0x4b,0xbd,0x8b,0x8a,
0x70,0x3e,0xb5,0x66,0x48,0x03,0xf6,0x0e,0x61,0x35,0x57,0xb9,0x86,0xc1,0x1d,0x9e,
0xe1,0xf8,0x98,0x11,0x69,0xd9,0x8e,0x94,0x9b,0x1e,0x87,0xe9,0xce,0x55,0x28,0xdf,
0x8c,0xa1,0x89,0x0d,0xbf,0xe6,0x42,0x68,0x41,0x99,0x2d,0x0f,0xb0,0x54,0xbb,0x16};

static unsigned char xtime(unsigned char x) {
    return (unsigned char)((x << 1) ^ ((x & 0x80) ? 0x1b : 0));
}

typedef struct {
    unsigned char rk[15][16];
    int rounds;
} z7_aes;

static void z7_aes_init(z7_aes *a, const unsigned char *key, size_t nbytes)
{
    static const unsigned char rcon[11] = {
        0,1,2,4,8,16,32,64,128,27,54};
    int nk = (int)(nbytes / 4);
    a->rounds = nk + 6;
    memcpy(a->rk[0], key, nbytes);
    int total = 4 * (a->rounds + 1);
    int rcon_idx = 1;
    for (int wi = nk; wi < total; wi++) {
        int i = wi / 4, k = wi % 4;
        const unsigned char *prev = (k == 0) ? a->rk[i-1] + 12 : a->rk[i] + (k-1)*4;
        unsigned char t[4];
        memcpy(t, prev, 4);
        if (wi % nk == 0) {
            unsigned char u = t[0];
            t[0] = (unsigned char)(sbox[t[1]] ^ rcon[rcon_idx++]);
            t[1] = sbox[t[2]]; t[2] = sbox[t[3]]; t[3] = sbox[u];
        } else if (nk > 6 && wi % nk == 4) {
            for (int j = 0; j < 4; j++) t[j] = sbox[t[j]];
        }
        const unsigned char *back = a->rk[(wi-nk)/4] + ((wi-nk)%4)*4;
        for (int j = 0; j < 4; j++)
            a->rk[i][k*4+j] = (unsigned char)(back[j] ^ t[j]);
    }
}

static void z7_aes_enc(const z7_aes *a, const unsigned char in[16], unsigned char out[16])
{
    unsigned char s[16];
    memcpy(s, in, 16);
    for (int k = 0; k < 16; k++) s[k] ^= a->rk[0][k];
    for (int r = 1; r <= a->rounds; r++) {
        static const int shift[16] = {0,5,10,15,4,9,14,3,8,13,2,7,12,1,6,11};
        unsigned char t[16];
        for (int k = 0; k < 16; k++) t[k] = sbox[s[shift[k]]];
        memcpy(s, t, 16);
        if (r != a->rounds) {
            for (int c = 0; c < 4; c++) {
                unsigned char *p = s + c*4;
                unsigned char x = p[0]^p[1]^p[2]^p[3];
                unsigned char y = p[0];
                p[0] ^= x ^ xtime((unsigned char)(y^p[1]));
                p[1] ^= x ^ xtime((unsigned char)(p[1]^p[2]));
                p[2] ^= x ^ xtime((unsigned char)(p[2]^p[3]));
                p[3] ^= x ^ xtime((unsigned char)(p[3]^y));
            }
        }
        for (int k = 0; k < 16; k++) s[k] ^= a->rk[r][k];
    }
    memcpy(out, s, 16);
}

/* ------------------------------------------------------------------ GCM --- */

static void z7_gcm_mul(unsigned char x[16], const unsigned char y[16])
{
    unsigned char z[16] = {0}, v[16];
    memcpy(v, y, 16);
    for (int i = 0; i < 128; i++) {
        if (x[i/8] & (0x80 >> (i%8)))
            for (int j = 0; j < 16; j++) z[j] ^= v[j];
        int lsb = v[15] & 1;
        for (int j = 15; j > 0; j--)
            v[j] = (unsigned char)((v[j] >> 1) | ((v[j-1] & 1) << 7));
        v[0] = (unsigned char)(v[0] >> 1);
        if (lsb) v[0] ^= 0xe1;
    }
    memcpy(x, z, 16);
}

/* Apple's ccgcm context is 712 bytes (host probe).  Keep our own internal
 * layout; callers only see the size via ccgcm_context_size(). */
#define Z7_GCM_CTX_SIZE 712
typedef struct {
    z7_aes aes;
    unsigned char H[16], J0[16], ctr[16], Y[16];
    unsigned char buf[16];
    unsigned char ks[16];      /* keystream block of the current data block */
    size_t buf_len;
    uint64_t aad_bits, data_bits;
    uint64_t iv_bits;          /* legacy AddIV: accumulated IV bits */
    int decrypt;
    int phase;                 /* 0 = AAD, 1 = data, 2 = finalized */
    int iv_legacy, iv_done;     /* legacy AddIV accumulation state */
} z7_gcm_ctx;

static void gcm_inc32(unsigned char ctr[16])
{
    uint32_t v = ((uint32_t)ctr[12] << 24) | ((uint32_t)ctr[13] << 16) |
                 ((uint32_t)ctr[14] << 8) | (uint32_t)ctr[15];
    v++;
    ctr[12] = (unsigned char)(v >> 24); ctr[13] = (unsigned char)(v >> 16);
    ctr[14] = (unsigned char)(v >> 8);  ctr[15] = (unsigned char)v;
}

static void gcm_start_data(z7_gcm_ctx *c)
{
    if (c->phase != 0) return;
    if (c->buf_len) {
        unsigned char blk[16] = {0};
        memcpy(blk, c->buf, c->buf_len);
        for (int j = 0; j < 16; j++) c->Y[j] ^= blk[j];
        z7_gcm_mul(c->Y, c->H);
        c->buf_len = 0;
    }
    c->phase = 1;
}

static int z7_gcm_init(const struct ccmode_gcm *mode, ccgcm_ctx *vctx,
                       size_t key_nbytes, const void *key)
{
    (void)mode;
    z7_gcm_ctx *c = (z7_gcm_ctx *)vctx;
    if (key_nbytes != 16 && key_nbytes != 24 && key_nbytes != 32) return -1;
    memset(c, 0, sizeof(*c));
    z7_aes_init(&c->aes, key, key_nbytes);
    {
        unsigned char zero[16] = {0};
        z7_aes_enc(&c->aes, zero, c->H);
    }
    memset(c->buf, 0, 16);
    c->decrypt = (mode == ccaes_gcm_decrypt_mode());
    return 0;
}

static int z7_gcm_set_iv(ccgcm_ctx *vctx, size_t iv_nbytes, const void *iv)
{
    z7_gcm_ctx *c = (z7_gcm_ctx *)vctx;
    memset(c->J0, 0, 16); memset(c->Y, 0, 16);
    if (iv_nbytes == 12) {
        memcpy(c->J0, iv, 12); c->J0[15] = 1;
    } else {
        unsigned char lenblk[16] = {0};
        uint64_t bits = (uint64_t)iv_nbytes * 8;
        for (int i = 0; i < 8; i++) lenblk[8+i] = (unsigned char)(bits >> (56 - 8*i));
        size_t n = iv_nbytes;
        const unsigned char *p = iv;
        while (n >= 16) {
            for (int j = 0; j < 16; j++) c->Y[j] ^= p[j];
            z7_gcm_mul(c->Y, c->H); p += 16; n -= 16;
        }
        if (n) {
            unsigned char tmp[16] = {0};
            memcpy(tmp, p, n);
            for (int j = 0; j < 16; j++) c->Y[j] ^= tmp[j];
            z7_gcm_mul(c->Y, c->H);
        }
        for (int j = 0; j < 16; j++) c->Y[j] ^= lenblk[j];
        z7_gcm_mul(c->Y, c->H);
        memcpy(c->J0, c->Y, 16);
        memset(c->Y, 0, 16);
    }
    memcpy(c->ctr, c->J0, 16);
    gcm_inc32(c->ctr);
    c->aad_bits = c->data_bits = 0;
    c->buf_len = 0; c->phase = 0;
    c->iv_legacy = 0; c->iv_done = 1; c->iv_bits = 0;
    return 0;
}

/* Legacy CCCryptorGCMAddIV path: each call hashes its own zero-padded chunk
 * into the IV GHASH; J0 and the length block are produced at first use. */
static int z7_gcm_set_iv_legacy(ccgcm_ctx *vctx, size_t iv_nbytes, const void *iv)
{
    z7_gcm_ctx *c = (z7_gcm_ctx *)vctx;
    /* Host probe: only the first AddIV call takes effect; later calls are
     * no-ops, and a first 12-byte call uses the standard fast path. */
    if (c->iv_legacy || c->iv_done) return 0;
    if (iv_nbytes == 12) return z7_gcm_set_iv(vctx, iv_nbytes, iv);
    c->iv_legacy = 1;
    c->iv_done = 0;
    c->iv_bits = 0;
    c->buf_len = 0;
    c->phase = 0;
    memset(c->Y, 0, 16);
    const unsigned char *p = iv;
    size_t n = iv_nbytes;
    while (n) {
        size_t take = n < 16 ? n : 16;
        unsigned char blk[16] = {0};
        memcpy(blk, p, take);
        for (int j = 0; j < 16; j++) c->Y[j] ^= blk[j];
        z7_gcm_mul(c->Y, c->H);
        p += take; n -= take;
    }
    c->iv_bits = (uint64_t)iv_nbytes * 8;
    return 0;
}

static void gcm_finish_iv(z7_gcm_ctx *c)
{
    if (!c->iv_legacy || c->iv_done) return;
    unsigned char lenblk[16] = {0};
    for (int i = 0; i < 8; i++) lenblk[8+i] = (unsigned char)(c->iv_bits >> (56 - 8*i));
    for (int j = 0; j < 16; j++) c->Y[j] ^= lenblk[j];
    z7_gcm_mul(c->Y, c->H);
    memcpy(c->J0, c->Y, 16);
    memset(c->Y, 0, 16);
    memcpy(c->ctr, c->J0, 16);
    gcm_inc32(c->ctr);
    c->iv_done = 1;
}

static int z7_gcm_aad(ccgcm_ctx *vctx, size_t nbytes, const void *in)
{
    z7_gcm_ctx *c = (z7_gcm_ctx *)vctx;
    gcm_finish_iv(c);
    if (c->phase != 0) return -1;
    const unsigned char *p = in;
    c->aad_bits += nbytes * 8;
    while (nbytes) {
        size_t take = 16 - c->buf_len;
        if (take > nbytes) take = nbytes;
        memcpy(c->buf + c->buf_len, p, take);
        c->buf_len += take; p += take; nbytes -= take;
        if (c->buf_len == 16) {
            for (int j = 0; j < 16; j++) c->Y[j] ^= c->buf[j];
            z7_gcm_mul(c->Y, c->H); c->buf_len = 0;
        }
    }
    return 0;
}

static int z7_gcm_update(ccgcm_ctx *vctx, size_t nbytes, const void *in, void *out)
{
    z7_gcm_ctx *c = (z7_gcm_ctx *)vctx;
    gcm_finish_iv(c);
    gcm_start_data(c);
    const unsigned char *p = in;
    unsigned char *q = out;
    c->data_bits += (uint64_t)nbytes * 8;
    /* buf_len doubles as the keystream offset inside the current block, so
     * chunked updates that end mid-block continue the same keystream. */
    while (nbytes) {
        if (c->buf_len == 0) {
            z7_aes_enc(&c->aes, c->ctr, c->ks);
            gcm_inc32(c->ctr);
        }
        size_t off = c->buf_len;
        size_t n = 16 - off;
        if (n > nbytes) n = nbytes;
        for (size_t j = 0; j < n; j++) {
            unsigned char ch = (unsigned char)(p[j] ^ c->ks[off + j]);
            q[j] = ch;
            c->buf[off + j] = c->decrypt ? p[j] : ch;
        }
        c->buf_len += n;
        if (c->buf_len == 16) {
            for (int j = 0; j < 16; j++) c->Y[j] ^= c->buf[j];
            z7_gcm_mul(c->Y, c->H);
            c->buf_len = 0;
        }
        p += n; q += n; nbytes -= n;
    }
    return 0;
}

static int z7_gcm_finalize(ccgcm_ctx *vctx, size_t tag_nbytes, void *tag)
{
    z7_gcm_ctx *c = (z7_gcm_ctx *)vctx;
    gcm_finish_iv(c);
    gcm_start_data(c);
    if (c->buf_len) {
        unsigned char blk[16] = {0};
        memcpy(blk, c->buf, c->buf_len);
        for (int j = 0; j < 16; j++) c->Y[j] ^= blk[j];
        z7_gcm_mul(c->Y, c->H);
        c->buf_len = 0;
    }
    uint64_t ab = c->aad_bits, db = c->data_bits;
    unsigned char lens[16] = {0};
    for (int i = 0; i < 8; i++) {
        lens[i]   = (unsigned char)(ab >> (56 - 8*i));
        lens[8+i] = (unsigned char)(db >> (56 - 8*i));
    }
    for (int j = 0; j < 16; j++) c->Y[j] ^= lens[j];
    z7_gcm_mul(c->Y, c->H);
    unsigned char ek[16], outtag[16];
    z7_aes_enc(&c->aes, c->J0, ek);
    for (int i = 0; i < 16; i++) outtag[i] = (unsigned char)(c->Y[i] ^ ek[i]);
    if (c->decrypt) {
        unsigned char in[16];
        memcpy(in, tag, tag_nbytes > 16 ? 16 : tag_nbytes);
        if (tag_nbytes > 16) memset(in + 16, 0, tag_nbytes - 16);
        if (memcmp(in, outtag, tag_nbytes > 16 ? 16 : tag_nbytes) != 0)
            return -69; /* CCMODE_INTEGRITY_FAILURE */
        memcpy(tag, outtag, tag_nbytes > 16 ? 16 : tag_nbytes);
    } else {
        memcpy(tag, outtag, tag_nbytes > 16 ? 16 : tag_nbytes);
    }
    c->phase = 2;
    return 0;
}

static int z7_gcm_reset(ccgcm_ctx *vctx)
{
    z7_gcm_ctx *c = (z7_gcm_ctx *)vctx;
    unsigned char key[32];
    size_t n = 32;
    /* key is not retained; caller must re-init.  Return call-sequence error. */
    (void)key; (void)n; (void)c;
    return -1;
}

/* Compute the GCM tag without tag verification, whatever the context's
 * encrypt/decrypt direction is (used by the deprecated CCCryptorGCMFinal,
 * which returns the tag for decrypt contexts too). */
int z7_gcm_finalize_no_verify(ccgcm_ctx *vctx, size_t tag_nbytes, void *tag)
{
    z7_gcm_ctx *c = (z7_gcm_ctx *)vctx;
    int dec = c->decrypt;
    c->decrypt = 0;
    int rc = z7_gcm_finalize(vctx, tag_nbytes, tag);
    c->decrypt = dec;
    return rc;
}

static const struct ccmode_gcm z7_gcm_enc = {
    Z7_GCM_CTX_SIZE, 4073947, 16,
    z7_gcm_init, z7_gcm_set_iv, z7_gcm_aad, z7_gcm_update,
    z7_gcm_finalize, z7_gcm_reset, NULL
};
static const struct ccmode_gcm z7_gcm_dec = {
    Z7_GCM_CTX_SIZE, 78647, 16,
    z7_gcm_init, z7_gcm_set_iv, z7_gcm_aad, z7_gcm_update,
    z7_gcm_finalize, z7_gcm_reset, NULL
};

const struct ccmode_gcm *ccaes_gcm_encrypt_mode(void) { return &z7_gcm_enc; }
const struct ccmode_gcm *ccaes_gcm_decrypt_mode(void) { return &z7_gcm_dec; }

size_t ccgcm_context_size(const struct ccmode_gcm *mode) { return mode->size; }
size_t ccgcm_block_size(const struct ccmode_gcm *mode) { return mode->block_size; }
int ccgcm_init(const struct ccmode_gcm *mode, ccgcm_ctx *ctx, size_t n, const void *key)
{ return mode->init(mode, ctx, n, key); }
int ccgcm_set_iv(const struct ccmode_gcm *mode, ccgcm_ctx *ctx, size_t n, const void *iv)
{ return mode->set_iv(ctx, n, iv); }
int ccgcm_set_iv_legacy(const struct ccmode_gcm *mode, ccgcm_ctx *ctx, size_t n, const void *iv)
{ (void)mode; return z7_gcm_set_iv_legacy(ctx, n, iv); }
int ccgcm_aad(const struct ccmode_gcm *mode, ccgcm_ctx *ctx, size_t n, const void *aad)
{ return mode->gmac(ctx, n, aad); }
int ccgcm_update(const struct ccmode_gcm *mode, ccgcm_ctx *ctx, size_t n, const void *in, void *out)
{ return mode->gcm(ctx, n, in, out); }
int ccgcm_finalize(const struct ccmode_gcm *mode, ccgcm_ctx *ctx, size_t n, void *tag)
{ return mode->finalize(ctx, n, tag); }

int ccgcm_one_shot(const struct ccmode_gcm *mode, size_t key_nbytes,
                   const void *key, size_t iv_nbytes, const void *iv,
                   size_t adata_nbytes, const void *adata, size_t nbytes,
                   const void *in, void *out, size_t tag_nbytes, void *tag)
{
    union { ccgcm_ctx align; unsigned char buf[Z7_GCM_CTX_SIZE]; } ctxu;
    ccgcm_ctx *cb = &ctxu.align;
    int rc = mode->init(mode, cb, key_nbytes, key);
    if (rc) return rc;
    rc = mode->set_iv(cb, iv_nbytes, iv);
    if (rc) return rc;
    if (adata_nbytes) { rc = mode->gmac(cb, adata_nbytes, adata); if (rc) return rc; }
    if (nbytes) { rc = mode->gcm(cb, nbytes, in, out); if (rc) return rc; }
    return mode->finalize(cb, tag_nbytes, tag);
}
