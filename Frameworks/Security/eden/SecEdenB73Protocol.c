// SPDX-License-Identifier: MPL-2.0
/* B73: Security breadth 28. The sec log scope cache, SecIsInternalRelease,
 * the TLS/DTLS option default versions, sec_retain/sec_release and the
 * sec_certificate/sec_trust/sec_identity protocol wrappers.
 * Behavior is pinned by tools/tests/B73-probe.host.txt (two identical host
 * runs); sources: SDK SecProtocol*.h headers and the in-tree Apple Security
 * sources (OSX/utilities/debugging.c, SecInternalRelease.c). */
#include "SecEden.h"
#include "Security.h"
#include <pthread.h>
#include <stdlib.h>
#include <string.h>

/* The ravynOS SDK os/log.h does not declare os_log_t (it lacks
 * OS_OBJECT_DECL(os_log)); use the documented ABI type directly. */
#if defined(__OS_LOG_H__)
typedef os_log_t b73_os_log_t;
#else
struct os_log_s;
typedef struct os_log_s *b73_os_log_t;
extern struct os_log_s _os_log_disabled;
extern b73_os_log_t os_log_create(const char *subsystem, const char *category);
#endif

#define SEC_LOG_SUBSYSTEM "com.apple.securityd"
#define SEC_LOG_DISABLED ((b73_os_log_t)&_os_log_disabled)

/* ---- log scopes: one cached os_log object per scope name, never freed ---- */

static pthread_mutex_t logLock = PTHREAD_MUTEX_INITIALIZER;
static bool logEnabled = true;
static struct log_scope { char *name; b73_os_log_t log; } *logScopes;
static size_t logScopeCount, logScopeCap;

static b73_os_log_t log_scope_cached(const char *name) {
    for (size_t i = 0; i < logScopeCount; i++)
        if (!strcmp(logScopes[i].name, name))
            return logScopes[i].log;

    b73_os_log_t log = os_log_create(SEC_LOG_SUBSYSTEM, name);
    if (logScopeCount == logScopeCap) {
        size_t cap = logScopeCap ? logScopeCap * 2 : 32;
        struct log_scope *grown = realloc(logScopes, cap * sizeof(*grown));
        if (grown) {
            logScopes = grown;
            logScopeCap = cap;
        }
    }
    char *copy = strdup(name);
    if (copy && logScopeCount < logScopeCap) {
        logScopes[logScopeCount].name = copy;
        logScopes[logScopeCount].log = log;
        logScopeCount++;
    } else {
        free(copy);
    }
    return log;
}

b73_os_log_t secLogObjForCFScope(CFStringRef scope) {
    if (!scope)
        scope = CFSTR("logging");
    CFIndex max = CFStringGetMaximumSizeForEncoding(CFStringGetLength(scope), kCFStringEncodingUTF8) + 1;
    char *buf = malloc((size_t)max);
    if (!buf)
        return SEC_LOG_DISABLED;

    b73_os_log_t result = SEC_LOG_DISABLED;
    if (CFStringGetCString(scope, buf, max, kCFStringEncodingUTF8)) {
        pthread_mutex_lock(&logLock);
        result = log_scope_cached(buf);
        pthread_mutex_unlock(&logLock);
    }
    free(buf);
    return result;
}

bool secLogEnabled(void) {
    pthread_mutex_lock(&logLock);
    bool enabled = logEnabled;
    pthread_mutex_unlock(&logLock);
    return enabled;
}

void secLogDisable(void) {
    pthread_mutex_lock(&logLock);
    logEnabled = false;
    pthread_mutex_unlock(&logLock);
}

void secLogEnable(void) {
    pthread_mutex_lock(&logLock);
    logEnabled = true;
    pthread_mutex_unlock(&logLock);
}

b73_os_log_t secLogObjForScope(const char *scope) {
    if (!secLogEnabled())
        return SEC_LOG_DISABLED;
    CFStringRef cfscope = scope ? CFStringCreateWithCString(NULL, scope, kCFStringEncodingISOLatin1) : NULL;
    b73_os_log_t result = secLogObjForCFScope(cfscope);
    if (cfscope)
        CFRelease(cfscope);
    return result;
}

/* ---- release builds are never internal ---- */

bool SecIsInternalRelease(void) {
    return false;
}

