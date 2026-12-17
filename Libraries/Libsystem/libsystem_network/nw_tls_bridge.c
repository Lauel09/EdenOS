/* SPDX-License-Identifier: MPL-2.0 */
#include "nw_internal.h"
#include <stdlib.h>
#include <string.h>
#include <stdio.h>
#include <unistd.h>
#include <errno.h>
#include <fcntl.h>
#include <dlfcn.h>
#include <poll.h>
#include <netdb.h>
#include <sys/socket.h>
#include <netinet/in.h>
#include <netinet/tcp.h>

/* OpenSSL 3 ABI constants (stable across OpenSSL 3.x) */
#define EDEN_SSL_VERIFY_NONE 0x00
#define EDEN_SSL_ERROR_NONE 0
#define EDEN_SSL_ERROR_SSL 1
#define EDEN_SSL_ERROR_WANT_READ 2
#define EDEN_SSL_ERROR_WANT_WRITE 3
#define EDEN_SSL_ERROR_SYSCALL 5
#define EDEN_SSL_ERROR_ZERO_RETURN 6
#define EDEN_SSL_FILETYPE_PEM 1
#define EDEN_SSL_CTRL_SET_TLSEXT_HOSTNAME 55
#define EDEN_TLSEXT_NAMETYPE_host_name 0
#define EDEN_SSL_CTRL_SET_MIN_PROTO_VERSION 123
#define EDEN_SSL_CTRL_SET_MAX_PROTO_VERSION 124

typedef void OSSL_METHOD;
typedef void OSSL_CTX;
typedef void OSSL_SSL;
typedef void OSSL_X509;
typedef void OSSL_STACK;
typedef void OSSL_CIPHER;

typedef struct {
    void *ssl_handle;
    void *crypto_handle;
    void *cf_handle;
    void *sec_handle;

    const OSSL_METHOD *(*TLS_client_method)(void);
    const OSSL_METHOD *(*TLS_server_method)(void);
    OSSL_CTX *(*SSL_CTX_new)(const OSSL_METHOD *);
    void (*SSL_CTX_free)(OSSL_CTX *);
    long (*SSL_CTX_ctrl)(OSSL_CTX *, int, long, void *);
    void (*SSL_CTX_set_verify)(OSSL_CTX *, int, void *);
    int (*SSL_CTX_use_certificate_chain_file)(OSSL_CTX *, const char *);
    int (*SSL_CTX_use_PrivateKey_file)(OSSL_CTX *, const char *, int);
    int (*SSL_CTX_check_private_key)(const OSSL_CTX *);

    OSSL_SSL *(*SSL_new)(OSSL_CTX *);
    void (*SSL_free)(OSSL_SSL *);
    int (*SSL_set_fd)(OSSL_SSL *, int);
    long (*SSL_ctrl)(OSSL_SSL *, int, long, void *);
    int (*SSL_connect)(OSSL_SSL *);
    int (*SSL_accept)(OSSL_SSL *);
    int (*SSL_do_handshake)(OSSL_SSL *);
    int (*SSL_read)(OSSL_SSL *, void *, int);
    int (*SSL_write)(OSSL_SSL *, const void *, int);
    int (*SSL_shutdown)(OSSL_SSL *);
    int (*SSL_get_error)(const OSSL_SSL *, int);
    int (*SSL_version)(const OSSL_SSL *);
    const OSSL_CIPHER *(*SSL_get_current_cipher)(const OSSL_SSL *);
    uint16_t (*SSL_CIPHER_get_protocol_id)(const OSSL_CIPHER *);
    OSSL_X509 *(*SSL_get1_peer_certificate)(const OSSL_SSL *);
    OSSL_X509 *(*SSL_get_peer_certificate)(const OSSL_SSL *);
    OSSL_STACK *(*SSL_get_peer_cert_chain)(const OSSL_SSL *);
    void (*X509_free)(OSSL_X509 *);
    int (*i2d_X509)(const OSSL_X509 *, unsigned char **);
    int (*OPENSSL_sk_num)(const OSSL_STACK *);
    void *(*OPENSSL_sk_value)(const OSSL_STACK *, int);
    void (*CRYPTO_free)(void *, const char *, int);

    /* CoreFoundation */
    void *(*CFDataCreate)(void *, const uint8_t *, long);
    void *(*CFArrayCreateMutable)(void *, long, void *);
    void (*CFArrayAppendValue)(void *, const void *);
    void *(*CFStringCreateWithCString)(void *, const char *, uint32_t);
    long (*CFErrorGetCode)(void *);
    void (*CFRelease)(void *);
    void *kCFTypeArrayCallBacks_ptr;

    /* Security */
    void *(*SecCertificateCreateWithData)(void *, void *);
    void *(*SecPolicyCreateSSL)(uint8_t, void *);
    int32_t (*SecTrustCreateWithCertificates)(void *, void *, void **);
    bool (*SecTrustEvaluateWithError)(void *, void **);
    void *(*sec_trust_create)(void *);
    void (*sec_release)(void *);
    void (*_eden_sec_protocol_options_get_info)(sec_protocol_options_t, uint16_t *, uint16_t *,
        const char **, const char **, const char **, void **, void **, dispatch_queue_t *);
    sec_protocol_metadata_t (*_eden_sec_protocol_metadata_create)(uint16_t, uint16_t,
        const char *, const char *, void *);
} tls_api_t;

