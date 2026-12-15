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
