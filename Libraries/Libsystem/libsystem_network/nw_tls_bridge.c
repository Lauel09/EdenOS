/* SPDX-License-Identifier: MPL-2.0 */
#include "nw_internal.h"
#include <stdlib.h>
#include <string.h>
#include <stdio.h>
#include <unistd.h>
#include <errno.h>
#include <limits.h>
#include <stdarg.h>
#include <fcntl.h>
#include <dlfcn.h>
#include <poll.h>
#include <netdb.h>
#include <sys/socket.h>
#include <netinet/in.h>
#include <netinet/tcp.h>

#include <openssl/ssl.h>
#include <openssl/err.h>
#include <openssl/x509.h>
#include <openssl/ocsp.h>
#include <openssl/pem.h>
#include <openssl/evp.h>
#include <openssl/rand.h>
#include <openssl/param_build.h>
#include <openssl/core_names.h>
#include <Block.h>

/* Only used for z_stream/types and inflate constants; the zlib functions are
 * resolved with dlopen so Network does not gain a new link dependency. */
#include "../../../Libraries/zlib/zlib.h"

/* Mirror of Frameworks/Security/eden/SecEdenB73Protocol.c struct sec_protocol_options
 * (verified by magic == 0x4237334Fu) so we can read alpn & peer_auth_required safely
 * without modifying Frameworks/Security. */
#define EDEN_SEC_PROTO_OPTS_MAGIC 0x4237334Fu
struct _eden_sec_protocol_options_mirror {
    struct {
        uintptr_t _cfisa;
        uint8_t _cfinfo[4];
    } base;
    uint32_t magic;
    uint16_t min_version;
    uint16_t max_version;
    char *server_name;
    char *alpn;
    char *cert_pem_path;
    char *key_pem_path;
    void *local_identity;
    bool peer_auth_required;
    void *verify_block;
    dispatch_queue_t verify_queue;
};

/* CoreFoundation / Security bridge (loaded from /System/Library/Frameworks — zero /usr/local) */
typedef struct {
    void *cf_handle;
    void *sec_handle;

    /* CoreFoundation */
    void *(*CFDataCreate)(void *, const uint8_t *, long);
    const uint8_t *(*CFDataGetBytePtr)(void *);
    long (*CFDataGetLength)(void *);
    void *(*CFArrayCreateMutable)(void *, long, void *);
    void (*CFArrayAppendValue)(void *, const void *);
    void *(*CFStringCreateWithCString)(void *, const char *, uint32_t);
    long (*CFErrorGetCode)(void *);
    void (*CFRelease)(void *);
    void *kCFTypeArrayCallBacks_ptr;

    /* Security */
    void *(*SecCertificateCreateWithData)(void *, void *);
    void *(*SecCertificateCopyData)(void *);
    void *(*SecPolicyCreateSSL)(uint8_t, void *);
    int32_t (*SecTrustCreateWithCertificates)(void *, void *, void **);
    bool (*SecTrustEvaluateWithError)(void *, void **);
    int32_t (*SecTrustSetOCSPResponse)(void *, void *);
    int32_t (*SecIdentityCopyCertificate)(void *, void **);
    int32_t (*SecIdentityCopyPrivateKey)(void *, void **);
    void *(*SecKeyCopyExternalRepresentation)(void *, void **);
    void *(*sec_identity_copy_ref)(void *);
    void *(*sec_trust_create)(void *);
    void *(*sec_retain)(void *);
    void (*sec_release)(void *);
    void (*_eden_sec_protocol_options_get_info)(sec_protocol_options_t, uint16_t *, uint16_t *,
        const char **, const char **, const char **, void **, void **, dispatch_queue_t *);
    sec_protocol_metadata_t (*_eden_sec_protocol_metadata_create)(uint16_t, uint16_t,
        const char *, const char *, void *);
} cf_sec_api_t;

static cf_sec_api_t g_api;
static pthread_once_t g_api_once = PTHREAD_ONCE_INIT;
static int g_api_ok = 0;

/* Process-wide server session ticket key (80 bytes for OpenSSL 3.x TLS 1.3 tickets) */
static unsigned char g_server_ticket_key[80];
static pthread_once_t g_ticket_key_once = PTHREAD_ONCE_INIT;

static void _init_server_ticket_key(void) {
    if (RAND_bytes(g_server_ticket_key, (int)sizeof(g_server_ticket_key)) != 1) {
        memset(g_server_ticket_key, 0xA5, sizeof(g_server_ticket_key));
    }
}

/* Thread-safe LRU TLS 1.3 client session ticket cache */
#define NW_TLS_SESS_CACHE_SIZE 64
struct nw_tls_cache_entry {
    char key[256];
    SSL_SESSION *sess;
    uint64_t lru_tick;
};

static pthread_mutex_t g_sess_cache_lock = PTHREAD_MUTEX_INITIALIZER;
static struct nw_tls_cache_entry g_sess_cache[NW_TLS_SESS_CACHE_SIZE];
static uint64_t g_sess_lru_counter = 0;

static void _tls_cache_store(const char *key, SSL_SESSION *sess) {
    if (!key || !key[0] || !sess) return;
    pthread_mutex_lock(&g_sess_cache_lock);
    int slot = -1;
    uint64_t oldest = UINT64_MAX;
    for (int i = 0; i < NW_TLS_SESS_CACHE_SIZE; i++) {
        if (g_sess_cache[i].sess && strcmp(g_sess_cache[i].key, key) == 0) {
            SSL_SESSION_free(g_sess_cache[i].sess);
            g_sess_cache[i].sess = sess;
            g_sess_cache[i].lru_tick = ++g_sess_lru_counter;
            pthread_mutex_unlock(&g_sess_cache_lock);
            return;
        }
        if (!g_sess_cache[i].sess && slot < 0) {
            slot = i;
        } else if (g_sess_cache[i].sess && g_sess_cache[i].lru_tick < oldest) {
            oldest = g_sess_cache[i].lru_tick;
            if (slot < 0) slot = i;
        }
    }
    if (slot < 0) slot = 0;
    if (g_sess_cache[slot].sess) SSL_SESSION_free(g_sess_cache[slot].sess);
    strncpy(g_sess_cache[slot].key, key, sizeof(g_sess_cache[slot].key) - 1);
    g_sess_cache[slot].key[sizeof(g_sess_cache[slot].key) - 1] = '\0';
    g_sess_cache[slot].sess = sess;
    g_sess_cache[slot].lru_tick = ++g_sess_lru_counter;
    pthread_mutex_unlock(&g_sess_cache_lock);
}

static SSL_SESSION *_tls_cache_lookup(const char *key) {
    if (!key || !key[0]) return NULL;
    pthread_mutex_lock(&g_sess_cache_lock);
    SSL_SESSION *found = NULL;
    for (int i = 0; i < NW_TLS_SESS_CACHE_SIZE; i++) {
        if (g_sess_cache[i].sess && strcmp(g_sess_cache[i].key, key) == 0) {
            g_sess_cache[i].lru_tick = ++g_sess_lru_counter;
            SSL_SESSION_up_ref(g_sess_cache[i].sess);
            found = g_sess_cache[i].sess;
            break;
        }
    }
    pthread_mutex_unlock(&g_sess_cache_lock);
    return found;
}

static void _tls_load_once(void) {
    g_api.cf_handle = dlopen("/System/Library/Frameworks/CoreFoundation.framework/Versions/A/CoreFoundation", RTLD_LAZY | RTLD_LOCAL);
    g_api.sec_handle = dlopen("/System/Library/Frameworks/Security.framework/Versions/A/Security", RTLD_LAZY | RTLD_LOCAL);
    if (!g_api.cf_handle || !g_api.sec_handle) return;

#define LOAD_CF(name)  g_api.name = dlsym(g_api.cf_handle, #name)
#define LOAD_SEC(name) g_api.name = dlsym(g_api.sec_handle, #name)

    LOAD_CF(CFDataCreate);
    LOAD_CF(CFDataGetBytePtr);
    LOAD_CF(CFDataGetLength);
    LOAD_CF(CFArrayCreateMutable);
    LOAD_CF(CFArrayAppendValue);
    LOAD_CF(CFStringCreateWithCString);
    LOAD_CF(CFErrorGetCode);
    LOAD_CF(CFRelease);
    g_api.kCFTypeArrayCallBacks_ptr = dlsym(g_api.cf_handle, "kCFTypeArrayCallBacks");

    LOAD_SEC(SecCertificateCreateWithData);
    LOAD_SEC(SecCertificateCopyData);
    LOAD_SEC(SecPolicyCreateSSL);
    LOAD_SEC(SecTrustCreateWithCertificates);
    LOAD_SEC(SecTrustEvaluateWithError);
    LOAD_SEC(SecTrustSetOCSPResponse);
    LOAD_SEC(SecIdentityCopyCertificate);
    LOAD_SEC(SecIdentityCopyPrivateKey);
    LOAD_SEC(SecKeyCopyExternalRepresentation);
    LOAD_SEC(sec_identity_copy_ref);
    LOAD_SEC(sec_trust_create);
    LOAD_SEC(sec_retain);
    LOAD_SEC(sec_release);
    LOAD_SEC(_eden_sec_protocol_options_get_info);
    LOAD_SEC(_eden_sec_protocol_metadata_create);

#undef LOAD_CF
#undef LOAD_SEC

    if (g_api.SecTrustEvaluateWithError && g_api.SecTrustCreateWithCertificates &&
        g_api.SecPolicyCreateSSL && g_api.SecCertificateCreateWithData) {
        g_api_ok = 1;
    }
}

int _nw_tls_load_libs(void) {
    pthread_once(&g_api_once, _tls_load_once);
    return g_api_ok ? 0 : -1;
}