/* ---- protocol option defaults (host-pinned values) ---- */

tls_protocol_version_t sec_protocol_options_get_default_min_tls_protocol_version(void) {
    return tls_protocol_version_TLSv12;
}

tls_protocol_version_t sec_protocol_options_get_default_max_tls_protocol_version(void) {
    return tls_protocol_version_TLSv13;
}

tls_protocol_version_t sec_protocol_options_get_default_min_dtls_protocol_version(void) {
    return tls_protocol_version_DTLSv12;
}

tls_protocol_version_t sec_protocol_options_get_default_max_dtls_protocol_version(void) {
    return tls_protocol_version_DTLSv12;
}

bool sec_protocol_options_are_equal(sec_protocol_options_t optionsA, sec_protocol_options_t optionsB) {
    if (optionsA == optionsB)
        return true;
    if (!optionsA || !optionsB)
        return false;
    sec_unimpl_once("sec_protocol_options_are_equal");
    return false;
}

/* ---- os_object style retain/release over CF types ---- */

void *sec_retain(void *obj) {
    return (void *)CFRetain((CFTypeRef)obj);
}

void sec_release(void *obj) {
    CFRelease((CFTypeRef)obj);
}

/* ---- sec_certificate/sec_trust/sec_identity wrappers ---- */

struct sec_certificate {
    SecRuntimeBase base;
    uint32_t magic;
    SecCertificateRef certificate;
};

struct sec_trust {
    SecRuntimeBase base;
    uint32_t magic;
    SecTrustRef trust;
};

struct sec_identity {
    SecRuntimeBase base;
    uint32_t magic;
    SecIdentityRef identity;
    CFArrayRef certificates;
};

#define WRAP_MAGIC_CERT 0x42373343u
#define WRAP_MAGIC_TRUST 0x42373354u
#define WRAP_MAGIC_IDENTITY 0x42373349u

static CFTypeID certWrapTypeID, trustWrapTypeID, identityWrapTypeID;
static pthread_once_t wrapOnce = PTHREAD_ONCE_INIT;

static void cert_wrap_finalize(CFTypeRef cf) {
    struct sec_certificate *w = (struct sec_certificate *)cf;
    if (w->certificate)
        CFRelease(w->certificate);
}

static Boolean cert_wrap_equal(CFTypeRef a, CFTypeRef b) {
    return CFEqual(((struct sec_certificate *)a)->certificate, ((struct sec_certificate *)b)->certificate);
}

static CFHashCode cert_wrap_hash(CFTypeRef cf) {
    return CFHash(((struct sec_certificate *)cf)->certificate);
}

static void trust_wrap_finalize(CFTypeRef cf) {
    struct sec_trust *w = (struct sec_trust *)cf;
    if (w->trust)
        CFRelease(w->trust);
}

static Boolean trust_wrap_equal(CFTypeRef a, CFTypeRef b) {
    return CFEqual(((struct sec_trust *)a)->trust, ((struct sec_trust *)b)->trust);
}

static CFHashCode trust_wrap_hash(CFTypeRef cf) {
    return CFHash(((struct sec_trust *)cf)->trust);
}

static void identity_wrap_finalize(CFTypeRef cf) {
    struct sec_identity *w = (struct sec_identity *)cf;
    if (w->identity)
        CFRelease(w->identity);
    if (w->certificates)
        CFRelease(w->certificates);
}

static Boolean identity_wrap_equal(CFTypeRef a, CFTypeRef b) {
    struct sec_identity *ia = (struct sec_identity *)a, *ib = (struct sec_identity *)b;
    if (!CFEqual(ia->identity, ib->identity))
        return false;
    if (!ia->certificates || !ib->certificates)
        return ia->certificates == ib->certificates;
    return CFEqual(ia->certificates, ib->certificates);
}

static CFHashCode identity_wrap_hash(CFTypeRef cf) {
    struct sec_identity *w = (struct sec_identity *)cf;
    return CFHash(w->identity) ^ (w->certificates ? CFHash(w->certificates) : 0);
}

