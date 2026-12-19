#include "SecEden.h"
#include "Security.h"
#include <string.h>
#include <stdlib.h>
#include <stdio.h>
#include <pthread.h>
#include <time.h>
#include <unistd.h>

unsigned char *CC_SHA1(const void *data, uint32_t len, unsigned char *md);
unsigned char *CC_SHA224(const void *data, uint32_t len, unsigned char *md);
unsigned char *CC_SHA256(const void *data, uint32_t len, unsigned char *md);
unsigned char *CC_SHA384(const void *data, uint32_t len, unsigned char *md);
unsigned char *CC_SHA512(const void *data, uint32_t len, unsigned char *md);
void CCHmac(int alg, const void *key, size_t keyLength, const void *data, size_t dataLength, void *mac);
#define HMAC_SHA1 0
#define HMAC_SHA256 2
#define HMAC_SHA384 3
#define HMAC_SHA512 4

typedef void *CCCryptorRef;
typedef int CCCryptorStatus;
typedef uint32_t CCAlgorithmT, CCModeT;
CCCryptorStatus CCCryptorCreateWithMode(int op, CCModeT mode, CCAlgorithmT alg, uint32_t padding, const void *iv, const void *key, size_t keyLength, const void *tweak, size_t tweakLength, int numRounds, uint32_t options, CCCryptorRef *cryptorRef);
CCCryptorStatus CCCryptorUpdate(CCCryptorRef ref, const void *dataIn, size_t dataInLength, void *dataOut, size_t dataOutCapacity, size_t *dataOutMoved);
CCCryptorStatus CCCryptorFinal(CCCryptorRef ref, void *dataOut, size_t dataOutCapacity, size_t *dataOutMoved);
CCCryptorStatus CCCryptorRelease(CCCryptorRef ref);
#define CC_ENCRYPT 0
#define CC_DECRYPT 1
#define CC_MODE_ECB 1
#define CC_MODE_CBC 2
#define CC_ALG_AES 0
#define CC_NO_PADDING 0

#define ERR_PARAM2 -50
#define SSL_MAGIC 0x5ec00021u
#define TLS_MAGIC_IDENT_NODEL 0

typedef struct CipherParams {
    uint32_t suite;
    int prfHash;
    int keyLen;
    int macLen;
    int ivLen;
    int isGCM;
    int isCBC;
    int isECDHE;
    int certKeyType;
} CipherParams;

static const CipherParams CIPHERS[] = {
    {0x1301, 2, 16, 0, 12, 1, 0, 1, 0},
    {0x1302, 3, 32, 0, 12, 1, 0, 1, 0},
    {0xC02B, 2, 16, 0, 4, 1, 0, 1, 2},
    {0xC02F, 2, 16, 0, 4, 1, 0, 1, 1},
    {0xC02C, 3, 32, 0, 4, 1, 0, 1, 2},
    {0xC030, 3, 32, 0, 4, 1, 0, 1, 1},
    {0xC023, 2, 16, 32, 16, 0, 1, 1, 2},
    {0xC027, 2, 16, 32, 16, 0, 1, 1, 1},
    {0xC024, 3, 32, 48, 16, 0, 1, 1, 2},
    {0xC028, 3, 32, 48, 16, 0, 1, 1, 1},
    {0x009C, 2, 16, 0, 4, 1, 0, 0, 1},
    {0x009D, 3, 32, 0, 4, 1, 0, 0, 1},
};
#define NCIPHERS (sizeof(CIPHERS) / sizeof(CIPHERS[0]))

static const CipherParams *cipher_params(uint32_t suite) {
    for (size_t i = 0; i < NCIPHERS; i++) if (CIPHERS[i].suite == suite) return &CIPHERS[i];
    return NULL;
}

struct SSLContext {
    SecRuntimeBase base;
    uint32_t magic;
    int side;
    int connType;
    SSLConnectionRef conn;
    SSLReadFunc readFunc;
    SSLWriteFunc writeFunc;
    char *peerDomain;
    CFArrayRef clientCerts;
    uint32_t sessionOptions;
    int protoMin;
    int protoMax;
    bool certVerify;
    SSLCipherSuite *enabled;
    size_t enabledCount;
    bool enabledSet;
    CFArrayRef alpnList;
    CFDataRef alpnSelected;
    CFArrayRef trustedRoots;
    Boolean trustedRootsReplace;
    SecCertificateRef encryptionCert;
    uint8_t *helloCookie;
    size_t helloCookieLen;
    uint8_t *peerID;
    size_t peerIDLen;
    int hsState;
    bool isTLS13;
    bool cliKeysActive;
    bool srvKeysActive;
    bool closed;
    bool peerClosed;
    bool certRequested;
    uint8_t tls13HsSecret[48];
    uint8_t tls13CliHsTraffic[48];
    uint8_t tls13SfHash[48];
    int tls13HashAlg;
    uint32_t suite;
    const CipherParams *cp;
    uint8_t clientRandom[32];
    uint8_t serverRandom[32];
    uint8_t master[48];
    uint8_t cliMac[48], srvMac[48], cliKey[32], srvKey[32], cliIV[48], srvIV[48];
    uint64_t cliSeq, srvSeq;
    uint8_t *hsBuf;
    size_t hsLen, hsCap;
    uint8_t *inBuf;
    size_t inLen, inCap, inPos;
    CFArrayRef peerCertsArr;
    uint8_t *skeParams;
    size_t skeParamsLen;
    uint8_t *skeSigAlg;
    uint8_t skeHashAlg;
    uint16_t skeSigAlgVal;
    uint8_t *skeSig;
    size_t skeSigLen;
    bool skeSeen;
    bool certSeen;
    bool emsNegotiated;
    bool authBreakDone;
    Boolean allowAnyRoot;
    Boolean rsaBlinding;
    int clientAuth;
    bool sessionTickets;
    CFDataRef ocspResponse;
    CFArrayRef certAuthorities;
    CFMutableArrayRef distinguishedNames;
    uint8_t *dhParams;
    size_t dhParamsLen;
    size_t dtlsMtu;
    OSStatus lastError;
};

static CFTypeID sslTypeID = 0;
static pthread_once_t sslOnce = PTHREAD_ONCE_INIT;

static void ssl_finalize(CFTypeRef cf) {
    struct SSLContext *c = (struct SSLContext *)cf;
    free(c->peerDomain);
    if (c->clientCerts) CFRelease(c->clientCerts);
    free(c->enabled);
    if (c->alpnList) CFRelease(c->alpnList);
    if (c->alpnSelected) CFRelease(c->alpnSelected);
    if (c->trustedRoots) CFRelease(c->trustedRoots);
    if (c->encryptionCert) CFRelease(c->encryptionCert);
    free(c->helloCookie);
    free(c->peerID);
    free(c->hsBuf);
    free(c->inBuf);
    if (c->peerCertsArr) CFRelease(c->peerCertsArr);
    free(c->skeParams);
    free(c->skeSig);
    if (c->ocspResponse) CFRelease(c->ocspResponse);
    if (c->certAuthorities) CFRelease(c->certAuthorities);
    if (c->distinguishedNames) CFRelease(c->distinguishedNames);
    free(c->dhParams);
}

static void register_ssl(void) {
    static const SecRuntimeClass sslClass = {0, "SSLContext", NULL, NULL, ssl_finalize, NULL, NULL, NULL, NULL, NULL, NULL, 0};
    sslTypeID = _CFRuntimeRegisterClass(&sslClass);
}

static void ensure_ssl(void) { pthread_once(&sslOnce, register_ssl); }

CFTypeID SSLContextGetTypeID(void) { ensure_ssl(); return sslTypeID; }

static bool is_ssl_ctx(SSLContextRef c) {
    if (!c) return false;
    if (c->magic == SSL_MAGIC) return true;
    return CFGetTypeID(c) == SSLContextGetTypeID();
}

static bool is_dtls_ctx(struct SSLContext *c) { return c->connType == kSSLDatagramType; }

/* Map the legacy SSLProtocol enum onto the version numbers the host stores
   (SecureTransport's internal tls_protocol_version values). */
static int ssl_protocol_to_version(int protocol) {
    switch (protocol) {
    case kSSLProtocol2: return 1;
    case kSSLProtocol3: return 2;
    case kTLSProtocol1: return 4;
    case kTLSProtocol11: return 7;
    case kTLSProtocol12: return 8;
    case 9: return 9;
    case kTLSProtocol13: return 10;
    default: return 0;
    }
}

static int ct_memcmp(const uint8_t *a, const uint8_t *b, size_t n) {
    uint8_t d = 0;
    for (size_t i = 0; i < n; i++) d |= (uint8_t)(a[i] ^ b[i]);
    return d ? -1 : 0;
}

static void hmac_hash(int hashAlg, const uint8_t *key, size_t klen, const uint8_t *data, size_t dlen, uint8_t *out) {
    int alg = hashAlg == 3 ? HMAC_SHA384 : (hashAlg == 4 ? HMAC_SHA512 : (hashAlg == 1 ? HMAC_SHA1 : HMAC_SHA256));
    CCHmac(alg, key, klen, data, dlen, out);
}

static int hash_len(int hashAlg) { return hashAlg == 3 ? 48 : (hashAlg == 4 ? 64 : (hashAlg == 1 ? 20 : 32)); }

static void hash_oneshot(int hashAlg, const uint8_t *data, size_t len, uint8_t *out) {
    switch (hashAlg) {
        case 1: CC_SHA1(data, (uint32_t)len, out); break;
        case 3: CC_SHA384(data, (uint32_t)len, out); break;
        case 4: CC_SHA512(data, (uint32_t)len, out); break;
        default: CC_SHA256(data, (uint32_t)len, out); break;
    }
}

static void prf(int hashAlg, const uint8_t *secret, size_t slen, const char *label, const uint8_t *seed, size_t seedLen, uint8_t *out, size_t olen) {
    size_t llen = strlen(label);
    size_t fullLen = llen + seedLen;
    uint8_t *full = malloc(fullLen ? fullLen : 1);
    if (!full) return;
    memcpy(full, label, llen);
    if (seedLen) memcpy(full + llen, seed, seedLen);
    int hl = hash_len(hashAlg);
    uint8_t *a = malloc(hl);
    uint8_t *buf = malloc(hl + fullLen);
    if (!a || !buf) { free(full); free(a); free(buf); return; }
    hmac_hash(hashAlg, secret, slen, full, fullLen, a);
    size_t done = 0;
    while (done < olen) {
        memcpy(buf, a, hl);
        memcpy(buf + hl, full, fullLen);
        uint8_t chunk[64];
        hmac_hash(hashAlg, secret, slen, buf, hl + fullLen, chunk);
        size_t take = olen - done < (size_t)hl ? olen - done : (size_t)hl;
        memcpy(out + done, chunk, take);
        done += take;
        if (done < olen) hmac_hash(hashAlg, secret, slen, a, hl, a);
    }
    free(full); free(a); free(buf);
}

static void hkdf_extract(int hashAlg, const uint8_t *salt, size_t saltLen, const uint8_t *ikm, size_t ikmLen, uint8_t *prkOut) {
    uint8_t zeros[64];
    if (!salt || saltLen == 0) {
        memset(zeros, 0, sizeof(zeros));
        salt = zeros;
        saltLen = (size_t)hash_len(hashAlg);
    }
    hmac_hash(hashAlg, salt, saltLen, ikm, ikmLen, prkOut);
}

static void hkdf_expand_label(int hashAlg, const uint8_t *secret, size_t secretLen, const char *label, const uint8_t *ctx, size_t ctxLen, uint8_t *out, size_t olen) {
    size_t llen = strlen(label);
    size_t fullLabelLen = 6 + llen;
    uint8_t info[512];
    size_t pos = 0;
    info[pos++] = (uint8_t)(olen >> 8);
    info[pos++] = (uint8_t)(olen & 0xff);
    info[pos++] = (uint8_t)fullLabelLen;
    memcpy(info + pos, "tls13 ", 6); pos += 6;
    memcpy(info + pos, label, llen); pos += llen;
    info[pos++] = (uint8_t)ctxLen;
    if (ctxLen) { memcpy(info + pos, ctx, ctxLen); pos += ctxLen; }
    int hl = hash_len(hashAlg);
    uint8_t t[64];
    size_t tlen = 0;
    size_t done = 0;
    uint8_t ctr = 1;
    while (done < olen) {
        uint8_t inbuf[64 + 512 + 1];
        size_t inlen = 0;
        if (tlen) { memcpy(inbuf, t, tlen); inlen += tlen; }
        memcpy(inbuf + inlen, info, pos); inlen += pos;
        inbuf[inlen++] = ctr++;
        hmac_hash(hashAlg, secret, secretLen, inbuf, inlen, t);
        tlen = (size_t)hl;
        size_t take = (olen - done < tlen) ? (olen - done) : tlen;
        memcpy(out + done, t, take);
        done += take;
    }
}

static void tls13_derive_secret(int hashAlg, const uint8_t *secret, const char *label, const uint8_t *transcriptHash, uint8_t *out) {
    size_t hl = (size_t)hash_len(hashAlg);
    hkdf_expand_label(hashAlg, secret, hl, label, transcriptHash, hl, out, hl);
}

static void tls13_make_nonce(const uint8_t *iv, uint64_t seq, uint8_t nonce[12]) {
    memcpy(nonce, iv, 12);
    for (int i = 0; i < 8; i++)
        nonce[11 - i] ^= (uint8_t)(seq >> (8 * i));
}