void _nw_tls_extract_sec_opts(sec_protocol_options_t sec_opts, nw_sec_opts_info_t *out) {
    memset(out, 0, sizeof(*out));
    out->min_version = TLS1_2_VERSION;
    out->max_version = TLS1_3_VERSION;
    if (!sec_opts) return;
    _nw_tls_load_libs();

    const struct _eden_sec_protocol_options_mirror *m =
        (const struct _eden_sec_protocol_options_mirror *)sec_opts;
    if (g_api._eden_sec_protocol_options_get_info) {
        g_api._eden_sec_protocol_options_get_info(sec_opts,
            &out->min_version, &out->max_version, &out->server_name,
            &out->cert_pem_path, &out->key_pem_path, &out->local_identity,
            &out->verify_block, &out->verify_queue);
    } else if (m->magic == EDEN_SEC_PROTO_OPTS_MAGIC) {
        out->min_version = m->min_version;
        out->max_version = m->max_version;
        out->server_name = m->server_name;
        out->cert_pem_path = m->cert_pem_path;
        out->key_pem_path = m->key_pem_path;
        out->local_identity = m->local_identity;
        out->verify_block = m->verify_block;
        out->verify_queue = m->verify_queue;
    }
    if (m->magic == EDEN_SEC_PROTO_OPTS_MAGIC) {
        out->alpn = m->alpn;
        out->peer_auth_required = m->peer_auth_required;
    }
}

/* Convert SecIdentityRef (or sec_identity_t) -> OpenSSL X509 + EVP_PKEY on SSL_CTX */
static int _load_sec_identity_into_ctx(SSL_CTX *ctx, void *sec_ident) {
    if (!ctx || !sec_ident || !g_api.SecIdentityCopyCertificate || !g_api.SecIdentityCopyPrivateKey ||
        !g_api.SecCertificateCopyData || !g_api.SecKeyCopyExternalRepresentation ||
        !g_api.CFDataGetBytePtr || !g_api.CFDataGetLength) {
        return -1;
    }
    void *ident_ref = g_api.sec_identity_copy_ref ? g_api.sec_identity_copy_ref(sec_ident) : sec_ident;
    if (!ident_ref) return -1;

    void *cert_ref = NULL;
    void *key_ref = NULL;
    if (g_api.SecIdentityCopyCertificate(ident_ref, &cert_ref) != 0 || !cert_ref) {
        if (g_api.sec_identity_copy_ref) g_api.CFRelease(ident_ref);
        return -1;
    }
    if (g_api.SecIdentityCopyPrivateKey(ident_ref, &key_ref) != 0 || !key_ref) {
        g_api.CFRelease(cert_ref);
        if (g_api.sec_identity_copy_ref) g_api.CFRelease(ident_ref);
        return -1;
    }
    if (g_api.sec_identity_copy_ref) g_api.CFRelease(ident_ref);

    void *cert_data = g_api.SecCertificateCopyData(cert_ref);
    void *key_data = g_api.SecKeyCopyExternalRepresentation(key_ref, NULL);
    g_api.CFRelease(cert_ref);
    g_api.CFRelease(key_ref);

    if (!cert_data || !key_data) {
        if (cert_data) g_api.CFRelease(cert_data);
        if (key_data) g_api.CFRelease(key_data);
        return -1;
    }

    const unsigned char *cp = g_api.CFDataGetBytePtr(cert_data);
    long clen = g_api.CFDataGetLength(cert_data);
    X509 *x509 = d2i_X509(NULL, &cp, clen);

    const unsigned char *kp = g_api.CFDataGetBytePtr(key_data);
    long klen = g_api.CFDataGetLength(key_data);
    EVP_PKEY *pkey = d2i_AutoPrivateKey(NULL, &kp, klen);
    if (!pkey && klen == 32) {
        pkey = EVP_PKEY_new_raw_private_key(EVP_PKEY_ED25519, NULL,
            g_api.CFDataGetBytePtr(key_data), 32);
    }

    g_api.CFRelease(cert_data);
    g_api.CFRelease(key_data);

    int rc = -1;
    if (x509 && pkey &&
        SSL_CTX_use_certificate(ctx, x509) == 1 &&
        SSL_CTX_use_PrivateKey(ctx, pkey) == 1 &&
        SSL_CTX_check_private_key(ctx) == 1) {
        rc = 0;
    }
    if (x509) X509_free(x509);
    if (pkey) EVP_PKEY_free(pkey);
    return rc;
}

int _nw_tls_configure_ssl_ctx_identity(void *ssl_ctx_void, const nw_sec_opts_info_t *info,
    const char *cert_pem_fallback, const char *key_pem_fallback) {
    SSL_CTX *ctx = (SSL_CTX *)ssl_ctx_void;
    if (!ctx) return -1;

    const char *cpath = (cert_pem_fallback && cert_pem_fallback[0]) ? cert_pem_fallback :
                        (info && info->cert_pem_path ? info->cert_pem_path : NULL);
    const char *kpath = (key_pem_fallback && key_pem_fallback[0]) ? key_pem_fallback :
                        (info && info->key_pem_path ? info->key_pem_path : NULL);

    if (cpath && kpath) {
        if (SSL_CTX_use_certificate_chain_file(ctx, cpath) == 1 &&
            SSL_CTX_use_PrivateKey_file(ctx, kpath, SSL_FILETYPE_PEM) == 1 &&
            SSL_CTX_check_private_key(ctx) == 1) {
            return 0;
        }
        return -1;
    }
    if (info && info->local_identity) {
        return _load_sec_identity_into_ctx(ctx, info->local_identity);
    }
    return 1; /* no identity configured */
}

/* Parse comma-separated ALPN string ("h2,http/1.1") into wire-format length-prefixed buffer */
static size_t _encode_alpn_wire(const char *alpn_csv, unsigned char *out, size_t out_cap) {
    if (!alpn_csv || !alpn_csv[0] || !out) return 0;
    size_t pos = 0;
    const char *p = alpn_csv;
    while (*p) {
        while (*p == ' ' || *p == ',') p++;
        if (!*p) break;
        const char *end = p;
        while (*end && *end != ',') end++;
        size_t len = (size_t)(end - p);
        while (len > 0 && p[len - 1] == ' ') len--;
        if (len > 0 && len <= 255 && pos + 1 + len <= out_cap) {
            out[pos++] = (unsigned char)len;
            memcpy(out + pos, p, len);
            pos += len;
        }
        p = end;
    }
    return pos;
}

struct nw_tls_session {
    SSL_CTX *ctx;
    SSL *ssl;
    bool is_server;
    bool verified;
    bool peer_auth_required;
    char *hostname;
    char *cache_key;
    unsigned char alpn_wire[256];
    size_t alpn_wire_len;
    nw_protocol_options_t tls_opts;
    sec_protocol_metadata_t sec_meta;
};

static int _server_alpn_select_cb(SSL *ssl, const unsigned char **out, unsigned char *outlen,
    const unsigned char *in, unsigned int inlen, void *arg) {
    (void)ssl;
    nw_tls_session_t *s = (nw_tls_session_t *)arg;
    if (!s || s->alpn_wire_len == 0) return SSL_TLSEXT_ERR_NOACK;
    unsigned char *sel = NULL;
    unsigned char sellen = 0;
    if (SSL_select_next_proto(&sel, &sellen, s->alpn_wire, (unsigned int)s->alpn_wire_len,
                              in, inlen) == OPENSSL_NPN_NEGOTIATED) {
        *out = sel;
        *outlen = sellen;
        return SSL_TLSEXT_ERR_OK;
    }
    return SSL_TLSEXT_ERR_NOACK;
}

static int _client_new_session_cb(SSL *ssl, SSL_SESSION *sess) {
    nw_tls_session_t *s = (nw_tls_session_t *)SSL_get_ex_data(ssl, 0);
    if (s && s->cache_key && sess) {
        SSL_SESSION *dup = SSL_SESSION_dup(sess);
        if (dup) {
            _tls_cache_store(s->cache_key, dup);
        }
    }
    return 0; /* OpenSSL retains ownership of original sess */
}

/* Permissive OpenSSL verify callback for mTLS: allows cert chain through to SecTrust / verify_block,
 * while SSL_VERIFY_FAIL_IF_NO_PEER_CERT still rejects missing client certificates at the TLS layer. */
static int _mtls_defer_verify_cb(int preverify_ok, X509_STORE_CTX *xctx) {
    (void)preverify_ok;
    (void)xctx;
    return 1;
}

static void *_build_peer_cert_array(SSL *ssl) {
    void *arr = g_api.CFArrayCreateMutable(NULL, 0, g_api.kCFTypeArrayCallBacks_ptr);
    if (!arr) return NULL;
    int added = 0;
    STACK_OF(X509) *chain = SSL_get_peer_cert_chain(ssl);
    int n = chain ? sk_X509_num(chain) : 0;
    if (n > 0) {
        for (int i = 0; i < n; i++) {
            X509 *x = sk_X509_value(chain, i);
            if (!x) continue;
            unsigned char *der = NULL;
            int der_len = i2d_X509(x, &der);
            if (der && der_len > 0) {
                void *cfdata = g_api.CFDataCreate(NULL, der, (long)der_len);
                if (cfdata) {
                    void *cert = g_api.SecCertificateCreateWithData(NULL, cfdata);
                    if (cert) {
                        g_api.CFArrayAppendValue(arr, cert);
                        g_api.CFRelease(cert);
                        added++;
                    }
                    g_api.CFRelease(cfdata);
                }
                OPENSSL_free(der);
            }
        }
    } else {
        X509 *leaf = SSL_get1_peer_certificate(ssl);
        if (leaf) {
            unsigned char *der = NULL;
            int der_len = i2d_X509(leaf, &der);
            if (der && der_len > 0) {
                void *cfdata = g_api.CFDataCreate(NULL, der, (long)der_len);
                if (cfdata) {
                    void *cert = g_api.SecCertificateCreateWithData(NULL, cfdata);
                    if (cert) {
                        g_api.CFArrayAppendValue(arr, cert);
                        g_api.CFRelease(cert);
                        added++;
                    }
                    g_api.CFRelease(cfdata);
                }
                OPENSSL_free(der);
            }
            X509_free(leaf);
        }
    }
    if (added == 0) {
        g_api.CFRelease(arr);
        return NULL;
    }
    return arr;
}