static void wrap_register(void) {
    static const SecRuntimeClass certClass = {0, "sec_certificate", NULL, NULL, cert_wrap_finalize, cert_wrap_equal, cert_wrap_hash, NULL, NULL, NULL, NULL, 0};
    static const SecRuntimeClass trustClass = {0, "sec_trust", NULL, NULL, trust_wrap_finalize, trust_wrap_equal, trust_wrap_hash, NULL, NULL, NULL, NULL, 0};
    static const SecRuntimeClass identityClass = {0, "sec_identity", NULL, NULL, identity_wrap_finalize, identity_wrap_equal, identity_wrap_hash, NULL, NULL, NULL, NULL, 0};
    certWrapTypeID = _CFRuntimeRegisterClass(&certClass);
    trustWrapTypeID = _CFRuntimeRegisterClass(&trustClass);
    identityWrapTypeID = _CFRuntimeRegisterClass(&identityClass);
}

sec_certificate_t sec_certificate_create(SecCertificateRef certificate) {
    if (!certificate)
        return NULL;
    pthread_once(&wrapOnce, wrap_register);
    struct sec_certificate *w = (struct sec_certificate *)_CFRuntimeCreateInstance(NULL, certWrapTypeID, sizeof(*w) - sizeof(SecRuntimeBase), NULL);
    if (!w)
        return NULL;
    w->magic = WRAP_MAGIC_CERT;
    w->certificate = (SecCertificateRef)CFRetain(certificate);
    return (sec_certificate_t)w;
}

SecCertificateRef sec_certificate_copy_ref(sec_certificate_t certificate) {
    if (!certificate)
        return NULL;
    return (SecCertificateRef)CFRetain(certificate->certificate);
}

sec_trust_t sec_trust_create(SecTrustRef trust) {
    if (!trust)
        return NULL;
    pthread_once(&wrapOnce, wrap_register);
    struct sec_trust *w = (struct sec_trust *)_CFRuntimeCreateInstance(NULL, trustWrapTypeID, sizeof(*w) - sizeof(SecRuntimeBase), NULL);
    if (!w)
        return NULL;
    w->magic = WRAP_MAGIC_TRUST;
    w->trust = (SecTrustRef)CFRetain(trust);
    return (sec_trust_t)w;
}

SecTrustRef sec_trust_copy_ref(sec_trust_t trust) {
    if (!trust)
        return NULL;
    return (SecTrustRef)CFRetain(trust->trust);
}

sec_identity_t sec_identity_create(SecIdentityRef identity) {
    if (!identity)
        return NULL;
    pthread_once(&wrapOnce, wrap_register);
    struct sec_identity *w = (struct sec_identity *)_CFRuntimeCreateInstance(NULL, identityWrapTypeID, sizeof(*w) - sizeof(SecRuntimeBase), NULL);
    if (!w)
        return NULL;
    w->magic = WRAP_MAGIC_IDENTITY;
    w->identity = (SecIdentityRef)CFRetain(identity);
    return (sec_identity_t)w;
}

sec_identity_t sec_identity_create_with_certificates(SecIdentityRef identity, CFArrayRef certificates) {
    if (!identity)
        return NULL;
    pthread_once(&wrapOnce, wrap_register);
    struct sec_identity *w = (struct sec_identity *)_CFRuntimeCreateInstance(NULL, identityWrapTypeID, sizeof(*w) - sizeof(SecRuntimeBase), NULL);
    if (!w)
        return NULL;
    w->magic = WRAP_MAGIC_IDENTITY;
    w->identity = (SecIdentityRef)CFRetain(identity);
    w->certificates = certificates ? (CFArrayRef)CFRetain(certificates) : NULL;
    return (sec_identity_t)w;
}

SecIdentityRef sec_identity_copy_ref(sec_identity_t identity) {
    if (!identity || !identity->identity)
        return NULL;
    return (SecIdentityRef)CFRetain(identity->identity);
}

CFArrayRef sec_identity_copy_certificates_ref(sec_identity_t identity) {
    if (!identity || !identity->certificates)
        return NULL;
    return (CFArrayRef)CFRetain(identity->certificates);
}

/* ---- sec_protocol_options & sec_protocol_metadata ---- */

#include <Block.h>

struct sec_protocol_options {
    SecRuntimeBase base;
    uint32_t magic;
    uint16_t min_version;
    uint16_t max_version;
    char *server_name;
    char *alpn;
    char *cert_pem_path;
    char *key_pem_path;
    sec_identity_t local_identity;
    bool peer_auth_required;
    sec_protocol_verify_t verify_block;
    dispatch_queue_t verify_queue;
};