static int aes_crypt(int encrypt, int mode, const uint8_t *key, size_t klen, const uint8_t *iv, const uint8_t *in, size_t len, uint8_t *out) {
    CCCryptorRef ref = NULL;
    CCCryptorStatus st = CCCryptorCreateWithMode(encrypt ? CC_ENCRYPT : CC_DECRYPT, (CCModeT)mode, CC_ALG_AES, CC_NO_PADDING, iv, key, klen, NULL, 0, 0, 0, &ref);
    if (st != 0 || !ref) return -1;
    size_t moved = 0, fimoved = 0;
    st = CCCryptorUpdate(ref, in, len, out, len, &moved);
    if (st == 0 && moved < len) {
        st = CCCryptorFinal(ref, out + moved, len - moved, &fimoved);
    }
    CCCryptorRelease(ref);
    return st == 0 ? 0 : -1;
}

static void ghash_mul(const uint8_t *x, const uint8_t *y, uint8_t *out) {
    uint8_t z[16] = {0};
    uint8_t v[16];
    memcpy(v, y, 16);
    for (int i = 0; i < 128; i++) {
        int bit = (x[i / 8] >> (7 - (i % 8))) & 1;
        if (bit) for (int j = 0; j < 16; j++) z[j] ^= v[j];
        int lsb = v[15] & 1;
        for (int j = 15; j > 0; j--) v[j] = (uint8_t)((v[j] >> 1) | (v[j - 1] << 7));
        v[0] >>= 1;
        if (lsb) v[0] ^= 0xe1;
    }
    memcpy(out, z, 16);
}

static void ghash_update(const uint8_t *h, const uint8_t *data, size_t len, uint8_t *y) {
    size_t off = 0;
    while (off < len) {
        uint8_t block[16] = {0};
        size_t take = len - off < 16 ? len - off : 16;
        memcpy(block, data + off, take);
        for (int i = 0; i < 16; i++) y[i] ^= block[i];
        uint8_t out[16];
        ghash_mul(y, h, out);
        memcpy(y, out, 16);
        off += take;
    }
}

static void gcm_crypt(int encrypt, const uint8_t *key, size_t klen, const uint8_t *nonce, size_t nlen, const uint8_t *aad, size_t aadlen, const uint8_t *in, size_t len, uint8_t *out, uint8_t *tag) {
    uint8_t h[16] = {0};
    aes_crypt(1, CC_MODE_ECB, key, klen, NULL, h, 16, h);
    uint8_t j0[16] = {0};
    if (nlen == 12) {
        memcpy(j0, nonce, 12);
        j0[15] = 1;
    }
    uint8_t y[16] = {0};
    ghash_update(h, aad, aadlen, y);
    ghash_update(h, in == out ? in : NULL, 0, y);
    if (encrypt) {
        uint8_t ctr0[16];
        memcpy(ctr0, j0, 16);
        size_t off = 0;
        while (off < len) {
            uint32_t ctr = ((uint32_t)ctr0[12] << 24) | ((uint32_t)ctr0[13] << 16) | ((uint32_t)ctr0[14] << 8) | ctr0[15];
            ctr++;
            ctr0[12] = (uint8_t)(ctr >> 24); ctr0[13] = (uint8_t)(ctr >> 16); ctr0[14] = (uint8_t)(ctr >> 8); ctr0[15] = (uint8_t)ctr;
            uint8_t ks[16];
            aes_crypt(1, CC_MODE_ECB, key, klen, NULL, ctr0, 16, ks);
            size_t take = len - off < 16 ? len - off : 16;
            for (size_t i = 0; i < take; i++) out[off + i] = (uint8_t)(in[off + i] ^ ks[i]);
            off += take;
        }
        ghash_update(h, out, len, y);
        uint8_t lens[16];
        uint64_t alen = (uint64_t)aadlen * 8, clen = (uint64_t)len * 8;
        for (int i = 0; i < 8; i++) lens[i] = (uint8_t)(alen >> (56 - 8 * i));
        for (int i = 0; i < 8; i++) lens[8 + i] = (uint8_t)(clen >> (56 - 8 * i));
        ghash_update(h, lens, 16, y);
    } else {
        ghash_update(h, in, len, y);
        uint8_t lens[16];
        uint64_t alen = (uint64_t)aadlen * 8, clen = (uint64_t)len * 8;
        for (int i = 0; i < 8; i++) lens[i] = (uint8_t)(alen >> (56 - 8 * i));
        for (int i = 0; i < 8; i++) lens[8 + i] = (uint8_t)(clen >> (56 - 8 * i));
        ghash_update(h, lens, 16, y);
        uint8_t ctr0[16];
        memcpy(ctr0, j0, 16);
        size_t off = 0;
        while (off < len) {
            uint32_t ctr = ((uint32_t)ctr0[12] << 24) | ((uint32_t)ctr0[13] << 16) | ((uint32_t)ctr0[14] << 8) | ctr0[15];
            ctr++;
            ctr0[12] = (uint8_t)(ctr >> 24); ctr0[13] = (uint8_t)(ctr >> 16); ctr0[14] = (uint8_t)(ctr >> 8); ctr0[15] = (uint8_t)ctr;
            uint8_t ks[16];
            aes_crypt(1, CC_MODE_ECB, key, klen, NULL, ctr0, 16, ks);
            size_t take = len - off < 16 ? len - off : 16;
            for (size_t i = 0; i < take; i++) out[off + i] = (uint8_t)(in[off + i] ^ ks[i]);
            off += take;
        }
    }
    uint8_t ej0[16];
    aes_crypt(1, CC_MODE_ECB, key, klen, NULL, j0, 16, ej0);
    for (int i = 0; i < 16; i++) tag[i] = (uint8_t)(ej0[i] ^ y[i]);
}

static OSStatus io_read_exact(struct SSLContext *c, uint8_t *buf, size_t len, bool allowWouldBlockAtStart) {
    size_t done = 0;
    int retries = 0;
    while (done < len) {
        size_t want = len - done;
        OSStatus st = c->readFunc(c->conn, buf + done, &want);
        if (st == 0 || st == errSSLWouldBlock) {
            if (want > len - done) return errSSLInternal;
            done += want;
        }
        if (st == errSSLWouldBlock) {
            if (done == len) return 0;
            if (done == 0 && allowWouldBlockAtStart) return errSSLWouldBlock;
            if (++retries > 10000) return st;
            usleep(1000);
            continue;
        }
        if (st != 0) return st;
        if (want == 0) return errSSLClosedNoNotify;
    }
    return 0;
}

static OSStatus io_write_all(struct SSLContext *c, const uint8_t *buf, size_t len) {
    size_t done = 0;
    int retries = 0;
    while (done < len) {
        size_t want = len - done;
        OSStatus st = c->writeFunc(c->conn, buf + done, &want);
        if (st == 0 || st == errSSLWouldBlock) {
            if (want > len - done) return errSSLInternal;
            done += want;
        }
        if (st == errSSLWouldBlock) {
            if (done == len) return 0;
            if (++retries > 10000) return st;
            usleep(1000);
            continue;
        }
        if (st != 0) return st;
        if (want == 0) return errSSLClosedAbort;
    }
    return 0;
}

static bool buf_append(uint8_t **buf, size_t *len, size_t *cap, const uint8_t *data, size_t dlen) {
    if (*len + dlen > *cap) {
        size_t ncap = (*len + dlen) * 2 + 64;
        uint8_t *nb = realloc(*buf, ncap);
        if (!nb) return false;
        *buf = nb; *cap = ncap;
    }
    memcpy(*buf + *len, data, dlen);
    *len += dlen;
    return true;
}

static void put_seq(uint8_t *dst, uint64_t seq) {
    for (int i = 0; i < 8; i++) dst[i] = (uint8_t)(seq >> (56 - 8 * i));
}

static OSStatus send_record(struct SSLContext *c, int type, const uint8_t *data, size_t len) {
    uint8_t hdr[5];
    hdr[0] = (uint8_t)type;
    hdr[1] = 0x03; hdr[2] = 0x03;
    if (!c->cliKeysActive) {
        hdr[3] = (uint8_t)(len >> 8); hdr[4] = (uint8_t)len;
        OSStatus st = io_write_all(c, hdr, 5);
        if (st) return st;
        return io_write_all(c, data, len);
    }
    if (c->isTLS13) {
        const CipherParams *cp = c->cp;
        size_t innerLen = len + 1;
        size_t plen = innerLen + 16;
        uint8_t *inner = malloc(innerLen);
        uint8_t *payload = malloc(plen);
        if (!inner || !payload) { free(inner); free(payload); return errSSLInternal; }
        if (len) memcpy(inner, data, len);
        inner[len] = (uint8_t)type;
        hdr[0] = 23; hdr[1] = 0x03; hdr[2] = 0x03;
        hdr[3] = (uint8_t)(plen >> 8); hdr[4] = (uint8_t)plen;
        uint8_t nonce[12], tag[16];
        tls13_make_nonce(c->cliIV, c->cliSeq, nonce);
        gcm_crypt(1, c->cliKey, cp->keyLen, nonce, 12, hdr, 5, inner, innerLen, payload, tag);
        memcpy(payload + innerLen, tag, 16);
        free(inner);
        OSStatus st = io_write_all(c, hdr, 5);
        if (!st) st = io_write_all(c, payload, plen);
        free(payload);
        if (!st) c->cliSeq++;
        return st;
    }
    const CipherParams *cp = c->cp;
    uint8_t *payload = NULL;
    size_t plen = 0;
    uint8_t nonce[12];
    uint8_t aad[13];
    if (cp->isGCM) {
        memcpy(nonce, c->cliIV, 4);
        put_seq(nonce + 4, c->cliSeq);
        memcpy(aad, nonce + 4, 8);
        aad[8] = (uint8_t)type; aad[9] = 0x03; aad[10] = 0x03;
        aad[11] = (uint8_t)(len >> 8); aad[12] = (uint8_t)len;
        plen = 8 + len + 16;
        payload = malloc(plen);
        if (!payload) return errSSLInternal;
        memcpy(payload, nonce + 4, 8);
        uint8_t tag[16];
        gcm_crypt(1, c->cliKey, cp->keyLen, nonce, 12, aad, 13, data, len, payload + 8, tag);
        memcpy(payload + 8 + len, tag, 16);
    } else {
        int macLen = cp->macLen;
        size_t contentLen = len + macLen + 1;
        size_t padLen = 16 - (contentLen % 16);
        if (padLen == 0) padLen = 16;
        size_t totalPlain = contentLen + padLen;
        uint8_t *plain = malloc(totalPlain);
        if (!plain) return errSSLInternal;
        memcpy(plain, data, len);
        size_t macDataLen = len;
        uint8_t *macBuf = malloc(13 + macDataLen);
        if (!macBuf) { free(plain); return errSSLInternal; }
        put_seq(macBuf, c->cliSeq);
        macBuf[8] = (uint8_t)type; macBuf[9] = 0x03; macBuf[10] = 0x03;
        macBuf[11] = (uint8_t)(len >> 8); macBuf[12] = (uint8_t)len;
        memcpy(macBuf + 13, data, len);
        hmac_hash(cp->prfHash, c->cliMac, macLen, macBuf, 13 + len, plain + len);
        free(macBuf);
        for (size_t i = 0; i <= padLen; i++) plain[len + macLen + i] = (uint8_t)padLen;
        uint8_t iv[16];
        if (SecRandomCopyBytes(NULL, 16, iv) != 0) { free(plain); return errSSLCrypto; }
        plen = 16 + totalPlain;
        payload = malloc(plen);
        if (!payload) { free(plain); return errSSLInternal; }
        memcpy(payload, iv, 16);
        if (aes_crypt(1, CC_MODE_CBC, c->cliKey, cp->keyLen, iv, plain, totalPlain, payload + 16) != 0) { free(plain); free(payload); return errSSLCrypto; }
        free(plain);
    }
    hdr[3] = (uint8_t)(plen >> 8); hdr[4] = (uint8_t)plen;
    OSStatus st = io_write_all(c, hdr, 5);
    if (!st) st = io_write_all(c, payload, plen);
    free(payload);
    if (!st) c->cliSeq++;
    return st;
}

static OSStatus send_alert(struct SSLContext *c, int level, int desc) {
    uint8_t alert[2] = { (uint8_t)level, (uint8_t)desc };
    return send_record(c, 21, alert, 2);
}

