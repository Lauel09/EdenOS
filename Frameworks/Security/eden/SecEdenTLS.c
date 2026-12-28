/* SPDX-License-Identifier: MPL-2.0 */
/*
 * SecEdenTLS.c -- OpenSSL 3.5 LTS backed SecureTransport (SSLContext) for
 * EdenOS Security.framework.
 *
 * Supports TLS 1.2 + TLS 1.3, X25519 / P-256 / P-384, ChaCha20-Poly1305 &
 * AES-GCM, ALPN, SNI, server TLS, mTLS client certificates, session resumption,
 * and SecTrust-backed peer verification.
 */
#include "SecEden.h"
#include "Security.h"
#include <string.h>
#include <stdlib.h>
#include <stdio.h>
#include <pthread.h>
#include <openssl/ssl.h>
#include <openssl/err.h>
#include <openssl/bio.h>
#include <openssl/x509.h>
#include <openssl/evp.h>
#include <openssl/bn.h>
#include <openssl/core_names.h>
#include <openssl/param_build.h>

#define SSL_MAGIC 0x5ec00033u

/* Supported cipher suites reported to SecureTransport callers (TLS 1.3 + TLS 1.2). */
static const SSLCipherSuite kSupportedCiphers[] = {
    0x1301, /* TLS_AES_128_GCM_SHA256 */
    0x1302, /* TLS_AES_256_GCM_SHA384 */
    0x1303, /* TLS_CHACHA20_POLY1305_SHA256 */
    0xc02f, /* TLS_ECDHE_RSA_WITH_AES_128_GCM_SHA256 */
    0xc030, /* TLS_ECDHE_RSA_WITH_AES_256_GCM_SHA384 */
    0xc02b, /* TLS_ECDHE_ECDSA_WITH_AES_128_GCM_SHA256 */
    0xc02c, /* TLS_ECDHE_ECDSA_WITH_AES_256_GCM_SHA384 */
    0xcca8, /* TLS_ECDHE_RSA_WITH_CHACHA20_POLY1305_SHA256 */
    0xcca9, /* TLS_ECDHE_ECDSA_WITH_CHACHA20_POLY1305_SHA256 */
};
#define NUM_SUPPORTED_CIPHERS (sizeof(kSupportedCiphers) / sizeof(kSupportedCiphers[0]))

/* Simple in-process session cache keyed by peerID for TLS 1.2/1.3 resumption. */
typedef struct SessionCacheEntry {
    uint8_t *peerID;
    size_t peerIDLen;
    SSL_SESSION *sess;
    struct SessionCacheEntry *next;
} SessionCacheEntry;

static pthread_mutex_t gSessionCacheMu = PTHREAD_MUTEX_INITIALIZER;
static SessionCacheEntry *gSessionCache = NULL;

static void session_cache_put(const uint8_t *id, size_t idLen, SSL_SESSION *sess) {
    if (!id || !idLen || !sess) return;
    pthread_mutex_lock(&gSessionCacheMu);
    for (SessionCacheEntry *e = gSessionCache; e; e = e->next) {
        if (e->peerIDLen == idLen && memcmp(e->peerID, id, idLen) == 0) {
            SSL_SESSION_free(e->sess);
            e->sess = sess;
            pthread_mutex_unlock(&gSessionCacheMu);
            return;
        }
    }
    SessionCacheEntry *e = calloc(1, sizeof(*e));
    if (e) {
        e->peerID = malloc(idLen);
        if (e->peerID) {
            memcpy(e->peerID, id, idLen);
            e->peerIDLen = idLen;
            e->sess = sess;
            e->next = gSessionCache;
            gSessionCache = e;
        } else {
            free(e);
            SSL_SESSION_free(sess);
        }
    } else {
        SSL_SESSION_free(sess);
    }
    pthread_mutex_unlock(&gSessionCacheMu);
}

static SSL_SESSION *session_cache_get(const uint8_t *id, size_t idLen) {
    if (!id || !idLen) return NULL;
    pthread_mutex_lock(&gSessionCacheMu);
    for (SessionCacheEntry *e = gSessionCache; e; e = e->next) {
        if (e->peerIDLen == idLen && memcmp(e->peerID, id, idLen) == 0 && e->sess) {
            SSL_SESSION_up_ref(e->sess);
            SSL_SESSION *res = e->sess;
            pthread_mutex_unlock(&gSessionCacheMu);
            return res;
        }
    }
    pthread_mutex_unlock(&gSessionCacheMu);
    return NULL;
}

struct SSLContext {
    SecRuntimeBase base;
    uint32_t magic;
    SSLProtocolSide side;
    SSLConnectionType connType;
    SSLConnectionRef conn;
    SSLReadFunc readFunc;
    SSLWriteFunc writeFunc;
    SSLSessionState state;

    char *peerName;
    size_t peerNameLen;
    uint8_t *peerID;
    size_t peerIDLen;

    SSLProtocol minVer;
    SSLProtocol maxVer;
    Boolean verify;
    Boolean breakOnServerAuth;
    Boolean breakOnClientAuth;
    Boolean breakOnCertRequested;
    Boolean falseStart;
    Boolean oneByteRecord;
    Boolean sessionTickets;
    Boolean allowsExpiredCerts;
    Boolean allowsExpiredRoots;
    Boolean allowsAnyRoot;
    Boolean rsaBlinding;
    SSLAuthenticate clientAuth;

    SSLCipherSuite *enabledCiphers;
    size_t numEnabledCiphers;

    CFArrayRef localCerts;
    CFArrayRef alpnOffered;
    CFArrayRef trustedRoots;
    Boolean trustedRootsReplace;
    CFArrayRef certAuthorities;
    CFMutableArrayRef distNames;
    CFDataRef ocspResponse;
    uint8_t *dhParams;
    size_t dhParamsLen;
    size_t maxDatagramRecordSize;

    SSL_CTX *sslCtx;
    SSL *ssl;
    OSStatus ioErr;
    OSStatus forcedErr;
    Boolean peerAuthPending;
    Boolean peerAuthDone;

    CFArrayRef peerCerts;
    SecTrustRef peerTrust;
    SSLProtocol negotiatedVer;
    SSLCipherSuite negotiatedCipher;
    char *negotiatedALPN;
};

static CFTypeID sslTypeID = 0;
static pthread_once_t sslOnce = PTHREAD_ONCE_INIT;
static BIO_METHOD *gSecBioMethod = NULL;

static int sec_bio_write(BIO *b, const char *buf, int len) {
    struct SSLContext *c = (struct SSLContext *)BIO_get_data(b);
    if (!c || !c->writeFunc || !buf || len <= 0) return -1;
    BIO_clear_retry_flags(b);
    size_t n = (size_t)len;
    OSStatus st = c->writeFunc(c->conn, buf, &n);
    if (st == 0) return (int)n;
    if (st == errSSLWouldBlock) {
        if (n > 0) return (int)n;
        BIO_set_retry_write(b);
        return -1;
    }
    c->ioErr = st;
    return -1;
}