static void _populate_sec_metadata_ssl(SSL *ssl, const char *hostname, void *certs,
    sec_protocol_metadata_t *out_meta) {
    if (!out_meta || *out_meta) return;
    uint16_t ver = (uint16_t)SSL_version(ssl);
    uint16_t cipher = 0;
    const SSL_CIPHER *c = SSL_get_current_cipher(ssl);
    if (c) cipher = SSL_CIPHER_get_protocol_id(c);

    char alpn_buf[128] = {0};
    const unsigned char *alpn_p = NULL;
    unsigned int alpn_len = 0;
    SSL_get0_alpn_selected(ssl, &alpn_p, &alpn_len);
    if (alpn_p && alpn_len > 0 && alpn_len < sizeof(alpn_buf)) {
        memcpy(alpn_buf, alpn_p, alpn_len);
        alpn_buf[alpn_len] = '\0';
    }

    if (g_api._eden_sec_protocol_metadata_create) {
        *out_meta = g_api._eden_sec_protocol_metadata_create(
            ver, cipher, hostname, alpn_buf[0] ? alpn_buf : NULL, certs);
    }
}

static void _populate_sec_metadata(nw_tls_session_t *sess, void *certs) {
    _populate_sec_metadata_ssl(sess->ssl, sess->hostname, certs, &sess->sec_meta);
}

#ifndef NW_TLS_VERIFY_TIMEOUT_NS
#define NW_TLS_VERIFY_TIMEOUT_NS (15LL * NSEC_PER_SEC)
#endif

typedef struct nw_verify_state {
    atomic_int refs;
    pthread_mutex_t lock;
    bool decided;
    bool pending;
    bool accepted;
    int32_t osstatus;
    dispatch_queue_t callback_queue;
    nw_tls_verify_result_t completion;
    void *wrapped_trust;
    sec_protocol_metadata_t sec_meta;
} nw_verify_state_t;

static void _verify_state_retain(nw_verify_state_t *st) {
    atomic_fetch_add_explicit(&st->refs, 1, memory_order_relaxed);
}

static void _verify_state_release(nw_verify_state_t *st) {
    if (!st) return;
    if (atomic_fetch_sub_explicit(&st->refs, 1, memory_order_acq_rel) != 1) return;
    if (st->completion) Block_release(st->completion);
    if (st->callback_queue) dispatch_release(st->callback_queue);
    if (st->wrapped_trust && g_api.sec_release) g_api.sec_release(st->wrapped_trust);
    if (st->sec_meta) _nw_tls_release_sec_metadata(st->sec_meta);
    pthread_mutex_destroy(&st->lock);
    free(st);
}

static void _verify_state_resolve(nw_verify_state_t *st, bool accepted, int32_t osstatus) {
    pthread_mutex_lock(&st->lock);
    if (st->decided) {
        pthread_mutex_unlock(&st->lock);
        return;
    }
    st->decided = true;
    st->accepted = accepted;
    st->osstatus = accepted ? 0 : (osstatus ? osstatus : -67843);
    bool notify = st->pending;
    nw_tls_verify_result_t cb = NULL;
    dispatch_queue_t q = NULL;
    if (notify) {
        cb = st->completion;
        st->completion = NULL;
        q = st->callback_queue;
        st->callback_queue = NULL;
    }
    int32_t code = st->osstatus;
    pthread_mutex_unlock(&st->lock);
    if (!notify) return;
    if (cb) {
        if (q) {
            dispatch_async(q, ^{
                cb(accepted, code);
                Block_release(cb);
                dispatch_release(q);
            });
        } else {
            cb(accepted, code);
            Block_release(cb);
        }
    } else if (q) {
        dispatch_release(q);
    }
}

int _nw_tls_verify_peer_begin(void *ssl_void, bool is_server, const char *hostname,
    sec_protocol_options_t sec_opts, dispatch_queue_t callback_queue,
    sec_protocol_metadata_t *out_meta, int32_t *out_osstatus, bool *out_accepted,
    nw_tls_verify_result_t completion) {
    if (out_accepted) *out_accepted = false;
    if (out_osstatus) *out_osstatus = 0;
    SSL *ssl = (SSL *)ssl_void;
    if (!ssl) {
        if (out_osstatus) *out_osstatus = -9800;
        return -1;
    }
    void *certs = _build_peer_cert_array(ssl);
    if (!certs) {
        if (out_osstatus) *out_osstatus = -67843; /* errSecNotTrusted */
        return -1;
    }

    _populate_sec_metadata_ssl(ssl, hostname, certs, out_meta);
    sec_protocol_metadata_t sec_meta = out_meta ? *out_meta : NULL;

    void *cfhost = (!is_server && hostname && hostname[0])
        ? g_api.CFStringCreateWithCString(NULL, hostname, 0x08000100u) : NULL;
    void *policy = g_api.SecPolicyCreateSSL(is_server ? 0 : 1, cfhost);
    if (cfhost) g_api.CFRelease(cfhost);
    if (!policy) {
        g_api.CFRelease(certs);
        if (out_osstatus) *out_osstatus = -26276;
        return -1;
    }

    void *trust = NULL;
    int32_t st = g_api.SecTrustCreateWithCertificates(certs, policy, &trust);
    g_api.CFRelease(policy);
    g_api.CFRelease(certs);
    if (st != 0 || !trust) {
        if (out_osstatus) *out_osstatus = st ? st : -25318;
        return -1;
    }

    /* Attach stapled OCSP response if present */
    if (!is_server && g_api.SecTrustSetOCSPResponse) {
        const unsigned char *ocsp_der = NULL;
        long ocsp_len = SSL_get_tlsext_status_ocsp_resp(ssl, &ocsp_der);
        if (ocsp_der && ocsp_len > 0) {
            void *ocsp_data = g_api.CFDataCreate(NULL, ocsp_der, ocsp_len);
            if (ocsp_data) {
                g_api.SecTrustSetOCSPResponse(trust, ocsp_data);
                g_api.CFRelease(ocsp_data);
            }
        }
    }

    /* Check custom verify_block if configured on sec_protocol_options */
    nw_sec_opts_info_t info;
    _nw_tls_extract_sec_opts(sec_opts, &info);
    if (info.verify_block) {
        if (!g_api.sec_trust_create) {
            g_api.CFRelease(trust);
            if (out_osstatus) *out_osstatus = -9800;
            return -1;
        }
        typedef void (^v_complete_t)(bool);
        typedef void (^v_block_t)(sec_protocol_metadata_t, void *, v_complete_t);
        v_block_t vb = (v_block_t)info.verify_block;
        void *wrapped_trust = g_api.sec_trust_create(trust);
        g_api.CFRelease(trust);
        trust = NULL;
        if (!wrapped_trust) {
            if (out_osstatus) *out_osstatus = -9800;
            return -1;
        }
        nw_verify_state_t *state = calloc(1, sizeof(*state));
        if (!state) {
            if (g_api.sec_release) g_api.sec_release(wrapped_trust);
            if (out_osstatus) *out_osstatus = -9800;
            return -1;
        }
        pthread_mutex_init(&state->lock, NULL);
        atomic_init(&state->refs, 1);
        if (callback_queue) {
            dispatch_retain(callback_queue);
            state->callback_queue = callback_queue;
        }
        if (completion) state->completion = Block_copy(completion);
        state->wrapped_trust = wrapped_trust;
        if (sec_meta) state->sec_meta = _nw_tls_retain_sec_metadata(sec_meta);

        /* The completion block keeps the state alive until complete() is called,
         * even if the handshake times out first. Repeated complete() calls are
         * ignored so the state is released exactly once. */
        _verify_state_retain(state);
        __block atomic_int completion_consumed = 0;
        v_complete_t done = Block_copy(^(bool ok) {
            if (atomic_exchange_explicit(&completion_consumed, 1, memory_order_acq_rel))
                return;
            _verify_state_resolve(state, ok, -67843);
            _verify_state_release(state);
        });

        /* Never block the connection's own callback queue. */
        if (info.verify_queue && info.verify_queue != callback_queue) {
            dispatch_queue_t vq = info.verify_queue;
            dispatch_retain(vq);
            v_block_t vb_keep = (v_block_t)Block_copy(info.verify_block);
            dispatch_async(vq, ^{
                vb_keep(sec_meta, wrapped_trust, done);
                Block_release(vb_keep);
                Block_release(done);
                dispatch_release(vq);
            });
        } else {
            vb(sec_meta, wrapped_trust, done);
            Block_release(done);
        }

        pthread_mutex_lock(&state->lock);
        bool decided = state->decided;
        bool accepted = state->accepted;
        int32_t status = state->osstatus;
        if (!decided) state->pending = true;
        pthread_mutex_unlock(&state->lock);

        if (!decided) {
            _verify_state_retain(state);
            dispatch_after(dispatch_time(DISPATCH_TIME_NOW, NW_TLS_VERIFY_TIMEOUT_NS),
                           dispatch_get_global_queue(QOS_CLASS_DEFAULT, 0), ^{
                               _verify_state_resolve(state, false, -67843);
                               _verify_state_release(state);
                           });
            _verify_state_release(state); /* owner */
            if (out_osstatus) *out_osstatus = 0;
            return 1;
        }
        _verify_state_release(state); /* owner */
        if (out_accepted) *out_accepted = accepted;
        if (out_osstatus) *out_osstatus = status;
        return accepted ? 0 : -1;
    }

    /* Mandatory real X.509 SecTrustEvaluateWithError against /etc/ssl/cert.pem */
    void *cferr = NULL;
    bool ok = g_api.SecTrustEvaluateWithError(trust, &cferr);
    int32_t code = 0;
    if (!ok) {
        code = (cferr && g_api.CFErrorGetCode) ? (int32_t)g_api.CFErrorGetCode(cferr) : -67843;
    }
    if (cferr) g_api.CFRelease(cferr);
    g_api.CFRelease(trust);
    if (!ok) {
        if (out_osstatus) *out_osstatus = code;
        return -1;
    }
    if (out_accepted) *out_accepted = true;
    return 0;
}