static OSStatus recv_record(struct SSLContext *c, int *typeOut, uint8_t **dataOut, size_t *lenOut) {
    uint8_t hdr[5];
    OSStatus st = io_read_exact(c, hdr, 5, c->hsState == 2);
    if (st) return st;
    int type = hdr[0];
    size_t plen = ((size_t)hdr[3] << 8) | hdr[4];
    if (plen > 18432) return errSSLRecordOverflow;
    uint8_t *raw = malloc(plen ? plen : 1);
    if (!raw) return errSSLInternal;
    st = io_read_exact(c, raw, plen, false);
    if (st) { free(raw); return st; }
    *typeOut = type;
    if (type == 20 || !c->srvKeysActive || (c->isTLS13 && type == 21)) {
        *dataOut = raw;
        *lenOut = plen;
        return 0;
    }
    if (c->isTLS13) {
        if (type != 23 || plen < 17) { free(raw); return errSSLPeerDecryptionFail; }
        const CipherParams *cp = c->cp;
        size_t clen = plen - 16;
        uint8_t nonce[12], tag[16];
        tls13_make_nonce(c->srvIV, c->srvSeq, nonce);
        uint8_t *plain = malloc(clen ? clen : 1);
        if (!plain) { free(raw); return errSSLInternal; }
        gcm_crypt(0, c->srvKey, cp->keyLen, nonce, 12, hdr, 5, raw, clen, plain, tag);
        if (ct_memcmp(tag, raw + clen, 16) != 0) { free(raw); free(plain); return errSSLPeerBadRecordMac; }
        free(raw);
        c->srvSeq++;
        while (clen > 0 && plain[clen - 1] == 0) clen--;
        if (clen == 0) { free(plain); return errSSLPeerUnexpectedMsg; }
        *typeOut = plain[clen - 1];
        *dataOut = plain;
        *lenOut = clen - 1;
        return 0;
    }
    const CipherParams *cp = c->cp;
    if (cp->isGCM) {
        if (plen < 8 + 16) { free(raw); return errSSLPeerDecryptionFail; }
        uint8_t nonce[12];
        memcpy(nonce, c->srvIV, 4);
        memcpy(nonce + 4, raw, 8);
        size_t clen = plen - 8 - 16;
        uint8_t aad[13];
        put_seq(aad, c->srvSeq);
        aad[8] = (uint8_t)type; aad[9] = hdr[1]; aad[10] = hdr[2];
        uint16_t alen = (uint16_t)clen;
        aad[11] = (uint8_t)(alen >> 8); aad[12] = (uint8_t)alen;
        uint8_t *plain = malloc(clen ? clen : 1);
        uint8_t tag[16];
        gcm_crypt(0, c->srvKey, cp->keyLen, nonce, 12, aad, 13, raw + 8, clen, plain, tag);
        if (ct_memcmp(tag, raw + 8 + clen, 16) != 0) { free(raw); free(plain); return errSSLPeerBadRecordMac; }
        free(raw);
        c->srvSeq++;
        *dataOut = plain;
        *lenOut = clen;
        return 0;
    }
    if (plen < 17 || (plen - 16) % 16 != 0) { free(raw); return errSSLPeerDecryptionFail; }
    size_t clen = plen - 16;
    uint8_t *plain = malloc(clen);
    if (aes_crypt(0, CC_MODE_CBC, c->srvKey, cp->keyLen, raw, raw + 16, clen, plain) != 0) { free(raw); free(plain); return errSSLCrypto; }
    free(raw);
    uint8_t pad = plain[clen - 1];
    if (pad >= 16 || pad + 1 > clen) { free(plain); return errSSLPeerDecryptionFail; }
    for (size_t i = 0; i <= pad; i++) if (plain[clen - 1 - i] != pad) { free(plain); return errSSLPeerDecryptionFail; }
    size_t dataLen = clen - pad - 1 - cp->macLen;
    if ((int)dataLen < 0) { free(plain); return errSSLPeerDecryptionFail; }
    uint8_t *macBuf = malloc(13 + dataLen);
    put_seq(macBuf, c->srvSeq);
    macBuf[8] = (uint8_t)type; macBuf[9] = hdr[1]; macBuf[10] = hdr[2];
    uint16_t alen = (uint16_t)dataLen;
    macBuf[11] = (uint8_t)(alen >> 8); macBuf[12] = (uint8_t)alen;
    memcpy(macBuf + 13, plain, dataLen);
    uint8_t mac[48];
    hmac_hash(cp->prfHash, c->srvMac, cp->macLen, macBuf, 13 + dataLen, mac);
    free(macBuf);
    if (ct_memcmp(mac, plain + dataLen, cp->macLen) != 0) { free(plain); return errSSLPeerBadRecordMac; }
    c->srvSeq++;
    *dataOut = plain;
    *lenOut = dataLen;
    return 0;
}

static OSStatus hs_send(struct SSLContext *c, int type, const uint8_t *body, size_t len) {
    size_t total = 4 + len;
    uint8_t *msg = malloc(total ? total : 1);
    if (!msg) return errSSLInternal;
    msg[0] = (uint8_t)type;
    msg[1] = (uint8_t)(len >> 16); msg[2] = (uint8_t)(len >> 8); msg[3] = (uint8_t)len;
    if (len) memcpy(msg + 4, body, len);
    if (!buf_append(&c->hsBuf, &c->hsLen, &c->hsCap, msg, total)) { free(msg); return errSSLInternal; }
    OSStatus st = send_record(c, 22, msg, total);
    free(msg);
    return st;
}

static OSStatus read_hs_message(struct SSLContext *c, int *typeOut, uint8_t **bodyOut, size_t *lenOut, bool expectCCS) {
    while (1) {
        if (c->inLen - c->inPos >= 4) {
            size_t mlen = ((size_t)c->inBuf[c->inPos + 1] << 16) | ((size_t)c->inBuf[c->inPos + 2] << 8) | c->inBuf[c->inPos + 3];
            if (c->inLen - c->inPos >= 4 + mlen) {
                int type = c->inBuf[c->inPos];
                uint8_t *body = malloc(mlen ? mlen : 1);
                if (mlen) memcpy(body, c->inBuf + c->inPos + 4, mlen);
                *typeOut = type;
                *bodyOut = body;
                *lenOut = mlen;
                c->inPos += 4 + mlen;
                if (c->inPos == c->inLen) { c->inPos = 0; c->inLen = 0; }
                return 0;
            }
        }
        int rtype = 0;
        uint8_t *rec = NULL;
        size_t rlen = 0;
        OSStatus st = recv_record(c, &rtype, &rec, &rlen);
        if (st) return st;
        if (rtype == 20) {
            bool badccs = (rlen != 1 || rec[0] != 0x01);
            free(rec);
            if (c->isTLS13) { if (badccs) return errSSLPeerUnexpectedMsg; continue; }
            if (!expectCCS || badccs) return errSSLPeerUnexpectedMsg;
            c->srvKeysActive = true;
            c->srvSeq = 0;
            continue;
        }
        if (rtype == 21) {
            int lvl = rlen >= 1 ? rec[0] : 2;
            int desc = rlen >= 2 ? rec[1] : 0;
            free(rec);
            if (desc == 0 && lvl == 1) { c->peerClosed = true; return errSSLClosedGraceful; }
            return errSSLFatalAlert;
        }
        if (rtype != 22) { free(rec); return errSSLPeerUnexpectedMsg; }
        if (!buf_append(&c->inBuf, &c->inLen, &c->inCap, rec, rlen)) { free(rec); return errSSLInternal; }
        free(rec);
    }
}

static bool hs_append_received(struct SSLContext *c, int type, const uint8_t *body, size_t len) {
    uint8_t hdr[4] = { (uint8_t)type, (uint8_t)(len >> 16), (uint8_t)(len >> 8), (uint8_t)len };
    if (!buf_append(&c->hsBuf, &c->hsLen, &c->hsCap, hdr, 4)) return false;
    if (len && !buf_append(&c->hsBuf, &c->hsLen, &c->hsCap, body, len)) return false;
    return true;
}

static void hs_hash(struct SSLContext *c, int hashAlg, uint8_t *out) {
    hash_oneshot(hashAlg, c->hsBuf, c->hsLen, out);
}

static OSStatus verify_trust(struct SSLContext *c) {
    if (!c->certVerify) return 0;
    CFStringRef host = c->peerDomain ? CFStringCreateWithCString(kCFAllocatorDefault, c->peerDomain, kCFStringEncodingUTF8) : NULL;
    SecPolicyRef pol = SecPolicyCreateSSL(true, host);
    if (host) CFRelease(host);
    if (!pol) return errSSLInternal;
    CFArrayRef pols = CFArrayCreate(kCFAllocatorDefault, (const void *[]){pol}, 1, &kCFTypeArrayCallBacks);
    SecTrustRef trust = NULL;
    OSStatus st = SecTrustCreateWithCertificates(c->peerCertsArr, pols, &trust);
    CFRelease(pol);
    CFRelease(pols);
    if (st != 0 || !trust) return errSSLXCertChainInvalid;
    if (c->trustedRoots) {
        SecTrustSetAnchorCertificates(trust, c->trustedRoots);
        SecTrustSetAnchorCertificatesOnly(trust, c->trustedRootsReplace);
    }
    CFErrorRef err = NULL;
    bool ok = SecTrustEvaluateWithError(trust, &err);
    OSStatus result = 0;
    if (!ok) {
        long code = err ? (long)CFErrorGetCode(err) : -25318;
        if (code == -67818) result = errSSLCertExpired;
        else if (code == -67819) result = errSSLCertNotYetValid;
        else if (code == -67900) result = errSSLHostNameMismatch;
        else result = errSSLXCertChainInvalid;
    }
    if (err) CFRelease(err);
    CFRelease(trust);
    return result;
}

static bool parse_der_sig_rs(const uint8_t *sig, size_t siglen, CFIndex coord, uint8_t *rOut, uint8_t *sOut) {
    const uint8_t *p = sig, *end = sig + siglen;
    if (p >= end || *p++ != 0x30) return false;
    if (p >= end) return false;
    if ((*p & 0x80) != 0) return false;
    p++;
    uint8_t *outs[2] = { rOut, sOut };
    for (int i = 0; i < 2; i++) {
        if (p >= end || *p++ != 0x02) return false;
        if (p >= end) return false;
        size_t ilen = *p++;
        if (ilen == 0 || p + ilen > end) return false;
        while (ilen > 1 && p[0] == 0x00) { p++; ilen--; }
        if ((CFIndex)ilen > coord) return false;
        memset(outs[i], 0, coord);
        memcpy(outs[i] + (coord - ilen), p, ilen);
        p += ilen;
    }
    return true;
}

static OSStatus verify_ske(struct SSLContext *c) {
    SecCertificateRef leaf = (SecCertificateRef)CFArrayGetValueAtIndex(c->peerCertsArr, 0);
    if (!leaf) return errSSLBadCert;
    size_t inputLen = 32 + 32 + c->skeParamsLen;
    uint8_t *input = malloc(inputLen);
    if (!input) return errSSLInternal;
    memcpy(input, c->clientRandom, 32);
    memcpy(input + 32, c->serverRandom, 32);
    memcpy(input + 64, c->skeParams, c->skeParamsLen);
    uint16_t sa = c->skeSigAlgVal;
    OSStatus result = errSSLPeerHandshakeFail;
    if (sa == 0x0403 || sa == 0x0503 || sa == 0x0603 || sa == 0x0203) {
        int hg = sa == 0x0503 ? 3 : (sa == 0x0603 ? 4 : (sa == 0x0203 ? 1 : 2));
        uint8_t hash[64];
        hash_oneshot(hg, input, inputLen, hash);
        if (leaf->spkiType == 2 && leaf->ecCurve && leaf->ecX) {
            uint8_t r[66], s[66];
            if (parse_der_sig_rs(c->skeSig, c->skeSigLen, leaf->ecCoordLen, r, s) &&
                sec_ecdsa_verify(leaf->ecCurve, leaf->ecX, leaf->ecY, hash, hash_len(hg), r, s))
                result = 0;
        }
    } else if (sa == 0x0401 || sa == 0x0501 || sa == 0x0601 || sa == 0x0201) {
        int hg = sa == 0x0501 ? SEC_HASH_SHA384 : (sa == 0x0601 ? SEC_HASH_SHA512 : (sa == 0x0201 ? SEC_HASH_SHA1 : SEC_HASH_SHA256));
        int hIdx = hg == SEC_HASH_SHA384 ? 3 : (hg == SEC_HASH_SHA512 ? 4 : (hg == SEC_HASH_SHA1 ? 1 : 2));
        uint8_t hash[64];
        hash_oneshot(hIdx, input, inputLen, hash);
        if (leaf->spkiType == 1 &&
            sec_rsa_pkcs1_verify(leaf->rsaN, leaf->rsaNLen, leaf->rsaE, leaf->rsaELen, hg, hash, hash_len(hIdx), c->skeSig, c->skeSigLen))
            result = 0;
    } else if (sa == 0x0804 || sa == 0x0805 || sa == 0x0806) {
        int hIdx = sa == 0x0805 ? 3 : (sa == 0x0806 ? 4 : 2);
        int secHg = sa == 0x0805 ? SEC_HASH_SHA384 : (sa == 0x0806 ? SEC_HASH_SHA512 : SEC_HASH_SHA256);
        uint8_t hash[64];
        hash_oneshot(hIdx, input, inputLen, hash);
        if (leaf->spkiType == 1 &&
            sec_rsa_pss_verify(leaf->rsaN, leaf->rsaNLen, leaf->rsaE, leaf->rsaELen, secHg, hash, hash_len(hIdx), c->skeSig, c->skeSigLen))
            result = 0;
    }
    free(input);
    return result;
}

static bool derive_keys(struct SSLContext *c, const uint8_t *premaster, size_t plen) {
    const CipherParams *cp = c->cp;
    uint8_t seed[64];
    memcpy(seed, c->clientRandom, 32);
    memcpy(seed + 32, c->serverRandom, 32);
    prf(cp->prfHash, premaster, plen, "master secret", seed, 64, c->master, 48);
    size_t need = 2 * (size_t)cp->macLen + 2 * (size_t)cp->keyLen + 2 * (size_t)cp->ivLen;
    uint8_t *kb = malloc(need);
    if (!kb) return false;
    memcpy(seed, c->serverRandom, 32);
    memcpy(seed + 32, c->clientRandom, 32);
    prf(cp->prfHash, c->master, 48, "key expansion", seed, 64, kb, need);
    size_t off = 0;
    memcpy(c->cliMac, kb + off, cp->macLen); off += cp->macLen;
    memcpy(c->srvMac, kb + off, cp->macLen); off += cp->macLen;
    memcpy(c->cliKey, kb + off, cp->keyLen); off += cp->keyLen;
    memcpy(c->srvKey, kb + off, cp->keyLen); off += cp->keyLen;
    memcpy(c->cliIV, kb + off, cp->ivLen); off += cp->ivLen;
    memcpy(c->srvIV, kb + off, cp->ivLen); off += cp->ivLen;
    free(kb);
    return true;
}