static int sec_bio_read(BIO *b, char *buf, int len) {
    struct SSLContext *c = (struct SSLContext *)BIO_get_data(b);
    if (!c || !c->readFunc || !buf || len <= 0) return -1;
    BIO_clear_retry_flags(b);
    size_t n = (size_t)len;
    OSStatus st = c->readFunc(c->conn, buf, &n);
    if (st == 0) return (int)n;
    if (st == errSSLWouldBlock) {
        if (n > 0) return (int)n;
        BIO_set_retry_read(b);
        return -1;
    }
    if (st == errSSLClosedGraceful) return 0;
    c->ioErr = st;
    return -1;
}

static long sec_bio_ctrl(BIO *b, int cmd, long num, void *ptr) {
    (void)b; (void)num; (void)ptr;
    if (cmd == BIO_CTRL_FLUSH) return 1;
    return 0;
}

static int sec_bio_create(BIO *b) {
    BIO_set_init(b, 1);
    return 1;
}

static int sec_bio_destroy(BIO *b) {
    if (!b) return 0;
    BIO_set_data(b, NULL);
    BIO_set_init(b, 0);
    return 1;
}

static void ssl_finalize(CFTypeRef cf) {
    struct SSLContext *c = (struct SSLContext *)cf;
    if (c->ssl) SSL_free(c->ssl);
    if (c->sslCtx) SSL_CTX_free(c->sslCtx);
    free(c->peerName);
    free(c->peerID);
    free(c->enabledCiphers);
    free(c->dhParams);
    free(c->negotiatedALPN);
    if (c->localCerts) CFRelease(c->localCerts);
    if (c->alpnOffered) CFRelease(c->alpnOffered);
    if (c->trustedRoots) CFRelease(c->trustedRoots);
    if (c->certAuthorities) CFRelease(c->certAuthorities);
    if (c->distNames) CFRelease(c->distNames);
    if (c->ocspResponse) CFRelease(c->ocspResponse);
    if (c->peerCerts) CFRelease(c->peerCerts);
    if (c->peerTrust) CFRelease(c->peerTrust);
}

static void register_ssl(void) {
    static const SecRuntimeClass cls = {
        0, "SSLContext", NULL, NULL, ssl_finalize, NULL, NULL, NULL, NULL, NULL, NULL, 0
    };
    sslTypeID = _CFRuntimeRegisterClass(&cls);
    gSecBioMethod = BIO_meth_new(BIO_TYPE_SOURCE_SINK | BIO_get_new_index(), "EdenSecureTransportBIO");
    if (gSecBioMethod) {
        BIO_meth_set_write(gSecBioMethod, sec_bio_write);
        BIO_meth_set_read(gSecBioMethod, sec_bio_read);
        BIO_meth_set_ctrl(gSecBioMethod, sec_bio_ctrl);
        BIO_meth_set_create(gSecBioMethod, sec_bio_create);
        BIO_meth_set_destroy(gSecBioMethod, sec_bio_destroy);
    }
}

static void ensure_ssl(void) { pthread_once(&sslOnce, register_ssl); }

CFTypeID SSLContextGetTypeID(void) { ensure_ssl(); return sslTypeID; }

static bool is_ssl(SSLContextRef c) {
    return c && c->magic == SSL_MAGIC;
}

static int proto_to_ossl_ver(SSLProtocol p) {
    switch (p) {
        case kTLSProtocol1:
        case kTLSProtocol1Only: return TLS1_VERSION;
        case kTLSProtocol11:    return TLS1_1_VERSION;
        case kTLSProtocol12:    return TLS1_2_VERSION;
        case kTLSProtocol13:    return TLS1_3_VERSION;
        case kSSLProtocolAll:   return TLS1_3_VERSION;
        default:                return 0;
    }
}

static SSLProtocol ossl_ver_to_proto(int v) {
    switch (v) {
        case TLS1_VERSION:   return kTLSProtocol1;
        case TLS1_1_VERSION: return kTLSProtocol11;
        case TLS1_2_VERSION: return kTLSProtocol12;
        case TLS1_3_VERSION: return kTLSProtocol13;
        default:             return kSSLProtocolUnknown;
    }
}

static uint8_t *build_alpn_wire(CFArrayRef protos, size_t *outLen) {
    if (!protos || !outLen) return NULL;
    CFIndex n = CFArrayGetCount(protos);
    size_t total = 0;
    for (CFIndex i = 0; i < n; i++) {
        CFStringRef s = (CFStringRef)CFArrayGetValueAtIndex(protos, i);
        if (!s || CFGetTypeID(s) != CFStringGetTypeID()) continue;
        char buf[256];
        if (!CFStringGetCString(s, buf, sizeof(buf), kCFStringEncodingUTF8)) continue;
        size_t l = strlen(buf);
        if (l > 0 && l < 256) total += 1 + l;
    }
    if (total == 0) return NULL;
    uint8_t *wire = malloc(total);
    if (!wire) return NULL;
    size_t pos = 0;
    for (CFIndex i = 0; i < n; i++) {
        CFStringRef s = (CFStringRef)CFArrayGetValueAtIndex(protos, i);
        if (!s || CFGetTypeID(s) != CFStringGetTypeID()) continue;
        char buf[256];
        if (!CFStringGetCString(s, buf, sizeof(buf), kCFStringEncodingUTF8)) continue;
        size_t l = strlen(buf);
        if (l > 0 && l < 256) {
            wire[pos++] = (uint8_t)l;
            memcpy(wire + pos, buf, l);
            pos += l;
        }
    }
    *outLen = pos;
    return wire;
}

static int server_alpn_select_cb(SSL *ssl, const unsigned char **out, unsigned char *outlen,
                                 const unsigned char *in, unsigned int inlen, void *arg) {
    (void)ssl;
    struct SSLContext *c = (struct SSLContext *)arg;
    if (!c || !c->alpnOffered) return SSL_TLSEXT_ERR_NOACK;
    size_t srvLen = 0;
    uint8_t *srvWire = build_alpn_wire(c->alpnOffered, &srvLen);
    if (!srvWire) return SSL_TLSEXT_ERR_NOACK;
    unsigned char *selected = NULL;
    unsigned char selLen = 0;
    int rc = SSL_select_next_proto(&selected, &selLen, srvWire, (unsigned int)srvLen, in, inlen);
    int ret = SSL_TLSEXT_ERR_NOACK;
    if (rc == OPENSSL_NPN_NEGOTIATED && selected && selLen > 0) {
        /* Point *out into the client's `in` buffer so it stays valid after srvWire is freed. */
        unsigned int pos = 0;
        while (pos < inlen) {
            unsigned char l = in[pos];
            if (pos + 1 + l > inlen) break;
            if (l == selLen && memcmp(in + pos + 1, selected, l) == 0) {
                *out = in + pos + 1;
                *outlen = l;
                ret = SSL_TLSEXT_ERR_OK;
                break;
            }
            pos += 1 + l;
        }
    }
    free(srvWire);
    return ret;
}

static int new_session_cb(SSL *ssl, SSL_SESSION *sess) {
    struct SSLContext *c = (struct SSLContext *)SSL_get_app_data(ssl);
    if (c && c->peerID && c->peerIDLen > 0) {
        session_cache_put(c->peerID, c->peerIDLen, sess);
        return 1; /* ownership transferred to cache */
    }
    return 0;
}