int _nw_tls_verify_peer_ssl(void *ssl_void, bool is_server, const char *hostname,
    sec_protocol_options_t sec_opts, dispatch_queue_t callback_queue,
    sec_protocol_metadata_t *out_meta, int32_t *out_osstatus) {
    dispatch_semaphore_t sem = dispatch_semaphore_create(0);
    __block bool late_accepted = false;
    __block int32_t late_status = 0;
    nw_tls_verify_result_t cb = ^(bool accepted, int32_t osstatus) {
        late_accepted = accepted;
        late_status = osstatus;
        dispatch_semaphore_signal(sem);
    };
    bool accepted = false;
    int r = _nw_tls_verify_peer_begin(ssl_void, is_server, hostname, sec_opts, callback_queue,
                                      out_meta, out_osstatus, &accepted, cb);
    if (r == 1) {
        dispatch_semaphore_wait(sem, DISPATCH_TIME_FOREVER);
        dispatch_release(sem);
        if (!late_accepted) {
            if (out_osstatus) *out_osstatus = late_status ? late_status : -67843;
            return -1;
        }
        return 0;
    }
    dispatch_release(sem);
    return (r == 0 && accepted) ? 0 : -1;
}

static int _verify_peer_with_sectrust(nw_tls_session_t *sess, int32_t *out_osstatus) {
    return _nw_tls_verify_peer_ssl(sess->ssl, sess->is_server, sess->hostname,
        sess->tls_opts ? sess->tls_opts->sec_opts : NULL, NULL,
        &sess->sec_meta, out_osstatus);
}

nw_tls_session_t *_nw_tls_client_create(int fd, const char *hostname,
    nw_protocol_options_t tls_opts, int32_t *out_sec_err) {
    if (_nw_tls_load_libs() != 0) {
        if (out_sec_err) *out_sec_err = -26276;
        return NULL;
    }
    nw_tls_session_t *s = calloc(1, sizeof(*s));
    if (!s) return NULL;
    s->is_server = false;
    s->tls_opts = tls_opts ? (nw_protocol_options_t)nw_retain(tls_opts) : NULL;

    nw_sec_opts_info_t info;
    _nw_tls_extract_sec_opts(tls_opts ? tls_opts->sec_opts : NULL, &info);

    const char *sni = (info.server_name && info.server_name[0]) ? info.server_name : hostname;
    if (sni && sni[0]) s->hostname = strdup(sni);

    s->ctx = SSL_CTX_new(TLS_client_method());
    if (!s->ctx) { _nw_tls_destroy(s); return NULL; }

    /* OpenSSL transport only; X.509 trust is ALWAYS enforced via SecTrustEvaluateWithError */
    SSL_CTX_set_verify(s->ctx, SSL_VERIFY_NONE, NULL);
    SSL_CTX_set_min_proto_version(s->ctx, info.min_version ? info.min_version : TLS1_2_VERSION);
    SSL_CTX_set_max_proto_version(s->ctx, info.max_version ? info.max_version : TLS1_3_VERSION);
    SSL_CTX_set1_groups_list(s->ctx, "X25519:P-256:P-384");

    /* Client mTLS identity if configured */
    if (_nw_tls_configure_ssl_ctx_identity(s->ctx, &info, NULL, NULL) < 0) {
        if (out_sec_err) *out_sec_err = -9800;
        _nw_tls_destroy(s);
        return NULL;
    }

    /* ALPN */
    if (info.alpn && info.alpn[0]) {
        s->alpn_wire_len = _encode_alpn_wire(info.alpn, s->alpn_wire, sizeof(s->alpn_wire));
        if (s->alpn_wire_len > 0) {
            SSL_CTX_set_alpn_protos(s->ctx, s->alpn_wire, (unsigned int)s->alpn_wire_len);
        }
    }

    /* Session resumption cache */
    SSL_CTX_set_session_cache_mode(s->ctx, SSL_SESS_CACHE_CLIENT | SSL_SESS_CACHE_NO_INTERNAL);
    SSL_CTX_sess_set_new_cb(s->ctx, _client_new_session_cb);

    s->ssl = SSL_new(s->ctx);
    if (!s->ssl) { _nw_tls_destroy(s); return NULL; }
    SSL_set_ex_data(s->ssl, 0, s);

    if (s->hostname) {
        SSL_set_tlsext_host_name(s->ssl, s->hostname);
        char ckey[256];
        snprintf(ckey, sizeof(ckey), "%s|%s", s->hostname, info.alpn ? info.alpn : "");
        s->cache_key = strdup(ckey);
        SSL_SESSION *cached = _tls_cache_lookup(s->cache_key);
        if (cached) {
            SSL_set_session(s->ssl, cached);
            SSL_SESSION_free(cached);
        }
    }

    /* Request OCSP stapling */
    SSL_set_tlsext_status_type(s->ssl, TLSEXT_STATUSTYPE_ocsp);

    SSL_set_fd(s->ssl, fd);
    return s;
}

nw_tls_session_t *_nw_tls_server_create(int fd, nw_protocol_options_t tls_opts,
    const char *cert_pem_path, const char *key_pem_path, int32_t *out_sec_err) {
    if (_nw_tls_load_libs() != 0) {
        if (out_sec_err) *out_sec_err = -26276;
        return NULL;
    }
    pthread_once(&g_ticket_key_once, _init_server_ticket_key);

    nw_tls_session_t *s = calloc(1, sizeof(*s));
    if (!s) return NULL;
    s->is_server = true;
    s->tls_opts = tls_opts ? (nw_protocol_options_t)nw_retain(tls_opts) : NULL;

    nw_sec_opts_info_t info;
    _nw_tls_extract_sec_opts(tls_opts ? tls_opts->sec_opts : NULL, &info);
    s->peer_auth_required = info.peer_auth_required;

    s->ctx = SSL_CTX_new(TLS_server_method());
    if (!s->ctx) { _nw_tls_destroy(s); return NULL; }

    SSL_CTX_set_min_proto_version(s->ctx, info.min_version ? info.min_version : TLS1_2_VERSION);
    SSL_CTX_set_max_proto_version(s->ctx, info.max_version ? info.max_version : TLS1_3_VERSION);
    SSL_CTX_set1_groups_list(s->ctx, "X25519:P-256:P-384");

    /* Shared process-wide ticket keys for stateless TLS 1.3 resumption across accepted connections */
    static const unsigned char sid_ctx[] = "EdenOS-NW-TLS";
    SSL_CTX_set_session_id_context(s->ctx, sid_ctx, (unsigned int)sizeof(sid_ctx) - 1);
    SSL_CTX_set_session_cache_mode(s->ctx, SSL_SESS_CACHE_SERVER | SSL_SESS_CACHE_NO_INTERNAL);
    SSL_CTX_set_tlsext_ticket_keys(s->ctx, g_server_ticket_key, sizeof(g_server_ticket_key));
    SSL_CTX_set_num_tickets(s->ctx, 2);

    if (_nw_tls_configure_ssl_ctx_identity(s->ctx, &info, cert_pem_path, key_pem_path) != 0) {
        if (out_sec_err) *out_sec_err = -9800;
        _nw_tls_destroy(s);
        return NULL;
    }

    if (info.alpn && info.alpn[0]) {
        s->alpn_wire_len = _encode_alpn_wire(info.alpn, s->alpn_wire, sizeof(s->alpn_wire));
        if (s->alpn_wire_len > 0) {
            SSL_CTX_set_alpn_select_cb(s->ctx, _server_alpn_select_cb, s);
        }
    }

    if (s->peer_auth_required) {
        SSL_CTX_set_verify(s->ctx, SSL_VERIFY_PEER | SSL_VERIFY_FAIL_IF_NO_PEER_CERT, _mtls_defer_verify_cb);
    }

    s->ssl = SSL_new(s->ctx);
    if (!s->ssl) { _nw_tls_destroy(s); return NULL; }
    SSL_set_fd(s->ssl, fd);
    return s;
}

int _nw_tls_handshake_step(nw_tls_session_t *sess, int32_t *out_err, nw_error_domain_t *out_domain) {
    if (!sess || !sess->ssl) {
        if (out_domain) *out_domain = nw_error_domain_tls;
        if (out_err) *out_err = -9800;
        return -1;
    }
    int r = sess->is_server ? SSL_accept(sess->ssl) : SSL_connect(sess->ssl);
    if (r == 1) {
        if (!sess->verified) {
            if (!sess->is_server || sess->peer_auth_required) {
                int32_t sec_err = 0;
                if (_verify_peer_with_sectrust(sess, &sec_err) != 0) {
                    SSL_shutdown(sess->ssl);
                    if (out_domain) *out_domain = nw_error_domain_tls;
                    if (out_err) *out_err = sec_err;
                    return -1;
                }
            } else {
                _populate_sec_metadata(sess, NULL);
            }
            sess->verified = true;
        }
        return 0;
    }
    int se = SSL_get_error(sess->ssl, r);
    if (se == SSL_ERROR_WANT_READ) return 1;
    if (se == SSL_ERROR_WANT_WRITE) return 2;
    if (out_domain) *out_domain = nw_error_domain_tls;
    if (out_err) *out_err = (se == SSL_ERROR_SYSCALL && errno) ? errno : -9800;
    if (se == SSL_ERROR_SYSCALL && errno && out_domain) *out_domain = nw_error_domain_posix;
    return -1;
}

ssize_t _nw_tls_read(nw_tls_session_t *sess, void *buf, size_t len) {
    if (!sess || !sess->ssl) return -1;
    if (len > 0x40000000u) len = 0x40000000u;
    ERR_clear_error();
    int r = SSL_read(sess->ssl, buf, (int)len);
    if (r > 0) return (ssize_t)r;
    int se = SSL_get_error(sess->ssl, r);
    if (se == SSL_ERROR_ZERO_RETURN) return 0;
    if (se == SSL_ERROR_WANT_READ) return -2;
    if (se == SSL_ERROR_WANT_WRITE) return -3;
    return -1;
}