static OSStatus tls13_finish_client(struct SSLContext *c) {
    const CipherParams *cp = c->cp;
    int ha = c->tls13HashAlg;
    size_t hl = (size_t)hash_len(ha);
    OSStatus st = 0;
    if (c->certRequested) {
        uint8_t emptyCert[4] = {0, 0, 0, 0};
        st = hs_send(c, 11, emptyCert, 4);
        if (st) return st;
    }
    uint8_t finKey[64], finHash[64], vd[64];
    hkdf_expand_label(ha, c->tls13CliHsTraffic, hl, "finished", NULL, 0, finKey, hl);
    hs_hash(c, ha, finHash);
    hmac_hash(ha, finKey, hl, finHash, hl, vd);
    st = hs_send(c, 20, vd, hl);
    if (st) return st;

    uint8_t emptyHash[64], derived2[64], zeros[64], masterSecret[64];
    uint8_t cliAp[64], srvAp[64];
    hash_oneshot(ha, (const uint8_t *)"", 0, emptyHash);
    memset(zeros, 0, sizeof(zeros));
    tls13_derive_secret(ha, c->tls13HsSecret, "derived", emptyHash, derived2);
    hkdf_extract(ha, derived2, hl, zeros, hl, masterSecret);
    tls13_derive_secret(ha, masterSecret, "c ap traffic", c->tls13SfHash, cliAp);
    tls13_derive_secret(ha, masterSecret, "s ap traffic", c->tls13SfHash, srvAp);
    hkdf_expand_label(ha, cliAp, hl, "key", NULL, 0, c->cliKey, (size_t)cp->keyLen);
    hkdf_expand_label(ha, cliAp, hl, "iv", NULL, 0, c->cliIV, 12);
    hkdf_expand_label(ha, srvAp, hl, "key", NULL, 0, c->srvKey, (size_t)cp->keyLen);
    hkdf_expand_label(ha, srvAp, hl, "iv", NULL, 0, c->srvIV, 12);
    c->cliSeq = 0;
    c->srvSeq = 0;
    c->cliKeysActive = true;
    c->srvKeysActive = true;
    c->hsState = 2;
    return 0;
}

static OSStatus tls13_verify_cert_verify(struct SSLContext *c, uint16_t sigAlg, const uint8_t *sig, size_t sigLen, const uint8_t *transcriptHash, size_t thLen) {
    if (!c->peerCertsArr || CFArrayGetCount(c->peerCertsArr) == 0) return errSSLBadCert;
    SecCertificateRef leaf = (SecCertificateRef)CFArrayGetValueAtIndex(c->peerCertsArr, 0);
    if (!leaf) return errSSLBadCert;
    uint8_t content[64 + 34 + 64];
    memset(content, 0x20, 64);
    static const char ctxStr[] = "TLS 1.3, server CertificateVerify";
    memcpy(content + 64, ctxStr, 34); /* includes NUL terminator */
    memcpy(content + 64 + 34, transcriptHash, thLen);
    size_t contentLen = 64 + 34 + thLen;
    if (sigAlg == 0x0403 || sigAlg == 0x0503 || sigAlg == 0x0603) {
        int hg = (sigAlg == 0x0503) ? 3 : ((sigAlg == 0x0603) ? 4 : 2);
        uint8_t hash[64];
        hash_oneshot(hg, content, contentLen, hash);
        if (leaf->spkiType == 2 && leaf->ecCurve && leaf->ecX) {
            uint8_t r[66], s[66];
            if (parse_der_sig_rs(sig, sigLen, leaf->ecCoordLen, r, s) &&
                sec_ecdsa_verify(leaf->ecCurve, leaf->ecX, leaf->ecY, hash, hash_len(hg), r, s))
                return 0;
        }
        return errSSLPeerHandshakeFail;
    }
    if (sigAlg == 0x0804 || sigAlg == 0x0805 || sigAlg == 0x0806) {
        int hg = (sigAlg == 0x0805) ? 3 : ((sigAlg == 0x0806) ? 4 : 2);
        int secHg = (sigAlg == 0x0805) ? SEC_HASH_SHA384 : ((sigAlg == 0x0806) ? SEC_HASH_SHA512 : SEC_HASH_SHA256);
        uint8_t hash[64];
        hash_oneshot(hg, content, contentLen, hash);
        if (leaf->spkiType == 1 &&
            sec_rsa_pss_verify(leaf->rsaN, leaf->rsaNLen, leaf->rsaE, leaf->rsaELen, secHg, hash, hash_len(hg), sig, sigLen))
            return 0;
        return errSSLPeerHandshakeFail;
    }
    return errSSLPeerHandshakeFail;
}

static OSStatus do_handshake_tls13(struct SSLContext *c, const uint8_t *sharedSecret, size_t ssLen) {
    const CipherParams *cp = c->cp;
    int ha = cp->prfHash;
    size_t hl = (size_t)hash_len(ha);
    c->isTLS13 = true;
    c->tls13HashAlg = ha;

    uint8_t zeros[64], emptyHash[64], earlySecret[64], derived1[64], hsSecret[64];
    uint8_t shHash[64], cliHs[64], srvHs[64];
    memset(zeros, 0, sizeof(zeros));
    hash_oneshot(ha, (const uint8_t *)"", 0, emptyHash);
    hkdf_extract(ha, NULL, 0, zeros, hl, earlySecret);
    tls13_derive_secret(ha, earlySecret, "derived", emptyHash, derived1);
    hkdf_extract(ha, derived1, hl, sharedSecret, ssLen, hsSecret);
    hs_hash(c, ha, shHash);
    tls13_derive_secret(ha, hsSecret, "c hs traffic", shHash, cliHs);
    tls13_derive_secret(ha, hsSecret, "s hs traffic", shHash, srvHs);
    memcpy(c->tls13HsSecret, hsSecret, hl);
    memcpy(c->tls13CliHsTraffic, cliHs, hl);

    hkdf_expand_label(ha, cliHs, hl, "key", NULL, 0, c->cliKey, (size_t)cp->keyLen);
    hkdf_expand_label(ha, cliHs, hl, "iv", NULL, 0, c->cliIV, 12);
    hkdf_expand_label(ha, srvHs, hl, "key", NULL, 0, c->srvKey, (size_t)cp->keyLen);
    hkdf_expand_label(ha, srvHs, hl, "iv", NULL, 0, c->srvIV, 12);
    c->cliSeq = 0;
    c->srvSeq = 0;
    c->cliKeysActive = true;
    c->srvKeysActive = true;

    bool gotEE = false, gotCert = false, gotCV = false, gotFin = false;
    while (!gotFin) {
        int mtype = 0;
        uint8_t *body = NULL;
        size_t blen = 0;
        OSStatus st = read_hs_message(c, &mtype, &body, &blen, false);
        if (st) return st;
        if (mtype == 8) {
            gotEE = true;
            if (!hs_append_received(c, mtype, body, blen)) { free(body); return errSSLInternal; }
        } else if (mtype == 13) {
            c->certRequested = true;
            if (!hs_append_received(c, mtype, body, blen)) { free(body); return errSSLInternal; }
        } else if (mtype == 11) {
            if (blen < 4) { free(body); return errSSLBadCert; }
            size_t ctxLen = body[0];
            size_t p = 1 + ctxLen;
            if (p + 3 > blen) { free(body); return errSSLBadCert; }
            size_t listLen = ((size_t)body[p] << 16) | ((size_t)body[p + 1] << 8) | body[p + 2];
            p += 3;
            size_t listEnd = p + listLen;
            if (listEnd > blen) { free(body); return errSSLBadCert; }
            CFMutableArrayRef arr = CFArrayCreateMutable(kCFAllocatorDefault, 0, &kCFTypeArrayCallBacks);
            while (p + 3 <= listEnd) {
                size_t certLen = ((size_t)body[p] << 16) | ((size_t)body[p + 1] << 8) | body[p + 2];
                p += 3;
                if (p + certLen + 2 > listEnd) break;
                SecCertificateRef cert = sec_cert_create_from_bytes(body + p, certLen);
                if (cert) { CFArrayAppendValue(arr, cert); CFRelease(cert); }
                p += certLen;
                size_t extLen = ((size_t)body[p] << 8) | body[p + 1];
                p += 2 + extLen;
            }
            if (c->peerCertsArr) CFRelease(c->peerCertsArr);
            c->peerCertsArr = arr;
            c->certSeen = true;
            gotCert = true;
            if (!hs_append_received(c, mtype, body, blen)) { free(body); return errSSLInternal; }
        } else if (mtype == 15) {
            if (!gotCert || blen < 4) { free(body); return errSSLPeerUnexpectedMsg; }
            uint16_t sigAlg = ((uint16_t)body[0] << 8) | body[1];
            size_t sigLen = ((size_t)body[2] << 8) | body[3];
            if (4 + sigLen > blen) { free(body); return errSSLBufferOverflow; }
            uint8_t th[64];
            hs_hash(c, ha, th);
            OSStatus vst = tls13_verify_cert_verify(c, sigAlg, body + 4, sigLen, th, hl);
            if (vst != 0) { free(body); send_alert(c, 2, 51); return vst; }
            gotCV = true;
            if (!hs_append_received(c, mtype, body, blen)) { free(body); return errSSLInternal; }
        } else if (mtype == 20) {
            if (!gotEE || !gotCert || !gotCV || blen != hl) { free(body); return errSSLPeerUnexpectedMsg; }
            uint8_t th[64], srvFinKey[64], expected[64];
            hs_hash(c, ha, th);
            hkdf_expand_label(ha, srvHs, hl, "finished", NULL, 0, srvFinKey, hl);
            hmac_hash(ha, srvFinKey, hl, th, hl, expected);
            bool ok = (ct_memcmp(expected, body, hl) == 0);
            if (!hs_append_received(c, mtype, body, blen)) { free(body); return errSSLInternal; }
            free(body);
            if (!ok) { send_alert(c, 2, 51); return errSSLPeerBadRecordMac; }
            gotFin = true;
            continue;
        } else {
            free(body);
            return errSSLPeerUnexpectedMsg;
        }
        free(body);
    }
    hs_hash(c, ha, c->tls13SfHash);
    if ((c->sessionOptions & 1u) && c->certVerify) {
        c->authBreakDone = true;
        return errSSLPeerAuthCompleted;
    }
    OSStatus tst = verify_trust(c);
    if (tst != 0) {
        send_alert(c, 2, tst == errSSLCertExpired ? 45 : (tst == errSSLHostNameMismatch ? 42 : 48));
        return tst;
    }
    return tls13_finish_client(c);
}