static EVP_PKEY *seckey_to_evp_pkey(SecKeyRef key) {
    if (!key) return NULL;
    CFDataRef ext = SecKeyCopyExternalRepresentation(key, NULL);
    if (!ext) return NULL;
    const uint8_t *bytes = CFDataGetBytePtr(ext);
    CFIndex len = CFDataGetLength(ext);
    EVP_PKEY *pkey = NULL;

    if (len > 0 && bytes[0] == 0x30) {
        const unsigned char *p = bytes;
        pkey = d2i_AutoPrivateKey(NULL, &p, (long)len);
    } else if (len > 0 && bytes[0] == 0x04) {
        CFIndex coord = (len - 1) / 3;
        const char *cname = (coord == 32) ? "prime256v1" :
                            (coord == 48) ? "secp384r1" :
                            (coord == 66) ? "secp521r1" : NULL;
        if (cname && (1 + 3 * coord) == len) {
            OSSL_PARAM_BLD *bld = OSSL_PARAM_BLD_new();
            BIGNUM *bd = BN_bin2bn(bytes + 1 + 2 * coord, (int)coord, NULL);
            if (bld && bd &&
                OSSL_PARAM_BLD_push_utf8_string(bld, OSSL_PKEY_PARAM_GROUP_NAME, cname, 0) == 1 &&
                OSSL_PARAM_BLD_push_octet_string(bld, OSSL_PKEY_PARAM_PUB_KEY, bytes, (size_t)(1 + 2 * coord)) == 1 &&
                OSSL_PARAM_BLD_push_BN(bld, OSSL_PKEY_PARAM_PRIV_KEY, bd) == 1) {
                OSSL_PARAM *params = OSSL_PARAM_BLD_to_param(bld);
                EVP_PKEY_CTX *pctx = EVP_PKEY_CTX_new_from_name(NULL, "EC", NULL);
                if (params && pctx && EVP_PKEY_fromdata_init(pctx) == 1) {
                    if (EVP_PKEY_fromdata(pctx, &pkey, EVP_PKEY_KEYPAIR, params) != 1) pkey = NULL;
                }
                EVP_PKEY_CTX_free(pctx);
                OSSL_PARAM_free(params);
            }
            BN_clear_free(bd);
            OSSL_PARAM_BLD_free(bld);
        }
    } else if (len == 32) {
        pkey = EVP_PKEY_new_raw_private_key(EVP_PKEY_ED25519, NULL, bytes, 32);
    }
    CFRelease(ext);
    return pkey;
}

static bool load_local_identity_into_ctx(SSL_CTX *ctx, CFArrayRef certs) {
    if (!ctx || !certs || CFArrayGetCount(certs) == 0) return true;
    CFTypeRef first = CFArrayGetValueAtIndex(certs, 0);
    if (!first || CFGetTypeID(first) != SecIdentityGetTypeID()) return false;
    SecCertificateRef leaf = NULL;
    SecKeyRef priv = NULL;
    if (SecIdentityCopyCertificate((SecIdentityRef)first, &leaf) != 0 || !leaf) return false;
    if (SecIdentityCopyPrivateKey((SecIdentityRef)first, &priv) != 0 || !priv) {
        CFRelease(leaf);
        return false;
    }
    CFDataRef leafDer = SecCertificateCopyData(leaf);
    CFRelease(leaf);
    if (!leafDer) { CFRelease(priv); return false; }
    const unsigned char *p = CFDataGetBytePtr(leafDer);
    X509 *x = d2i_X509(NULL, &p, (long)CFDataGetLength(leafDer));
    CFRelease(leafDer);
    EVP_PKEY *pkey = seckey_to_evp_pkey(priv);
    CFRelease(priv);
    bool ok = (x && pkey &&
               SSL_CTX_use_certificate(ctx, x) == 1 &&
               SSL_CTX_use_PrivateKey(ctx, pkey) == 1);
    X509_free(x);
    EVP_PKEY_free(pkey);
    if (!ok) return false;

    CFIndex n = CFArrayGetCount(certs);
    for (CFIndex i = 1; i < n; i++) {
        CFTypeRef item = CFArrayGetValueAtIndex(certs, i);
        if (!item || CFGetTypeID(item) != SecCertificateGetTypeID()) continue;
        CFDataRef der = SecCertificateCopyData((SecCertificateRef)item);
        if (!der) continue;
        const unsigned char *cp = CFDataGetBytePtr(der);
        X509 *xc = d2i_X509(NULL, &cp, (long)CFDataGetLength(der));
        CFRelease(der);
        if (xc) {
            if (SSL_CTX_add_extra_chain_cert(ctx, xc) != 1) X509_free(xc);
        }
    }
    return true;
}

static bool configure_openssl(struct SSLContext *c) {
    if (c->ssl) return true;
    const SSL_METHOD *meth = (c->side == kSSLServerSide) ? TLS_server_method() : TLS_client_method();
    c->sslCtx = SSL_CTX_new(meth);
    if (!c->sslCtx) return false;

    int minv = proto_to_ossl_ver(c->minVer);
    int maxv = proto_to_ossl_ver(c->maxVer);
    if (minv > 0) SSL_CTX_set_min_proto_version(c->sslCtx, minv);
    if (maxv > 0) SSL_CTX_set_max_proto_version(c->sslCtx, maxv);

    /* Modern key exchange groups (X25519 preferred, plus P-256/P-384) and TLS 1.3 + 1.2 ciphers. */
    SSL_CTX_set1_groups_list(c->sslCtx, "X25519:P-256:P-384");

    /* If caller explicitly restricted ciphers to TLS 1.3 or TLS 1.2 suites, configure OpenSSL accordingly. */
    if (c->enabledCiphers && c->numEnabledCiphers > 0) {
        char tls13List[256] = {0};
        for (size_t i = 0; i < c->numEnabledCiphers; i++) {
            const char *name = NULL;
            if (c->enabledCiphers[i] == 0x1301) name = "TLS_AES_128_GCM_SHA256";
            else if (c->enabledCiphers[i] == 0x1302) name = "TLS_AES_256_GCM_SHA384";
            else if (c->enabledCiphers[i] == 0x1303) name = "TLS_CHACHA20_POLY1305_SHA256";
            if (name) {
                if (tls13List[0]) strncat(tls13List, ":", sizeof(tls13List) - strlen(tls13List) - 1);
                strncat(tls13List, name, sizeof(tls13List) - strlen(tls13List) - 1);
            }
        }
        if (tls13List[0]) {
            SSL_CTX_set_ciphersuites(c->sslCtx, tls13List);
        }
    }

    if (c->sessionTickets) {
        SSL_CTX_set_session_cache_mode(c->sslCtx, SSL_SESS_CACHE_CLIENT | SSL_SESS_CACHE_NO_INTERNAL_STORE);
        SSL_CTX_sess_set_new_cb(c->sslCtx, new_session_cb);
    } else {
        SSL_CTX_set_options(c->sslCtx, SSL_OP_NO_TICKET);
    }

    /* Verification is performed via SecTrustEvaluateWithError after handshake. */
    if (c->side == kSSLServerSide) {
        if (c->clientAuth == kAlwaysAuthenticate) {
            SSL_CTX_set_verify(c->sslCtx, SSL_VERIFY_PEER | SSL_VERIFY_FAIL_IF_NO_PEER_CERT, NULL);
        } else if (c->clientAuth == kTryAuthenticate) {
            SSL_CTX_set_verify(c->sslCtx, SSL_VERIFY_PEER, NULL);
        } else {
            SSL_CTX_set_verify(c->sslCtx, SSL_VERIFY_NONE, NULL);
        }
    } else {
        SSL_CTX_set_verify(c->sslCtx, SSL_VERIFY_NONE, NULL);
    }

    if (c->localCerts) {
        if (!load_local_identity_into_ctx(c->sslCtx, c->localCerts)) {
            SSL_CTX_free(c->sslCtx);
            c->sslCtx = NULL;
            return false;
        }
    }

    if (c->alpnOffered) {
        if (c->side == kSSLServerSide) {
            SSL_CTX_set_alpn_select_cb(c->sslCtx, server_alpn_select_cb, c);
        } else {
            size_t wireLen = 0;
            uint8_t *wire = build_alpn_wire(c->alpnOffered, &wireLen);
            if (wire) {
                SSL_CTX_set_alpn_protos(c->sslCtx, wire, (unsigned int)wireLen);
                free(wire);
            }
        }
    }

    c->ssl = SSL_new(c->sslCtx);
    if (!c->ssl) {
        SSL_CTX_free(c->sslCtx);
        c->sslCtx = NULL;
        return false;
    }
    SSL_set_app_data(c->ssl, c);

    if (c->side == kSSLClientSide && c->peerName && c->peerNameLen > 0) {
        SSL_set_tlsext_host_name(c->ssl, c->peerName);
    }
    if (c->side == kSSLClientSide && c->peerID && c->peerIDLen > 0) {
        SSL_SESSION *cached = session_cache_get(c->peerID, c->peerIDLen);
        if (cached) {
            SSL_set_session(c->ssl, cached);
            SSL_SESSION_free(cached);
        }
    }

    BIO *bio = BIO_new(gSecBioMethod);
    if (!bio) {
        SSL_free(c->ssl); c->ssl = NULL;
        SSL_CTX_free(c->sslCtx); c->sslCtx = NULL;
        return false;
    }
    BIO_set_data(bio, c);
    SSL_set_bio(c->ssl, bio, bio);
    return true;
}