ssize_t _nw_tls_write(nw_tls_session_t *sess, const void *buf, size_t len) {
    if (!sess || !sess->ssl) return -1;
    if (len > 0x40000000u) len = 0x40000000u;
    ERR_clear_error();
    int r = SSL_write(sess->ssl, buf, (int)len);
    if (r > 0) return (ssize_t)r;
    int se = SSL_get_error(sess->ssl, r);
    if (se == SSL_ERROR_WANT_READ) return -2;
    if (se == SSL_ERROR_WANT_WRITE) return -3;
    return -1;
}

uint16_t _nw_tls_get_version(nw_tls_session_t *sess) {
    return (sess && sess->ssl) ? (uint16_t)SSL_version(sess->ssl) : 0;
}

uint16_t _nw_tls_get_cipher(nw_tls_session_t *sess) {
    if (!sess || !sess->ssl) return 0;
    const SSL_CIPHER *c = SSL_get_current_cipher(sess->ssl);
    return c ? SSL_CIPHER_get_protocol_id(c) : 0;
}

bool _nw_tls_is_session_resumed(nw_tls_session_t *sess) {
    return (sess && sess->ssl) ? (SSL_session_reused(sess->ssl) == 1) : false;
}

sec_protocol_metadata_t _nw_tls_copy_sec_metadata(nw_tls_session_t *sess) {
    if (!sess || !sess->sec_meta) return NULL;
    return g_api.sec_retain ? (sec_protocol_metadata_t)g_api.sec_retain(sess->sec_meta) : sess->sec_meta;
}

sec_protocol_metadata_t _nw_tls_retain_sec_metadata(sec_protocol_metadata_t meta) {
    if (!meta) return NULL;
    return g_api.sec_retain ? (sec_protocol_metadata_t)g_api.sec_retain(meta) : meta;
}

void _nw_tls_release_sec_metadata(sec_protocol_metadata_t meta) {
    if (meta && g_api.sec_release) g_api.sec_release(meta);
}

void _nw_tls_destroy(nw_tls_session_t *sess) {
    if (!sess) return;
    if (sess->ssl) {
        SSL_set_ex_data(sess->ssl, 0, NULL);
        SSL_shutdown(sess->ssl);
        SSL_free(sess->ssl);
    }
    if (sess->ctx) SSL_CTX_free(sess->ctx);
    if (sess->sec_meta && g_api.sec_release) g_api.sec_release(sess->sec_meta);
    nw_release(sess->tls_opts);
    free(sess->hostname);
    free(sess->cache_key);
    free(sess);
}

/* ---- Exact SecTrust OSStatus -> NSURLErrorServerCertificate* mapping ---- */

int32_t _eden_sec_status_to_nsurl_error(int32_t osstatus) {
    switch (osstatus) {
    case -67818: /* errSecCertificateExpired */
        return -1201; /* NSURLErrorServerCertificateHasBadDate */
    case -67819: /* errSecCertificateNotValidYet */
        return -1204; /* NSURLErrorServerCertificateNotYetValid */
    case -67843: /* errSecNotTrusted */
    case -25318: /* errSecCreateChainFailed */
        return -1203; /* NSURLErrorServerCertificateHasUnknownRoot */
    case -67602: /* errSecHostNameMismatch */
    default:
        return -1202; /* NSURLErrorServerCertificateUntrusted */
    }
}

/* ---- Shared blocking HTTP/1.1 + HTTPS (TLS 1.2/1.3 + SecTrust) engine ---- */

static int _connect_timeout(const char *host, uint16_t port, int timeout_ms, int32_t *out_dns, int32_t *out_errno) {
    struct addrinfo hints = {0}, *res = NULL;
    hints.ai_socktype = SOCK_STREAM;
    hints.ai_family = AF_UNSPEC;
    char pstr[16];
    snprintf(pstr, sizeof(pstr), "%u", (unsigned)port);
    int gai = getaddrinfo(host, pstr, &hints, &res);
    if (gai != 0 || !res) {
        if (out_dns) *out_dns = gai;
        return -1;
    }
    int fd = -1;
    int last_err = ECONNREFUSED;
    for (struct addrinfo *ai = res; ai; ai = ai->ai_next) {
        fd = socket(ai->ai_family, ai->ai_socktype, ai->ai_protocol);
        if (fd < 0) { last_err = errno; continue; }
        int fl = fcntl(fd, F_GETFL, 0);
        fcntl(fd, F_SETFL, fl | O_NONBLOCK);
        int rc = connect(fd, ai->ai_addr, ai->ai_addrlen);
        if (rc == 0) break;
        if (errno == EINPROGRESS) {
            struct pollfd pfd = { .fd = fd, .events = POLLOUT };
            int pr = poll(&pfd, 1, timeout_ms);
            if (pr > 0) {
                int soerr = 0;
                socklen_t slen = sizeof(soerr);
                if (getsockopt(fd, SOL_SOCKET, SO_ERROR, &soerr, &slen) == 0 && soerr == 0) break;
                last_err = soerr ? soerr : ECONNREFUSED;
            } else {
                last_err = (pr == 0) ? ETIMEDOUT : errno;
            }
        } else {
            last_err = errno;
        }
        close(fd);
        fd = -1;
    }
    freeaddrinfo(res);
    if (fd < 0 && out_errno) *out_errno = last_err;
    return fd;
}

static int _dechunk_body(uint8_t *buf, size_t len, uint8_t **out_buf, size_t *out_len,
                         int *out_complete) {
    if (out_buf) *out_buf = NULL;
    if (out_len) *out_len = 0;
    if (out_complete) *out_complete = 0;
    if (len == (size_t)-1) return -1;
    uint8_t *dst = malloc(len + 1);
    if (!dst) return -1;
    size_t pos = 0, w = 0;
    int complete = 0;
    while (pos < len) {
        size_t line_end = pos;
        while (line_end + 1 < len && !(buf[line_end] == '\r' && buf[line_end + 1] == '\n'))
            line_end++;
        if (line_end + 1 >= len) break;
        size_t i = pos;
        while (i < line_end && (buf[i] == ' ' || buf[i] == '\t')) i++;
        uint64_t csz = 0;
        int digits = 0;
        while (i < line_end) {
            unsigned v;
            if (buf[i] >= '0' && buf[i] <= '9') v = (unsigned)(buf[i] - '0');
            else if (buf[i] >= 'a' && buf[i] <= 'f') v = (unsigned)(buf[i] - 'a' + 10);
            else if (buf[i] >= 'A' && buf[i] <= 'F') v = (unsigned)(buf[i] - 'A' + 10);
            else break;
            if (csz > (UINT64_MAX - v) / 16ULL) { free(dst); return -1; }
            csz = csz * 16ULL + v;
            digits++;
            i++;
        }
        while (i < line_end && (buf[i] == ' ' || buf[i] == '\t')) i++;
        if (!digits || (i < line_end && buf[i] != ';')) break;
        pos = line_end + 2;
        if (csz == 0) {
            for (;;) {
                if (pos + 2 > len) break;
                if (buf[pos] == '\r' && buf[pos + 1] == '\n') {
                    pos += 2;
                    complete = 1;
                    break;
                }
                size_t trailer_end = pos;
                while (trailer_end + 1 < len &&
                       !(buf[trailer_end] == '\r' && buf[trailer_end + 1] == '\n'))
                    trailer_end++;
                if (trailer_end + 1 >= len) break;
                pos = trailer_end + 2;
            }
            break;
        }
        if (csz > (uint64_t)(len - pos)) break;
        memcpy(dst + w, buf + pos, (size_t)csz);
        w += (size_t)csz;
        pos += (size_t)csz;
        if (pos + 2 > len || buf[pos] != '\r' || buf[pos + 1] != '\n') break;
        pos += 2;
    }
    if (!complete) {
        free(dst);
        return -1;
    }
    dst[w] = 0;
    if (out_buf) *out_buf = dst;
    if (out_len) *out_len = w;
    if (out_complete) *out_complete = complete;
    return 0;
}

static int _https_find_header_term(const uint8_t *buf, size_t len, size_t from, size_t *sep) {
    if (len < 4 || from > len - 4) return 0;
    for (size_t i = from; i + 3 < len; i++) {
        if (buf[i] == '\r' && buf[i + 1] == '\n' && buf[i + 2] == '\r' && buf[i + 3] == '\n') {
            *sep = i;
            return 1;
        }
    }
    return 0;
}

static int _https_status_from_line(const uint8_t *buf, size_t len) {
    if (len < 12 || memcmp(buf, "HTTP/", 5) != 0) return -1;
    size_t i = 5;
    while (i < len && buf[i] != ' ') i++;
    while (i < len && buf[i] == ' ') i++;
    if (i + 3 > len) return -1;
    if (buf[i] < '0' || buf[i] > '9' || buf[i + 1] < '0' || buf[i + 1] > '9' ||
        buf[i + 2] < '0' || buf[i + 2] > '9')
        return -1;
    return (buf[i] - '0') * 100 + (buf[i + 1] - '0') * 10 + (buf[i + 2] - '0');
}

typedef struct {
    size_t pos;
    uint64_t rem;
    int state; /* 0 size line, 1 data, 2 data CRLF, 3 trailers, 4 done */
} eden_https_chunk_scan_t;