static OSStatus do_handshake(struct SSLContext *c) {
    if (c->side != kSSLClientSide) {
        sec_unimpl_once("SSLHandshake server side");
        return errSSLInternal;
    }
    if (c->protoMax != 0 && c->protoMax < kTLSProtocol12) {
        sec_unimpl_once("SSLHandshake TLS<1.2");
        return errSSLNegotiation;
    }
    if (c->authBreakDone && c->isTLS13) {
        return tls13_finish_client(c);
    }
    SecCertificateRef leaf = NULL;
    OSStatus st = 0;
    bool allowTLS13 = (c->protoMax == 0 || c->protoMax >= kTLSProtocol13);
    uint8_t ksPriv[32], ksPubX[32], ksPubY[32];
    bool haveKeyShare = false;
    if (!c->authBreakDone) {
    uint32_t now = (uint32_t)time(NULL);
    c->clientRandom[0] = (uint8_t)(now >> 24); c->clientRandom[1] = (uint8_t)(now >> 16); c->clientRandom[2] = (uint8_t)(now >> 8); c->clientRandom[3] = (uint8_t)now;
    if (SecRandomCopyBytes(NULL, 28, c->clientRandom + 4) != 0) return errSSLCrypto;
    if (allowTLS13) {
        if (sec_ec_random_scalar(SEC_EC_P256, ksPriv) && sec_ec_pubkey(SEC_EC_P256, ksPriv, ksPubX, ksPubY))
            haveKeyShare = true;
    }
    uint8_t ch[4096];
    size_t cl = 0;
    ch[cl++] = 0x03; ch[cl++] = 0x03;
    memcpy(ch + cl, c->clientRandom, 32); cl += 32;
    if (haveKeyShare) {
        ch[cl++] = 32;
        if (SecRandomCopyBytes(NULL, 32, ch + cl) != 0) return errSSLCrypto;
        cl += 32;
    } else {
        ch[cl++] = 0;
    }
    size_t cipherPos = cl;
    ch[cl++] = 0; ch[cl++] = 0;
    uint16_t offered[16];
    size_t offeredN = 0;
    if (c->enabledSet) {
        for (size_t i = 0; i < c->enabledCount && offeredN < 16; i++) if (cipher_params(c->enabled[i])) offered[offeredN++] = (uint16_t)c->enabled[i];
    } else {
        for (size_t i = 0; i < NCIPHERS && offeredN < 16; i++) {
            if (!haveKeyShare && (CIPHERS[i].suite == 0x1301 || CIPHERS[i].suite == 0x1302)) continue;
            offered[offeredN++] = (uint16_t)CIPHERS[i].suite;
        }
    }
    if (offeredN == 0) return errSSLNegotiation;
    for (size_t i = 0; i < offeredN; i++) { ch[cl++] = (uint8_t)(offered[i] >> 8); ch[cl++] = (uint8_t)offered[i]; }
    size_t clenPos = cipherPos;
    ch[clenPos] = (uint8_t)((cl - cipherPos - 2) >> 8);
    ch[clenPos + 1] = (uint8_t)(cl - cipherPos - 2);
    ch[cl++] = 1; ch[cl++] = 0;
    size_t extLenPos = cl;
    ch[cl++] = 0; ch[cl++] = 0;
    size_t extStart = cl;
    #define PUT_EXT(id) do { ch[cl++] = (uint8_t)((id) >> 8); ch[cl++] = (uint8_t)(id); ch[cl++] = 0; ch[cl++] = 0; _lp = cl - 2; _s = cl; } while (0)
    #define CLOSE_EXT() do { size_t _l = cl - _s; ch[_lp] = (uint8_t)(_l >> 8); ch[_lp + 1] = (uint8_t)_l; } while (0)
    /* renegotiation_info intentionally omitted: renegotiation unsupported (no_renegotiation alert instead) */
    if (c->peerDomain && c->peerDomain[0]) {
        bool isIP = true;
        for (const char *p = c->peerDomain; *p; p++) if (!((*p >= '0' && *p <= '9') || *p == '.')) isIP = false;
        if (!isIP) {
            size_t _lp, _s;
            PUT_EXT(0x0000);
            size_t hl = strlen(c->peerDomain);
            size_t lp = cl;
            ch[cl++] = 0; ch[cl++] = 0;
            ch[cl++] = 0;
            ch[cl++] = (uint8_t)(hl >> 8); ch[cl++] = (uint8_t)hl;
            memcpy(ch + cl, c->peerDomain, hl); cl += hl;
            size_t l = cl - lp - 2;
            ch[lp] = (uint8_t)(l >> 8); ch[lp + 1] = (uint8_t)l;
            CLOSE_EXT();
        }
    }
    {
        size_t _lp, _s;
        PUT_EXT(0x000b);
        ch[cl++] = 0x02; ch[cl++] = 0x00; ch[cl++] = 0x01;
        CLOSE_EXT();
    }
    {
        size_t _lp, _s;
        PUT_EXT(0x000a);
        ch[cl++] = 0x00; ch[cl++] = 0x06;
        ch[cl++] = 0x00; ch[cl++] = 0x17; ch[cl++] = 0x00; ch[cl++] = 0x18; ch[cl++] = 0x00; ch[cl++] = 0x19;
        CLOSE_EXT();
    }
    {
        size_t _lp, _s;
        PUT_EXT(0x000d);
        static const uint16_t sigAlgs[] = {0x0403,0x0503,0x0603,0x0804,0x0805,0x0806,0x0401,0x0501,0x0601,0x0201,0x0203};
        ch[cl++] = 0; ch[cl++] = (uint8_t)(sizeof(sigAlgs));
        for (size_t i = 0; i < sizeof(sigAlgs)/sizeof(sigAlgs[0]); i++) { ch[cl++] = (uint8_t)(sigAlgs[i] >> 8); ch[cl++] = (uint8_t)sigAlgs[i]; }
        CLOSE_EXT();
    }
    if (haveKeyShare) {
        size_t _lp, _s;
        PUT_EXT(0x002b);
        ch[cl++] = 4; ch[cl++] = 0x03; ch[cl++] = 0x04; ch[cl++] = 0x03; ch[cl++] = 0x03;
        CLOSE_EXT();
        PUT_EXT(0x0033);
        ch[cl++] = 0x00; ch[cl++] = 69;
        ch[cl++] = 0x00; ch[cl++] = 0x17;
        ch[cl++] = 0x00; ch[cl++] = 65;
        ch[cl++] = 0x04;
        memcpy(ch + cl, ksPubX, 32); cl += 32;
        memcpy(ch + cl, ksPubY, 32); cl += 32;
        CLOSE_EXT();
    }
    if (c->alpnList && CFArrayGetCount(c->alpnList) > 0) {
        size_t _lp, _s;
        PUT_EXT(0x0010);
        size_t lp = cl;
        ch[cl++] = 0; ch[cl++] = 0;
        CFIndex n = CFArrayGetCount(c->alpnList);
        for (CFIndex i = 0; i < n; i++) {
            CFTypeRef item = CFArrayGetValueAtIndex(c->alpnList, i);
            if (!item) continue;
            if (CFGetTypeID(item) == CFStringGetTypeID()) {
                char tmp[256];
                if (!CFStringGetCString((CFStringRef)item, tmp, sizeof tmp, kCFStringEncodingUTF8)) continue;
                size_t dl = strlen(tmp);
                ch[cl++] = (uint8_t)dl;
                memcpy(ch + cl, tmp, dl); cl += dl;
            } else if (CFGetTypeID(item) == CFDataGetTypeID()) {
                CFIndex dl = CFDataGetLength(item);
                ch[cl++] = (uint8_t)dl;
                memcpy(ch + cl, CFDataGetBytePtr(item), dl); cl += dl;
            }
        }
        size_t l = cl - lp - 2;
        ch[lp] = (uint8_t)(l >> 8); ch[lp + 1] = (uint8_t)l;
        CLOSE_EXT();
    }
    size_t extLen = cl - extStart;
    ch[extLenPos] = (uint8_t)(extLen >> 8); ch[extLenPos + 1] = (uint8_t)extLen;
    st = hs_send(c, 1, ch, cl);
    if (st) return st;
    bool gotSH = false, gotSHD = false;
    uint8_t *skeBodySaved = NULL;
    size_t skeSavedLen = 0;
    while (!gotSHD) {
        int mtype = 0;
        uint8_t *body = NULL;
        size_t blen = 0;
        st = read_hs_message(c, &mtype, &body, &blen, false);
        if (st) { free(skeBodySaved); return st; }
        if (!hs_append_received(c, mtype, body, blen)) { free(body); free(skeBodySaved); return errSSLInternal; }
        if (mtype == 2) {
            if (gotSH || blen < 38) { free(body); free(skeBodySaved); return errSSLPeerUnexpectedMsg; }
            if (body[0] != 0x03 || body[1] != 0x03) { free(body); free(skeBodySaved); return errSSLNegotiation; }
            memcpy(c->serverRandom, body + 2, 32);
            size_t sidLen = body[34];
            size_t p = 35 + sidLen;
            if (p + 3 > blen) { free(body); free(skeBodySaved); return errSSLBufferOverflow; }
            uint32_t suite = ((uint32_t)body[p] << 8) | body[p + 1];
            const CipherParams *cp = cipher_params(suite);
            if (!cp) { free(body); free(skeBodySaved); send_alert(c, 2, 40); return errSSLNegotiation; }
            bool allowed = false;
            for (size_t i = 0; i < offeredN; i++) if (offered[i] == suite) allowed = true;
            if (!allowed) { free(body); free(skeBodySaved); return errSSLNegotiation; }
            c->suite = suite;
            c->cp = cp;
            p += 2;
            if (p >= blen || body[p] != 0) { free(body); free(skeBodySaved); return errSSLNegotiation; }
            p++;
            uint16_t shVer = 0x0303;
            uint8_t srvKsPoint[65];
            bool gotSrvKs = false;
            if (p + 2 <= blen) {
                size_t elen = ((size_t)body[p] << 8) | body[p + 1];
                p += 2;
                size_t eend = p + elen < blen ? p + elen : blen;
                while (p + 4 <= eend) {
                    uint16_t et = ((uint16_t)body[p] << 8) | body[p + 1];
                    size_t evlen = ((size_t)body[p + 2] << 8) | body[p + 3];
                    p += 4;
                    if (p + evlen > eend) break;
                    if (et == 0x0010 && evlen >= 3) {
                        size_t al = body[p + 2];
                        if (3 + al <= evlen) {
                            c->alpnSelected = CFDataCreate(kCFAllocatorDefault, body + p + 3, al);
                        }
                    } else if (et == 0x002b && evlen == 2) {
                        shVer = ((uint16_t)body[p] << 8) | body[p + 1];
                    } else if (et == 0x0033 && evlen >= 4) {
                        uint16_t grp = ((uint16_t)body[p] << 8) | body[p + 1];
                        size_t klen = ((size_t)body[p + 2] << 8) | body[p + 3];
                        if (grp == 0x0017 && klen == 65 && 4 + klen <= evlen && body[p + 4] == 0x04) {
                            memcpy(srvKsPoint, body + p + 4, 65);
                            gotSrvKs = true;
                        }
                    }
                    p += evlen;
                }
            }
            gotSH = true;
            if (shVer == 0x0304) {
                free(body); free(skeBodySaved);
                if (!haveKeyShare || !gotSrvKs) return errSSLNegotiation;
                uint8_t sharedSecret[32];
                if (!sec_ecdh(SEC_EC_P256, ksPriv, srvKsPoint + 1, srvKsPoint + 33, sharedSecret)) return errSSLCrypto;
                return do_handshake_tls13(c, sharedSecret, 32);
            }
        } else if (mtype == 11) {
            if (blen < 3) { free(body); free(skeBodySaved); return errSSLBadCert; }
            size_t total = ((size_t)body[0] << 16) | ((size_t)body[1] << 8) | body[2];
            size_t p = 3;
            CFMutableArrayRef arr = CFArrayCreateMutable(kCFAllocatorDefault, 0, &kCFTypeArrayCallBacks);
            while (p + 3 <= blen && p + 3 <= 3 + total) {
                size_t certLen = ((size_t)body[p] << 16) | ((size_t)body[p + 1] << 8) | body[p + 2];
                p += 3;
                if (p + certLen > blen) { p = blen; break; }
                SecCertificateRef cert = sec_cert_create_from_bytes(body + p, certLen);
                if (cert) { CFArrayAppendValue(arr, cert); CFRelease(cert); }
                p += certLen;
            }
            if (c->peerCertsArr) CFRelease(c->peerCertsArr);
            c->peerCertsArr = arr;
            c->certSeen = true;
        } else if (mtype == 12) {
            if (!c->cp || !c->cp->isECDHE) { free(body); free(skeBodySaved); return errSSLPeerUnexpectedMsg; }
            if (blen < 4) { free(body); free(skeBodySaved); return errSSLBufferOverflow; }
            if (body[0] != 3) { free(body); free(skeBodySaved); return errSSLNegotiation; }
            uint16_t grp = ((uint16_t)body[1] << 8) | body[2];
            size_t plen = body[3];
            if (4 + plen + 4 > blen) { free(body); free(skeBodySaved); return errSSLBufferOverflow; }
            free(c->skeParams);
            c->skeParams = malloc(4 + plen);
            memcpy(c->skeParams, body, 4 + plen);
            c->skeParamsLen = 4 + plen;
            size_t sp = 4 + plen;
            c->skeSigAlgVal = ((uint16_t)body[sp] << 8) | body[sp + 1];
            size_t siglen = ((size_t)body[sp + 2] << 8) | body[sp + 3];
            sp += 4;
            if (sp + siglen > blen) { free(body); free(skeBodySaved); return errSSLBufferOverflow; }
            free(c->skeSig);
            c->skeSig = malloc(siglen ? siglen : 1);
            memcpy(c->skeSig, body + sp, siglen);
            c->skeSigLen = siglen;
            c->skeSeen = true;
            (void)grp;
            skeBodySaved = body;
            skeSavedLen = blen;
            body = NULL;
            continue;
        } else if (mtype == 15) {
            c->certRequested = true;
        } else if (mtype == 14) {
            gotSHD = true;
        } else if (mtype == 4) {
        } else if (mtype == 20) {
            free(body); free(skeBodySaved); return errSSLPeerUnexpectedMsg;
        } else {
            free(body); free(skeBodySaved); return errSSLPeerUnexpectedMsg;
        }
        free(body);
    }
    free(skeBodySaved);
    (void)skeSavedLen;
    if (!gotSH || !c->cp) return errSSLNegotiation;
    if (!c->peerCertsArr || CFArrayGetCount(c->peerCertsArr) == 0) return errSSLBadCert;
    leaf = (SecCertificateRef)CFArrayGetValueAtIndex(c->peerCertsArr, 0);
    if (c->cp->certKeyType == 1 && leaf->spkiType != 1) return errSSLNegotiation;
    if (c->cp->certKeyType == 2 && leaf->spkiType != 2) return errSSLNegotiation;
    if ((c->sessionOptions & 1u) && c->certVerify) { c->authBreakDone = true; return errSSLPeerAuthCompleted; }
    st = verify_trust(c);
    if (st) { send_alert(c, 2, st == errSSLCertExpired ? 45 : (st == errSSLHostNameMismatch ? 42 : 48)); return st; }
    }
    if (!leaf && c->peerCertsArr && CFArrayGetCount(c->peerCertsArr) > 0) leaf = (SecCertificateRef)CFArrayGetValueAtIndex(c->peerCertsArr, 0);
    if (c->cp->isECDHE) {
        if (!c->skeSeen) return errSSLPeerUnexpectedMsg;
        st = verify_ske(c);
        if (st) { send_alert(c, 2, 40); return st; }
    }
    uint8_t premaster[128];
    size_t premasterLen = 0;
    uint8_t *cke = NULL;
    size_t ckeLen = 0;
    if (c->cp->isECDHE) {
        uint16_t grp = ((uint16_t)c->skeParams[1] << 8) | c->skeParams[2];
        int curve = grp == 23 ? SEC_EC_P256 : (grp == 24 ? SEC_EC_P384 : (grp == 25 ? SEC_EC_P521 : 0));
        if (!curve) { send_alert(c, 2, 40); return errSSLNegotiation; }
        CFIndex coord = sec_ec_coord_len(curve);
        uint8_t *serverPoint = c->skeParams + 4;
        if (c->skeParamsLen < 4 + 1 + 2 * (size_t)coord || serverPoint[0] != 0x04) { send_alert(c, 2, 40); return errSSLNegotiation; }
        uint8_t priv[66], px[66], py[66];
        if (!sec_ec_random_scalar(curve, priv)) return errSSLCrypto;
        if (!sec_ec_pubkey(curve, priv, px, py)) return errSSLCrypto;
        if (!sec_ecdh(curve, priv, serverPoint + 1, serverPoint + 1 + coord, premaster)) return errSSLCrypto;
        premasterLen = coord;
        ckeLen = 1 + 1 + 2 * coord;
        cke = malloc(ckeLen);
        cke[0] = (uint8_t)(1 + 2 * coord);
        cke[1] = 0x04;
        memcpy(cke + 2, px, coord);
        memcpy(cke + 2 + coord, py, coord);
    } else {
        premaster[0] = 0x03; premaster[1] = 0x03;
        if (SecRandomCopyBytes(NULL, 46, premaster + 2) != 0) return errSSLCrypto;
        premasterLen = 48;
        size_t klen = leaf->rsaNLen;
        uint8_t *em = malloc(klen);
        if (!em) return errSSLInternal;
        memset(em, 0, klen);
        em[1] = 0x02;
        size_t psLen = klen - 48 - 3;
        for (size_t i = 0; i < psLen; i++) {
            uint8_t b = 0;
            while (b == 0) if (SecRandomCopyBytes(NULL, 1, &b) != 0) { free(em); return errSSLCrypto; }
            em[2 + i] = b;
        }
        em[2 + psLen] = 0x00;
        memcpy(em + 3 + psLen, premaster, 48);
        uint8_t *enc = malloc(klen);
        if (!enc) { free(em); return errSSLInternal; }
        if (!sec_rsa_public_op(leaf->rsaN, leaf->rsaNLen, leaf->rsaE, leaf->rsaELen, em, klen, enc, klen)) { free(em); free(enc); return errSSLCrypto; }
        free(em);
        cke = malloc(klen + 2);
        if (!cke) { free(enc); return errSSLInternal; }
        cke[0] = (uint8_t)(klen >> 8); cke[1] = (uint8_t)klen;
        memcpy(cke + 2, enc, klen);
        free(enc);
        ckeLen = klen + 2;
    }
    if (c->certRequested) {
        sec_unimpl_once("TLS client certificate");
        st = hs_send(c, 11, NULL, 0);
        if (st) { free(cke); return st; }
    }
    if (!derive_keys(c, premaster, premasterLen)) { free(cke); return errSSLCrypto; }
    st = hs_send(c, 16, cke, ckeLen);
    free(cke);
    if (st) return st;
    uint8_t ccs = 0x01;
    st = send_record(c, 20, &ccs, 1);
    if (st) return st;
    c->cliKeysActive = true;
    c->cliSeq = 0;
    {
        uint8_t finishedHash[64];
        hs_hash(c, c->cp->prfHash, finishedHash);
        uint8_t vd[12];
        prf(c->cp->prfHash, c->master, 48, "client finished", finishedHash, hash_len(c->cp->prfHash), vd, 12);
        st = hs_send(c, 20, vd, 12);
        if (st) return st;
    }
    {
        int mtype = 0;
        uint8_t *body = NULL;
        size_t blen = 0;
        st = read_hs_message(c, &mtype, &body, &blen, true);
        if (st) return st;
        if (mtype != 20 || blen != 12) { free(body); return errSSLPeerUnexpectedMsg; }
        uint8_t finishedHash[64];
        hs_hash(c, c->cp->prfHash, finishedHash);
        uint8_t expected[12];
        prf(c->cp->prfHash, c->master, 48, "server finished", finishedHash, hash_len(c->cp->prfHash), expected, 12);
        bool ok = ct_memcmp(expected, body, 12) == 0;
        free(body);
        if (!ok) { send_alert(c, 2, 20); return errSSLPeerBadRecordMac; }
    }
    c->hsState = 2;
    return 0;
}