static void capture_peer_info(struct SSLContext *c) {
    if (!c || !c->ssl) return;
    c->negotiatedVer = ossl_ver_to_proto(SSL_version(c->ssl));
    const SSL_CIPHER *ci = SSL_get_current_cipher(c->ssl);
    if (ci) {
        c->negotiatedCipher = (SSLCipherSuite)(SSL_CIPHER_get_protocol_id(ci) & 0xffffu);
    }
    const unsigned char *alpn = NULL;
    unsigned int alpnLen = 0;
    SSL_get0_alpn_selected(c->ssl, &alpn, &alpnLen);
    free(c->negotiatedALPN);
    c->negotiatedALPN = NULL;
    if (alpn && alpnLen > 0) {
        c->negotiatedALPN = malloc(alpnLen + 1);
        if (c->negotiatedALPN) {
            memcpy(c->negotiatedALPN, alpn, alpnLen);
            c->negotiatedALPN[alpnLen] = 0;
        }
    }

    /* Extract peer certificate chain into SecCertificateRef array + SecTrustRef. */
    if (c->peerCerts) { CFRelease(c->peerCerts); c->peerCerts = NULL; }
    if (c->peerTrust) { CFRelease(c->peerTrust); c->peerTrust = NULL; }

    CFMutableArrayRef arr = CFArrayCreateMutable(kCFAllocatorDefault, 0, &kCFTypeArrayCallBacks);
    if (!arr) return;

    X509 *leaf = SSL_get1_peer_certificate(c->ssl);
    STACK_OF(X509) *chain = SSL_get_peer_cert_chain(c->ssl);
    if (c->side == kSSLServerSide && leaf) {
        unsigned char *der = NULL;
        int dlen = i2d_X509(leaf, &der);
        if (dlen > 0 && der) {
            CFDataRef d = CFDataCreate(kCFAllocatorDefault, der, dlen);
            if (d) {
                SecCertificateRef sc = SecCertificateCreateWithData(kCFAllocatorDefault, d);
                if (sc) { CFArrayAppendValue(arr, sc); CFRelease(sc); }
                CFRelease(d);
            }
            OPENSSL_free(der);
        }
    }
    if (chain) {
        int n = sk_X509_num(chain);
        for (int i = 0; i < n; i++) {
            X509 *x = sk_X509_value(chain, i);
            unsigned char *der = NULL;
            int dlen = i2d_X509(x, &der);
            if (dlen > 0 && der) {
                CFDataRef d = CFDataCreate(kCFAllocatorDefault, der, dlen);
                if (d) {
                    SecCertificateRef sc = SecCertificateCreateWithData(kCFAllocatorDefault, d);
                    if (sc) { CFArrayAppendValue(arr, sc); CFRelease(sc); }
                    CFRelease(d);
                }
                OPENSSL_free(der);
            }
        }
    } else if (leaf && CFArrayGetCount(arr) == 0) {
        unsigned char *der = NULL;
        int dlen = i2d_X509(leaf, &der);
        if (dlen > 0 && der) {
            CFDataRef d = CFDataCreate(kCFAllocatorDefault, der, dlen);
            if (d) {
                SecCertificateRef sc = SecCertificateCreateWithData(kCFAllocatorDefault, d);
                if (sc) { CFArrayAppendValue(arr, sc); CFRelease(sc); }
                CFRelease(d);
            }
            OPENSSL_free(der);
        }
    }
    X509_free(leaf);

    if (CFArrayGetCount(arr) > 0) {
        c->peerCerts = arr;
        CFStringRef host = (c->peerName && c->peerNameLen > 0)
            ? CFStringCreateWithBytes(kCFAllocatorDefault, (const UInt8 *)c->peerName, (CFIndex)c->peerNameLen, kCFStringEncodingUTF8, false)
            : NULL;
        SecPolicyRef pol = SecPolicyCreateSSL(c->side == kSSLClientSide, host);
        if (host) CFRelease(host);
        if (pol) {
            SecTrustRef tr = NULL;
            if (SecTrustCreateWithCertificates(c->peerCerts, pol, &tr) == 0 && tr) {
                if (c->trustedRoots) {
                    SecTrustSetAnchorCertificates(tr, c->trustedRoots);
                    SecTrustSetAnchorCertificatesOnly(tr, c->trustedRootsReplace);
                }
                c->peerTrust = tr;
            }
            CFRelease(pol);
        }
    } else {
        CFRelease(arr);
    }
}

SSLContextRef SSLCreateContext(CFAllocatorRef allocator, SSLProtocolSide protocolSide, SSLConnectionType connectionType) {
    ensure_ssl();
    SSLContextRef c = (SSLContextRef)_CFRuntimeCreateInstance(allocator ? allocator : kCFAllocatorDefault,
                                                              sslTypeID,
                                                              sizeof(struct SSLContext) - sizeof(SecRuntimeBase),
                                                              NULL);
    if (!c) return NULL;
    c->magic = SSL_MAGIC;
    c->side = protocolSide;
    c->connType = connectionType;
    c->state = kSSLIdle;
    c->minVer = kTLSProtocol12;
    c->maxVer = kTLSProtocol13;
    c->verify = true;
    c->sessionTickets = true;
    c->rsaBlinding = true;
    c->maxDatagramRecordSize = 1400;
    c->enabledCiphers = malloc(sizeof(kSupportedCiphers));
    if (c->enabledCiphers) {
        memcpy(c->enabledCiphers, kSupportedCiphers, sizeof(kSupportedCiphers));
        c->numEnabledCiphers = NUM_SUPPORTED_CIPHERS;
    }
    return c;
}