static tls_api_t g_api;
static pthread_once_t g_api_once = PTHREAD_ONCE_INIT;
static int g_api_ok = 0;

static void _tls_load_once(void) {
    g_api.crypto_handle = dlopen("/usr/local/lib/libcrypto.3.dylib", RTLD_LAZY | RTLD_GLOBAL);
    if (!g_api.crypto_handle)
        g_api.crypto_handle = dlopen("/opt/homebrew/opt/openssl@3/lib/libcrypto.3.dylib", RTLD_LAZY | RTLD_GLOBAL);
    g_api.ssl_handle = dlopen("/usr/local/lib/libssl.3.dylib", RTLD_LAZY | RTLD_LOCAL);
    if (!g_api.ssl_handle)
        g_api.ssl_handle = dlopen("/opt/homebrew/opt/openssl@3/lib/libssl.3.dylib", RTLD_LAZY | RTLD_LOCAL);
    g_api.cf_handle = dlopen("/System/Library/Frameworks/CoreFoundation.framework/Versions/A/CoreFoundation", RTLD_LAZY | RTLD_LOCAL);
    g_api.sec_handle = dlopen("/System/Library/Frameworks/Security.framework/Versions/A/Security", RTLD_LAZY | RTLD_LOCAL);

    if (!g_api.ssl_handle || !g_api.crypto_handle || !g_api.cf_handle || !g_api.sec_handle)
        return;

#define LOAD_SSL(name) g_api.name = dlsym(g_api.ssl_handle, #name)
#define LOAD_CRY(name) g_api.name = dlsym(g_api.crypto_handle, #name)
#define LOAD_CF(name)  g_api.name = dlsym(g_api.cf_handle, #name)
#define LOAD_SEC(name) g_api.name = dlsym(g_api.sec_handle, #name)

    LOAD_SSL(TLS_client_method);
    LOAD_SSL(TLS_server_method);
    LOAD_SSL(SSL_CTX_new);
    LOAD_SSL(SSL_CTX_free);
    LOAD_SSL(SSL_CTX_ctrl);
    LOAD_SSL(SSL_CTX_set_verify);
    LOAD_SSL(SSL_CTX_use_certificate_chain_file);
    LOAD_SSL(SSL_CTX_use_PrivateKey_file);
    LOAD_SSL(SSL_CTX_check_private_key);
    LOAD_SSL(SSL_new);
    LOAD_SSL(SSL_free);
    LOAD_SSL(SSL_set_fd);
    LOAD_SSL(SSL_ctrl);
    LOAD_SSL(SSL_connect);
    LOAD_SSL(SSL_accept);
    LOAD_SSL(SSL_do_handshake);
    LOAD_SSL(SSL_read);
    LOAD_SSL(SSL_write);
    LOAD_SSL(SSL_shutdown);
    LOAD_SSL(SSL_get_error);
    LOAD_SSL(SSL_version);
    LOAD_SSL(SSL_get_current_cipher);
    LOAD_SSL(SSL_CIPHER_get_protocol_id);
    LOAD_SSL(SSL_get1_peer_certificate);
    LOAD_SSL(SSL_get_peer_certificate);
    LOAD_SSL(SSL_get_peer_cert_chain);

    LOAD_CRY(X509_free);
    LOAD_CRY(i2d_X509);
    LOAD_CRY(OPENSSL_sk_num);
    LOAD_CRY(OPENSSL_sk_value);
    LOAD_CRY(CRYPTO_free);

    LOAD_CF(CFDataCreate);
    LOAD_CF(CFArrayCreateMutable);
    LOAD_CF(CFArrayAppendValue);
    LOAD_CF(CFStringCreateWithCString);
    LOAD_CF(CFErrorGetCode);
    LOAD_CF(CFRelease);
    g_api.kCFTypeArrayCallBacks_ptr = dlsym(g_api.cf_handle, "kCFTypeArrayCallBacks");

    LOAD_SEC(SecCertificateCreateWithData);
    LOAD_SEC(SecPolicyCreateSSL);
    LOAD_SEC(SecTrustCreateWithCertificates);
    LOAD_SEC(SecTrustEvaluateWithError);
    LOAD_SEC(sec_trust_create);
    LOAD_SEC(sec_release);
    LOAD_SEC(_eden_sec_protocol_options_get_info);
    LOAD_SEC(_eden_sec_protocol_metadata_create);

#undef LOAD_SSL
#undef LOAD_CRY
#undef LOAD_CF
#undef LOAD_SEC

    if (g_api.TLS_client_method && g_api.SSL_CTX_new && g_api.SSL_new &&
        g_api.SSL_set_fd && g_api.SSL_connect && g_api.SSL_read && g_api.SSL_write &&
        g_api.SecTrustEvaluateWithError && g_api.SecTrustCreateWithCertificates &&
        g_api.SecPolicyCreateSSL && g_api.SecCertificateCreateWithData) {
        g_api_ok = 1;
    }
}