SSLContextRef SSLCreateContext(CFAllocatorRef allocator, SSLProtocolSide protocolSide, SSLConnectionType connectionType) {
    ensure_ssl();
    SSLContextRef c = (SSLContextRef)_CFRuntimeCreateInstance(allocator, sslTypeID, sizeof(struct SSLContext) - sizeof(SecRuntimeBase), NULL);
    if (!c) return NULL;
    c->magic = SSL_MAGIC;
    c->side = (int)protocolSide;
    c->connType = (int)connectionType;
    c->protoMin = kTLSProtocol1;
    c->protoMax = kTLSProtocol13;
    c->certVerify = true;
    c->rsaBlinding = true;
    c->dtlsMtu = 1400;
    return c;
}

OSStatus SSLDisposeContext(SSLContextRef context) {
    if (!is_ssl_ctx(context)) return ERR_PARAM2;
    CFRelease(context);
    return 0;
}

OSStatus SSLSetConnection(SSLContextRef context, SSLConnectionRef connection) {
    if (!is_ssl_ctx(context)) return ERR_PARAM2;
    context->conn = connection;
    return 0;
}

OSStatus SSLGetConnection(SSLContextRef context, SSLConnectionRef *connection) {
    if (!is_ssl_ctx(context) || !connection) return ERR_PARAM2;
    *connection = context->conn;
    return 0;
}

OSStatus SSLSetIOFuncs(SSLContextRef context, SSLReadFunc readFunc, SSLWriteFunc writeFunc) {
    if (!is_ssl_ctx(context)) return ERR_PARAM2;
    context->readFunc = readFunc;
    context->writeFunc = writeFunc;
    return 0;
}

OSStatus SSLSetPeerDomainName(SSLContextRef context, const char *peerName, size_t peerNameLen) {
    if (!is_ssl_ctx(context)) return ERR_PARAM2;
    free(context->peerDomain);
    context->peerDomain = NULL;
    if (peerName && peerNameLen) {
        context->peerDomain = malloc(peerNameLen + 1);
        if (!context->peerDomain) return ERR_PARAM2;
        memcpy(context->peerDomain, peerName, peerNameLen);
        context->peerDomain[peerNameLen] = 0;
    }
    return 0;
}

OSStatus SSLGetPeerDomainNameLength(SSLContextRef context, size_t *peerNameLen) {
    if (!is_ssl_ctx(context) || !peerNameLen) return ERR_PARAM2;
    *peerNameLen = context->peerDomain ? strlen(context->peerDomain) : 0;
    return 0;
}

OSStatus SSLGetPeerDomainName(SSLContextRef context, char *peerName, size_t *peerNameLen) {
    if (!is_ssl_ctx(context) || !peerNameLen) return ERR_PARAM2;
    size_t need = context->peerDomain ? strlen(context->peerDomain) : 0;
    if (!peerName || *peerNameLen < need) { *peerNameLen = need; return errSSLBufferOverflow; }
    if (need) memcpy(peerName, context->peerDomain, need);
    *peerNameLen = need;
    return 0;
}

OSStatus SSLCopyRequestedPeerNameLength(SSLContextRef context, size_t *peerNameLen) {
    if (!is_ssl_ctx(context) || !peerNameLen) return ERR_PARAM2;
    *peerNameLen = context->peerDomain ? strlen(context->peerDomain) : 0;
    return 0;
}

OSStatus SSLCopyRequestedPeerName(SSLContextRef context, char *peerName, size_t *peerNameLen) {
    if (!is_ssl_ctx(context) || !peerNameLen) return ERR_PARAM2;
    size_t need = context->peerDomain ? strlen(context->peerDomain) : 0;
    if (!peerName) { *peerNameLen = need; return errSSLBufferOverflow; }
    if (*peerNameLen < need) return errSSLBufferOverflow;
    if (need) memcpy(peerName, context->peerDomain, need);
    *peerNameLen = need;
    return 0;
}

OSStatus SSLSetCertificate(SSLContextRef context, CFArrayRef certRefs) {
    if (!is_ssl_ctx(context)) return ERR_PARAM2;
    if (context->clientCerts) CFRelease(context->clientCerts);
    context->clientCerts = certRefs ? (CFArrayRef)CFRetain(certRefs) : NULL;
    return 0;
}

OSStatus SSLSetSessionOption(SSLContextRef context, SSLSessionOption option, Boolean value) {
    if (!is_ssl_ctx(context)) return ERR_PARAM2;
    if (value) context->sessionOptions |= (1u << (unsigned)option);
    else context->sessionOptions &= ~(1u << (unsigned)option);
    return 0;
}

OSStatus SSLGetSessionOption(SSLContextRef context, SSLSessionOption option, Boolean *value) {
    if (!is_ssl_ctx(context) || !value) return ERR_PARAM2;
    *value = (context->sessionOptions & (1u << (unsigned)option)) ? true : false;
    return 0;
}

OSStatus SSLSetPeerID(SSLContextRef context, const void *peerID, size_t peerIDLen) {
    if (!is_ssl_ctx(context) || !peerID || peerIDLen == 0) return ERR_PARAM2;
    if (context->hsState != 0) return -909;
    free(context->peerID);
    context->peerID = NULL;
    context->peerIDLen = 0;
    context->peerID = malloc(peerIDLen);
    if (!context->peerID) return -108;
    memcpy(context->peerID, peerID, peerIDLen);
    context->peerIDLen = peerIDLen;
    sec_unimpl_once("SSLSetPeerID session resumption");
    return 0;
}

OSStatus SSLGetPeerID(SSLContextRef context, const void **peerID, size_t *peerIDLen) {
    if (!is_ssl_ctx(context) || !peerID || !peerIDLen) return ERR_PARAM2;
    *peerID = context->peerID;
    *peerIDLen = context->peerIDLen;
    return 0;
}

OSStatus SSLGetSessionState(SSLContextRef context, SSLSessionState *state) {
    if (!is_ssl_ctx(context) || !state) return ERR_PARAM2;
    switch (context->hsState) {
    case 0: *state = kSSLIdle; break;
    case 1: *state = kSSLHandshake; break;
    case 2: *state = kSSLConnected; break;
    default: *state = context->closed ? kSSLClosed : kSSLAborted; break;
    }
    return 0;
}

OSStatus SSLSetProtocolVersionMin(SSLContextRef context, SSLProtocol minVersion) {
    if (!is_ssl_ctx(context)) return ERR_PARAM2;
    int v = ssl_protocol_to_version((int)minVersion);
    if (is_dtls_ctx(context)) {
        if (v < 9 || v > 9) return errSSLIllegalParam;
        if (v < context->protoMax) context->protoMax = v;
    } else {
        if (v < kSSLProtocol3 || v > kTLSProtocol13) return errSSLIllegalParam;
        if (v > context->protoMax) context->protoMax = v;
    }
    context->protoMin = v;
    return 0;
}

OSStatus SSLSetProtocolVersionMax(SSLContextRef context, SSLProtocol maxVersion) {
    if (!is_ssl_ctx(context)) return ERR_PARAM2;
    int v = ssl_protocol_to_version((int)maxVersion);
    if (is_dtls_ctx(context)) {
        if (v < 9 || v > 9) return errSSLIllegalParam;
        if (v > context->protoMin) context->protoMin = v;
    } else {
        if (v < kSSLProtocol3 || v > kTLSProtocol13) return errSSLIllegalParam;
        if (v < context->protoMin) context->protoMin = v;
    }
    context->protoMax = v;
    return 0;
}

OSStatus SSLGetProtocolVersionMin(SSLContextRef context, SSLProtocol *minVersion) {
    if (!is_ssl_ctx(context) || !minVersion) return ERR_PARAM2;
    *minVersion = (SSLProtocol)context->protoMin;
    return 0;
}

OSStatus SSLGetProtocolVersionMax(SSLContextRef context, SSLProtocol *maxVersion) {
    if (!is_ssl_ctx(context) || !maxVersion) return ERR_PARAM2;
    *maxVersion = (SSLProtocol)context->protoMax;
    return 0;
}

/* OSS sslContext.c: SSLSetProtocolVersion is a legacy shorthand: min is always
   the lowest stream version, max selects the ceiling. */
OSStatus SSLSetProtocolVersion(SSLContextRef context, SSLProtocol version) {
    if (!is_ssl_ctx(context)) return ERR_PARAM2;
    if (context->hsState != 0 || is_dtls_ctx(context)) return -909;
    int max;
    switch ((int)version) {
    case kSSLProtocol3: max = kSSLProtocol3; break;
    case kSSLProtocol3Only: context->protoMin = kSSLProtocol3; context->protoMax = kSSLProtocol3; return 0;
    case kTLSProtocol1: max = kTLSProtocol1; break;
    case kTLSProtocol1Only: context->protoMin = kTLSProtocol1; context->protoMax = kTLSProtocol1; return 0;
    case kTLSProtocol11: max = kTLSProtocol11; break;
    case kTLSProtocol12:
    case kSSLProtocolAll:
    case kSSLProtocolUnknown: max = kTLSProtocol12; break;
    default: return ERR_PARAM2;
    }
    context->protoMin = kSSLProtocol3;
    context->protoMax = max;
    return 0;
}