OSStatus SSLDisposeContext(SSLContextRef context) {
    if (!is_ssl(context)) return -50;
    CFRelease(context);
    return 0;
}

OSStatus SSLSetConnection(SSLContextRef context, SSLConnectionRef connection) {
    if (!is_ssl(context)) return -50;
    context->conn = connection;
    return 0;
}

OSStatus SSLGetConnection(SSLContextRef context, SSLConnectionRef *connection) {
    if (!is_ssl(context) || !connection) return -50;
    *connection = context->conn;
    return 0;
}

OSStatus SSLSetIOFuncs(SSLContextRef context, SSLReadFunc readFunc, SSLWriteFunc writeFunc) {
    if (!is_ssl(context) || !readFunc || !writeFunc) return -50;
    context->readFunc = readFunc;
    context->writeFunc = writeFunc;
    return 0;
}

OSStatus SSLSetPeerDomainName(SSLContextRef context, const char *peerName, size_t peerNameLen) {
    if (!is_ssl(context)) return -50;
    free(context->peerName);
    context->peerName = NULL;
    context->peerNameLen = 0;
    if (peerName && peerNameLen > 0) {
        context->peerName = malloc(peerNameLen + 1);
        if (!context->peerName) return -108;
        memcpy(context->peerName, peerName, peerNameLen);
        context->peerName[peerNameLen] = 0;
        context->peerNameLen = peerNameLen;
    }
    return 0;
}

OSStatus SSLGetPeerDomainNameLength(SSLContextRef context, size_t *peerNameLen) {
    if (!is_ssl(context) || !peerNameLen) return -50;
    *peerNameLen = context->peerNameLen;
    return 0;
}

OSStatus SSLGetPeerDomainName(SSLContextRef context, char *peerName, size_t *peerNameLen) {
    if (!is_ssl(context) || !peerName || !peerNameLen) return -50;
    if (*peerNameLen < context->peerNameLen) return errSSLBufferOverflow;
    if (context->peerNameLen && context->peerName) memcpy(peerName, context->peerName, context->peerNameLen);
    *peerNameLen = context->peerNameLen;
    return 0;
}

OSStatus SSLCopyRequestedPeerNameLength(SSLContextRef context, size_t *peerNameLen) {
    if (!is_ssl(context) || !peerNameLen) return -50;
    const char *sni = context->ssl ? SSL_get_servername(context->ssl, TLSEXT_NAMETYPE_host_name) : NULL;
    *peerNameLen = sni ? strlen(sni) : 0;
    return 0;
}

OSStatus SSLCopyRequestedPeerName(SSLContextRef context, char *peerName, size_t *peerNameLen) {
    if (!is_ssl(context) || !peerName || !peerNameLen) return -50;
    const char *sni = context->ssl ? SSL_get_servername(context->ssl, TLSEXT_NAMETYPE_host_name) : NULL;
    size_t l = sni ? strlen(sni) : 0;
    if (*peerNameLen < l) return errSSLBufferOverflow;
    if (l) memcpy(peerName, sni, l);
    *peerNameLen = l;
    return 0;
}

OSStatus SSLSetCertificate(SSLContextRef context, CFArrayRef certRefs) {
    if (!is_ssl(context)) return -50;
    if (context->localCerts) CFRelease(context->localCerts);
    context->localCerts = certRefs ? CFArrayCreateCopy(kCFAllocatorDefault, certRefs) : NULL;
    return 0;
}

OSStatus SSLSetSessionOption(SSLContextRef context, SSLSessionOption option, Boolean value) {
    if (!is_ssl(context)) return -50;
    switch (option) {
        case kSSLSessionOptionBreakOnServerAuth: context->breakOnServerAuth = value; return 0;
        case kSSLSessionOptionBreakOnCertRequested: context->breakOnCertRequested = value; return 0;
        case kSSLSessionOptionBreakOnClientAuth: context->breakOnClientAuth = value; return 0;
        case kSSLSessionOptionFalseStart: context->falseStart = value; return 0;
        case kSSLSessionOptionSendOneByteRecord: context->oneByteRecord = value; return 0;
        case kSSLSessionOptionEnableSessionTickets: context->sessionTickets = value; return 0;
        case kSSLSessionOptionAllowServerIdentityChange:
        case kSSLSessionOptionFallback:
        case kSSLSessionOptionBreakOnClientHello:
        case kSSLSessionOptionAllowRenegotiation:
            return 0;
        default: return -50;
    }
}

OSStatus SSLGetSessionOption(SSLContextRef context, SSLSessionOption option, Boolean *value) {
    if (!is_ssl(context) || !value) return -50;
    switch (option) {
        case kSSLSessionOptionBreakOnServerAuth: *value = context->breakOnServerAuth; return 0;
        case kSSLSessionOptionBreakOnCertRequested: *value = context->breakOnCertRequested; return 0;
        case kSSLSessionOptionBreakOnClientAuth: *value = context->breakOnClientAuth; return 0;
        case kSSLSessionOptionFalseStart: *value = context->falseStart; return 0;
        case kSSLSessionOptionSendOneByteRecord: *value = context->oneByteRecord; return 0;
        case kSSLSessionOptionEnableSessionTickets: *value = context->sessionTickets; return 0;
        default: *value = false; return 0;
    }
}

OSStatus SSLSetPeerID(SSLContextRef context, const void *peerID, size_t peerIDLen) {
    if (!is_ssl(context)) return -50;
    free(context->peerID);
    context->peerID = NULL;
    context->peerIDLen = 0;
    if (peerID && peerIDLen > 0) {
        context->peerID = malloc(peerIDLen);
        if (!context->peerID) return -108;
        memcpy(context->peerID, peerID, peerIDLen);
        context->peerIDLen = peerIDLen;
    }
    return 0;
}

OSStatus SSLGetPeerID(SSLContextRef context, const void **peerID, size_t *peerIDLen) {
    if (!is_ssl(context) || !peerID || !peerIDLen) return -50;
    *peerID = context->peerID;
    *peerIDLen = context->peerIDLen;
    return 0;
}

OSStatus SSLGetSessionState(SSLContextRef context, SSLSessionState *state) {
    if (!is_ssl(context) || !state) return -50;
    *state = context->state;
    return 0;
}

OSStatus SSLSetProtocolVersionMin(SSLContextRef context, SSLProtocol minVersion) {
    if (!is_ssl(context)) return -50;
    if (minVersion < kSSLProtocol3 || minVersion > kTLSProtocol13) return -50;
    context->minVer = minVersion;
    if (context->maxVer < minVersion) context->maxVer = minVersion;
    return 0;
}