static int _https_chunked_complete(const uint8_t *buf, size_t len,
                                   eden_https_chunk_scan_t *st) {
    for (;;) {
        if (st->state == 4) return 1;
        if (st->state == 0) {
            size_t i = st->pos;
            while (i + 1 < len && !(buf[i] == '\r' && buf[i + 1] == '\n')) i++;
            if (i + 1 >= len) return 0;
            size_t j = st->pos;
            while (j < i && (buf[j] == ' ' || buf[j] == '\t')) j++;
            uint64_t sz = 0;
            int digits = 0;
            while (j < i) {
                unsigned v;
                if (buf[j] >= '0' && buf[j] <= '9') v = (unsigned)(buf[j] - '0');
                else if (buf[j] >= 'a' && buf[j] <= 'f') v = (unsigned)(buf[j] - 'a' + 10);
                else if (buf[j] >= 'A' && buf[j] <= 'F') v = (unsigned)(buf[j] - 'A' + 10);
                else break;
                if (sz > (UINT64_MAX - v) / 16ULL) return -1;
                sz = sz * 16ULL + v;
                digits++;
                j++;
            }
            if (!digits) return -1;
            st->pos = i + 2;
            if (sz == 0) {
                st->state = 3;
            } else {
                st->rem = sz;
                st->state = 1;
            }
        } else if (st->state == 1) {
            size_t avail = len - st->pos;
            size_t take = avail;
            if ((uint64_t)take > st->rem) take = (size_t)st->rem;
            st->pos += take;
            st->rem -= (uint64_t)take;
            if (st->rem != 0) return 0;
            st->state = 2;
        } else if (st->state == 2) {
            if (len - st->pos < 2) return 0;
            if (buf[st->pos] != '\r' || buf[st->pos + 1] != '\n') return -1;
            st->pos += 2;
            st->state = 0;
        } else if (st->state == 3) {
            if (len - st->pos < 2) return 0;
            if (buf[st->pos] == '\r' && buf[st->pos + 1] == '\n') {
                st->pos += 2;
                st->state = 4;
                return 1;
            }
            size_t i = st->pos;
            while (i + 1 < len && !(buf[i] == '\r' && buf[i + 1] == '\n')) i++;
            if (i + 1 >= len) return 0;
            st->pos = i + 2;
        }
    }
}

static int _https_headers_have_field(const char *headers, const char *name) {
    if (!headers || !name) return 0;
    size_t nlen = strlen(name);
    const char *p = headers;
    while (*p) {
        const char *eol = strstr(p, "\r\n");
        size_t llen = eol ? (size_t)(eol - p) : strlen(p);
        if (llen > nlen && strncasecmp(p, name, nlen) == 0 && p[nlen] == ':')
            return 1;
        if (!eol) break;
        p = eol + 2;
    }
    return 0;
}

static int _https_timeout_ms(double timeout_sec) {
    if (!(timeout_sec > 0.0)) return 15000;
    double ms = timeout_sec * 1000.0;
    if (!(ms < (double)INT_MAX)) return INT_MAX;
    if (ms < 1.0) return 1;
    return (int)ms;
}

static int _https_hdr_append(char **buf, size_t *len, size_t *cap, const char *fmt, ...) {
    va_list ap;
    va_start(ap, fmt);
    va_list ap2;
    va_copy(ap2, ap);
    int need = vsnprintf(NULL, 0, fmt, ap2);
    va_end(ap2);
    if (need < 0) {
        va_end(ap);
        return -1;
    }
    size_t n = (size_t)need;
    if (*len + n + 1 > *cap) {
        size_t ncap = *cap ? *cap : 256;
        while (ncap < *len + n + 1) ncap *= 2;
        char *nb = (char *)realloc(*buf, ncap);
        if (!nb) {
            va_end(ap);
            return -1;
        }
        *buf = nb;
        *cap = ncap;
    }
    vsnprintf(*buf + *len, *cap - *len, fmt, ap);
    va_end(ap);
    *len += n;
    return 0;
}

static int _https_find_header(const char *headers, const char *name,
                              const char **value, size_t *value_len) {
    if (!headers || !name) return 0;
    size_t nlen = strlen(name);
    const char *p = headers;
    while (*p) {
        const char *eol = strstr(p, "\r\n");
        size_t llen = eol ? (size_t)(eol - p) : strlen(p);
        if (llen > nlen && strncasecmp(p, name, nlen) == 0 && p[nlen] == ':') {
            const char *v = p + nlen + 1;
            while (v < p + llen && (*v == ' ' || *v == '\t')) v++;
            if (value) *value = v;
            if (value_len) *value_len = (size_t)((p + llen) - v);
            return 1;
        }
        if (!eol) break;
        p = eol + 2;
    }
    return 0;
}

static int _https_parse_u64_value(const char *s, size_t len, uint64_t *out) {
    if (!s || !out) return 0;
    size_t i = 0;
    while (i < len && (s[i] == ' ' || s[i] == '\t')) i++;
    if (i == len) return 0;
    uint64_t v = 0;
    size_t digits = 0;
    for (; i < len; i++) {
        if (s[i] == ' ' || s[i] == '\t') continue;
        if (s[i] < '0' || s[i] > '9') return 0;
        unsigned d = (unsigned)(s[i] - '0');
        if (v > (UINT64_MAX - d) / 10ULL) return 0;
        v = v * 10ULL + d;
        digits++;
    }
    if (!digits) return 0;
    *out = v;
    return 1;
}

static int _https_header_u64(const char *headers, const char *name, uint64_t *out) {
    const char *v = NULL;
    size_t vlen = 0;
    if (!_https_find_header(headers, name, &v, &vlen)) return 0;
    return _https_parse_u64_value(v, vlen, out);
}

static int _https_encoding_supported(const char *tok, size_t len) {
    while (len > 0 && (*tok == ' ' || *tok == '\t')) {
        tok++;
        len--;
    }
    while (len > 0 && (tok[len - 1] == ' ' || tok[len - 1] == '\t')) len--;
    size_t name_len = 0;
    while (name_len < len && tok[name_len] != ';') name_len++;
    while (name_len > 0 && (tok[name_len - 1] == ' ' || tok[name_len - 1] == '\t')) name_len--;
    return (name_len == 4 && strncasecmp(tok, "gzip", 4) == 0) ||
           (name_len == 6 && strncasecmp(tok, "x-gzip", 6) == 0) ||
           (name_len == 7 && strncasecmp(tok, "deflate", 7) == 0) ||
           (name_len == 8 && strncasecmp(tok, "identity", 8) == 0);
}

static int _https_append_extra_headers(char **buf, size_t *len, size_t *cap,
                                       const char *headers) {
    if (!headers || !headers[0]) return 0;
    int err = 0;
    const char *p = headers;
    while (*p) {
        const char *eol = strstr(p, "\r\n");
        size_t llen = eol ? (size_t)(eol - p) : strlen(p);
        if (llen > 0) {
            const char *colon = (const char *)memchr(p, ':', llen);
            if (colon && (size_t)(colon - p) == 15 && strncasecmp(p, "Accept-Encoding", 15) == 0) {
                const char *v = colon + 1;
                size_t vlen = (size_t)((p + llen) - v);
                char filtered[512];
                size_t flen = 0;
                size_t i = 0;
                while (i < vlen) {
                    while (i < vlen && (v[i] == ' ' || v[i] == '\t' || v[i] == ',')) i++;
                    size_t start = i;
                    while (i < vlen && v[i] != ',') i++;
                    size_t end = i;
                    while (start < end && (v[start] == ' ' || v[start] == '\t')) start++;
                    while (end > start && (v[end - 1] == ' ' || v[end - 1] == '\t')) end--;
                    if (end > start && _https_encoding_supported(v + start, end - start)) {
                        if (flen && flen + 2 < sizeof(filtered)) {
                            filtered[flen++] = ',';
                            filtered[flen++] = ' ';
                        }
                        size_t tlen = end - start;
                        if (flen + tlen < sizeof(filtered)) {
                            memcpy(filtered + flen, v + start, tlen);
                            flen += tlen;
                        }
                    }
                    if (i < vlen && v[i] == ',') i++;
                }
                filtered[flen] = 0;
                if (flen)
                    err |= _https_hdr_append(buf, len, cap, "Accept-Encoding: %s\r\n", filtered);
            } else {
                err |= _https_hdr_append(buf, len, cap, "%.*s\r\n", (int)llen, p);
            }
        }
        if (!eol) break;
        p = eol + 2;
    }
    return err ? -1 : 0;
}

typedef struct {
    void *handle;
    int (*inflate_init2)(z_stream *, int, const char *, int);
    int (*inflate_stream)(z_stream *, int);
    int (*inflate_end)(z_stream *);
    const char *(*zlib_version_str)(void);
} _https_zlib_api_t;

static _https_zlib_api_t g_https_zlib;
static pthread_once_t g_https_zlib_once = PTHREAD_ONCE_INIT;

static void _https_zlib_load_once(void) {
    const char *paths[] = {"/usr/lib/libz.1.dylib", "/usr/lib/libz.dylib", "libz.1.dylib",
                           "libz.dylib", NULL};
    for (int i = 0; paths[i] && !g_https_zlib.handle; i++)
        g_https_zlib.handle = dlopen(paths[i], RTLD_LAZY | RTLD_LOCAL);
    if (!g_https_zlib.handle) return;
    void *sym = NULL;
#define HTTPS_ZLIB_LOAD(field, name)                                                               \
    do {                                                                                           \
        sym = dlsym(g_https_zlib.handle, name);                                                    \
        if (sym) memcpy(&g_https_zlib.field, &sym, sizeof(sym));                                   \
    } while (0)
    HTTPS_ZLIB_LOAD(inflate_init2, "inflateInit2_");
    HTTPS_ZLIB_LOAD(inflate_stream, "inflate");
    HTTPS_ZLIB_LOAD(inflate_end, "inflateEnd");
    HTTPS_ZLIB_LOAD(zlib_version_str, "zlibVersion");
#undef HTTPS_ZLIB_LOAD
}