/* OSS sslContext.c: the legacy getter only reports the combinations the
   original SSLProtocol enum can express; anything else is errSecParam. */
OSStatus SSLGetProtocolVersion(SSLContextRef context, SSLProtocol *protocol) {
    if (!is_ssl_ctx(context) || !protocol) return ERR_PARAM2;
    if (context->protoMax == kTLSProtocol12) {
        if (context->protoMin == kSSLProtocol3) { *protocol = kSSLProtocolAll; return 0; }
    } else if (context->protoMax == kTLSProtocol11) {
        if (context->protoMin == kSSLProtocol3) { *protocol = kTLSProtocol11; return 0; }
    } else if (context->protoMax == kTLSProtocol1) {
        if (context->protoMin == kSSLProtocol3) { *protocol = kTLSProtocol1; return 0; }
        else if (context->protoMin == kTLSProtocol1) *protocol = kTLSProtocol1Only;
    } else if (context->protoMax == kSSLProtocol3) {
        if (context->protoMin == kSSLProtocol3) { *protocol = kSSLProtocol3; return 0; }
    }
    return ERR_PARAM2;
}

OSStatus SSLSetProtocolVersionEnabled(SSLContextRef context, SSLProtocol protocol, Boolean enable) {
    if (!is_ssl_ctx(context)) return ERR_PARAM2;
    if (context->hsState != 0 || is_dtls_ctx(context)) return -909;
    if ((int)protocol == kSSLProtocolAll) {
        context->protoMin = enable ? kSSLProtocol3 : kSSLProtocolUnknown;
        context->protoMax = enable ? kTLSProtocol12 : kSSLProtocolUnknown;
        return 0;
    }
    int v = ssl_protocol_to_version((int)protocol);
    if (enable) {
        if (v < kSSLProtocol3 || v > kTLSProtocol12) return ERR_PARAM2;
        if (v > context->protoMax) {
            context->protoMax = v;
            if (context->protoMin == kSSLProtocolUnknown) context->protoMin = v;
        }
        if (v < context->protoMin) context->protoMin = v;
    } else {
        if (v < kSSLProtocol2 || v > kTLSProtocol12) return ERR_PARAM2;
        int next;
        switch (v) {
        case kSSLProtocol2: next = kSSLProtocol3; break;
        case kSSLProtocol3: next = kTLSProtocol1; break;
        case kTLSProtocol1: next = kTLSProtocol11; break;
        case kTLSProtocol11: next = kTLSProtocol12; break;
        default: next = kSSLProtocolUnknown; break;
        }
        if (context->protoMin < next) context->protoMin = next;
        if (context->protoMin > context->protoMax) {
            context->protoMin = kSSLProtocolUnknown;
            context->protoMax = kSSLProtocolUnknown;
        }
    }
    return 0;
}

OSStatus SSLGetProtocolVersionEnabled(SSLContextRef context, SSLProtocol protocol, Boolean *enable) {
    if (!is_ssl_ctx(context) || !enable) return ERR_PARAM2;
    if (is_dtls_ctx(context)) return -909;
    switch ((int)protocol) {
    case kSSLProtocol2:
    case kSSLProtocol3:
    case kTLSProtocol1:
    case kTLSProtocol11:
    case kTLSProtocol12: {
        int v = ssl_protocol_to_version((int)protocol);
        *enable = (context->protoMin <= v && context->protoMax >= v);
        return 0;
    }
    case kSSLProtocolAll:
        *enable = (context->protoMin <= kSSLProtocol3 && context->protoMax >= kTLSProtocol12);
        return 0;
    default:
        return ERR_PARAM2;
    }
}

OSStatus SSLSetEnableCertVerify(SSLContextRef context, Boolean verify) {
    if (!is_ssl_ctx(context)) return ERR_PARAM2;
    context->certVerify = verify != false;
    return 0;
}

OSStatus SSLGetEnableCertVerify(SSLContextRef context, Boolean *verify) {
    if (!is_ssl_ctx(context) || !verify) return ERR_PARAM2;
    *verify = context->certVerify ? true : false;
    return 0;
}

OSStatus SSLHandshake(SSLContextRef context) {
    if (!is_ssl_ctx(context)) return ERR_PARAM2;
    if (context->hsState == 2) return 0;
    if (!context->readFunc || !context->writeFunc) return ERR_PARAM2;
    if (context->hsState == 1 && context->authBreakDone) {
    } else if (context->hsState != 0) return errSSLInternal;
    context->hsState = 1;
    OSStatus st = do_handshake(context);
    if (st != 0) context->hsState = 3;
    if (st == errSSLWouldBlock || st == errSSLPeerAuthCompleted) context->hsState = 1;
    return st;
}

static bool c_buffered_read(struct SSLContext *c, void *data, size_t dataLength, size_t *processed);
OSStatus SSLRead(SSLContextRef context, void *data, size_t dataLength, size_t *processed) {
    if (!is_ssl_ctx(context) || !data || !processed) return ERR_PARAM2;
    *processed = 0;
    if (context->hsState != 2) return errSSLInternal;
    if (c_buffered_read(context, data, dataLength, processed)) return 0;
    while (*processed < dataLength && !context->peerClosed) {
        int rtype = 0;
        uint8_t *rec = NULL;
        size_t rlen = 0;
        OSStatus st = recv_record(context, &rtype, &rec, &rlen);
        if (st) {
            if (st == errSSLWouldBlock && *processed > 0) return 0;
            return st;
        }
        if (rtype == 21) {
            int desc = rlen >= 2 ? rec[1] : -1;
            free(rec);
            context->peerClosed = true;
            if (desc == 0) return *processed ? 0 : errSSLClosedGraceful;
            return errSSLFatalAlert;
        }
        if (rtype == 23) {
            if (!buf_append(&context->inBuf, &context->inLen, &context->inCap, rec, rlen)) { free(rec); return errSSLInternal; }
            free(rec);
            c_buffered_read(context, data, dataLength, processed);
            break;
        }
        if (rtype == 20 && context->isTLS13) {
            free(rec);
            continue;
        }
        if (rtype == 22) {
            if (context->isTLS13 && rlen >= 4 && rec[0] == 4) {
                /* RFC 8446 NewSessionTicket post-handshake message */
                free(rec);
                continue;
            }
            OSStatus ast = send_alert(context, 1, 100);
            (void)ast;
            free(rec);
            return errSSLPeerUnexpectedMsg;
        }
        free(rec);
        return errSSLPeerUnexpectedMsg;
    }
    return 0;
}

static bool c_buffered_read(struct SSLContext *c, void *data, size_t dataLength, size_t *processed) {
    size_t avail = c->inLen - c->inPos;
    if (avail == 0) return false;
    size_t take = avail < dataLength - *processed ? avail : dataLength - *processed;
    memcpy((uint8_t *)data + *processed, c->inBuf + c->inPos, take);
    c->inPos += take;
    *processed += take;
    if (c->inPos == c->inLen) { c->inPos = 0; c->inLen = 0; }
    return *processed > 0;
}

OSStatus SSLWrite(SSLContextRef context, const void *data, size_t dataLength, size_t *processed) {
    if (!is_ssl_ctx(context) || !processed) return ERR_PARAM2;
    *processed = 0;
    if (context->hsState != 2) return errSSLInternal;
    if (context->closed) return errSSLClosedAbort;
    const uint8_t *p = (const uint8_t *)data;
    size_t left = dataLength;
    while (left > 0) {
        size_t chunk = left > 16000 ? 16000 : left;
        OSStatus st = send_record(context, 23, p, chunk);
        if (st) {
            if (st == errSSLWouldBlock) return *processed ? 0 : st;
            return st;
        }
        p += chunk;
        left -= chunk;
        *processed += chunk;
    }
    return 0;
}

OSStatus SSLClose(SSLContextRef context) {
    if (!is_ssl_ctx(context)) return ERR_PARAM2;
    if (context->hsState == 2 && !context->closed) {
        send_alert(context, 1, 0);
    }
    context->closed = true;
    return 0;
}

OSStatus SSLSetEnabledCiphers(SSLContextRef context, const SSLCipherSuite *ciphers, size_t numCiphers) {
    if (!is_ssl_ctx(context)) return ERR_PARAM2;
    free(context->enabled);
    context->enabled = NULL;
    context->enabledCount = 0;
    context->enabledSet = numCiphers > 0;
    if (numCiphers && ciphers) {
        context->enabled = malloc(numCiphers * sizeof(SSLCipherSuite));
        if (!context->enabled) return ERR_PARAM2;
        memcpy(context->enabled, ciphers, numCiphers * sizeof(SSLCipherSuite));
        context->enabledCount = numCiphers;
    }
    return 0;
}

OSStatus SSLGetNumberSupportedCiphers(SSLContextRef context, size_t *numCiphers) {
    if (!is_ssl_ctx(context) || !numCiphers) return ERR_PARAM2;
    *numCiphers = NCIPHERS;
    return 0;
}

OSStatus SSLGetSupportedCiphers(SSLContextRef context, SSLCipherSuite *ciphers, size_t *numCiphers) {
    if (!is_ssl_ctx(context) || !numCiphers) return ERR_PARAM2;
    if (!ciphers || *numCiphers < (size_t)NCIPHERS) { *numCiphers = NCIPHERS; return errSSLBufferOverflow; }
    for (size_t i = 0; i < NCIPHERS; i++) ciphers[i] = (SSLCipherSuite)CIPHERS[i].suite;
    *numCiphers = NCIPHERS;
    return 0;
}

OSStatus SSLGetNumberEnabledCiphers(SSLContextRef context, size_t *numCiphers) {
    if (!is_ssl_ctx(context) || !numCiphers) return ERR_PARAM2;
    *numCiphers = context->enabledSet ? context->enabledCount : NCIPHERS;
    return 0;
}

OSStatus SSLGetEnabledCiphers(SSLContextRef context, SSLCipherSuite *ciphers, size_t *numCiphers) {
    if (!is_ssl_ctx(context) || !numCiphers) return ERR_PARAM2;
    size_t n = context->enabledSet ? context->enabledCount : NCIPHERS;
    if (!ciphers || *numCiphers < n) { *numCiphers = n; return errSSLBufferOverflow; }
    if (context->enabledSet) {
        for (size_t i = 0; i < n; i++) ciphers[i] = context->enabled[i];
    } else {
        for (size_t i = 0; i < NCIPHERS; i++) ciphers[i] = (SSLCipherSuite)CIPHERS[i].suite;
    }
    *numCiphers = n;
    return 0;
}

OSStatus SSLGetNegotiatedCipher(SSLContextRef context, SSLCipherSuite *cipherSuite) {
    if (!is_ssl_ctx(context) || !cipherSuite) return ERR_PARAM2;
    if (context->hsState != 2) return -909;
    *cipherSuite = (SSLCipherSuite)context->suite;
    return 0;
}

OSStatus SSLGetNegotiatedProtocolVersion(SSLContextRef context, SSLProtocol *protocolVersion) {
    if (!is_ssl_ctx(context) || !protocolVersion) return ERR_PARAM2;
    *protocolVersion = context->hsState == 2 ? (SSLProtocol)(context->isTLS13 ? kTLSProtocol13 : kTLSProtocol12) : (SSLProtocol)kSSLProtocolUnknown;
    return 0;
}

OSStatus SSLCopyPeerTrust(SSLContextRef context, SecTrustRef *peerTrust) {
    if (!is_ssl_ctx(context) || !peerTrust) return ERR_PARAM2;
    *peerTrust = NULL;
    if (!context->peerCertsArr) return errSSLInternal;
    CFStringRef host = context->peerDomain ? CFStringCreateWithCString(kCFAllocatorDefault, context->peerDomain, kCFStringEncodingUTF8) : NULL;
    SecPolicyRef pol = SecPolicyCreateSSL(true, host);
    if (host) CFRelease(host);
    CFArrayRef pols = CFArrayCreate(kCFAllocatorDefault, (const void *[]){pol}, 1, &kCFTypeArrayCallBacks);
    OSStatus st = SecTrustCreateWithCertificates(context->peerCertsArr, pols, peerTrust);
    CFRelease(pol);
    CFRelease(pols);
    return st;
}

OSStatus SSLCopyPeerCertificates(SSLContextRef context, CFArrayRef *certs) {
    if (!is_ssl_ctx(context) || !certs) return ERR_PARAM2;
    *certs = context->peerCertsArr ? (CFArrayRef)CFRetain(context->peerCertsArr) : NULL;
    return 0;
}

OSStatus SSLSetALPNProtocols(SSLContextRef context, CFArrayRef alpnProtocols) {
    if (!is_ssl_ctx(context)) return ERR_PARAM2;
    if (context->alpnList) CFRelease(context->alpnList);
    context->alpnList = alpnProtocols ? (CFArrayRef)CFRetain(alpnProtocols) : NULL;
    return 0;
}

OSStatus SSLCopyALPNProtocols(SSLContextRef context, CFArrayRef *alpnProtocols) {
    if (!is_ssl_ctx(context) || !alpnProtocols) return ERR_PARAM2;
    if (context->alpnSelected) {
        CFStringRef s = CFStringCreateWithBytes(kCFAllocatorDefault, CFDataGetBytePtr(context->alpnSelected), CFDataGetLength(context->alpnSelected), kCFStringEncodingUTF8, false);
        CFTypeRef items[1] = { s };
        *alpnProtocols = CFArrayCreate(kCFAllocatorDefault, items, 1, &kCFTypeArrayCallBacks);
        if (s) CFRelease(s);
    } else {
        *alpnProtocols = CFArrayCreate(kCFAllocatorDefault, NULL, 0, &kCFTypeArrayCallBacks);
    }
    return 0;
}