OSStatus SSLSetProtocolVersionMax(SSLContextRef context, SSLProtocol maxVersion) {
    if (!is_ssl(context)) return -50;
    if (maxVersion < kSSLProtocol3 || maxVersion > kTLSProtocol13) return -50;
    context->maxVer = maxVersion;
    if (context->minVer > maxVersion) context->minVer = maxVersion;
    return 0;
}

OSStatus SSLGetProtocolVersionMin(SSLContextRef context, SSLProtocol *minVersion) {
    if (!is_ssl(context) || !minVersion) return -50;
    *minVersion = context->minVer;
    return 0;
}

OSStatus SSLGetProtocolVersionMax(SSLContextRef context, SSLProtocol *maxVersion) {
    if (!is_ssl(context) || !maxVersion) return -50;
    *maxVersion = context->maxVer;
    return 0;
}

OSStatus SSLSetProtocolVersion(SSLContextRef context, SSLProtocol version) {
    if (!is_ssl(context)) return -50;
    if (version == kSSLProtocolAll) {
        context->minVer = kTLSProtocol1;
        context->maxVer = kTLSProtocol13;
        return 0;
    }
    if (version == kTLSProtocol1 || version == kTLSProtocol11 ||
        version == kTLSProtocol12 || version == kTLSProtocol13) {
        context->minVer = version;
        context->maxVer = version;
        return 0;
    }
    return -50;
}

OSStatus SSLGetProtocolVersion(SSLContextRef context, SSLProtocol *protocol) {
    if (!is_ssl(context) || !protocol) return -50;
    *protocol = (context->negotiatedVer != kSSLProtocolUnknown) ? context->negotiatedVer : context->maxVer;
    return 0;
}

OSStatus SSLSetProtocolVersionEnabled(SSLContextRef context, SSLProtocol protocol, Boolean enable) {
    if (!is_ssl(context)) return -50;
    if (protocol == kSSLProtocolAll) {
        if (enable) { context->minVer = kTLSProtocol1; context->maxVer = kTLSProtocol13; }
        return 0;
    }
    if (protocol < kTLSProtocol1 || protocol > kTLSProtocol13) return -50;
    if (enable) {
        if (protocol < context->minVer) context->minVer = protocol;
        if (protocol > context->maxVer) context->maxVer = protocol;
    }
    return 0;
}

OSStatus SSLGetProtocolVersionEnabled(SSLContextRef context, SSLProtocol protocol, Boolean *enable) {
    if (!is_ssl(context) || !enable) return -50;
    if (protocol == kSSLProtocolAll) { *enable = true; return 0; }
    *enable = (protocol >= context->minVer && protocol <= context->maxVer);
    return 0;
}

OSStatus SSLSetEnableCertVerify(SSLContextRef context, Boolean verify) {
    if (!is_ssl(context)) return -50;
    context->verify = verify;
    return 0;
}

OSStatus SSLGetEnableCertVerify(SSLContextRef context, Boolean *verify) {
    if (!is_ssl(context) || !verify) return -50;
    *verify = context->verify;
    return 0;
}

OSStatus SSLHandshake(SSLContextRef context) {
    if (!is_ssl(context)) return -50;
    if (context->forcedErr) return context->forcedErr;
    if (!context->readFunc || !context->writeFunc) return -50;
    if (context->state == kSSLConnected) return 0;
    if (context->peerAuthPending) {
        context->peerAuthPending = false;
        context->peerAuthDone = true;
        context->state = kSSLConnected;
        return 0;
    }
    if (!configure_openssl(context)) {
        context->state = kSSLAborted;
        return errSSLInternal;
    }

    context->state = kSSLHandshake;
    context->ioErr = 0;
    int rc = (context->side == kSSLServerSide)
        ? SSL_accept(context->ssl)
        : SSL_connect(context->ssl);

    if (rc == 1) {
        capture_peer_info(context);
        if (context->side == kSSLClientSide && !context->peerAuthDone) {
            if (context->breakOnServerAuth) {
                context->peerAuthPending = true;
                return errSSLPeerAuthCompleted;
            }
            if (context->verify && !context->allowsAnyRoot) {
                if (!context->peerTrust) {
                    context->state = kSSLAborted;
                    return errSSLXCertChainInvalid;
                }
                CFErrorRef terr = NULL;
                bool ok = SecTrustEvaluateWithError(context->peerTrust, &terr);
                if (!ok) {
                    OSStatus code = errSSLXCertChainInvalid;
                    if (terr) {
                        CFIndex ec = CFErrorGetCode(terr);
                        if (ec == -67818) code = errSSLCertExpired;
                        else if (ec == -67602) code = errSSLHostNameMismatch;
                        CFRelease(terr);
                    }
                    context->state = kSSLAborted;
                    return code;
                }
            }
        }
        context->peerAuthDone = true;
        context->state = kSSLConnected;
        return 0;
    }

    int err = SSL_get_error(context->ssl, rc);
    if (err == SSL_ERROR_WANT_READ || err == SSL_ERROR_WANT_WRITE) {
        return errSSLWouldBlock;
    }
    if (err == SSL_ERROR_ZERO_RETURN) {
        context->state = kSSLClosed;
        return errSSLClosedGraceful;
    }
    context->state = kSSLAborted;
    if (context->ioErr) return context->ioErr;
    return errSSLPeerHandshakeFail;
}

OSStatus SSLRead(SSLContextRef context, void *data, size_t dataLength, size_t *processed) {
    if (processed) *processed = 0;
    if (!is_ssl(context) || !processed || (dataLength > 0 && !data)) return -50;
    if (context->state != kSSLConnected || !context->ssl) return errSSLClosedAbort;
    if (dataLength == 0) return 0;

    context->ioErr = 0;
    int n = SSL_read(context->ssl, data, (int)dataLength);
    if (n > 0) {
        *processed = (size_t)n;
        return 0;
    }
    int err = SSL_get_error(context->ssl, n);
    if (err == SSL_ERROR_WANT_READ || err == SSL_ERROR_WANT_WRITE) return errSSLWouldBlock;
    if (err == SSL_ERROR_ZERO_RETURN) {
        context->state = kSSLClosed;
        return errSSLClosedGraceful;
    }
    if (context->ioErr) return context->ioErr;
    return errSSLClosedAbort;
}

OSStatus SSLWrite(SSLContextRef context, const void *data, size_t dataLength, size_t *processed) {
    if (processed) *processed = 0;
    if (!is_ssl(context) || !processed || (dataLength > 0 && !data)) return -50;
    if (context->state != kSSLConnected || !context->ssl) return errSSLClosedAbort;
    if (dataLength == 0) return 0;

    context->ioErr = 0;
    int n = SSL_write(context->ssl, data, (int)dataLength);
    if (n > 0) {
        *processed = (size_t)n;
        return 0;
    }
    int err = SSL_get_error(context->ssl, n);
    if (err == SSL_ERROR_WANT_READ || err == SSL_ERROR_WANT_WRITE) return errSSLWouldBlock;
    if (context->ioErr) return context->ioErr;
    return errSSLClosedAbort;
}

OSStatus SSLClose(SSLContextRef context) {
    if (!is_ssl(context)) return -50;
    if (context->ssl && context->state == kSSLConnected) {
        SSL_shutdown(context->ssl);
    }
    context->state = kSSLClosed;
    return 0;
}