int _nw_tls_load_libs(void) {
    pthread_once(&g_api_once, _tls_load_once);
    return g_api_ok ? 0 : -1;
}

struct nw_tls_session {
    OSSL_CTX *ctx;
    OSSL_SSL *ssl;
    bool is_server;
    bool verified;
    char *hostname;
    nw_protocol_options_t tls_opts;
    sec_protocol_metadata_t sec_meta;
};

static void *_build_peer_cert_array(OSSL_SSL *ssl) {
    void *arr = g_api.CFArrayCreateMutable(NULL, 0, g_api.kCFTypeArrayCallBacks_ptr);
    if (!arr) return NULL;
    OSSL_STACK *chain = g_api.SSL_get_peer_cert_chain ? g_api.SSL_get_peer_cert_chain(ssl) : NULL;
    int n = (chain && g_api.OPENSSL_sk_num) ? g_api.OPENSSL_sk_num(chain) : 0;
    if (n > 0) {
        for (int i = 0; i < n; i++) {
            OSSL_X509 *x = (OSSL_X509 *)g_api.OPENSSL_sk_value(chain, i);
            if (!x) continue;
            unsigned char *der = NULL;
            int der_len = g_api.i2d_X509(x, &der);
            if (der && der_len > 0) {
                void *cfdata = g_api.CFDataCreate(NULL, der, (long)der_len);
                if (cfdata) {
                    void *cert = g_api.SecCertificateCreateWithData(NULL, cfdata);
                    if (cert) {
                        g_api.CFArrayAppendValue(arr, cert);
                        g_api.CFRelease(cert);
                    }
                    g_api.CFRelease(cfdata);
                }
                g_api.CRYPTO_free(der, __FILE__, __LINE__);
            }
        }
    } else {
        OSSL_X509 *leaf = g_api.SSL_get1_peer_certificate ? g_api.SSL_get1_peer_certificate(ssl)
                        : (g_api.SSL_get_peer_certificate ? g_api.SSL_get_peer_certificate(ssl) : NULL);
        if (leaf) {
            unsigned char *der = NULL;
            int der_len = g_api.i2d_X509(leaf, &der);
            if (der && der_len > 0) {
                void *cfdata = g_api.CFDataCreate(NULL, der, (long)der_len);
                if (cfdata) {
                    void *cert = g_api.SecCertificateCreateWithData(NULL, cfdata);
                    if (cert) {
                        g_api.CFArrayAppendValue(arr, cert);
                        g_api.CFRelease(cert);
                    }
                    g_api.CFRelease(cfdata);
                }
                g_api.CRYPTO_free(der, __FILE__, __LINE__);
            }
            if (g_api.SSL_get1_peer_certificate && g_api.X509_free) g_api.X509_free(leaf);
        }
    }
    return arr;
}