static int _https_inflate_attempt(const uint8_t *in, size_t inlen, int window_bits,
                                  uint8_t **out, size_t *out_len) {
    pthread_once(&g_https_zlib_once, _https_zlib_load_once);
    if (!g_https_zlib.inflate_init2 || !g_https_zlib.inflate_stream || !g_https_zlib.inflate_end)
        return -1;
    if (inlen > UINT_MAX) return -1;
    z_stream zs;
    memset(&zs, 0, sizeof(zs));
    zs.next_in = (Bytef *)in;
    zs.avail_in = (uInt)inlen;
    const char *ver = g_https_zlib.zlib_version_str ? g_https_zlib.zlib_version_str() : ZLIB_VERSION;
    if (g_https_zlib.inflate_init2(&zs, window_bits, ver, (int)sizeof(z_stream)) != Z_OK)
        return -1;
    size_t cap = (inlen <= (SIZE_MAX - 1024) / 2) ? inlen * 2 + 1024 : 0;
    if (cap < 1024) cap = 1024;
    uint8_t *buf = (uint8_t *)malloc(cap);
    if (!buf) {
        g_https_zlib.inflate_end(&zs);
        return -1;
    }
    size_t total = 0;
    int ok = 0;
    for (;;) {
        if (total + 1 >= cap) {
            if (cap > SIZE_MAX / 2) break;
            size_t ncap = cap * 2;
            uint8_t *nb = (uint8_t *)realloc(buf, ncap);
            if (!nb) break;
            buf = nb;
            cap = ncap;
        }
        size_t room = cap - total;
        uInt avail_out = room > UINT_MAX ? UINT_MAX : (uInt)room;
        zs.next_out = buf + total;
        zs.avail_out = avail_out;
        uInt avail_in_before = zs.avail_in;
        int r = g_https_zlib.inflate_stream(&zs, Z_NO_FLUSH);
        size_t produced = (size_t)avail_out - (size_t)zs.avail_out;
        total += produced;
        if (r == Z_STREAM_END) {
            ok = 1;
            break;
        }
        if (r != Z_OK) break;
        if (produced == 0 && zs.avail_in == avail_in_before) break;
        if (zs.avail_in == 0 && zs.avail_out != 0) break;
    }
    g_https_zlib.inflate_end(&zs);
    if (!ok) {
        free(buf);
        return -1;
    }
    uint8_t *nb = (uint8_t *)realloc(buf, total + 1);
    if (!nb) {
        free(buf);
        return -1;
    }
    nb[total] = 0;
    *out = nb;
    *out_len = total;
    return 0;
}

static int _https_decode_content_encoding(eden_https_result_t *out) {
    const char *val = NULL;
    size_t vlen = 0;
    if (!_https_find_header(out->raw_headers, "Content-Encoding", &val, &vlen)) return 0;
    if (vlen == 0) return 0;
    if (vlen >= 512) {
        out->url_error = -1015;
        return -1;
    }
    char enc[512];
    memcpy(enc, val, vlen);
    enc[vlen] = 0;
    char *tokens[16];
    int ntok = 0;
    char *p = enc;
    while (*p && ntok < 16) {
        while (*p == ' ' || *p == '\t' || *p == ',') p++;
        if (!*p) break;
        tokens[ntok++] = p;
        while (*p && *p != ',') p++;
        if (*p == ',') *p++ = 0;
    }
    for (int i = ntok - 1; i >= 0; i--) {
        char *tok = tokens[i];
        while (*tok == ' ' || *tok == '\t') tok++;
        char *semi = strchr(tok, ';');
        if (semi) *semi = 0;
        size_t tlen = strlen(tok);
        while (tlen > 0 && (tok[tlen - 1] == ' ' || tok[tlen - 1] == '\t')) tok[--tlen] = 0;
        if (!tok[0] || strcasecmp(tok, "identity") == 0) continue;
        uint8_t *decoded = NULL;
        size_t decoded_len = 0;
        int rc = -1;
        if (strcasecmp(tok, "gzip") == 0 || strcasecmp(tok, "x-gzip") == 0)
            rc = _https_inflate_attempt(out->body, out->body_len, 16 + MAX_WBITS, &decoded,
                                        &decoded_len);
        else if (strcasecmp(tok, "deflate") == 0) {
            rc = _https_inflate_attempt(out->body, out->body_len, MAX_WBITS, &decoded,
                                        &decoded_len);
            if (rc != 0)
                rc = _https_inflate_attempt(out->body, out->body_len, -MAX_WBITS, &decoded,
                                            &decoded_len);
        }
        if (rc != 0) {
            out->url_error = -1015;
            return -1;
        }
        free(out->body);
        out->body = decoded;
        out->body_len = decoded_len;
    }
    return 0;
}

static int _https_write_all(int fd, nw_tls_session_t *tls, const void *buf, size_t len,
                            int timeout_ms, eden_https_result_t *out) {
    const uint8_t *p = (const uint8_t *)buf;
    size_t sent = 0;
    while (sent < len) {
        ssize_t n;
        if (tls) {
            n = _nw_tls_write(tls, p + sent, len - sent);
            if (n == -2 || n == -3) {
                struct pollfd pfd = { .fd = fd, .events = (short)(n == -2 ? POLLIN : POLLOUT) };
                int pr = poll(&pfd, 1, timeout_ms);
                if (pr <= 0) {
                    out->posix_errno = (pr == 0) ? ETIMEDOUT : errno;
                    return -1;
                }
                continue;
            }
        } else {
            n = send(fd, p + sent, len - sent, 0);
            if (n < 0 && (errno == EAGAIN || errno == EWOULDBLOCK)) {
                struct pollfd pfd = { .fd = fd, .events = POLLOUT };
                int pr = poll(&pfd, 1, timeout_ms);
                if (pr <= 0) {
                    out->posix_errno = (pr == 0) ? ETIMEDOUT : errno;
                    return -1;
                }
                continue;
            }
        }
        if (n <= 0) {
            out->posix_errno = errno ? errno : EIO;
            return -1;
        }
        sent += (size_t)n;
    }
    return 0;
}