OSStatus SSLSetEnabledCiphers(SSLContextRef context, const SSLCipherSuite *ciphers, size_t numCiphers) {
    if (!is_ssl(context) || (!ciphers && numCiphers > 0)) return -50;
    SSLCipherSuite *copy = numCiphers ? malloc(numCiphers * sizeof(SSLCipherSuite)) : NULL;
    if (numCiphers && !copy) return -108;
    if (numCiphers) memcpy(copy, ciphers, numCiphers * sizeof(SSLCipherSuite));
    free(context->enabledCiphers);
    context->enabledCiphers = copy;
    context->numEnabledCiphers = numCiphers;
    return 0;
}

OSStatus SSLGetNumberSupportedCiphers(SSLContextRef context, size_t *numCiphers) {
    if (!is_ssl(context) || !numCiphers) return -50;
    *numCiphers = NUM_SUPPORTED_CIPHERS;
    return 0;
}

OSStatus SSLGetSupportedCiphers(SSLContextRef context, SSLCipherSuite *ciphers, size_t *numCiphers) {
    if (!is_ssl(context) || !ciphers || !numCiphers) return -50;
    if (*numCiphers < NUM_SUPPORTED_CIPHERS) return errSSLBufferOverflow;
    memcpy(ciphers, kSupportedCiphers, sizeof(kSupportedCiphers));
    *numCiphers = NUM_SUPPORTED_CIPHERS;
    return 0;
}

OSStatus SSLGetNumberEnabledCiphers(SSLContextRef context, size_t *numCiphers) {
    if (!is_ssl(context) || !numCiphers) return -50;
    *numCiphers = context->numEnabledCiphers;
    return 0;
}

OSStatus SSLGetEnabledCiphers(SSLContextRef context, SSLCipherSuite *ciphers, size_t *numCiphers) {
    if (!is_ssl(context) || !ciphers || !numCiphers) return -50;
    if (*numCiphers < context->numEnabledCiphers) return errSSLBufferOverflow;
    if (context->numEnabledCiphers && context->enabledCiphers) {
        memcpy(ciphers, context->enabledCiphers, context->numEnabledCiphers * sizeof(SSLCipherSuite));
    }
    *numCiphers = context->numEnabledCiphers;
    return 0;
}

OSStatus SSLGetNegotiatedCipher(SSLContextRef context, SSLCipherSuite *cipherSuite) {
    if (!is_ssl(context) || !cipherSuite) return -50;
    *cipherSuite = context->negotiatedCipher;
    return 0;
}

OSStatus SSLGetNegotiatedProtocolVersion(SSLContextRef context, SSLProtocol *protocolVersion) {
    if (!is_ssl(context) || !protocolVersion) return -50;
    *protocolVersion = context->negotiatedVer;
    return 0;
}

OSStatus SSLCopyPeerTrust(SSLContextRef context, SecTrustRef *peerTrust) {
    if (!is_ssl(context) || !peerTrust) return -50;
    *peerTrust = context->peerTrust ? (SecTrustRef)CFRetain(context->peerTrust) : NULL;
    return 0;
}

OSStatus SSLCopyPeerCertificates(SSLContextRef context, CFArrayRef *certs) {
    if (!is_ssl(context) || !certs) return -50;
    *certs = context->peerCerts ? (CFArrayRef)CFRetain(context->peerCerts) : NULL;
    return 0;
}

OSStatus SSLSetALPNProtocols(SSLContextRef context, CFArrayRef alpnProtocols) {
    if (!is_ssl(context)) return -50;
    if (context->alpnOffered) CFRelease(context->alpnOffered);
    context->alpnOffered = alpnProtocols ? CFArrayCreateCopy(kCFAllocatorDefault, alpnProtocols) : NULL;
    return 0;
}

OSStatus SSLCopyALPNProtocols(SSLContextRef context, CFArrayRef *alpnProtocols) {
    if (!is_ssl(context) || !alpnProtocols) return -50;
    *alpnProtocols = NULL;
    if (context->negotiatedALPN && context->negotiatedALPN[0]) {
        CFStringRef s = CFStringCreateWithCString(kCFAllocatorDefault, context->negotiatedALPN, kCFStringEncodingUTF8);
        if (s) {
            *alpnProtocols = CFArrayCreate(kCFAllocatorDefault, (const void **)&s, 1, &kCFTypeArrayCallBacks);
            CFRelease(s);
            return 0;
        }
    }
    if (context->alpnOffered) {
        *alpnProtocols = (CFArrayRef)CFRetain(context->alpnOffered);
        return 0;
    }
    return -50;
}

OSStatus SSLSetTrustedRoots(SSLContextRef context, CFArrayRef trustedRoots, Boolean replaceExisting) {
    if (!is_ssl(context)) return -50;
    if (context->trustedRoots) CFRelease(context->trustedRoots);
    context->trustedRoots = trustedRoots ? CFArrayCreateCopy(kCFAllocatorDefault, trustedRoots) : NULL;
    context->trustedRootsReplace = replaceExisting;
    return 0;
}

OSStatus SSLCopyTrustedRoots(SSLContextRef context, CFArrayRef *trustedRoots) {
    if (!is_ssl(context) || !trustedRoots) return -50;
    *trustedRoots = context->trustedRoots ? (CFArrayRef)CFRetain(context->trustedRoots) : NULL;
    return 0;
}

OSStatus SSLSetEncryptionCertificate(SSLContextRef context, SecCertificateRef certRef) {
    (void)certRef;
    return is_ssl(context) ? 0 : -50;
}

OSStatus SSLSetDatagramHelloCookie(SSLContextRef dtlsContext, const void *cookie, size_t cookieLen) {
    (void)cookie; (void)cookieLen;
    if (!is_ssl(dtlsContext)) return -50;
    return (dtlsContext->connType == kSSLDatagramType) ? 0 : -50;
}

OSStatus SSLGetBufferedReadSize(SSLContextRef context, size_t *bufferedSize) {
    if (!is_ssl(context) || !bufferedSize) return -50;
    *bufferedSize = context->ssl ? (size_t)SSL_pending(context->ssl) : 0;
    return 0;
}

OSStatus SSLNewContext(Boolean isServer, SSLContextRef *context) {
    if (!context) return -50;
    *context = SSLCreateContext(kCFAllocatorDefault, isServer ? kSSLServerSide : kSSLClientSide, kSSLStreamType);
    return *context ? 0 : -108;
}

OSStatus SSLCopyDistinguishedNames(SSLContextRef context, CFArrayRef *names) {
    if (!is_ssl(context) || !names) return -50;
    *names = context->distNames ? CFArrayCreateCopy(kCFAllocatorDefault, context->distNames) : NULL;
    return 0;
}

const CFStringRef kSSLSessionConfig_standard = CFSTR("standard");
const CFStringRef kSSLSessionConfig_default = CFSTR("default");