OSStatus SSLSetTrustedRoots(SSLContextRef context, CFArrayRef trustedRoots, Boolean replaceExisting) {
    if (!is_ssl_ctx(context)) return ERR_PARAM2;
    if (context->trustedRoots) CFRelease(context->trustedRoots);
    context->trustedRoots = trustedRoots ? (CFArrayRef)CFRetain(trustedRoots) : NULL;
    context->trustedRootsReplace = replaceExisting;
    return 0;
}

OSStatus SSLCopyTrustedRoots(SSLContextRef context, CFArrayRef *trustedRoots) {
    if (!is_ssl_ctx(context) || !trustedRoots) return ERR_PARAM2;
    *trustedRoots = context->trustedRoots ? (CFArrayRef)CFRetain(context->trustedRoots) : NULL;
    return 0;
}

OSStatus SSLSetEncryptionCertificate(SSLContextRef context, SecCertificateRef certRef) {
    if (!is_ssl_ctx(context)) return ERR_PARAM2;
    if (context->encryptionCert) CFRelease(context->encryptionCert);
    context->encryptionCert = certRef ? (SecCertificateRef)CFRetain(certRef) : NULL;
    return 0;
}

OSStatus SSLSetDatagramHelloCookie(SSLContextRef dtlsContext, const void *cookie, size_t cookieLen) {
    if (!is_ssl_ctx(dtlsContext)) return ERR_PARAM2;
    if (!is_dtls_ctx(dtlsContext)) return ERR_PARAM2;
    if (cookieLen > 32) return ERR_PARAM2;
    if (cookieLen && !cookie) return ERR_PARAM2;
    uint8_t *copy = NULL;
    if (cookieLen) {
        copy = malloc(cookieLen);
        if (!copy) return -108;
        memcpy(copy, cookie, cookieLen);
    }
    free(dtlsContext->helloCookie);
    dtlsContext->helloCookie = copy;
    dtlsContext->helloCookieLen = cookieLen;
    return 0;
}

OSStatus SSLGetBufferedReadSize(SSLContextRef context, size_t *bufferedSize) {
    if (!is_ssl_ctx(context) || !bufferedSize) return ERR_PARAM2;
    *bufferedSize = context->inLen - context->inPos;
    return 0;
}

/* B35: legacy SSL context creation and distinguished-name accessor. */
OSStatus SSLNewContext(Boolean isServer, SSLContextRef *context) {
    if (!context) return ERR_PARAM2;
    SSLContextRef c = SSLCreateContext(kCFAllocatorDefault, isServer ? kSSLServerSide : kSSLClientSide, kSSLStreamType);
    if (!c) return ERR_PARAM2;
    *context = c;
    return 0;
}

OSStatus SSLCopyDistinguishedNames(SSLContextRef context, CFArrayRef *names) {
    if (!is_ssl_ctx(context) || !names) return ERR_PARAM2;
    *names = NULL;
    return 0;
}

/* Session configuration names are CFStrings whose contents equal their
   constant names (measured on the host). */
const CFStringRef kSSLSessionConfig_standard = CFSTR("standard");
const CFStringRef kSSLSessionConfig_default = CFSTR("default");

OSStatus SSLGetAllowsExpiredCerts(SSLContextRef context, Boolean *allowsExpired) {
    (void)context; (void)allowsExpired;
    return -4;
}

OSStatus SSLSetAllowsExpiredCerts(SSLContextRef context, Boolean allowsExpired) {
    (void)context; (void)allowsExpired;
    return 0;
}

OSStatus SSLGetAllowsExpiredRoots(SSLContextRef context, Boolean *allowsExpired) {
    (void)context; (void)allowsExpired;
    return -4;
}

OSStatus SSLSetAllowsExpiredRoots(SSLContextRef context, Boolean allowsExpired) {
    (void)context; (void)allowsExpired;
    return 0;
}

OSStatus SSLGetAllowsAnyRoot(SSLContextRef context, Boolean *anyRoot) {
    if (!is_ssl_ctx(context) || !anyRoot) return ERR_PARAM2;
    *anyRoot = context->allowAnyRoot;
    return 0;
}

OSStatus SSLSetAllowsAnyRoot(SSLContextRef context, Boolean anyRoot) {
    if (!is_ssl_ctx(context)) return ERR_PARAM2;
    context->allowAnyRoot = anyRoot;
    return 0;
}

OSStatus SSLGetClientCertificateState(SSLContextRef context, SSLClientCertificateState *clientState) {
    if (!is_ssl_ctx(context) || !clientState) return ERR_PARAM2;
    if (context->side == kSSLClientSide) {
        if (!context->certRequested) *clientState = kSSLClientCertNone;
        else *clientState = context->clientCerts ? kSSLClientCertSent : kSSLClientCertRequested;
    } else {
        *clientState = kSSLClientCertNone;
    }
    return 0;
}

OSStatus SSLSetClientSideAuthenticate(SSLContextRef context, SSLAuthenticate auth) {
    if (!is_ssl_ctx(context)) return ERR_PARAM2;
    if (context->hsState != 0) return -909;
    context->clientAuth = (int)auth;
    return 0;
}

OSStatus SSLAddDistinguishedName(SSLContextRef context, const void *derDN, size_t derDNLen) {
    if (!is_ssl_ctx(context)) return ERR_PARAM2;
    if (context->hsState != 0) return -909;
    if (!derDN && derDNLen) return ERR_PARAM2;
    if (!context->distinguishedNames)
        context->distinguishedNames = CFArrayCreateMutable(kCFAllocatorDefault, 0, &kCFTypeArrayCallBacks);
    if (!context->distinguishedNames) return -108;
    CFDataRef dn = CFDataCreate(kCFAllocatorDefault, (const UInt8 *)derDN, (CFIndex)derDNLen);
    if (!dn) return -108;
    CFArrayAppendValue(context->distinguishedNames, dn);
    CFRelease(dn);
    return 0;
}

OSStatus SSLSetCertificateAuthorities(SSLContextRef context, CFTypeRef certificateOrArray, Boolean replaceExisting) {
    if (!is_ssl_ctx(context) || context->hsState != 0 || context->side != kSSLServerSide) return ERR_PARAM2;
    if (!certificateOrArray) return ERR_PARAM2;
    if (replaceExisting && context->certAuthorities) {
        CFRelease(context->certAuthorities);
        context->certAuthorities = NULL;
    }
    CFTypeID t = CFGetTypeID(certificateOrArray);
    CFArrayRef src = NULL;
    CFArrayRef one = NULL;
    if (t == SecCertificateGetTypeID()) {
        const void *v = certificateOrArray;
        one = CFArrayCreate(kCFAllocatorDefault, &v, 1, &kCFTypeArrayCallBacks);
        src = one;
    } else if (t == CFArrayGetTypeID()) {
        src = (CFArrayRef)certificateOrArray;
    } else {
        return ERR_PARAM2;
    }
    if (!src) return -108;
    CFIndex n = CFArrayGetCount(src);
    for (CFIndex i = 0; i < n; i++) {
        SecCertificateRef cert = (SecCertificateRef)CFArrayGetValueAtIndex(src, i);
        if (!cert || CFGetTypeID(cert) != SecCertificateGetTypeID()) {
            if (one) CFRelease(one);
            return ERR_PARAM2;
        }
    }
    if (!context->certAuthorities)
        context->certAuthorities = CFArrayCreateMutable(kCFAllocatorDefault, 0, &kCFTypeArrayCallBacks);
    if (!context->certAuthorities) { if (one) CFRelease(one); return -108; }
    for (CFIndex i = 0; i < n; i++) {
        SecCertificateRef cert = (SecCertificateRef)CFArrayGetValueAtIndex(src, i);
        CFArrayAppendValue((CFMutableArrayRef)context->certAuthorities, cert);
        CFDataRef subject = SecCertificateCopySubjectSequence(cert);
        if (subject) {
            SSLAddDistinguishedName(context, CFDataGetBytePtr(subject), (size_t)CFDataGetLength(subject));
            CFRelease(subject);
        }
    }
    if (one) CFRelease(one);
    return 0;
}

OSStatus SSLCopyCertificateAuthorities(SSLContextRef context, CFArrayRef *certificates) {
    if (!is_ssl_ctx(context) || !certificates) return ERR_PARAM2;
    if (!context->certAuthorities) { *certificates = NULL; return 0; }
    *certificates = (CFArrayRef)CFRetain(context->certAuthorities);
    return 0;
}

OSStatus SSLGetDiffieHellmanParams(SSLContextRef context, const void **dhParams, size_t *dhParamsLen) {
    if (!is_ssl_ctx(context) || !dhParams || !dhParamsLen) return ERR_PARAM2;
    *dhParams = context->dhParams;
    *dhParamsLen = context->dhParamsLen;
    return 0;
}

OSStatus SSLSetDiffieHellmanParams(SSLContextRef context, const void *dhParams, size_t dhParamsLen) {
    if (!is_ssl_ctx(context)) return ERR_PARAM2;
    if (context->hsState != 0) return -909;
    if (!dhParams || dhParamsLen == 0) return ERR_PARAM2;
    uint8_t *copy = malloc(dhParamsLen);
    if (!copy) return -108;
    memcpy(copy, dhParams, dhParamsLen);
    free(context->dhParams);
    context->dhParams = copy;
    context->dhParamsLen = dhParamsLen;
    /* The host stores the blob and then rejects anything that is not a DER
       SEQUENCE (measured: 2-byte non-DER blob returns paramErr). */
    return copy[0] == 0x30 ? 0 : ERR_PARAM2;
}

OSStatus SSLGetRsaBlinding(SSLContextRef context, Boolean *blinding) {
    if (!is_ssl_ctx(context) || !blinding) return ERR_PARAM2;
    *blinding = context->rsaBlinding;
    return 0;
}

OSStatus SSLSetRsaBlinding(SSLContextRef context, Boolean blinding) {
    if (!is_ssl_ctx(context)) return ERR_PARAM2;
    context->rsaBlinding = blinding;
    return 0;
}

OSStatus SSLReHandshake(SSLContextRef context) {
    if (!is_ssl_ctx(context)) return ERR_PARAM2;
    if (context->closed) return context->peerClosed ? errSSLClosedGraceful : errSSLClosedAbort;
    if (context->hsState == 1) return -909;
    if (context->side == kSSLServerSide) {
        sec_unimpl_once("SSLReHandshake server renegotiation");
        return errSSLIllegalParam;
    }
    sec_unimpl_once("SSLReHandshake renegotiation");
    return 0;
}

OSStatus SSLSetError(SSLContextRef context, OSStatus status) {
    if (!is_ssl_ctx(context)) return ERR_PARAM2;
    context->lastError = status;
    sec_unimpl_once("SSLSetError alert mapping");
    return 0;
}

OSStatus SSLSetOCSPResponse(SSLContextRef context, CFDataRef response) {
    if (!is_ssl_ctx(context) || !response) return ERR_PARAM2;
    if (context->ocspResponse) CFRelease(context->ocspResponse);
    context->ocspResponse = (CFDataRef)CFRetain(response);
    return 0;
}

OSStatus SSLSetSessionTicketsEnabled(SSLContextRef context, Boolean enabled) {
    if (!is_ssl_ctx(context)) return ERR_PARAM2;
    context->sessionTickets = enabled != false;
    sec_unimpl_once("SSLSetSessionTicketsEnabled ticket resumption");
    return 0;
}

OSStatus SSLSetSessionConfig(SSLContextRef context, CFStringRef config) {
    if (!is_ssl_ctx(context)) return ERR_PARAM2;
    if (!config) return ERR_PARAM2;
    char name[64] = {0};
    if (!CFStringGetCString(config, name, sizeof(name), kCFStringEncodingUTF8)) return ERR_PARAM2;
    if (!strcmp(name, "standard") || !strcmp(name, "default") ||
        !strcmp(name, "legacy") || !strcmp(name, "legacy_DHE") ||
        !strcmp(name, "anonymous") || !strncmp(name, "ATS", 3) ||
        strstr(name, "fallback")) {
        if (strcmp(name, "standard") && strcmp(name, "default"))
            sec_unimpl_once("SSLSetSessionConfig cipher differentiation");
        return 0;
    }
    return ERR_PARAM2;
}

OSStatus SSLSetMaxDatagramRecordSize(SSLContextRef context, size_t maxSize) {
    if (!is_ssl_ctx(context)) return ERR_PARAM2;
    if (!is_dtls_ctx(context)) return ERR_PARAM2;
    (void)maxSize;
    sec_unimpl_once("SSLSetMaxDatagramRecordSize DTLS record sizing");
    return 0;
}

OSStatus SSLGetMaxDatagramRecordSize(SSLContextRef context, size_t *maxSize) {
    if (!is_ssl_ctx(context) || !maxSize) return ERR_PARAM2;
    if (!is_dtls_ctx(context)) return ERR_PARAM2;
    *maxSize = context->dtlsMtu;
    return 0;
}

OSStatus SSLGetDatagramWriteSize(SSLContextRef context, size_t *bufSize) {
    if (!is_ssl_ctx(context) || !bufSize) return ERR_PARAM2;
    if (!is_dtls_ctx(context)) return ERR_PARAM2;
    size_t m = context->dtlsMtu - 13;
    m &= ~(size_t)15;
    m -= 16;
    m -= 1;
    m -= 32;
    *bufSize = m;
    return 0;
}