struct sec_protocol_metadata {
    SecRuntimeBase base;
    uint32_t magic;
    uint16_t tls_version;
    uint16_t ciphersuite;
    char *server_name;
    char *alpn;
    CFArrayRef peer_certs;
};

#define WRAP_MAGIC_PROTO_OPTS 0x4237334Fu
#define WRAP_MAGIC_PROTO_META 0x4237334Du

static CFTypeID protoOptsTypeID, protoMetaTypeID;
static pthread_once_t protoOnce = PTHREAD_ONCE_INIT;

static void proto_opts_finalize(CFTypeRef cf) {
    struct sec_protocol_options *o = (struct sec_protocol_options *)cf;
    free(o->server_name);
    free(o->alpn);
    free(o->cert_pem_path);
    free(o->key_pem_path);
    if (o->local_identity) CFRelease((CFTypeRef)o->local_identity);
    if (o->verify_block) Block_release(o->verify_block);
    if (o->verify_queue) dispatch_release(o->verify_queue);
}

static void proto_meta_finalize(CFTypeRef cf) {
    struct sec_protocol_metadata *m = (struct sec_protocol_metadata *)cf;
    free(m->server_name);
    free(m->alpn);
    if (m->peer_certs) CFRelease(m->peer_certs);
}

static void proto_register(void) {
    static const SecRuntimeClass optsCls = {
        .version = 0, .className = "sec_protocol_options", .finalize = proto_opts_finalize
    };
    static const SecRuntimeClass metaCls = {
        .version = 0, .className = "sec_protocol_metadata", .finalize = proto_meta_finalize
    };
    protoOptsTypeID = _CFRuntimeRegisterClass(&optsCls);
    protoMetaTypeID = _CFRuntimeRegisterClass(&metaCls);
}

sec_protocol_options_t _eden_sec_protocol_options_create(void) {
    pthread_once(&protoOnce, proto_register);
    struct sec_protocol_options *o = (struct sec_protocol_options *)_CFRuntimeCreateInstance(
        NULL, protoOptsTypeID, sizeof(*o) - sizeof(SecRuntimeBase), NULL);
    if (!o) return NULL;
    o->magic = WRAP_MAGIC_PROTO_OPTS;
    o->min_version = tls_protocol_version_TLSv12;
    o->max_version = tls_protocol_version_TLSv13;
    o->peer_auth_required = true;
    return o;
}

void sec_protocol_options_set_min_tls_protocol_version(sec_protocol_options_t options, tls_protocol_version_t version) {
    if (options && options->magic == WRAP_MAGIC_PROTO_OPTS) options->min_version = version;
}

void sec_protocol_options_set_max_tls_protocol_version(sec_protocol_options_t options, tls_protocol_version_t version) {
    if (options && options->magic == WRAP_MAGIC_PROTO_OPTS) options->max_version = version;
}

void sec_protocol_options_set_tls_server_name(sec_protocol_options_t options, const char *server_name) {
    if (!options || options->magic != WRAP_MAGIC_PROTO_OPTS) return;
    free(options->server_name);
    options->server_name = server_name ? strdup(server_name) : NULL;
}

void sec_protocol_options_set_local_identity(sec_protocol_options_t options, sec_identity_t identity) {
    if (!options || options->magic != WRAP_MAGIC_PROTO_OPTS) return;
    if (options->local_identity) CFRelease((CFTypeRef)options->local_identity);
    options->local_identity = identity ? (sec_identity_t)CFRetain((CFTypeRef)identity) : NULL;
}

void sec_protocol_options_add_tls_application_protocol(sec_protocol_options_t options, const char *application_protocol) {
    if (!options || options->magic != WRAP_MAGIC_PROTO_OPTS || !application_protocol) return;
    free(options->alpn);
    options->alpn = strdup(application_protocol);
}

void sec_protocol_options_set_peer_authentication_required(sec_protocol_options_t options, bool peer_authentication_required) {
    if (options && options->magic == WRAP_MAGIC_PROTO_OPTS) options->peer_auth_required = peer_authentication_required;
}