OSStatus SSLGetAllowsExpiredCerts(SSLContextRef context, Boolean *allowsExpired) {
    if (!is_ssl(context) || !allowsExpired) return -50;
    *allowsExpired = context->allowsExpiredCerts;
    return 0;
}
OSStatus SSLSetAllowsExpiredCerts(SSLContextRef context, Boolean allowsExpired) {
    if (!is_ssl(context)) return -50;
    context->allowsExpiredCerts = allowsExpired;
    return 0;
}
OSStatus SSLGetAllowsExpiredRoots(SSLContextRef context, Boolean *allowsExpired) {
    if (!is_ssl(context) || !allowsExpired) return -50;
    *allowsExpired = context->allowsExpiredRoots;
    return 0;
}
OSStatus SSLSetAllowsExpiredRoots(SSLContextRef context, Boolean allowsExpired) {
    if (!is_ssl(context)) return -50;
    context->allowsExpiredRoots = allowsExpired;
    return 0;
}
OSStatus SSLGetAllowsAnyRoot(SSLContextRef context, Boolean *anyRoot) {
    if (!is_ssl(context) || !anyRoot) return -50;
    *anyRoot = context->allowsAnyRoot;
    return 0;
}
OSStatus SSLSetAllowsAnyRoot(SSLContextRef context, Boolean anyRoot) {
    if (!is_ssl(context)) return -50;
    context->allowsAnyRoot = anyRoot;
    return 0;
}
OSStatus SSLGetClientCertificateState(SSLContextRef context, SSLClientCertificateState *clientState) {
    if (!is_ssl(context) || !clientState) return -50;
    if (context->side == kSSLClientSide && context->localCerts && context->state == kSSLConnected) {
        *clientState = kSSLClientCertSent;
    } else {
        *clientState = kSSLClientCertNone;
    }
    return 0;
}
OSStatus SSLSetClientSideAuthenticate(SSLContextRef context, SSLAuthenticate auth) {
    if (!is_ssl(context)) return -50;
    context->clientAuth = auth;
    return 0;
}
OSStatus SSLAddDistinguishedName(SSLContextRef context, const void *derDN, size_t derDNLen) {
    if (!is_ssl(context) || !derDN || derDNLen == 0) return -50;
    if (!context->distNames) {
        context->distNames = CFArrayCreateMutable(kCFAllocatorDefault, 0, &kCFTypeArrayCallBacks);
    }
    if (!context->distNames) return -108;
    CFDataRef d = CFDataCreate(kCFAllocatorDefault, (const UInt8 *)derDN, (CFIndex)derDNLen);
    if (!d) return -108;
    CFArrayAppendValue(context->distNames, d);
    CFRelease(d);
    return 0;
}
OSStatus SSLSetCertificateAuthorities(SSLContextRef context, CFTypeRef certificateOrArray, Boolean replaceExisting) {
    if (!is_ssl(context)) return -50;
    if (replaceExisting && context->certAuthorities) {
        CFRelease(context->certAuthorities);
        context->certAuthorities = NULL;
    }
    if (!certificateOrArray) return 0;
    CFMutableArrayRef arr = context->certAuthorities
        ? CFArrayCreateMutableCopy(kCFAllocatorDefault, 0, context->certAuthorities)
        : CFArrayCreateMutable(kCFAllocatorDefault, 0, &kCFTypeArrayCallBacks);
    if (!arr) return -108;
    if (CFGetTypeID(certificateOrArray) == CFArrayGetTypeID()) {
        CFArrayRef src = (CFArrayRef)certificateOrArray;
        for (CFIndex i = 0; i < CFArrayGetCount(src); i++) {
            CFArrayAppendValue(arr, CFArrayGetValueAtIndex(src, i));
        }
    } else {
        CFArrayAppendValue(arr, certificateOrArray);
    }
    if (context->certAuthorities) CFRelease(context->certAuthorities);
    context->certAuthorities = arr;
    return 0;
}
OSStatus SSLCopyCertificateAuthorities(SSLContextRef context, CFArrayRef *certificates) {
    if (!is_ssl(context) || !certificates) return -50;
    *certificates = context->certAuthorities ? (CFArrayRef)CFRetain(context->certAuthorities) : NULL;
    return 0;
}
OSStatus SSLGetDiffieHellmanParams(SSLContextRef context, const void **dhParams, size_t *dhParamsLen) {
    if (!is_ssl(context) || !dhParams || !dhParamsLen) return -50;
    *dhParams = context->dhParams;
    *dhParamsLen = context->dhParamsLen;
    return 0;
}
OSStatus SSLSetDiffieHellmanParams(SSLContextRef context, const void *dhParams, size_t dhParamsLen) {
    if (!is_ssl(context)) return -50;
    free(context->dhParams);
    context->dhParams = NULL;
    context->dhParamsLen = 0;
    if (dhParams && dhParamsLen > 0) {
        context->dhParams = malloc(dhParamsLen);
        if (!context->dhParams) return -108;
        memcpy(context->dhParams, dhParams, dhParamsLen);
        context->dhParamsLen = dhParamsLen;
    }
    return 0;
}
OSStatus SSLGetRsaBlinding(SSLContextRef context, Boolean *blinding) {
    if (!is_ssl(context) || !blinding) return -50;
    *blinding = context->rsaBlinding;
    return 0;
}
OSStatus SSLSetRsaBlinding(SSLContextRef context, Boolean blinding) {
    if (!is_ssl(context)) return -50;
    context->rsaBlinding = blinding;
    return 0;
}
OSStatus SSLReHandshake(SSLContextRef context) {
    if (!is_ssl(context)) return -50;
    if (context->ssl && context->state == kSSLConnected) {
        if (SSL_version(context->ssl) == TLS1_3_VERSION) {
            return SSL_key_update(context->ssl, SSL_KEY_UPDATE_REQUESTED) == 1 ? 0 : errSSLProtocol;
        }
    }
    return 0;
}
OSStatus SSLSetError(SSLContextRef context, OSStatus status) {
    if (!is_ssl(context)) return -50;
    context->forcedErr = status;
    return 0;
}
OSStatus SSLSetOCSPResponse(SSLContextRef context, CFDataRef response) {
    if (!is_ssl(context)) return -50;
    if (context->ocspResponse) CFRelease(context->ocspResponse);
    context->ocspResponse = response ? (CFDataRef)CFRetain(response) : NULL;
    return 0;
}
OSStatus SSLSetSessionTicketsEnabled(SSLContextRef context, Boolean enabled) {
    if (!is_ssl(context)) return -50;
    context->sessionTickets = enabled;
    return 0;
}
OSStatus SSLSetSessionConfig(SSLContextRef context, CFStringRef config) {
    if (!is_ssl(context) || !config) return -50;
    context->minVer = kTLSProtocol12;
    context->maxVer = kTLSProtocol13;
    return 0;
}
OSStatus SSLSetMaxDatagramRecordSize(SSLContextRef context, size_t maxSize) {
    if (!is_ssl(context)) return -50;
    context->maxDatagramRecordSize = maxSize;
    return 0;
}
OSStatus SSLGetMaxDatagramRecordSize(SSLContextRef context, size_t *maxSize) {
    if (!is_ssl(context) || !maxSize) return -50;
    *maxSize = context->maxDatagramRecordSize;
    return 0;
}
OSStatus SSLGetDatagramWriteSize(SSLContextRef context, size_t *bufSize) {
    if (!is_ssl(context) || !bufSize) return -50;
    *bufSize = context->maxDatagramRecordSize;
    return 0;
}