static int _verify_peer_with_sectrust(nw_tls_session_t *sess, int32_t *out_osstatus) {
    if (out_osstatus) *out_osstatus = 0;
    void *certs = _build_peer_cert_array(sess->ssl);
    if (!certs) {
        if (out_osstatus) *out_osstatus = -67843; /* errSecNotTrusted */
        return -1;
    }

    uint16_t ver = (uint16_t)g_api.SSL_version(sess->ssl);
    uint16_t cipher = 0;
    if (g_api.SSL_get_current_cipher && g_api.SSL_CIPHER_get_protocol_id) {
        const OSSL_CIPHER *c = g_api.SSL_get_current_cipher(sess->ssl);
        if (c) cipher = g_api.SSL_CIPHER_get_protocol_id(c);
    }
    if (g_api._eden_sec_protocol_metadata_create) {
        sess->sec_meta = g_api._eden_sec_protocol_metadata_create(ver, cipher, sess->hostname, NULL, certs);
    }

    void *cfhost = sess->hostname ? g_api.CFStringCreateWithCString(NULL, sess->hostname, 0x08000100u) : NULL;
    void *policy = g_api.SecPolicyCreateSSL(1, cfhost);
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

    /* Check custom verify_block if configured on sec_protocol_options */
    void *verify_block = NULL;
    dispatch_queue_t verify_queue = NULL;
    if (sess->tls_opts && sess->tls_opts->sec_opts && g_api._eden_sec_protocol_options_get_info) {
        g_api._eden_sec_protocol_options_get_info(sess->tls_opts->sec_opts,
            NULL, NULL, NULL, NULL, NULL, NULL, &verify_block, &verify_queue);
    }
    if (verify_block && g_api.sec_trust_create) {
        typedef void (^v_complete_t)(bool);
        typedef void (^v_block_t)(sec_protocol_metadata_t, void *, v_complete_t);
        v_block_t vb = (v_block_t)verify_block;
        void *wrapped_trust = g_api.sec_trust_create(trust);
        dispatch_semaphore_t sem = dispatch_semaphore_create(0);
        __block bool accepted = false;
        v_complete_t done = ^(bool ok) {
            accepted = ok;
            dispatch_semaphore_signal(sem);
        };
        if (verify_queue) {
            dispatch_async(verify_queue, ^{ vb(sess->sec_meta, wrapped_trust, done); });
        } else {
            vb(sess->sec_meta, wrapped_trust, done);
        }
        dispatch_semaphore_wait(sem, dispatch_time(DISPATCH_TIME_NOW, 10LL * NSEC_PER_SEC));
        dispatch_release(sem);
        if (wrapped_trust && g_api.sec_release) g_api.sec_release(wrapped_trust);
        g_api.CFRelease(trust);
        if (!accepted) {
            if (out_osstatus) *out_osstatus = -67843;
            return -1;
        }
        return 0;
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
    return 0;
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

    uint16_t min_ver = 0x0303, max_ver = 0x0304;
    const char *opt_sni = NULL;
    if (tls_opts && tls_opts->sec_opts && g_api._eden_sec_protocol_options_get_info) {
        g_api._eden_sec_protocol_options_get_info(tls_opts->sec_opts,
            &min_ver, &max_ver, &opt_sni, NULL, NULL, NULL, NULL, NULL);
    }
    const char *sni = (opt_sni && opt_sni[0]) ? opt_sni : hostname;
    if (sni && sni[0]) s->hostname = strdup(sni);

    s->ctx = g_api.SSL_CTX_new(g_api.TLS_client_method());
    if (!s->ctx) { _nw_tls_destroy(s); return NULL; }

    /* OpenSSL transport only; X.509 trust is ALWAYS enforced via SecTrustEvaluateWithError */
    g_api.SSL_CTX_set_verify(s->ctx, EDEN_SSL_VERIFY_NONE, NULL);
    if (g_api.SSL_CTX_ctrl) {
        if (min_ver) g_api.SSL_CTX_ctrl(s->ctx, EDEN_SSL_CTRL_SET_MIN_PROTO_VERSION, (long)min_ver, NULL);
        if (max_ver) g_api.SSL_CTX_ctrl(s->ctx, EDEN_SSL_CTRL_SET_MAX_PROTO_VERSION, (long)max_ver, NULL);
    }

    s->ssl = g_api.SSL_new(s->ctx);
    if (!s->ssl) { _nw_tls_destroy(s); return NULL; }
    if (s->hostname && g_api.SSL_ctrl) {
        g_api.SSL_ctrl(s->ssl, EDEN_SSL_CTRL_SET_TLSEXT_HOSTNAME, EDEN_TLSEXT_NAMETYPE_host_name, s->hostname);
    }
    g_api.SSL_set_fd(s->ssl, fd);
    return s;
}

nw_tls_session_t *_nw_tls_server_create(int fd, nw_protocol_options_t tls_opts,
    const char *cert_pem_path, const char *key_pem_path, int32_t *out_sec_err) {
    if (_nw_tls_load_libs() != 0 || !g_api.TLS_server_method) {
        if (out_sec_err) *out_sec_err = -26276;
        return NULL;
    }
    nw_tls_session_t *s = calloc(1, sizeof(*s));
    if (!s) return NULL;
    s->is_server = true;
    s->tls_opts = tls_opts ? (nw_protocol_options_t)nw_retain(tls_opts) : NULL;

    uint16_t min_ver = 0x0303, max_ver = 0x0304;
    const char *opt_cert = NULL, *opt_key = NULL;
    if (tls_opts && tls_opts->sec_opts && g_api._eden_sec_protocol_options_get_info) {
        g_api._eden_sec_protocol_options_get_info(tls_opts->sec_opts,
            &min_ver, &max_ver, NULL, &opt_cert, &opt_key, NULL, NULL, NULL);
    }
    const char *cpath = (cert_pem_path && cert_pem_path[0]) ? cert_pem_path : opt_cert;
    const char *kpath = (key_pem_path && key_pem_path[0]) ? key_pem_path : opt_key;

    s->ctx = g_api.SSL_CTX_new(g_api.TLS_server_method());
    if (!s->ctx) { _nw_tls_destroy(s); return NULL; }
    if (g_api.SSL_CTX_ctrl) {
        if (min_ver) g_api.SSL_CTX_ctrl(s->ctx, EDEN_SSL_CTRL_SET_MIN_PROTO_VERSION, (long)min_ver, NULL);
        if (max_ver) g_api.SSL_CTX_ctrl(s->ctx, EDEN_SSL_CTRL_SET_MAX_PROTO_VERSION, (long)max_ver, NULL);
    }
    if (!cpath || !kpath ||
        g_api.SSL_CTX_use_certificate_chain_file(s->ctx, cpath) != 1 ||
        g_api.SSL_CTX_use_PrivateKey_file(s->ctx, kpath, EDEN_SSL_FILETYPE_PEM) != 1 ||
        g_api.SSL_CTX_check_private_key(s->ctx) != 1) {
        if (out_sec_err) *out_sec_err = -9800; /* errSSLProtocol */
        _nw_tls_destroy(s);
        return NULL;
    }

    s->ssl = g_api.SSL_new(s->ctx);
    if (!s->ssl) { _nw_tls_destroy(s); return NULL; }
    g_api.SSL_set_fd(s->ssl, fd);
    return s;
}

int _nw_tls_handshake_step(nw_tls_session_t *sess, int32_t *out_err, nw_error_domain_t *out_domain) {
    if (!sess || !sess->ssl) {
        if (out_domain) *out_domain = nw_error_domain_tls;
        if (out_err) *out_err = -9800;
        return -1;
    }
    int r = sess->is_server ? g_api.SSL_accept(sess->ssl) : g_api.SSL_connect(sess->ssl);
    if (r == 1) {
        if (!sess->is_server && !sess->verified) {
            int32_t sec_err = 0;
            if (_verify_peer_with_sectrust(sess, &sec_err) != 0) {
                g_api.SSL_shutdown(sess->ssl);
                if (out_domain) *out_domain = nw_error_domain_tls;
                if (out_err) *out_err = sec_err;
                return -1;
            }
            sess->verified = true;
        }
        return 0;
    }
    int se = g_api.SSL_get_error(sess->ssl, r);
    if (se == EDEN_SSL_ERROR_WANT_READ) return 1;
    if (se == EDEN_SSL_ERROR_WANT_WRITE) return 2;
    if (out_domain) *out_domain = nw_error_domain_tls;
    if (out_err) *out_err = (se == EDEN_SSL_ERROR_SYSCALL && errno) ? errno : -9800;
    if (se == EDEN_SSL_ERROR_SYSCALL && errno && out_domain) *out_domain = nw_error_domain_posix;
    return -1;
}

ssize_t _nw_tls_read(nw_tls_session_t *sess, void *buf, size_t len) {
    if (!sess || !sess->ssl) return -1;
    if (len > 0x40000000u) len = 0x40000000u;
    int r = g_api.SSL_read(sess->ssl, buf, (int)len);
    if (r > 0) return (ssize_t)r;
    int se = g_api.SSL_get_error(sess->ssl, r);
    if (se == EDEN_SSL_ERROR_ZERO_RETURN) return 0;
    if (se == EDEN_SSL_ERROR_WANT_READ) return -2;
    if (se == EDEN_SSL_ERROR_WANT_WRITE) return -3;
    return -1;
}

ssize_t _nw_tls_write(nw_tls_session_t *sess, const void *buf, size_t len) {
    if (!sess || !sess->ssl) return -1;
    if (len > 0x40000000u) len = 0x40000000u;
    int r = g_api.SSL_write(sess->ssl, buf, (int)len);
    if (r > 0) return (ssize_t)r;
    int se = g_api.SSL_get_error(sess->ssl, r);
    if (se == EDEN_SSL_ERROR_WANT_READ) return -2;
    if (se == EDEN_SSL_ERROR_WANT_WRITE) return -3;
    return -1;
}

uint16_t _nw_tls_get_version(nw_tls_session_t *sess) {
    return (sess && sess->ssl && g_api.SSL_version) ? (uint16_t)g_api.SSL_version(sess->ssl) : 0;
}

uint16_t _nw_tls_get_cipher(nw_tls_session_t *sess) {
    if (!sess || !sess->ssl || !g_api.SSL_get_current_cipher || !g_api.SSL_CIPHER_get_protocol_id) return 0;
    const OSSL_CIPHER *c = g_api.SSL_get_current_cipher(sess->ssl);
    return c ? g_api.SSL_CIPHER_get_protocol_id(c) : 0;
}

sec_protocol_metadata_t _nw_tls_copy_sec_metadata(nw_tls_session_t *sess) {
    if (!sess || !sess->sec_meta) return NULL;
    typedef void *(*sec_ret_fn)(void *);
    sec_ret_fn p_ret = (sec_ret_fn)dlsym(g_api.sec_handle, "sec_retain");
    return p_ret ? (sec_protocol_metadata_t)p_ret(sess->sec_meta) : sess->sec_meta;
}

void _nw_tls_destroy(nw_tls_session_t *sess) {
    if (!sess) return;
    if (sess->ssl) {
        g_api.SSL_shutdown(sess->ssl);
        g_api.SSL_free(sess->ssl);
    }
    if (sess->ctx) g_api.SSL_CTX_free(sess->ctx);
    if (sess->sec_meta && g_api.sec_release) g_api.sec_release(sess->sec_meta);
    nw_release(sess->tls_opts);
    free(sess->hostname);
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

static void _dechunk_body(uint8_t *buf, size_t len, uint8_t **out_buf, size_t *out_len) {
    uint8_t *dst = malloc(len + 1);
    if (!dst) { *out_buf = NULL; *out_len = 0; return; }
    size_t pos = 0, w = 0;
    while (pos < len) {
        char *endp = NULL;
        unsigned long csz = strtoul((char *)buf + pos, &endp, 16);
        if (!endp) break;
        const char *crlf = strstr(endp, "\r\n");
        if (!crlf) break;
        pos = (size_t)((const uint8_t *)crlf - buf) + 2;
        if (csz == 0) break;
        if (pos + csz > len) csz = len - pos;
        memcpy(dst + w, buf + pos, csz);
        w += csz;
        pos += csz;
        if (pos + 2 <= len && buf[pos] == '\r' && buf[pos + 1] == '\n') pos += 2;
    }
    dst[w] = 0;
    *out_buf = dst;
    *out_len = w;
}

int _eden_https_perform(const char *method, const char *host, uint16_t port,
    const char *path_and_query, const char *extra_headers,
    const uint8_t *req_body, size_t req_body_len,
    bool use_tls, double timeout_sec, eden_https_result_t *out) {
    memset(out, 0, sizeof(*out));
    int timeout_ms = (timeout_sec > 0.0) ? (int)(timeout_sec * 1000.0) : 15000;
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

    /* Build HTTP/1.1 request */
    const char *m = (method && method[0]) ? method : "GET";
    const char *p = (path_and_query && path_and_query[0]) ? path_and_query : "/";
    bool default_port = (use_tls && port == 443) || (!use_tls && port == 80);
    size_t hdr_cap = strlen(m) + strlen(p) + strlen(host) + (extra_headers ? strlen(extra_headers) : 0) + 512;
    char *req = malloc(hdr_cap + req_body_len);
    if (!req) {
        if (tls) _nw_tls_destroy(tls);
        close(fd);
        out->posix_errno = ENOMEM;
        return -1;
    }
    int hlen = default_port
        ? snprintf(req, hdr_cap, "%s %s HTTP/1.1\r\nHost: %s\r\nConnection: close\r\nUser-Agent: EdenOS-CFNetwork/1.0\r\n%s",
            m, p, host, extra_headers ? extra_headers : "")
        : snprintf(req, hdr_cap, "%s %s HTTP/1.1\r\nHost: %s:%u\r\nConnection: close\r\nUser-Agent: EdenOS-CFNetwork/1.0\r\n%s",
            m, p, host, (unsigned)port, extra_headers ? extra_headers : "");
    if (req_body && req_body_len > 0) {
        hlen += snprintf(req + hlen, hdr_cap - (size_t)hlen, "Content-Length: %zu\r\n", req_body_len);
    }
    hlen += snprintf(req + hlen, hdr_cap - (size_t)hlen, "\r\n");
    if (req_body && req_body_len > 0) {
        memcpy(req + hlen, req_body, req_body_len);
        hlen += (int)req_body_len;
    }

    size_t sent = 0;
    while (sent < (size_t)hlen) {
        ssize_t n;
        if (tls) {
            n = _nw_tls_write(tls, req + sent, (size_t)hlen - sent);
            if (n == -2 || n == -3) {
                struct pollfd pfd = { .fd = fd, .events = (short)(n == -2 ? POLLIN : POLLOUT) };
                if (poll(&pfd, 1, timeout_ms) <= 0) { n = -1; break; }
                continue;
            }
        } else {
            n = send(fd, req + sent, (size_t)hlen - sent, 0);
            if (n < 0 && (errno == EAGAIN || errno == EWOULDBLOCK)) {
                struct pollfd pfd = { .fd = fd, .events = POLLOUT };
                if (poll(&pfd, 1, timeout_ms) <= 0) { n = -1; break; }
                continue;
            }
        }
        if (n <= 0) {
            out->posix_errno = errno ? errno : EIO;
            free(req);
            if (tls) _nw_tls_destroy(tls);
            close(fd);
            return -1;
        }
        sent += (size_t)n;
    }
    free(req);

    /* Read HTTP response until EOF */
    size_t cap = 16384, total = 0;
    uint8_t *resp = malloc(cap);
    if (!resp) {
        if (tls) _nw_tls_destroy(tls);
        close(fd);
        out->posix_errno = ENOMEM;
        return -1;
    }
    for (;;) {
        if (total + 8192 + 1 > cap) {
            cap *= 2;
            uint8_t *nr = realloc(resp, cap);
            if (!nr) break;
            resp = nr;
        }
        ssize_t n;
        if (tls) {
            n = _nw_tls_read(tls, resp + total, 8192);
            if (n == -2 || n == -3) {
                struct pollfd pfd = { .fd = fd, .events = (short)(n == -2 ? POLLIN : POLLOUT) };
                if (poll(&pfd, 1, timeout_ms) <= 0) break;
                continue;
            }
        } else {
            n = recv(fd, resp + total, 8192, 0);
            if (n < 0 && (errno == EAGAIN || errno == EWOULDBLOCK)) {
                struct pollfd pfd = { .fd = fd, .events = POLLIN };
                if (poll(&pfd, 1, timeout_ms) <= 0) break;
                continue;
            }
        }
        if (n <= 0) break;
        total += (size_t)n;
    }
    resp[total] = 0;
    if (tls) _nw_tls_destroy(tls);
    close(fd);

    uint8_t *hdr_end = NULL;
    for (size_t i = 0; i + 3 < total; i++) {
        if (resp[i] == '\r' && resp[i+1] == '\n' && resp[i+2] == '\r' && resp[i+3] == '\n') {
            hdr_end = resp + i;
            break;
        }
    }
    if (!hdr_end) {
        free(resp);
        out->posix_errno = EPROTO;
        return -1;
    }
    size_t hbytes = (size_t)(hdr_end - resp);
    out->raw_headers = malloc(hbytes + 1);
    if (out->raw_headers) {
        memcpy(out->raw_headers, resp, hbytes);
        out->raw_headers[hbytes] = 0;
        out->raw_headers_len = hbytes;
    }
    /* Parse status line */
    const char *eol = strstr(out->raw_headers ? out->raw_headers : "", "\r\n");
    size_t sl_len = eol ? (size_t)(eol - out->raw_headers) : hbytes;
    out->status_line = strndup(out->raw_headers ? out->raw_headers : "", sl_len);
    const char *sp = out->status_line ? strchr(out->status_line, ' ') : NULL;
    if (sp) out->status_code = atoi(sp + 1);

    uint8_t *bstart = hdr_end + 4;
    size_t blen = total - (size_t)(bstart - resp);
    bool is_chunked = (out->raw_headers && (strcasestr(out->raw_headers, "Transfer-Encoding: chunked") != NULL ||
                       strcasestr(out->raw_headers, "Transfer-Encoding:chunked") != NULL));
    if (is_chunked) {
        _dechunk_body(bstart, blen, &out->body, &out->body_len);
    } else {
        out->body = malloc(blen + 1);
        if (out->body) {
            memcpy(out->body, bstart, blen);
            out->body[blen] = 0;
            out->body_len = blen;
        }
    }
    free(resp);
    return 0;
}

void _eden_https_result_free(eden_https_result_t *res) {
    if (!res) return;
    free(res->status_line);
    free(res->raw_headers);
    free(res->body);
    memset(res, 0, sizeof(*res));
}