void sec_protocol_options_set_verify_block(sec_protocol_options_t options, sec_protocol_verify_t verify_block, dispatch_queue_t verify_block_queue) {
    if (!options || options->magic != WRAP_MAGIC_PROTO_OPTS) return;
    if (options->verify_block) Block_release(options->verify_block);
    if (options->verify_queue) dispatch_release(options->verify_queue);
    options->verify_block = verify_block ? Block_copy(verify_block) : NULL;
    if (verify_block_queue) dispatch_retain(verify_block_queue);
    options->verify_queue = verify_block_queue;
}

void _eden_sec_protocol_options_set_pem_files(sec_protocol_options_t options, const char *cert_pem_path, const char *key_pem_path) {
    if (!options || options->magic != WRAP_MAGIC_PROTO_OPTS) return;
    free(options->cert_pem_path);
    free(options->key_pem_path);
    options->cert_pem_path = cert_pem_path ? strdup(cert_pem_path) : NULL;
    options->key_pem_path = key_pem_path ? strdup(key_pem_path) : NULL;
}

void _eden_sec_protocol_options_get_info(sec_protocol_options_t options, uint16_t *min_ver, uint16_t *max_ver,
    const char **server_name, const char **cert_pem, const char **key_pem, sec_identity_t *identity,
    sec_protocol_verify_t *verify_block, dispatch_queue_t *verify_queue) {
    if (!options || options->magic != WRAP_MAGIC_PROTO_OPTS) return;
    if (min_ver) *min_ver = options->min_version;
    if (max_ver) *max_ver = options->max_version;
    if (server_name) *server_name = options->server_name;
    if (cert_pem) *cert_pem = options->cert_pem_path;
    if (key_pem) *key_pem = options->key_pem_path;
    if (identity) *identity = options->local_identity;
    if (verify_block) *verify_block = options->verify_block;
    if (verify_queue) *verify_queue = options->verify_queue;
}

sec_protocol_metadata_t _eden_sec_protocol_metadata_create(uint16_t tls_ver, uint16_t ciphersuite,
    const char *server_name, const char *alpn, CFArrayRef peer_certs) {
    pthread_once(&protoOnce, proto_register);
    struct sec_protocol_metadata *m = (struct sec_protocol_metadata *)_CFRuntimeCreateInstance(
        NULL, protoMetaTypeID, sizeof(*m) - sizeof(SecRuntimeBase), NULL);
    if (!m) return NULL;
    m->magic = WRAP_MAGIC_PROTO_META;
    m->tls_version = tls_ver;
    m->ciphersuite = ciphersuite;
    m->server_name = server_name ? strdup(server_name) : NULL;
    m->alpn = alpn ? strdup(alpn) : NULL;
    m->peer_certs = peer_certs ? (CFArrayRef)CFRetain(peer_certs) : NULL;
    return m;
}

tls_protocol_version_t sec_protocol_metadata_get_negotiated_tls_protocol_version(sec_protocol_metadata_t metadata) {
    return (metadata && metadata->magic == WRAP_MAGIC_PROTO_META) ? metadata->tls_version : 0;
}

tls_ciphersuite_t sec_protocol_metadata_get_negotiated_tls_ciphersuite(sec_protocol_metadata_t metadata) {
    return (metadata && metadata->magic == WRAP_MAGIC_PROTO_META) ? metadata->ciphersuite : 0;
}

const char *sec_protocol_metadata_get_negotiated_protocol(sec_protocol_metadata_t metadata) {
    return (metadata && metadata->magic == WRAP_MAGIC_PROTO_META) ? metadata->alpn : NULL;
}

const char *sec_protocol_metadata_get_server_name(sec_protocol_metadata_t metadata) {
    return (metadata && metadata->magic == WRAP_MAGIC_PROTO_META) ? metadata->server_name : NULL;
}

bool sec_protocol_metadata_access_peer_certificate_chain(sec_protocol_metadata_t metadata, void (^handler)(sec_certificate_t certificate)) {
    if (!metadata || metadata->magic != WRAP_MAGIC_PROTO_META || !metadata->peer_certs || !handler) return false;
    CFIndex n = CFArrayGetCount(metadata->peer_certs);
    for (CFIndex i = 0; i < n; i++) {
        SecCertificateRef c = (SecCertificateRef)CFArrayGetValueAtIndex(metadata->peer_certs, i);
        sec_certificate_t w = sec_certificate_create(c);
        if (w) {
            handler(w);
            sec_release(w);
        }
    }
    return n > 0;
}