static int _eden_https_perform_common(const char *method, const char *host, uint16_t port,
    const char *path_and_query, const char *extra_headers,
    const uint8_t *req_body, size_t req_body_len,
    eden_https_body_read_t read_body, void *body_ctx, bool stream_body,
    bool has_content_length, uint64_t content_length,
    bool use_tls, double timeout_sec, eden_https_result_t *out) {
    memset(out, 0, sizeof(*out));
    int timeout_ms = _https_timeout_ms(timeout_sec);
    int fd = _connect_timeout(host, port, timeout_ms, &out->dns_err, &out->posix_errno);
    if (fd < 0) return -1;

    nw_tls_session_t *tls = NULL;
    if (use_tls) {
        int32_t sec_err = 0;
        tls = _nw_tls_client_create(fd, host, NULL, &sec_err);
        if (!tls) {
            out->tls_osstatus = sec_err ? sec_err : -9800;
            close(fd);
            return -1;
        }
        for (;;) {
            int32_t err = 0;
            nw_error_domain_t dom = nw_error_domain_tls;
            int step = _nw_tls_handshake_step(tls, &err, &dom);
            if (step == 0) break;
            if (step < 0) {
                if (dom == nw_error_domain_posix) out->posix_errno = err;
                else out->tls_osstatus = err ? err : -9800;
                _nw_tls_destroy(tls);
                close(fd);
                return -1;
            }
            struct pollfd pfd = { .fd = fd, .events = (short)(step == 1 ? POLLIN : POLLOUT) };
            int pr = poll(&pfd, 1, timeout_ms);
            if (pr <= 0) {
                out->posix_errno = (pr == 0) ? ETIMEDOUT : errno;
                _nw_tls_destroy(tls);
                close(fd);
                return -1;
            }
        }
        out->tls_version = _nw_tls_get_version(tls);
    }

    bool send_content_length = false;
    uint64_t declared_length = 0;
    bool chunked = false;
    if (stream_body) {
        if (has_content_length) {
            send_content_length = true;
            declared_length = content_length;
        } else {
            chunked = true;
        }
    } else if (req_body && req_body_len > 0) {
        send_content_length = true;
        declared_length = (uint64_t)req_body_len;
    }

    const char *m = (method && method[0]) ? method : "GET";
    const char *p = (path_and_query && path_and_query[0]) ? path_and_query : "/";
    bool default_port = (use_tls && port == 443) || (!use_tls && port == 80);
    char *hdr = NULL;
    size_t hlen = 0, hcap = 0;
    int hdr_err = 0;
    hdr_err |= _https_hdr_append(&hdr, &hlen, &hcap, "%s %s HTTP/1.1\r\n", m, p);
    if (default_port)
        hdr_err |= _https_hdr_append(&hdr, &hlen, &hcap, "Host: %s\r\nConnection: close\r\n", host);
    else
        hdr_err |= _https_hdr_append(&hdr, &hlen, &hcap, "Host: %s:%u\r\nConnection: close\r\n",
                                     host, (unsigned)port);
    if (!_https_headers_have_field(extra_headers, "User-Agent"))
        hdr_err |= _https_hdr_append(&hdr, &hlen, &hcap, "User-Agent: EdenOS-CFNetwork/1.0\r\n");
    if (send_content_length)
        hdr_err |= _https_hdr_append(&hdr, &hlen, &hcap, "Content-Length: %llu\r\n",
                                     (unsigned long long)declared_length);
    else if (chunked)
        hdr_err |= _https_hdr_append(&hdr, &hlen, &hcap, "Transfer-Encoding: chunked\r\n");
    if (extra_headers && extra_headers[0])
        hdr_err |= _https_append_extra_headers(&hdr, &hlen, &hcap, extra_headers);
    hdr_err |= _https_hdr_append(&hdr, &hlen, &hcap, "\r\n");
    if (hdr_err != 0 || !hdr) {
        free(hdr);
        if (tls) _nw_tls_destroy(tls);
        close(fd);
        out->posix_errno = ENOMEM;
        return -1;
    }

    int io_rc = _https_write_all(fd, tls, hdr, hlen, timeout_ms, out);
    free(hdr);
    if (io_rc != 0) {
        if (tls) _nw_tls_destroy(tls);
        close(fd);
        return -1;
    }
    if (!stream_body) {
        if (req_body && req_body_len > 0 &&
            _https_write_all(fd, tls, req_body, req_body_len, timeout_ms, out) != 0) {
            if (tls) _nw_tls_destroy(tls);
            close(fd);
            return -1;
        }
    } else {
        uint8_t *chunk = (uint8_t *)malloc(65536);
        if (!chunk) {
            if (tls) _nw_tls_destroy(tls);
            close(fd);
            out->posix_errno = ENOMEM;
            return -1;
        }
        uint64_t total = 0;
        int body_err = 0;
        for (;;) {
            size_t got = 0;
            if (!read_body || read_body(body_ctx, chunk, 65536, &got) != 0 || got > 65536) {
                body_err = 1;
                break;
            }
            if (got == 0) break;
            if (send_content_length && (got > declared_length || total > declared_length - got)) {
                body_err = 1;
                break;
            }
            if (chunked) {
                char prefix[32];
                int pn = snprintf(prefix, sizeof(prefix), "%zx\r\n", got);
                if (pn <= 0 ||
                    _https_write_all(fd, tls, prefix, (size_t)pn, timeout_ms, out) != 0 ||
                    _https_write_all(fd, tls, chunk, got, timeout_ms, out) != 0 ||
                    _https_write_all(fd, tls, "\r\n", 2, timeout_ms, out) != 0) {
                    body_err = 1;
                    break;
                }
            } else if (_https_write_all(fd, tls, chunk, got, timeout_ms, out) != 0) {
                body_err = 1;
                break;
            }
            total += got;
        }
        free(chunk);
        if (!body_err && send_content_length && total != declared_length) body_err = 1;
        if (!body_err && chunked &&
            _https_write_all(fd, tls, "0\r\n\r\n", 5, timeout_ms, out) != 0)
            body_err = 1;
        if (body_err) {
            if (out->posix_errno == 0) out->posix_errno = EIO;
            if (tls) _nw_tls_destroy(tls);
            close(fd);
            return -1;
        }
    }

    size_t cap = 16384, total = 0;
    uint8_t *resp = malloc(cap);
    if (!resp) {
        if (tls) _nw_tls_destroy(tls);
        close(fd);
        out->posix_errno = ENOMEM;
        return -1;
    }
    int read_error = 0;
    int read_timed_out = 0;
    int header_alloc_failed = 0;
    int final_headers = 0;
    int no_body = 0;
    int is_chunked = 0;
    int has_resp_content_length = 0;
    uint64_t resp_content_length = 0;
    size_t hdr_start = 0;
    size_t final_body_off = 0;
    int is_head = (method && strcasecmp(method, "HEAD") == 0);
    eden_https_chunk_scan_t chunk_scan;
    memset(&chunk_scan, 0, sizeof(chunk_scan));
    for (;;) {
        if (total + 8192 + 1 > cap) {
            if (cap > SIZE_MAX / 2) {
                read_error = 1;
                break;
            }
            cap *= 2;
            uint8_t *nr = realloc(resp, cap);
            if (!nr) {
                read_error = 1;
                break;
            }
            resp = nr;
        }
        ssize_t n;
        if (tls) {
            n = _nw_tls_read(tls, resp + total, 8192);
            if (n == -2 || n == -3) {
                struct pollfd pfd = { .fd = fd, .events = (short)(n == -2 ? POLLIN : POLLOUT) };
                int pr;
                do {
                    pr = poll(&pfd, 1, timeout_ms);
                } while (pr < 0 && errno == EINTR);
                if (pr == 0) {
                    read_timed_out = 1;
                    break;
                }
                if (pr < 0) {
                    read_error = 1;
                    break;
                }
                continue;
            }
            if (n < 0) {
                read_error = 1;
                break;
            }
        } else {
            n = recv(fd, resp + total, 8192, 0);
            if (n < 0 && errno == EINTR) continue;
            if (n < 0 && (errno == EAGAIN || errno == EWOULDBLOCK)) {
                struct pollfd pfd = { .fd = fd, .events = POLLIN };
                int pr;
                do {
                    pr = poll(&pfd, 1, timeout_ms);
                } while (pr < 0 && errno == EINTR);
                if (pr == 0) {
                    read_timed_out = 1;
                    break;
                }
                if (pr < 0) {
                    read_error = 1;
                    break;
                }
                continue;
            }
            if (n < 0) {
                read_error = 1;
                break;
            }
        }
        if (n == 0) break;
        total += (size_t)n;
        resp[total] = 0;
        if (!final_headers) {
            for (;;) {
                size_t sep = 0;
                if (!_https_find_header_term(resp, total, hdr_start, &sep)) break;
                size_t hdr_len = sep - hdr_start;
                int status = _https_status_from_line(resp + hdr_start, hdr_len);
                if (status >= 100 && status <= 199) {
                    hdr_start = sep + 4;
                    continue;
                }
                out->raw_headers = malloc(hdr_len + 1);
                if (!out->raw_headers) {
                    header_alloc_failed = 1;
                    break;
                }
                memcpy(out->raw_headers, resp + hdr_start, hdr_len);
                out->raw_headers[hdr_len] = 0;
                out->raw_headers_len = hdr_len;
                const char *eol = strstr(out->raw_headers, "\r\n");
                size_t sl_len = eol ? (size_t)(eol - out->raw_headers) : hdr_len;
                out->status_line = strndup(out->raw_headers, sl_len);
                const char *sp = out->status_line ? strchr(out->status_line, ' ') : NULL;
                out->status_code = sp ? atoi(sp + 1) : (status >= 0 ? status : 0);
                final_headers = 1;
                final_body_off = sep + 4;
                no_body = is_head || out->status_code == 204 || out->status_code == 304;
                if (!no_body) {
                    is_chunked =
                        (strcasestr(out->raw_headers, "Transfer-Encoding: chunked") != NULL ||
                         strcasestr(out->raw_headers, "Transfer-Encoding:chunked") != NULL);
                    if (!is_chunked)
                        has_resp_content_length = _https_header_u64(
                            out->raw_headers, "Content-Length", &resp_content_length);
                }
                break;
            }
            if (header_alloc_failed) break;
        }
        if (final_headers) {
            if (no_body) break;
            size_t body_have = total - final_body_off;
            if (is_chunked) {
                int cr = _https_chunked_complete(resp + final_body_off, body_have, &chunk_scan);
                if (cr > 0) break;
                if (cr < 0) {
                    read_error = 1;
                    break;
                }
            } else if (has_resp_content_length &&
                       (uint64_t)body_have >= resp_content_length) {
                break;
            }
        }
    }
    resp[total] = 0;
    if (tls) _nw_tls_destroy(tls);
    close(fd);
    if (header_alloc_failed) {
        free(resp);
        out->posix_errno = ENOMEM;
        return -1;
    }
    if (read_timed_out) {
        free(resp);
        out->posix_errno = ETIMEDOUT;
        out->url_error = -1001; /* NSURLErrorTimedOut */
        return -1;
    }
    if (!final_headers) {
        free(resp);
        out->posix_errno = read_error ? ECONNRESET : EPROTO;
        if (read_error) out->url_error = -1005; /* NSURLErrorNetworkConnectionLost */
        return -1;
    }

    uint8_t *bstart = resp + final_body_off;
    size_t blen = total - final_body_off;
    if (no_body) {
        blen = 0;
        is_chunked = 0;
        has_resp_content_length = 0;
    } else if (is_chunked) {
        int complete = 0;
        if (_dechunk_body(bstart, blen, &out->body, &out->body_len, &complete) != 0 ||
            !complete) {
            free(resp);
            out->posix_errno = ECONNRESET;
            out->url_error = -1005; /* NSURLErrorNetworkConnectionLost */
            return -1;
        }
    } else if (has_resp_content_length) {
        if ((uint64_t)blen < resp_content_length) {
            free(resp);
            out->posix_errno = ECONNRESET;
            out->url_error = -1005; /* NSURLErrorNetworkConnectionLost */
            return -1;
        }
        size_t copy_len =
            resp_content_length <= (uint64_t)SIZE_MAX ? (size_t)resp_content_length : blen;
        if (copy_len > blen) copy_len = blen;
        out->body = malloc(copy_len + 1);
        if (out->body) {
            memcpy(out->body, bstart, copy_len);
            out->body[copy_len] = 0;
            out->body_len = copy_len;
        }
    } else {
        out->body = malloc(blen + 1);
        if (out->body) {
            memcpy(out->body, bstart, blen);
            out->body[blen] = 0;
            out->body_len = blen;
        }
    }
    free(resp);
    if (!no_body && !out->body && (blen > 0 || has_resp_content_length || is_chunked)) {
        out->posix_errno = ENOMEM;
        return -1;
    }
    if (!no_body && _https_decode_content_encoding(out) != 0) return -1;
    return 0;
}
int _eden_https_perform(const char *method, const char *host, uint16_t port,
    const char *path_and_query, const char *extra_headers,
    const uint8_t *req_body, size_t req_body_len,
    bool use_tls, double timeout_sec, eden_https_result_t *out) {
    return _eden_https_perform_common(method, host, port, path_and_query, extra_headers,
        req_body, req_body_len, NULL, NULL, false, false, 0, use_tls, timeout_sec, out);
}

int _eden_https_perform_stream(const char *method, const char *host, uint16_t port,
    const char *path_and_query, const char *extra_headers,
    eden_https_body_read_t read_body, void *body_ctx,
    bool has_content_length, uint64_t content_length,
    bool use_tls, double timeout_sec, eden_https_result_t *out) {
    return _eden_https_perform_common(method, host, port, path_and_query, extra_headers,
        NULL, 0, read_body, body_ctx, true, has_content_length, content_length,
        use_tls, timeout_sec, out);
}

void _eden_https_result_free(eden_https_result_t *res) {
    if (!res) return;
    free(res->status_line);
    free(res->raw_headers);
    free(res->body);
    memset(res, 0, sizeof(*res));
}
