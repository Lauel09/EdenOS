#include "SecEden.h"
#include "Security.h"
#include <string.h>
#include <strings.h>
#include <stdlib.h>
#include <stdio.h>
#include <ctype.h>
#include <pthread.h>
#include <sys/types.h>
#include <sys/stat.h>
#include <unistd.h>
#include <arpa/inet.h>
#include <openssl/x509.h>
#include <openssl/x509_vfy.h>
#include <openssl/pem.h>
#include <openssl/bio.h>
#include <openssl/ocsp.h>
#include <openssl/evp.h>

unsigned char *CC_SHA1(const void *data, uint32_t len, unsigned char *md);

#define ERR_PARAM -50
#define ERR_INTERNAL -26276
#define ERR_UNIMPLEMENTED -4
#define ERR_CREATE_CHAIN -25318
#define ERR_NOT_TRUSTED -67843
#define ERR_NOT_FOUND -25300
#define ERR_CERT_EXPIRED -67818
#define ERR_CERT_NOT_YET -67819
#define ERR_NAME_MISMATCH -67602
#define ERR_NO_BASIC_CONSTRAINTS_CA -67605
#define ERR_INVALID_KEY_USAGE -67608
#define ERR_INVALID_EKU -67609
#define ERR_PATH_LEN -67611
#define ERR_CERT_VALIDITY_TOO_LONG -67901
#define ERR_CERT_IS_CA -67902

static void cssm_name_free(void *p);
static void cssm_alg_free(void *p);
static CFTypeID certTypeID = 0, policyTypeID = 0, trustTypeID = 0;
static CFTypeID accessControlTypeID = 0, accessTypeID = 0, aclTypeID = 0, trustedAppTypeID = 0;
static pthread_once_t typesOnce = PTHREAD_ONCE_INIT;

static void cert_finalize(CFTypeRef cf) {
    struct __SecCertificate *c = (struct __SecCertificate *)cf;
    if (c->der) CFRelease(c->der);
    free(c->issuer); free(c->subject); free(c->rsaN); free(c->rsaE); free(c->cn); free(c->ecX); free(c->ecY); free(c->spkiDer); free(c->psi);
    if (c->sanDns) { for (int i = 0; i < c->sanCount; i++) free(c->sanDns[i]); free(c->sanDns); }
    if (c->sanEmails) { for (int i = 0; i < c->sanEmailCount; i++) free(c->sanEmails[i]); free(c->sanEmails); }
    if (c->sanIps) { for (int i = 0; i < c->sanIpCount; i++) free(c->sanIps[i]); free(c->sanIps); }
    if (c->sha1Digest) CFRelease(c->sha1Digest);
    if (c->normIssuer) CFRelease(c->normIssuer);
    if (c->normSubject) CFRelease(c->normSubject);
    free(c->serial);
    free(c->extValue.data);
    free(c->sanValue.data);
    cssm_name_free(c->cssmSubject);
    cssm_name_free(c->cssmIssuer);
    cssm_alg_free(c->cssmAlg);
}

static void policy_finalize(CFTypeRef cf) {
    struct __SecPolicy *p = (struct __SecPolicy *)cf;
    free(p->hostname);
    free(p->oidStr);
    if (p->oid) CFRelease(p->oid);
    if (p->name) CFRelease(p->name);
    if (p->options) CFRelease(p->options);
}

/* Equality and hashing follow the published SecPolicy implementation: the
 * name takes part only when both policies have one. */
static Boolean policy_equal(CFTypeRef cf1, CFTypeRef cf2) {
    struct __SecPolicy *a = (struct __SecPolicy *)cf1, *b = (struct __SecPolicy *)cf2;
    if (a->name && b->name)
        return CFEqual(a->oid, b->oid) && CFEqual(a->name, b->name) && CFEqual(a->options, b->options);
    return CFEqual(a->oid, b->oid) && CFEqual(a->options, b->options);
}

static CFHashCode policy_hash(CFTypeRef cf) {
    struct __SecPolicy *p = (struct __SecPolicy *)cf;
    if (p->name) return CFHash(p->oid) + CFHash(p->name) + CFHash(p->options);
    return CFHash(p->oid) + CFHash(p->options);
}

static void trust_free_evidence(struct __SecTrust *t) {
    for (int i = 0; i < 16; i++) { free(t->statusCodes[i]); t->statusCodes[i] = NULL; }
    free(t->statusEvidence);
    t->statusEvidence = NULL;
}

static void trust_finalize(CFTypeRef cf) {
    struct __SecTrust *t = (struct __SecTrust *)cf;
    trust_free_evidence(t);
    if (t->certs) CFRelease(t->certs);
    if (t->policies) CFRelease(t->policies);
    if (t->anchors) CFRelease(t->anchors);
    if (t->verifyDate) CFRelease(t->verifyDate);
    if (t->exceptions) CFRelease(t->exceptions);
    if (t->pinningPolicyName) CFRelease(t->pinningPolicyName);
    if (t->trustedLogs) CFRelease(t->trustedLogs);
    if (t->ocspResponses) CFRelease(t->ocspResponses);
    if (t->tsRetained) CFRelease(t->tsRetained);
    free(t->chain);
}

static void accesscontrol_finalize(CFTypeRef cf) {
    struct __SecAccessControl *a = (struct __SecAccessControl *)cf;
    if (a->protection) CFRelease(a->protection);
    if (a->constraints) CFRelease(a->constraints);
}
static void acl_finalize(CFTypeRef cf) {
    struct __SecACL *a = (struct __SecACL *)cf;
    if (a->desc) CFRelease(a->desc);
    if (a->apps) CFRelease(a->apps);
    if (a->auths) CFRelease(a->auths);
    if (a->authTags) CFRelease(a->authTags);
}
static void access_finalize(CFTypeRef cf) {
    struct __SecAccess *a = (struct __SecAccess *)cf;
    if (a->descriptor) CFRelease(a->descriptor);
    if (a->acls) CFRelease(a->acls);
}
static void trustedapp_finalize(CFTypeRef cf) {
    struct __SecTrustedApplication *a = (struct __SecTrustedApplication *)cf;
    if (a->pathStr) CFRelease(a->pathStr);
}

static Boolean cert_equal(CFTypeRef a, CFTypeRef b) {
    if (a == b) return true;
    if (!a || !b || CFGetTypeID(a) != CFGetTypeID(b)) return false;
    SecCertificateRef ca = (SecCertificateRef)a, cb = (SecCertificateRef)b;
    return ca->der && cb->der && CFEqual(ca->der, cb->der);
}

static CFHashCode cert_hash(CFTypeRef cf) {
    SecCertificateRef c = (SecCertificateRef)cf;
    return c && c->der ? CFHash(c->der) : 0;
}

static void register_types(void) {
    static const SecRuntimeClass certClass = {0, "SecCertificate", NULL, NULL, cert_finalize, cert_equal, cert_hash, NULL, NULL, NULL, NULL, 0};
    static const SecRuntimeClass policyClass = {0, "SecPolicy", NULL, NULL, policy_finalize, policy_equal, policy_hash, NULL, NULL, NULL, NULL, 0};
    static const SecRuntimeClass trustClass = {0, "SecTrust", NULL, NULL, trust_finalize, NULL, NULL, NULL, NULL, NULL, NULL, 0};
    certTypeID = _CFRuntimeRegisterClass(&certClass);
    policyTypeID = _CFRuntimeRegisterClass(&policyClass);
    trustTypeID = _CFRuntimeRegisterClass(&trustClass);
    static const SecRuntimeClass acClass = {0, "SecAccessControl", NULL, NULL, accesscontrol_finalize, NULL, NULL, NULL, NULL, NULL, NULL, 0};
    static const SecRuntimeClass accessClass = {0, "SecAccess", NULL, NULL, access_finalize, NULL, NULL, NULL, NULL, NULL, NULL, 0};
    static const SecRuntimeClass aclClass = {0, "SecACL", NULL, NULL, acl_finalize, NULL, NULL, NULL, NULL, NULL, NULL, 0};
    static const SecRuntimeClass tappClass = {0, "SecTrustedApplication", NULL, NULL, trustedapp_finalize, NULL, NULL, NULL, NULL, NULL, NULL, 0};
    accessControlTypeID = _CFRuntimeRegisterClass(&acClass);
    accessTypeID = _CFRuntimeRegisterClass(&accessClass);
    aclTypeID = _CFRuntimeRegisterClass(&aclClass);
    trustedAppTypeID = _CFRuntimeRegisterClass(&tappClass);
}

static void ensure_types(void) { pthread_once(&typesOnce, register_types); }

CFTypeID SecCertificateGetTypeID(void) { ensure_types(); return certTypeID; }
CFTypeID SecPolicyGetTypeID(void) { ensure_types(); return policyTypeID; }
CFTypeID SecTrustGetTypeID(void) { ensure_types(); return trustTypeID; }
CFTypeID SecAccessControlGetTypeID(void) { ensure_types(); return accessControlTypeID; }
CFTypeID SecAccessGetTypeID(void) { ensure_types(); return accessTypeID; }
CFTypeID SecACLGetTypeID(void) { ensure_types(); return aclTypeID; }
CFTypeID SecTrustedApplicationGetTypeID(void) { ensure_types(); return trustedAppTypeID; }
#define SEC_MAGIC_AC 0x5ec00021u
#define SEC_MAGIC_ACL 0x5ec00022u
#define SEC_MAGIC_ACCESS 0x5ec00023u
#define SEC_MAGIC_TAPP 0x5ec00024u

#define SEC_MAGIC_CERT 0x5ec00001u
#define SEC_MAGIC_POLICY 0x5ec00002u
#define SEC_MAGIC_TRUST 0x5ec00003u

static bool sec_is_cert(CFTypeRef o) {
    if (!o) return false;
    if (((struct __SecCertificate *)o)->magic == SEC_MAGIC_CERT) return true;
    return CFGetTypeID(o) == SecCertificateGetTypeID();
}

static SecCertificateRef cert_alloc(CFAllocatorRef alloc) {
    ensure_types();
    SecCertificateRef c = (SecCertificateRef)_CFRuntimeCreateInstance(alloc, certTypeID, sizeof(struct __SecCertificate) - sizeof(SecRuntimeBase), NULL);
    if (c) c->magic = SEC_MAGIC_CERT;
    return c;
}

SecCertificateRef sec_cert_create_from_bytes(const uint8_t *bytes, CFIndex len) {
    SecCertificateRef c = cert_alloc(kCFAllocatorDefault);
    if (!c) return NULL;
    c->der = CFDataCreate(kCFAllocatorDefault, bytes, sec_cert_der_length(bytes, len));
    if (!c->der || !sec_parse_cert_into(c, CFDataGetBytePtr(c->der), CFDataGetLength(c->der))) {
        CFRelease(c);
        return NULL;
    }
    return c;
}

SecCertificateRef SecCertificateCreateWithData(CFAllocatorRef alloc, CFDataRef data) {
    (void)alloc;
    if (!data) return NULL;
    return sec_cert_create_from_bytes(CFDataGetBytePtr(data), CFDataGetLength(data));
}

CFDataRef SecCertificateCopyData(SecCertificateRef cert) {
    if (!sec_is_cert(cert)) return NULL;
    return CFDataCreateCopy(kCFAllocatorDefault, cert->der);
}

static CFIndex name_equal(const uint8_t *a, CFIndex alen, const uint8_t *b, CFIndex blen) {
    return alen == blen && memcmp(a, b, alen) == 0;
}

CFDataRef SecCertificateCopyIssuerSequence(SecCertificateRef cert) {
    if (!cert || !cert->issuer) return NULL;
    return CFDataCreate(kCFAllocatorDefault, cert->issuer, cert->issuerLen);
}

CFDataRef SecCertificateCopySubjectSequence(SecCertificateRef cert) {
    if (!cert || !cert->subject) return NULL;
    return CFDataCreate(kCFAllocatorDefault, cert->subject, cert->subjectLen);
}

OSStatus SecCertificateCopyCommonName(SecCertificateRef cert, CFStringRef *cn) {
    static const uint8_t oid_cn[] = {0x55,0x04,0x03};
    if (!cert) return ERR_PARAM;
    if (!cert->subject) return ERR_INTERNAL;
    CFArrayRef names = sec_dn_copy_values(cert->subject, cert->subjectLen, oid_cn, sizeof oid_cn);
    if (!names || CFArrayGetCount(names) == 0) {
        if (names) CFRelease(names);
        return ERR_INTERNAL;
    }
    if (cn) *cn = CFRetain(CFArrayGetValueAtIndex(names, CFArrayGetCount(names) - 1));
    CFRelease(names);
    return 0;
}

CFDataRef SecCertificateCopySerialNumberData(SecCertificateRef cert, CFErrorRef *error) {
    if (error) *error = NULL;
    if (!sec_is_cert(cert) || !cert->serial) {
        if (error) *error = CFErrorCreate(kCFAllocatorDefault, kCFErrorDomainOSStatus, ERR_PARAM, NULL);
        return NULL;
    }
    return CFDataCreate(kCFAllocatorDefault, cert->serial, cert->serialLen);
}

static CFDateRef cert_date_copy(int64_t unixSec) {
    return CFDateCreate(kCFAllocatorDefault, (CFAbsoluteTime)unixSec - 978307200.0);
}

CFDateRef SecCertificateCopyNotValidBeforeDate(SecCertificateRef cert) {
    if (!sec_is_cert(cert)) return NULL;
    return cert_date_copy(cert->notBefore);
}

CFDateRef SecCertificateCopyNotValidAfterDate(SecCertificateRef cert) {
    if (!sec_is_cert(cert)) return NULL;
    return cert_date_copy(cert->notAfter);
}

OSStatus SecCertificateCopyEmailAddresses(SecCertificateRef cert, CFArrayRef *emailAddresses) {
    if (!cert || !emailAddresses) return ERR_PARAM;
    CFArrayRef a = SecCertificateCopyRFC822Names(cert);
    if (!a) a = CFArrayCreate(kCFAllocatorDefault, NULL, 0, &kCFTypeArrayCallBacks);
    *emailAddresses = a;
    return 0;
}

static char *xstrdup_cf(CFStringRef s) {
    char buf[512];
    if (!s || CFGetTypeID(s) != CFStringGetTypeID() || !CFStringGetCString(s, buf, sizeof buf, kCFStringEncodingUTF8)) return NULL;
    size_t n = strlen(buf);
    char *r = malloc(n + 1);
    if (r) memcpy(r, buf, n + 1);
    return r;
}
static uint32_t oid_str_to_der(const char *s, uint8_t *out, uint32_t cap) {
    if (!s || !cap) return 0;
    char *end = NULL;
    unsigned long a = strtoul(s, &end, 10);
    if (end == s || *end != '.') return 0;
    unsigned long b = strtoul(end + 1, &end, 10);
    uint32_t n = 0;
    out[n++] = (uint8_t)(a * 40 + b);
    while (*end == '.') {
        unsigned long v = strtoul(end + 1, &end, 10);
        uint8_t tmp[8];
        int k = 0;
        do { tmp[k++] = (uint8_t)(v & 0x7f); v >>= 7; } while (v && k < 8);
        while (k-- > 0) {
            if (n >= cap) return n;
            out[n++] = (uint8_t)(tmp[k] | (k ? 0x80 : 0));
        }
    }
    return n;
}
static SecPolicyRef policy_new(int kind, bool server, CFStringRef hostname) {
    ensure_types();
    SecPolicyRef p = (SecPolicyRef)_CFRuntimeCreateInstance(kCFAllocatorDefault, policyTypeID, sizeof(struct __SecPolicy) - sizeof(SecRuntimeBase), NULL);
    if (!p) return NULL;
    p->magic = SEC_MAGIC_POLICY;
    p->kind = kind;
    p->server = server;
    p->client = !server && kind == 1;
    p->hostname = xstrdup_cf(hostname);
    p->options = CFDictionaryCreateMutable(kCFAllocatorDefault, 0, &kCFTypeDictionaryKeyCallBacks, &kCFTypeDictionaryValueCallBacks);
    if (p->options && hostname) CFDictionarySetValue((CFMutableDictionaryRef)p->options, CFSTR("SSLHostname"), hostname);
    CFStringRef oidS = kind == 0 ? CFSTR("1.2.840.113635.100.1.2") :
                       kind == 2 ? CFSTR("1.2.840.113635.100.1.21") :
                       kind == 3 ? CFSTR("1.2.840.113635.100.1.19") :
                       kind == 4 ? CFSTR("1.2.840.113635.100.1.8") :
                       kind == 5 ? CFSTR("1.2.840.113635.100.1.9") :
                       kind == 6 ? CFSTR("1.2.840.113635.100.1.16") :
                       kind == 7 ? CFSTR("1.2.840.113635.100.1.20") :
                       server ? CFSTR("1.2.840.113635.100.1.3.1") : CFSTR("1.2.840.113635.100.1.3.2");
    p->oidStr = xstrdup_cf(oidS);
    if (p->oidStr) {
        /* SecPolicyGetOID vends the base SSL OID even though the policy string carries the server/client suffix. */
        const char *derSrc = kind == 1 ? "1.2.840.113635.100.1.3" : p->oidStr;
        p->oidDerLen = oid_str_to_der(derSrc, p->oidDer, (uint32_t)sizeof p->oidDer);
        p->oid = CFStringCreateWithCString(kCFAllocatorDefault, p->oidStr, kCFStringEncodingUTF8);
    }
    const char *n = kind == 0 ? "basicX509" : kind == 1 ? (server ? "sslServer" : "sslClient") : kind == 2 ? "revocation" : kind == 3 ? "MacAppStoreReceipt" : NULL;
    if (n) p->name = CFStringCreateWithCString(kCFAllocatorDefault, n, kCFStringEncodingUTF8);
    return p;
}

CFStringRef SecPolicyGetOidString(SecPolicyRef policy) {
    if (!policy) return NULL;
    return ((struct __SecPolicy *)policy)->oid;
}

CFStringRef SecPolicyGetName(SecPolicyRef policy) {
    if (!policy) return NULL;
    return ((struct __SecPolicy *)policy)->name;
}

void SecPolicySetName(SecPolicyRef policy, CFStringRef policyName) {
    if (!policy || !policyName) return;
    struct __SecPolicy *p = (struct __SecPolicy *)policy;
    CFStringRef old = p->name;
    p->name = CFStringCreateCopy(kCFAllocatorDefault, policyName);
    if (old) CFRelease(old);
}

CFDictionaryRef SecPolicyGetOptions(SecPolicyRef policy) {
    if (!policy) return NULL;
    return ((struct __SecPolicy *)policy)->options;
}

void SecPolicySetOptionsValue(SecPolicyRef policy, CFStringRef key, CFTypeRef value) {
    if (!policy || !key) return;
    struct __SecPolicy *p = (struct __SecPolicy *)policy;
    if (!p->options) {
        if (!value) return;
        p->options = CFDictionaryCreateMutable(kCFAllocatorDefault, 0, &kCFTypeDictionaryKeyCallBacks, &kCFTypeDictionaryValueCallBacks);
    }
    if (!p->options) return;
    if (value) CFDictionarySetValue((CFMutableDictionaryRef)p->options, key, value);
    else CFDictionaryRemoveValue((CFMutableDictionaryRef)p->options, key);
}

SecPolicyRef SecPolicyCreateBasicX509(void) { return policy_new(0, false, NULL); }
SecPolicyRef SecPolicyCreateSSL(Boolean server, CFStringRef hostname) { return policy_new(1, server != 0, hostname); }
SecPolicyRef SecPolicyCreateRevocation(uint64_t revocationFlags) {
    if (revocationFlags == 0 || (revocationFlags & ~0x7full)) return NULL;
    SecPolicyRef p = policy_new(2, false, NULL);
    if (p) p->revFlags = (uint32_t)revocationFlags;
    return p;
}
static int policy_kind_for_oid(CFTypeRef oid, bool *serverOut) {
    static const struct { const char *oid; int kind; bool server; } oids[] = {
        {"1.2.840.113635.100.1.2", 0, true},
        {"1.2.840.113635.100.1.3", 1, true},
        {"1.2.840.113635.100.1.21", 2, true},
        {"1.2.840.113635.100.1.19", 3, true},
    };
    if (serverOut) *serverOut = true;
    if (!oid || CFGetTypeID(oid) != CFStringGetTypeID()) return -1;
    char buf[128];
    if (!CFStringGetCString((CFStringRef)oid, buf, sizeof buf, kCFStringEncodingUTF8)) return -1;
    for (size_t i = 0; i < sizeof oids / sizeof oids[0]; i++) {
        if (strcmp(buf, oids[i].oid) == 0) {
            if (serverOut) *serverOut = oids[i].server;
            return oids[i].kind;
        }
    }
    return -1;
}
SecPolicyRef SecPolicyCreateWithOID(CFTypeRef policyOID) {
    bool server = true;
    int kind = policy_kind_for_oid(policyOID, &server);
    if (kind < 0) return NULL;
    SecPolicyRef p = policy_new(kind, server, NULL);
    if (p) p->client = !server && kind == 1;
    return p;
}
/* OIDs accepted by SecPolicyCreateWithProperties on the host
 * (tools/tests/B102-probe.host.txt): basic, SSL (+server/client suffixes),
 * revocation, MacAppStoreReceipt, SMIME, EAP, code signing, timestamping.
 * Passbook signing (.22) is rejected by the host. */
static int policy_kind_for_properties(CFTypeRef oid, bool *serverOut) {
    static const struct { const char *oid; int kind; bool server; } oids[] = {
        {"1.2.840.113635.100.1.2", 0, true},
        {"1.2.840.113635.100.1.3", 1, true},
        {"1.2.840.113635.100.1.3.1", 1, true},
        {"1.2.840.113635.100.1.3.2", 1, false},
        {"1.2.840.113635.100.1.21", 2, true},
        {"1.2.840.113635.100.1.19", 3, true},
        {"1.2.840.113635.100.1.8", 4, true},
        {"1.2.840.113635.100.1.9", 5, true},
        {"1.2.840.113635.100.1.16", 6, true},
        {"1.2.840.113635.100.1.20", 7, true},
    };
    if (serverOut) *serverOut = true;
    if (!oid || CFGetTypeID(oid) != CFStringGetTypeID()) return -1;
    char buf[128];
    if (!CFStringGetCString((CFStringRef)oid, buf, sizeof buf, kCFStringEncodingUTF8)) return -1;
    for (size_t i = 0; i < sizeof oids / sizeof oids[0]; i++) {
        if (strcmp(buf, oids[i].oid) == 0) {
            if (serverOut) *serverOut = oids[i].server;
            return oids[i].kind;
        }
    }
    return -1;
}
SecPolicyRef SecPolicyCreateWithProperties(CFTypeRef policyIdentifier, CFDictionaryRef properties) {
    bool server = true;
    int kind = policy_kind_for_properties(policyIdentifier, &server);
    if (kind < 0) return NULL;
    CFStringRef name = NULL;
    bool client = false;
    uint32_t flags = 0;
    if (properties && CFGetTypeID(properties) == CFDictionaryGetTypeID()) {
        CFTypeRef nv = CFDictionaryGetValue(properties, CFSTR("SecPolicyName"));
        if (kind == 1 && nv && CFGetTypeID(nv) != CFStringGetTypeID()) return NULL;
        if (nv && CFGetTypeID(nv) == CFStringGetTypeID()) name = (CFStringRef)nv;
        CFTypeRef cv = CFDictionaryGetValue(properties, CFSTR("SecPolicyClient"));
        if (cv && CFGetTypeID(cv) == CFBooleanGetTypeID() && CFBooleanGetValue(cv)) client = true;
        CFTypeRef fv = CFDictionaryGetValue(properties, CFSTR("SecPolicyRevocationFlags"));
        if (fv && CFGetTypeID(fv) == CFNumberGetTypeID()) { long long x = 0; CFNumberGetValue((CFNumberRef)fv, kCFNumberLongLongType, &x); flags = (uint32_t)x; }
    }
    bool effClient = kind == 1 && (client || !server);
    SecPolicyRef p = policy_new(kind, kind == 1 ? !effClient : server, name);
    if (!p) return NULL;
    p->client = effClient;
    p->server = kind == 1 ? !p->client : server;
    p->revFlags = flags;
    return p;
}
/* Policy OID registry, pinned by tools/tests/B68-probe.host.txt. Apple's
 * published SecPolicy sources carry the same entries: the revocation OCSP
 * and CRL OIDs canonicalize to the revocation policy OID. */
static const struct { const char *in; const char *out; } policyOidMap[] = {
    {"1.2.840.113635.100.1.2", "1.2.840.113635.100.1.2"},
    {"1.2.840.113635.100.1.3", "1.2.840.113635.100.1.3"},
    {"1.2.840.113635.100.1.6", "1.2.840.113635.100.1.21"},
    {"1.2.840.113635.100.1.7", "1.2.840.113635.100.1.21"},
    {"1.2.840.113635.100.1.8", "1.2.840.113635.100.1.8"},
    {"1.2.840.113635.100.1.9", "1.2.840.113635.100.1.9"},
    {"1.2.840.113635.100.1.10", "1.2.840.113635.100.1.10"},
    {"1.2.840.113635.100.1.11", "1.2.840.113635.100.1.11"},
    {"1.2.840.113635.100.1.12", "1.2.840.113635.100.1.12"},
    {"1.2.840.113635.100.1.14", "1.2.840.113635.100.1.14"},
    {"1.2.840.113635.100.1.15", "1.2.840.113635.100.1.15"},
    {"1.2.840.113635.100.1.16", "1.2.840.113635.100.1.16"},
    {"1.2.840.113635.100.1.17", "1.2.840.113635.100.1.17"},
    {"1.2.840.113635.100.1.18", "1.2.840.113635.100.1.18"},
    {"1.2.840.113635.100.1.19", "1.2.840.113635.100.1.19"},
    {"1.2.840.113635.100.1.20", "1.2.840.113635.100.1.20"},
    {"1.2.840.113635.100.1.21", "1.2.840.113635.100.1.21"},
    {"1.2.840.113635.100.1.22", "1.2.840.113635.100.1.22"},
    {"1.2.840.113635.100.1.23", "1.2.840.113635.100.1.23"},
    {"1.2.840.113635.100.1.24", "1.2.840.113635.100.1.24"},
    {"1.2.840.113635.100.1.25", "1.2.840.113635.100.1.25"},
    {"1.2.840.113635.100.1.26", "1.2.840.113635.100.1.26"},
    {"1.2.840.113635.100.1.27", "1.2.840.113635.100.1.27"},
    {"1.2.840.113635.100.1.34", "1.2.840.113635.100.1.34"},
    {"1.2.840.113635.100.1.40", "1.2.840.113635.100.1.40"},
};
#define POLICY_OID_MAP_COUNT (sizeof policyOidMap / sizeof policyOidMap[0])

/* Legacy private policy names accepted by the OID lookup. */
static const struct { const char *name; const char *oid; } policyNameMap[] = {
    {"basicX509", "1.2.840.113635.100.1.2"},
    {"sslServer", "1.2.840.113635.100.1.3"},
    {"sslClient", "1.2.840.113635.100.1.3"},
    {"SMIME", "1.2.840.113635.100.1.8"},
    {"eapServer", "1.2.840.113635.100.1.9"},
    {"eapClient", "1.2.840.113635.100.1.9"},
    {"revocation", "1.2.840.113635.100.1.21"},
};
#define POLICY_NAME_MAP_COUNT (sizeof policyNameMap / sizeof policyNameMap[0])

static CFStringRef policyOidStrings[POLICY_OID_MAP_COUNT];
static pthread_once_t policyOidOnce = PTHREAD_ONCE_INIT;
static void policy_oid_strings_init(void) {
    for (size_t i = 0; i < POLICY_OID_MAP_COUNT; i++)
        policyOidStrings[i] = CFStringCreateWithCString(kCFAllocatorDefault, policyOidMap[i].out, kCFStringEncodingUTF8);
}

static bool der_to_oid_str(const uint8_t *d, size_t n, char *out, size_t cap) {
    if (!d || n < 1 || cap < 8) return false;
    unsigned a = d[0] / 40, b = d[0] % 40;
    if (a > 2) { a = 2; b = d[0] - 80; }
    size_t len = (size_t)snprintf(out, cap, "%u.%u", a, b);
    uint64_t v = 0;
    bool pending = false;
    for (size_t i = 1; i < n; i++) {
        if (v > (UINT64_MAX >> 7)) return false;
        v = (v << 7) | (d[i] & 0x7f);
        pending = true;
        if (!(d[i] & 0x80)) {
            if (len >= cap) return false;
            int w = snprintf(out + len, cap - len, ".%llu", (unsigned long long)v);
            if (w < 0 || (size_t)w >= cap - len) return false;
            len += (size_t)w;
            v = 0;
            pending = false;
        }
    }
    return !pending;
}

static bool policy_der_for_string(CFStringRef s, uint8_t *out, uint32_t cap, uint32_t *len) {
    char buf[512];
    if (!s || !CFStringGetCString(s, buf, sizeof buf, kCFStringEncodingUTF8)) return false;
    const char *canon = NULL;
    for (size_t i = 0; i < POLICY_NAME_MAP_COUNT && !canon; i++)
        if (strcmp(buf, policyNameMap[i].name) == 0) canon = policyNameMap[i].oid;
    for (size_t i = 0; i < POLICY_OID_MAP_COUNT && !canon; i++)
        if (strcmp(buf, policyOidMap[i].in) == 0) canon = policyOidMap[i].out;
    if (!canon) return false;
    *len = oid_str_to_der(canon, out, cap);
    return *len > 0;
}

CFStringRef SecPolicyGetStringForOID(CSSM_OID *oid) {
    if (!oid || !oid->Data) return NULL;
    char buf[512];
    if (!der_to_oid_str(oid->Data, oid->Length, buf, sizeof buf)) return NULL;
    pthread_once(&policyOidOnce, policy_oid_strings_init);
    for (size_t i = 0; i < POLICY_OID_MAP_COUNT; i++)
        if (strcmp(buf, policyOidMap[i].in) == 0) return policyOidStrings[i];
    return NULL;
}

OSStatus SecPolicyGetOID(SecPolicyRef policy, CSSM_OID *oid) {
    if (!policy || !oid) return ERR_PARAM;
    struct __SecPolicy *p = (struct __SecPolicy *)policy;
    if (p->magic != SEC_MAGIC_POLICY && CFGetTypeID(policy) != SecPolicyGetTypeID()) return ERR_PARAM;
    if (p->oidDerLen) {
        oid->Length = p->oidDerLen;
        oid->Data = p->oidDer;
        return 0;
    }
    uint32_t len = 0;
    if (!policy_der_for_string(p->oid, p->oidDer, (uint32_t)sizeof p->oidDer, &len)) return -67585;
    p->oidDerLen = len;
    oid->Length = len;
    oid->Data = p->oidDer;
    return 0;
}

/* Generic policy constructor: Apple's published SecPolicyCreate requires both
 * an OID and an options dictionary, keeps the caller's dictionary (so later
 * mutations are visible), and leaves the OID string untouched. */
SecPolicyRef SecPolicyCreate(CFStringRef oid, CFStringRef name, CFDictionaryRef options) {
    if (!oid || !options) return NULL;
    ensure_types();
    SecPolicyRef p = (SecPolicyRef)_CFRuntimeCreateInstance(kCFAllocatorDefault, policyTypeID, sizeof(struct __SecPolicy) - sizeof(SecRuntimeBase), NULL);
    if (!p) return NULL;
    p->magic = SEC_MAGIC_POLICY;
    p->kind = -1;
    p->server = true;
    p->oid = CFStringCreateCopy(kCFAllocatorDefault, oid);
    p->oidStr = xstrdup_cf(oid);
    if (name) p->name = CFStringCreateCopy(kCFAllocatorDefault, name);
    p->options = (CFDictionaryRef)CFRetain(options);
    if (p->oidStr) {
        if (strcmp(p->oidStr, "1.2.840.113635.100.1.2") == 0) p->kind = 0;
        else if (strcmp(p->oidStr, "1.2.840.113635.100.1.3") == 0) p->kind = 1;
        else if (strcmp(p->oidStr, "1.2.840.113635.100.1.21") == 0) p->kind = 2;
    }
    return p;
}

void SecPolicySetSSLHostname(SecPolicyRef policy, CFStringRef hostname) {
    if (!policy || !hostname) return;
    struct __SecPolicy *p = (struct __SecPolicy *)policy;
    SecPolicySetOptionsValue(policy, CFSTR("SSLHostname"), hostname);
    char *s = xstrdup_cf(hostname);
    if (s) { free(p->hostname); p->hostname = s; }
}

CFStringRef SecPolicyGetCompatibilityOidString(SecPolicyRef policy) {
    if (!policy) return NULL;
    struct __SecPolicy *p = (struct __SecPolicy *)policy;
    if (p->oidStr && (strcmp(p->oidStr, "1.2.840.113635.100.1.3.1") == 0 ||
                      strcmp(p->oidStr, "1.2.840.113635.100.1.3.2") == 0))
        return CFSTR("1.2.840.113635.100.1.3");
    return p->oid;
}

static bool is_cert_obj(CFTypeRef o) { return sec_is_cert(o); }

static CFArrayRef certs_array_from(CFTypeRef certificates) {
    if (!certificates) return NULL;
    if (CFGetTypeID(certificates) == CFArrayGetTypeID()) {
        CFArrayRef in = (CFArrayRef)certificates;
        CFIndex n = CFArrayGetCount(in);
        CFMutableArrayRef out = CFArrayCreateMutable(kCFAllocatorDefault, n, &kCFTypeArrayCallBacks);
        for (CFIndex i = 0; i < n; i++) {
            CFTypeRef v = CFArrayGetValueAtIndex(in, i);
            if (is_cert_obj(v)) CFArrayAppendValue(out, v);
        }
        return out;
    }
    if (is_cert_obj(certificates)) {
        CFTypeRef vals[1] = { certificates };
        return CFArrayCreate(kCFAllocatorDefault, vals, 1, &kCFTypeArrayCallBacks);
    }
    return NULL;
}

static bool is_policy_obj(CFTypeRef o) {
    return o && (CFGetTypeID(o) == SecPolicyGetTypeID() || ((struct __SecPolicy *)o)->magic == SEC_MAGIC_POLICY);
}
static bool policies_valid(CFTypeRef policies) {
    if (!policies) return false;
    ensure_types();
    if (CFGetTypeID(policies) == CFArrayGetTypeID()) {
        if (CFArrayGetCount((CFArrayRef)policies) == 0) return false;
        for (CFIndex i = 0; i < CFArrayGetCount((CFArrayRef)policies); i++)
            if (!is_policy_obj(CFArrayGetValueAtIndex((CFArrayRef)policies, i))) return false;
        return true;
    }
    return is_policy_obj(policies);
}
static CFArrayRef policies_array_from(CFTypeRef policies) {
    if (!policies) return NULL;
    if (CFGetTypeID(policies) == CFArrayGetTypeID()) return CFArrayCreateCopy(kCFAllocatorDefault, (CFArrayRef)policies);
    CFTypeRef vals[1] = { policies };
    return CFArrayCreate(kCFAllocatorDefault, vals, 1, &kCFTypeArrayCallBacks);
}

OSStatus SecTrustCreateWithCertificates(CFTypeRef certificates, CFTypeRef policies, SecTrustRef *trust) {
    if (!certificates) return ERR_PARAM;
    CFArrayRef certInputs = certs_array_from(certificates);
    if (!certInputs || CFArrayGetCount(certInputs) == 0) {
        if (certInputs) CFRelease(certInputs);
        return ERR_PARAM;
    }
    if (policies && !policies_valid(policies)) {
        CFRelease(certInputs);
        return ERR_PARAM;
    }
    if (!trust) {
        CFRelease(certInputs);
        return 0;
    }
    ensure_types();
    SecTrustRef t = (SecTrustRef)_CFRuntimeCreateInstance(kCFAllocatorDefault, trustTypeID, sizeof(struct __SecTrust) - sizeof(SecRuntimeBase), NULL);
    if (!t) {
        CFRelease(certInputs);
        return ERR_PARAM;
    }
    t->magic = SEC_MAGIC_TRUST;
    t->certs = certInputs;
    t->policies = policies_array_from(policies);
    *trust = t;
    return 0;
}

OSStatus SecTrustSetPolicies(SecTrustRef trust, CFTypeRef policies) {
    if (!trust || !policies_valid(policies)) return ERR_PARAM;
    if (trust->policies) CFRelease(trust->policies);
    trust->policies = policies_array_from(policies);
    trust->evaluated = false;
    return 0;
}

OSStatus SecTrustCopyPolicies(SecTrustRef trust, CFArrayRef *policies) {
    if (!trust || !policies) return ERR_PARAM;
    *policies = trust->policies ? CFArrayCreateCopy(kCFAllocatorDefault, trust->policies) : CFArrayCreate(kCFAllocatorDefault, NULL, 0, &kCFTypeArrayCallBacks);
    return 0;
}

OSStatus SecTrustSetAnchorCertificates(SecTrustRef trust, CFArrayRef anchors) {
    if (!trust) return ERR_PARAM;
    if (anchors && CFGetTypeID(anchors) != CFArrayGetTypeID()) return ERR_PARAM;
    if (trust->anchors) CFRelease(trust->anchors);
    trust->anchors = anchors ? CFArrayCreateCopy(kCFAllocatorDefault, anchors) : NULL;
    trust->anchorsSet = anchors != NULL;
    trust->anchorsOnly = anchors != NULL;
    trust->chainBuilt = false;
    trust->evaluated = false;
    return 0;
}

OSStatus SecTrustSetAnchorCertificatesOnly(SecTrustRef trust, Boolean only) {
    if (!trust) return ERR_PARAM;
    trust->anchorsOnly = only != 0;
    trust->chainBuilt = false;
    trust->evaluated = false;
    return 0;
}

OSStatus SecTrustCopyCustomAnchorCertificates(SecTrustRef trust, CFArrayRef *anchors) {
    if (!trust || !anchors) return ERR_PARAM;
    *anchors = trust->anchors ? CFArrayCreateCopy(kCFAllocatorDefault, trust->anchors) : NULL;
    return 0;
}

OSStatus SecTrustSetVerifyDate(SecTrustRef trust, CFDateRef date) {
    if (!trust || !date) return ERR_PARAM;
    if (trust->verifyDate) CFRelease(trust->verifyDate);
    trust->verifyDate = date ? (CFDateRef)CFRetain(date) : NULL;
    trust->evaluated = false;
    return 0;
}

static pthread_mutex_t default_roots_lock = PTHREAD_MUTEX_INITIALIZER;
static SecCertificateRef *default_roots_cache = NULL;
static CFIndex default_roots_count = 0;
static X509_STORE *default_x509_store = NULL;
static bool default_roots_loaded = false;
static time_t default_roots_mtime = 0;
static off_t default_roots_size = 0;
static char default_roots_path_used[512] = {0};

static const char *resolve_ca_bundle_path(void) {
    const char *env = getenv("EDEN_SSL_CERT_FILE");
    if (env && env[0] && access(env, R_OK) == 0) return env;
    if (access("/etc/ssl/cert.pem", R_OK) == 0) return "/etc/ssl/cert.pem";
    if (access("/System/Library/OpenSSL/cert.pem", R_OK) == 0) return "/System/Library/OpenSSL/cert.pem";
    if (access("/etc/ssl/certs/ca-certificates.crt", R_OK) == 0) return "/etc/ssl/certs/ca-certificates.crt";
    return "/etc/ssl/cert.pem";
}

SecCertificateRef *sec_default_roots(CFIndex *count_out) {
    pthread_mutex_lock(&default_roots_lock);
    const char *ca_path = resolve_ca_bundle_path();
    struct stat st;
    bool have_stat = (stat(ca_path, &st) == 0);
    bool path_changed = (strcmp(default_roots_path_used, ca_path) != 0);
    bool need_reload = !default_roots_loaded || path_changed ||
                       (have_stat && (st.st_mtime != default_roots_mtime || st.st_size != default_roots_size));
    if (need_reload) {
        default_roots_loaded = true;
        snprintf(default_roots_path_used, sizeof default_roots_path_used, "%s", ca_path);
        if (default_roots_cache) {
            for (CFIndex i = 0; i < default_roots_count; i++) CFRelease(default_roots_cache[i]);
            free(default_roots_cache);
            default_roots_cache = NULL;
            default_roots_count = 0;
        }
        if (default_x509_store) {
            X509_STORE_free(default_x509_store);
            default_x509_store = NULL;
        }
        BIO *bio = BIO_new_file(ca_path, "rb");
        if (!bio) {
            sec_unimpl_once("default roots /etc/ssl/cert.pem missing");
        } else {
            if (have_stat) {
                default_roots_mtime = st.st_mtime;
                default_roots_size = st.st_size;
            }
            default_x509_store = X509_STORE_new();
            X509 *x = NULL;
            while ((x = PEM_read_bio_X509(bio, NULL, NULL, NULL)) != NULL) {
                if (default_x509_store) X509_STORE_add_cert(default_x509_store, x);
                int dlen = i2d_X509(x, NULL);
                if (dlen > 0) {
                    uint8_t *der = malloc((size_t)dlen);
                    if (der) {
                        uint8_t *p = der;
                        if (i2d_X509(x, &p) == dlen) {
                            SecCertificateRef c = sec_cert_create_from_bytes(der, (CFIndex)dlen);
                            if (c) {
                                SecCertificateRef *nl = realloc(default_roots_cache, sizeof(SecCertificateRef) * (size_t)(default_roots_count + 1));
                                if (nl) { default_roots_cache = nl; default_roots_cache[default_roots_count++] = c; }
                                else CFRelease(c);
                            }
                        }
                        free(der);
                    }
                }
                X509_free(x);
            }
            BIO_free(bio);
        }
    }
    if (count_out) *count_out = default_roots_count;
    SecCertificateRef *res = default_roots_cache;
    pthread_mutex_unlock(&default_roots_lock);
    return res;
}

static CFMutableDictionaryRef ts_load(uint32_t domain);

static int ts_parse_result(CFTypeRef settings) {
    if (!settings) return 1;
    if (CFGetTypeID(settings) == CFDictionaryGetTypeID()) {
        CFTypeRef rv = CFDictionaryGetValue((CFDictionaryRef)settings, CFSTR("kSecTrustSettingsResult"));
        if (!rv) return 1;
        if (CFGetTypeID(rv) == CFNumberGetTypeID()) {
            long v = 0;
            CFNumberGetValue((CFNumberRef)rv, kCFNumberLongType, &v);
            return (int)v;
        }
        return 1;
    }
    if (CFGetTypeID(settings) == CFArrayGetTypeID()) {
        CFArrayRef arr = (CFArrayRef)settings;
        CFIndex n = CFArrayGetCount(arr);
        if (n == 0) return 1;
        int best = 0;
        for (CFIndex i = 0; i < n; i++) {
            int r = ts_parse_result(CFArrayGetValueAtIndex(arr, i));
            if (r == 3) return 3;
            if (r == 1 || r == 2) best = r;
        }
        return best;
    }
    return 0;
}

static int ts_eval_cert(SecCertificateRef cert) {
    if (!cert || !cert->der) return 0;
    CFStringRef key = SecTrustSettingsCertHashStrFromCert(cert);
    if (!key) return 0;
    int res = 0;
    for (uint32_t dom = 0; dom <= 1; dom++) {
        CFMutableDictionaryRef db = ts_load(dom);
        if (!db) continue;
        CFTypeRef v = CFDictionaryGetValue(db, key);
        if (v && CFGetTypeID(v) == CFDictionaryGetTypeID()) {
            CFTypeRef ts = CFDictionaryGetValue((CFDictionaryRef)v, CFSTR("TrustSettings"));
            res = ts_parse_result(ts);
            CFRelease(db);
            if (res != 0) break;
        } else {
            CFRelease(db);
        }
    }
    CFRelease(key);
    return res;
}

static CFArrayRef ts_copy_trusted_certs(void) {
    CFMutableArrayRef out = CFArrayCreateMutable(kCFAllocatorDefault, 0, &kCFTypeArrayCallBacks);
    if (!out) return NULL;
    for (uint32_t dom = 0; dom <= 1; dom++) {
        CFMutableDictionaryRef db = ts_load(dom);
        if (!db) continue;
        CFIndex n = CFDictionaryGetCount(db);
        if (n > 0) {
            const void **vs = malloc(sizeof(void *) * (size_t)n);
            if (vs) {
                CFDictionaryGetKeysAndValues(db, NULL, vs);
                for (CFIndex i = 0; i < n; i++) {
                    CFTypeRef v = vs[i];
                    if (!v || CFGetTypeID(v) != CFDictionaryGetTypeID()) continue;
                    CFTypeRef ts = CFDictionaryGetValue((CFDictionaryRef)v, CFSTR("TrustSettings"));
                    int r = ts_parse_result(ts);
                    if (r != 1 && r != 2) continue;
                    CFTypeRef der = CFDictionaryGetValue((CFDictionaryRef)v, CFSTR("Cert"));
                    if (!der || CFGetTypeID(der) != CFDataGetTypeID()) continue;
                    SecCertificateRef c = SecCertificateCreateWithData(kCFAllocatorDefault, (CFDataRef)der);
                    if (c) { CFArrayAppendValue(out, c); CFRelease(c); }
                }
                free(vs);
            }
        }
        CFRelease(db);
    }
    return out;
}

static bool der_in_anchors(SecTrustRef t, SecCertificateRef c, bool from_default) {
    const uint8_t *cd = CFDataGetBytePtr(c->der);
    CFIndex cl = CFDataGetLength(c->der);
    if (t->anchors) {
        CFIndex n = CFArrayGetCount(t->anchors);
        for (CFIndex i = 0; i < n; i++) {
            SecCertificateRef a = (SecCertificateRef)CFArrayGetValueAtIndex(t->anchors, i);
            if (a && a->der && CFDataGetLength(a->der) == cl && memcmp(CFDataGetBytePtr(a->der), cd, cl) == 0) return true;
        }
    }
    if (from_default) {
        CFIndex n = 0;
        SecCertificateRef *roots = sec_default_roots(&n);
        for (CFIndex i = 0; i < n; i++) {
            SecCertificateRef a = roots[i];
            if (a->der && CFDataGetLength(a->der) == cl && memcmp(CFDataGetBytePtr(a->der), cd, cl) == 0) return true;
        }
    }
    return false;
}

static void build_chain(SecTrustRef t) {
    if (t->chainBuilt) return;
    t->chainBuilt = true;
    t->chainComplete = false;
    free(t->chain);
    t->chain = NULL;
    t->chainCount = 0;
    if (t->tsRetained) { CFRelease(t->tsRetained); t->tsRetained = NULL; }
    CFIndex cap = 0;
    CFIndex inputn = CFArrayGetCount(t->certs);
    if (inputn == 0) return;
    bool use_default = !t->anchorsOnly;
    bool explicit_anchors = t->anchorsSet;
    CFIndex defn = 0;
    SecCertificateRef *defroots = use_default ? sec_default_roots(&defn) : NULL;
    CFArrayRef tsAnchors = use_default ? ts_copy_trusted_certs() : NULL;
    t->tsRetained = tsAnchors;
    CFIndex tsn = tsAnchors ? CFArrayGetCount(tsAnchors) : 0;
    CFIndex anchorn = t->anchors ? CFArrayGetCount(t->anchors) : 0;
    CFIndex pooln = (inputn - 1) + anchorn + tsn + defn;
    bool *used = calloc((size_t)pooln + 2, sizeof(bool));
    SecCertificateRef *pool = malloc(sizeof(SecCertificateRef) * (size_t)(pooln ? pooln : 1));
    bool *poolIsAnchor = calloc((size_t)(pooln ? pooln : 1), sizeof(bool));
    CFIndex pi = 0;
    for (CFIndex i = 1; i < inputn; i++) pool[pi++] = (SecCertificateRef)CFArrayGetValueAtIndex(t->certs, i);
    if (t->anchors) for (CFIndex i = 0; i < anchorn; i++) { pool[pi] = (SecCertificateRef)CFArrayGetValueAtIndex(t->anchors, i); poolIsAnchor[pi] = true; pi++; }
    if (tsAnchors) for (CFIndex i = 0; i < tsn; i++) { pool[pi] = (SecCertificateRef)CFArrayGetValueAtIndex(tsAnchors, i); poolIsAnchor[pi] = true; pi++; }
    if (use_default) for (CFIndex i = 0; i < defn; i++) { pool[pi] = defroots[i]; poolIsAnchor[pi] = true; pi++; }
    (void)explicit_anchors;
    cap = pooln + 1;
    t->chain = malloc(sizeof(SecCertificateRef) * (size_t)cap);
    t->chain[t->chainCount++] = (SecCertificateRef)CFArrayGetValueAtIndex(t->certs, 0);
    if (der_in_anchors(t, t->chain[0], use_default)) t->chainComplete = true;
    if (!t->chainComplete && use_default) {
        int tsr = ts_eval_cert(t->chain[0]);
        if (tsr == 1 || tsr == 2) t->chainComplete = true;
    }
    if (!t->chainComplete && (t->options & 0x40u)) {
        SecCertificateRef leaf0 = t->chain[0];
        if (name_equal(leaf0->subject, leaf0->subjectLen, leaf0->issuer, leaf0->issuerLen) && sec_verify_signature(leaf0, leaf0)) t->chainComplete = true;
    }
    while (!t->chainComplete && t->chainCount <= pooln) {
        SecCertificateRef cur = t->chain[t->chainCount - 1];
        if (name_equal(cur->subject, cur->subjectLen, cur->issuer, cur->issuerLen)) break;
        int found = -1;
        for (CFIndex i = 0; i < pooln; i++) {
            if (used[i]) continue;
            SecCertificateRef cand = pool[i];
            if (!cand || !name_equal(cand->subject, cand->subjectLen, cur->issuer, cur->issuerLen)) continue;
            if (!sec_verify_signature(cur, cand)) continue;
            found = (int)i;
            if (poolIsAnchor[i] || der_in_anchors(t, cand, use_default)) break;
        }
        if (found < 0) break;
        used[found] = true;
        t->chain[t->chainCount++] = pool[found];
        if (poolIsAnchor[found] || der_in_anchors(t, pool[found], use_default)) t->chainComplete = true;
        else if (use_default) {
            int tsr = ts_eval_cert(pool[found]);
            if (tsr == 1 || tsr == 2) t->chainComplete = true;
        }
    }
    free(used); free(pool); free(poolIsAnchor);
}

static uint32_t puny_adapt(uint32_t delta, uint32_t numpoints, bool firsttime) {
    delta = firsttime ? (delta / 700) : (delta >> 1);
    delta += delta / numpoints;
    uint32_t k = 0;
    while (delta > 455) { delta /= 35; k += 36; }
    return k + (36 * delta) / (delta + 38);
}
static char puny_digit(uint32_t d) { return (char)(d < 26 ? ('a' + d) : ('0' + (d - 26))); }

static bool idna_label_to_ascii(const char *src, size_t slen, char *out, size_t cap) {
    bool ascii = true;
    for (size_t i = 0; i < slen; i++) {
        if ((unsigned char)src[i] >= 0x80) { ascii = false; break; }
    }
    if (ascii) {
        if (slen >= cap) return false;
        for (size_t i = 0; i < slen; i++) out[i] = (char)tolower((unsigned char)src[i]);
        out[slen] = 0;
        return true;
    }
    uint32_t cps[256];
    size_t ncp = 0;
    size_t i = 0;
    while (i < slen && ncp < 256) {
        unsigned char b = (unsigned char)src[i];
        uint32_t cp = 0;
        if (b < 0x80) { cp = (uint32_t)tolower(b); i += 1; }
        else if ((b & 0xE0) == 0xC0 && i + 1 < slen) { cp = ((uint32_t)(b & 0x1F) << 6) | (src[i + 1] & 0x3F); i += 2; }
        else if ((b & 0xF0) == 0xE0 && i + 2 < slen) { cp = ((uint32_t)(b & 0x0F) << 12) | ((uint32_t)(src[i + 1] & 0x3F) << 6) | (src[i + 2] & 0x3F); i += 3; }
        else if ((b & 0xF8) == 0xF0 && i + 3 < slen) { cp = ((uint32_t)(b & 0x07) << 18) | ((uint32_t)(src[i + 1] & 0x3F) << 12) | ((uint32_t)(src[i + 2] & 0x3F) << 6) | (src[i + 3] & 0x3F); i += 4; }
        else return false;
        cps[ncp++] = cp;
    }
    size_t pos = 0;
    if (cap < 5) return false;
    memcpy(out, "xn--", 4); pos = 4;
    uint32_t bcount = 0;
    for (size_t j = 0; j < ncp; j++) {
        if (cps[j] < 0x80) {
            if (pos + 1 >= cap) return false;
            out[pos++] = (char)cps[j];
            bcount++;
        }
    }
    uint32_t h = bcount;
    if (bcount > 0) {
        if (pos + 1 >= cap) return false;
        out[pos++] = '-';
    }
    uint32_t n = 128, delta = 0, bias = 72;
    while (h < ncp) {
        uint32_t m = 0x110000u;
        for (size_t j = 0; j < ncp; j++) if (cps[j] >= n && cps[j] < m) m = cps[j];
        if (m == 0x110000u) return false;
        delta += (m - n) * (h + 1);
        n = m;
        for (size_t j = 0; j < ncp; j++) {
            if (cps[j] < n) delta++;
            else if (cps[j] == n) {
                uint32_t q = delta;
                for (uint32_t k = 36; ; k += 36) {
                    uint32_t t = (k <= bias) ? 1 : (k >= bias + 26 ? 26 : k - bias);
                    if (q < t) break;
                    if (pos + 1 >= cap) return false;
                    out[pos++] = puny_digit(t + (q - t) % (36 - t));
                    q = (q - t) / (36 - t);
                }
                if (pos + 1 >= cap) return false;
                out[pos++] = puny_digit(q);
                bias = puny_adapt(delta, h + 1, h == bcount);
                delta = 0;
                h++;
            }
        }
        delta++; n++;
    }
    out[pos] = 0;
    return true;
}

static bool idna_to_ascii(const char *in, char *out, size_t cap) {
    if (!in || !cap) return false;
    size_t opos = 0;
    const char *p = in;
    while (*p) {
        const char *dot = strchr(p, '.');
        size_t llen = dot ? (size_t)(dot - p) : strlen(p);
        char lbuf[256];
        if (!idna_label_to_ascii(p, llen, lbuf, sizeof lbuf)) return false;
        size_t alen = strlen(lbuf);
        if (opos + alen + (dot ? 2 : 1) > cap) return false;
        memcpy(out + opos, lbuf, alen);
        opos += alen;
        if (dot) { out[opos++] = '.'; p = dot + 1; }
        else break;
    }
    out[opos] = 0;
    return true;
}

static bool ip_literal_matches(const char *a, const char *b) {
    char ba[128], bb[128];
    size_t la = strlen(a), lb = strlen(b);
    if (la >= 2 && a[0] == '[' && a[la - 1] == ']') { a++; la -= 2; }
    if (lb >= 2 && b[0] == '[' && b[lb - 1] == ']') { b++; lb -= 2; }
    if (la >= sizeof ba || lb >= sizeof bb) return false;
    memcpy(ba, a, la); ba[la] = 0;
    memcpy(bb, b, lb); bb[lb] = 0;
    uint8_t addrA[16], addrB[16];
    if (inet_pton(AF_INET, ba, addrA) == 1 && inet_pton(AF_INET, bb, addrB) == 1)
        return memcmp(addrA, addrB, 4) == 0;
    if (inet_pton(AF_INET6, ba, addrA) == 1 && inet_pton(AF_INET6, bb, addrB) == 1)
        return memcmp(addrA, addrB, 16) == 0;
    return false;
}

static bool hostname_matches(const char *pat, const char *host) {
    if (!pat || !host) return false;
    if (ip_literal_matches(pat, host)) return true;
    char apat[512], ahost[512];
    const char *p = idna_to_ascii(pat, apat, sizeof apat) ? apat : pat;
    const char *h = idna_to_ascii(host, ahost, sizeof ahost) ? ahost : host;
    if (p[0] == '*' && p[1] == '.') {
        const char *suffix = p + 1;
        size_t hlen = strlen(h), slen = strlen(suffix);
        if (hlen <= slen) return false;
        if (strcasecmp(h + hlen - slen, suffix) != 0) return false;
        const char *label_end = h + hlen - slen;
        if (label_end == h) return false;
        for (const char *q = h; q < label_end; q++) if (*q == '.') return false;
        return true;
    }
    return strcasecmp(p, h) == 0;
}

static void fail_trust(SecTrustRef t, OSStatus status, CFIndex result) {
    t->evalStatus = status;
    t->evalResult = result;
}

/* Subtype ranks follow SecTrustInternal.h SecTrustErrorSubType order (lower wins). */
#define SUBTYPE_BLOCKED 0
#define SUBTYPE_COMPLIANCE 5
#define SUBTYPE_TRUST 7
#define SUBTYPE_USAGE 8
#define SUBTYPE_NAME 9
#define SUBTYPE_EXPIRED 10

static void add_fail(SecTrustRef t, CFIndex certIx, const char *name, int cssmCode, OSStatus status, int subtype) {
    if (certIx < 0 || certIx >= 16) return;
    for (int i = 0; i < t->failCount[certIx]; i++) {
        if (!strcmp(t->fails[certIx][i].name, name)) return;
    }
    if (t->failCount[certIx] >= 8) return;
    int n = t->failCount[certIx]++;
    t->fails[certIx][n].name = name;
    t->fails[certIx][n].cssmCode = cssmCode;
    t->fails[certIx][n].status = status;
    t->fails[certIx][n].subtype = subtype;
}

static bool der_in_default_roots(SecCertificateRef c) {
    if (!c || !c->der) return false;
    const uint8_t *cd = CFDataGetBytePtr(c->der);
    CFIndex cl = CFDataGetLength(c->der);
    CFIndex n = 0;
    SecCertificateRef *roots = sec_default_roots(&n);
    for (CFIndex i = 0; i < n; i++) {
        if (roots[i] && roots[i]->der && CFDataGetLength(roots[i]->der) == cl && !memcmp(CFDataGetBytePtr(roots[i]->der), cd, cl)) return true;
    }
    return false;
}

static bool validity_period_too_long(SecTrustRef t, SecCertificateRef leaf) {
    int64_t period = leaf->notAfter - leaf->notBefore;
    double nbCF = (double)leaf->notBefore - 978307200.0;
    bool systemRoot = t->chainComplete && t->chainCount > 0 &&
        der_in_default_roots(t->chain[t->chainCount - 1]) &&
        !der_in_anchors(t, t->chain[t->chainCount - 1], false);
    if (systemRoot) {
        int64_t maxPeriod;
        if (nbCF < 489024000.0) maxPeriod = (int64_t)60 * 60 * 24 * (365 * 5 + 2) + 3600;
        else if (nbCF < 541555200.0) maxPeriod = (int64_t)60 * 60 * 24 * (365 * 3 + 2 * 31 + 30 + 1) + 3600;
        else maxPeriod = (int64_t)60 * 60 * 24 * 825 + 3600;
        return period > maxPeriod;
    }
    if (nbCF > 583628400.0) return period > (int64_t)60 * 60 * 24 * 825 + 3600;
    return false;
}

static void evaluate_core(SecTrustRef t) {
    build_chain(t);
    t->evalStatus = 0;
    t->evalResult = 4;
    for (int i = 0; i < 16; i++) t->failCount[i] = 0;
    double cfnow = t->verifyDate ? CFDateGetAbsoluteTime(t->verifyDate) : CFAbsoluteTimeGetCurrent();
    int64_t epoch = (int64_t)(cfnow + 978307200.0);
    bool allowExpired = (t->options & 0x1u) != 0;
    bool allowExpiredRoot = (t->options & 0x8u) != 0;
    t->temporalFail = false;
    for (CFIndex i = 0; i < t->chainCount; i++) {
        SecCertificateRef c = t->chain[i];
        bool isAnchor = t->chainComplete && i == t->chainCount - 1;
        if (allowExpired || (isAnchor && allowExpiredRoot)) continue;
        if (epoch < c->notBefore) {
            t->temporalFail = true;
            add_fail(t, i, "TemporalValidity", -2147409655, ERR_CERT_NOT_YET, SUBTYPE_EXPIRED);
        } else if (epoch > c->notAfter) {
            t->temporalFail = true;
            add_fail(t, i, "TemporalValidity", -2147409654, ERR_CERT_EXPIRED, SUBTYPE_EXPIRED);
        }
    }
    if (!t->chainComplete) {
        SecCertificateRef leaf = t->chainCount > 0 ? t->chain[0] : NULL;
        bool selfIssuedLeaf = leaf && name_equal(leaf->subject, leaf->subjectLen, leaf->issuer, leaf->issuerLen);
        SecCertificateRef last = t->chainCount > 0 ? t->chain[t->chainCount - 1] : NULL;
        bool selfIssuedRoot = last && name_equal(last->subject, last->subjectLen, last->issuer, last->issuerLen);
        CFIndex anchorIx = t->chainCount > 0 ? t->chainCount - 1 : 0;
        if (selfIssuedLeaf || selfIssuedRoot) add_fail(t, anchorIx, "AnchorTrusted", -2147409622, ERR_NOT_TRUSTED, SUBTYPE_TRUST);
        else add_fail(t, 0, "MissingIntermediate", -2147409622, ERR_CREATE_CHAIN, SUBTYPE_TRUST);
    }
    for (CFIndex i = 1; i < t->chainCount; i++) {
        SecCertificateRef issuer = t->chain[i];
        if (issuer->hasBC && !issuer->isCA) add_fail(t, i, "BasicConstraintsCA", -2147408893, ERR_NO_BASIC_CONSTRAINTS_CA, SUBTYPE_COMPLIANCE);
        if (issuer->hasKU && !(issuer->kuByte0 & 0x04)) add_fail(t, i, "KeyUsage", -2147408890, ERR_INVALID_KEY_USAGE, SUBTYPE_USAGE);
        if (issuer->hasBC && issuer->bcPathLen >= 0) {
            CFIndex below = 0;
            for (CFIndex j = 1; j < i; j++) below++;
            if (below > issuer->bcPathLen) add_fail(t, i, "BasicConstraintsPathLen", -2147408887, ERR_PATH_LEN, SUBTYPE_COMPLIANCE);
        }
    }
    if (t->policies && t->chainCount > 0) {
        CFIndex pn = CFArrayGetCount(t->policies);
        for (CFIndex i = 0; i < pn; i++) {
            SecPolicyRef p = (SecPolicyRef)CFArrayGetValueAtIndex(t->policies, i);
            if (!p || (p->magic != SEC_MAGIC_POLICY && CFGetTypeID(p) != SecPolicyGetTypeID())) continue;
            if (p->kind != 1) continue;
            SecCertificateRef leaf = t->chain[0];
            if (leaf->hasEKU && !(leaf->ekuMask & 64u)) {
                uint32_t need = p->server ? 1u : 2u;
                bool ok = (leaf->ekuMask & need) != 0 || (p->server && (leaf->ekuMask & 384u) != 0);
                if (!ok) add_fail(t, 0, "ExtendedKeyUsage", -2147408889, ERR_INVALID_EKU, SUBTYPE_USAGE);
            }
            if (leaf->hasKU) {
                bool kuok = p->server ? ((leaf->kuByte0 & 0x80) || (leaf->kuByte0 & 0x20)) : (leaf->kuByte0 & 0x80);
                if (!kuok) add_fail(t, 0, "KeyUsage", -2147408890, ERR_INVALID_KEY_USAGE, SUBTYPE_USAGE);
            }
            if (p->server) {
                if (validity_period_too_long(t, leaf))
                    add_fail(t, 0, "OtherTrustValidityPeriod", -2147409651, ERR_CERT_VALIDITY_TOO_LONG, SUBTYPE_COMPLIANCE);
                if (!(leaf->ekuMask & 1u))
                    add_fail(t, 0, "ServerAuthEKU", -2147408889, ERR_INVALID_EKU, SUBTYPE_USAGE);
            }
            if (p->hostname) {
                bool ok = false;
                for (int s = 0; s < leaf->sanCount; s++) if (hostname_matches(leaf->sanDns[s], p->hostname)) ok = true;
                for (int s = 0; s < leaf->sanIpCount; s++) if (hostname_matches(leaf->sanIps[s], p->hostname)) ok = true;
                if (!ok && leaf->sanCount == 0 && leaf->sanIpCount == 0 && leaf->cn) ok = hostname_matches(leaf->cn, p->hostname);
                if (!ok) add_fail(t, 0, "SSLHostname", -2147408896, ERR_NAME_MISMATCH, SUBTYPE_NAME);
            }
        }
    }
    for (CFIndex ci = 0; ci < t->chainCount && ci < 16; ci++) {
        if (ts_eval_cert(t->chain[ci]) == 3) {
            add_fail(t, ci, "TrustSettingDeny", -2147408842, ERR_NOT_TRUSTED, SUBTYPE_BLOCKED);
        }
    }
    if (t->ocspResponses && t->chainCount >= 1) {
        SecCertificateRef leaf = t->chain[0];
        SecCertificateRef issuer = t->chainCount >= 2 ? t->chain[1] : t->chain[0];
        const uint8_t *lp = leaf && leaf->der ? CFDataGetBytePtr(leaf->der) : NULL;
        const uint8_t *ip = issuer && issuer->der ? CFDataGetBytePtr(issuer->der) : NULL;
        X509 *xleaf = lp ? d2i_X509(NULL, &lp, CFDataGetLength(leaf->der)) : NULL;
        X509 *xiss = ip ? d2i_X509(NULL, &ip, CFDataGetLength(issuer->der)) : NULL;
        if (xleaf && xiss) {
            CFIndex oc = CFArrayGetCount(t->ocspResponses);
            for (CFIndex oi = 0; oi < oc; oi++) {
                CFTypeRef item = CFArrayGetValueAtIndex(t->ocspResponses, oi);
                if (!item || CFGetTypeID(item) != CFDataGetTypeID()) continue;
                const uint8_t *rp = CFDataGetBytePtr((CFDataRef)item);
                OCSP_RESPONSE *resp = d2i_OCSP_RESPONSE(NULL, &rp, CFDataGetLength((CFDataRef)item));
                if (!resp) continue;
                if (OCSP_response_status(resp) == OCSP_RESPONSE_STATUS_SUCCESSFUL) {
                    OCSP_BASICRESP *bs = OCSP_response_get1_basic(resp);
                    if (bs) {
                        const EVP_MD *mds[2] = { EVP_sha1(), EVP_sha256() };
                        for (int m = 0; m < 2; m++) {
                            OCSP_CERTID *cid = OCSP_cert_to_id(mds[m], xleaf, xiss);
                            if (!cid) continue;
                            int status = 0, reason = 0;
                            ASN1_GENERALIZEDTIME *revtime = NULL, *thisupd = NULL, *nextupd = NULL;
                            if (OCSP_resp_find_status(bs, cid, &status, &reason, &revtime, &thisupd, &nextupd)) {
                                if (status == V_OCSP_CERTSTATUS_REVOKED) {
                                    add_fail(t, 0, "Revocation", -2147409652, -67820, SUBTYPE_BLOCKED);
                                }
                                OCSP_CERTID_free(cid);
                                break;
                            }
                            OCSP_CERTID_free(cid);
                        }
                        OCSP_BASICRESP_free(bs);
                    }
                }
                OCSP_RESPONSE_free(resp);
            }
        }
        if (xleaf) X509_free(xleaf);
        if (xiss) X509_free(xiss);
    }
    int bestSubtype = 99;
    for (CFIndex ci = 0; ci < t->chainCount && ci < 16; ci++) {
        for (int fi = 0; fi < t->failCount[ci]; fi++) {
            if (t->fails[ci][fi].subtype < bestSubtype) {
                bestSubtype = t->fails[ci][fi].subtype;
                t->evalStatus = t->fails[ci][fi].status;
            }
        }
    }
    if (t->chainCount == 0) {
        t->evalStatus = ERR_CREATE_CHAIN;
        t->evalResult = 5;
    } else if (bestSubtype != 99) {
        t->evalResult = 5;
    }
}

static bool cert_sha1_matches(SecCertificateRef c, CFTypeRef digestVal) {
    if (!c || !c->der || !digestVal || CFGetTypeID(digestVal) != CFDataGetTypeID()) return false;
    if (CFDataGetLength((CFDataRef)digestVal) != 20) return false;
    uint8_t md[20];
    CC_SHA1(CFDataGetBytePtr(c->der), (uint32_t)CFDataGetLength(c->der), md);
    return memcmp(md, CFDataGetBytePtr((CFDataRef)digestVal), 20) == 0;
}

static bool apply_exceptions(struct __SecTrust *t, bool *hasStored) {
    *hasStored = false;
    if (!t->exceptions) return false;
    CFPropertyListRef pl = CFPropertyListCreateWithData(kCFAllocatorDefault, t->exceptions, kCFPropertyListImmutable, NULL, NULL);
    if (!pl || CFGetTypeID(pl) != CFArrayGetTypeID()) { if (pl) CFRelease(pl); return false; }
    CFArrayRef arr = (CFArrayRef)pl;
    *hasStored = CFArrayGetCount(arr) > 0;
    CFIndex lim = t->chainCount < CFArrayGetCount(arr) ? t->chainCount : CFArrayGetCount(arr);
    for (CFIndex i = 0; i < lim; i++) {
        CFTypeRef ev = CFArrayGetValueAtIndex(arr, i);
        if (!ev || CFGetTypeID(ev) != CFDictionaryGetTypeID()) continue;
        CFDictionaryRef e = (CFDictionaryRef)ev;
        CFTypeRef sha = CFDictionaryGetValue(e, CFSTR("SHA1Digest"));
        if (sha && !cert_sha1_matches(t->chain[i], sha)) continue;
        int w = 0;
        for (int r = 0; r < t->failCount[i]; r++) {
            CFStringRef nm = CFStringCreateWithCString(kCFAllocatorDefault, t->fails[i][r].name, kCFStringEncodingUTF8);
            CFTypeRef v = nm ? CFDictionaryGetValue(e, nm) : NULL;
            bool excepted = v && CFGetTypeID(v) == CFBooleanGetTypeID() && !CFBooleanGetValue((CFBooleanRef)v);
            if (nm) CFRelease(nm);
            if (!excepted) t->fails[i][w++] = t->fails[i][r];
        }
        t->failCount[i] = w;
    }
    CFRelease(pl);
    return true;
}

static void evaluate_trust(SecTrustRef t) {
    if (t->evaluated) return;
    evaluate_core(t);
    t->evaluated = true;
    t->evalAbsTime = CFAbsoluteTimeGetCurrent();
    bool hasStored = false;
    if (t->chainCount > 0) apply_exceptions(t, &hasStored);
    if (t->chainCount > 0) {
        int bestSubtype = 99;
        t->evalStatus = 0;
        bool anyFail = false;
        for (CFIndex ci = 0; ci < t->chainCount && ci < 16; ci++) {
            for (int fi = 0; fi < t->failCount[ci]; fi++) {
                anyFail = true;
                if (t->fails[ci][fi].subtype < bestSubtype) {
                    bestSubtype = t->fails[ci][fi].subtype;
                    t->evalStatus = t->fails[ci][fi].status;
                }
            }
        }
        if (!anyFail) {
            t->evalStatus = 0;
            t->evalResult = (hasStored || (t->options & (1u | 8u | 64u))) ? 1 : 4;
        } else {
            t->evalResult = 5;
        }
    }
}

bool SecTrustEvaluateWithError(SecTrustRef trust, CFErrorRef *error) {
    if (error) *error = NULL;
    if (!trust) return false;
    evaluate_trust(trust);
    if (trust->evalStatus == 0 && (trust->evalResult == 4 || trust->evalResult == 1)) return true;
    if (error) *error = CFErrorCreate(kCFAllocatorDefault, kCFErrorDomainOSStatus, trust->evalStatus, NULL);
    return false;
}

OSStatus SecTrustEvaluate(SecTrustRef trust, SecTrustResultType *result) {
    if (!trust) {
        if (result) *result = (SecTrustResultType)0;
        return ERR_PARAM;
    }
    evaluate_trust(trust);
    if (result) *result = (SecTrustResultType)trust->evalResult;
    return 0;
}

OSStatus SecTrustGetTrustResult(SecTrustRef trust, SecTrustResultType *result) {
    if (!trust || !result) return ERR_PARAM;
    /* Apple returns the current result without evaluating; invalid before. */
    *result = trust->evaluated ? (SecTrustResultType)trust->evalResult : (SecTrustResultType)0;
    return 0;
}

CFAbsoluteTime SecTrustGetVerifyTime(SecTrustRef trust) {
    if (!trust) return 0;
    return trust->verifyDate ? CFDateGetAbsoluteTime(trust->verifyDate) : CFAbsoluteTimeGetCurrent();
}

OSStatus SecTrustSetOptions(SecTrustRef trust, SecTrustOptionFlags options) {
    if (!trust) return ERR_PARAM;
    uint32_t triggerBits = 1u | 8u | 64u;
    uint32_t preserved = (options & triggerBits) ? 0 : (trust->options & triggerBits);
    trust->options = options | preserved;
    trust->evaluated = false;
    return 0;
}

OSStatus SecTrustCopyAnchorCertificates(CFArrayRef *anchors) {
    if (!anchors) return ERR_PARAM;
    *anchors = NULL;
    CFIndex n = 0;
    SecCertificateRef *roots = sec_default_roots(&n);
    CFMutableArrayRef out = CFArrayCreateMutable(kCFAllocatorDefault, 0, &kCFTypeArrayCallBacks);
    if (!out) return ERR_PARAM;
    for (CFIndex i = 0; i < n; i++) if (roots[i]) CFArrayAppendValue(out, roots[i]);
    *anchors = out;
    return 0;
}

static SecCertificateRef trust_leaf_cert(SecTrustRef t) {
    if (t->chainCount > 0 && t->chain[0]) return t->chain[0];
    if (t->certs && CFArrayGetCount(t->certs) > 0) return (SecCertificateRef)CFArrayGetValueAtIndex(t->certs, 0);
    return NULL;
}

CFDataRef SecTrustCopyExceptions(SecTrustRef trust) {
    if (!trust) return NULL;
    struct __SecTrust *t = (struct __SecTrust *)trust;
    CFDataRef savedExceptions = t->exceptions;
    t->exceptions = NULL;
    uint32_t savedOptions = t->options;
    t->options &= ~(1u | 8u | 64u);
    t->evaluated = false;
    evaluate_trust(t);
    CFDataRef result = NULL;
    if (t->chainCount > 0) {
        static const char *const checkOrder[] = {
            "SSLHostname", "TemporalValidity", "KeyUsage", "ExtendedKeyUsage",
            "BasicConstraintsCA", "BasicConstraintsPathLen",
            "AnchorTrusted", "MissingIntermediate",
            "OtherTrustValidityPeriod", "ServerAuthEKU",
        };
        CFMutableArrayRef exceptions = CFArrayCreateMutable(kCFAllocatorDefault, (CFIndex)t->chainCount, &kCFTypeArrayCallBacks);
        if (exceptions) {
            for (CFIndex ix = 0; ix < t->chainCount; ix++) {
                CFMutableDictionaryRef exception;
                if (ix == 0 || t->failCount[ix] > 0) {
                    exception = CFDictionaryCreateMutable(kCFAllocatorDefault, 0, &kCFTypeDictionaryKeyCallBacks, &kCFTypeDictionaryValueCallBacks);
                    if (exception) {
                        for (size_t oi = 0; oi < sizeof checkOrder / sizeof checkOrder[0]; oi++) {
                            for (int fi = 0; fi < t->failCount[ix]; fi++) {
                                if (strcmp(t->fails[ix][fi].name, checkOrder[oi])) continue;
                                CFStringRef nm = CFStringCreateWithCString(kCFAllocatorDefault, t->fails[ix][fi].name, kCFStringEncodingUTF8);
                                if (nm) { CFDictionarySetValue(exception, nm, kCFBooleanFalse); CFRelease(nm); }
                            }
                        }
                        SecCertificateRef cert = t->chain[ix];
                        if (cert && cert->der) {
                            uint8_t md[20];
                            CC_SHA1(CFDataGetBytePtr(cert->der), (uint32_t)CFDataGetLength(cert->der), md);
                            CFDataRef digest = CFDataCreate(kCFAllocatorDefault, md, 20);
                            if (digest) { CFDictionarySetValue(exception, CFSTR("SHA1Digest"), digest); CFRelease(digest); }
                        }
                    }
                } else {
                    exception = CFDictionaryCreateMutable(kCFAllocatorDefault, 0, &kCFTypeDictionaryKeyCallBacks, &kCFTypeDictionaryValueCallBacks);
                }
                if (exception) { CFArrayAppendValue(exceptions, exception); CFRelease(exception); }
            }
            while (CFArrayGetCount(exceptions) > 1) {
                CFIndex lastIx = CFArrayGetCount(exceptions) - 1;
                CFDictionaryRef last = (CFDictionaryRef)CFArrayGetValueAtIndex(exceptions, lastIx);
                if (!last || CFGetTypeID(last) != CFDictionaryGetTypeID() || CFDictionaryGetCount(last) > 0) break;
                CFArrayRemoveValueAtIndex(exceptions, lastIx);
            }
            result = CFPropertyListCreateData(kCFAllocatorDefault, exceptions, kCFPropertyListBinaryFormat_v1_0, 0, NULL);
            CFRelease(exceptions);
        }
    }
    t->exceptions = savedExceptions;
    t->options = savedOptions;
    t->evaluated = false;
    return result;
}

bool SecTrustSetExceptions(SecTrustRef trust, CFDataRef exceptions) {
    if (!trust) return false;
    struct __SecTrust *t = (struct __SecTrust *)trust;
    bool hadStored = t->exceptions != NULL;
    CFArrayRef parsed = NULL;
    if (exceptions) {
        CFPropertyListRef pl = CFPropertyListCreateWithData(kCFAllocatorDefault, exceptions, kCFPropertyListImmutable, NULL, NULL);
        if (pl && CFGetTypeID(pl) == CFArrayGetTypeID()) parsed = (CFArrayRef)pl;
        else if (pl) CFRelease(pl);
    }
    if (parsed) {
        if (t->exceptions) CFRelease(t->exceptions);
        t->exceptions = CFDataCreateCopy(kCFAllocatorDefault, exceptions);
        t->evaluated = false;
        bool valid = false;
        SecCertificateRef leaf = trust_leaf_cert(t);
        if (leaf && CFArrayGetCount(parsed) > 0) {
            CFTypeRef e0 = CFArrayGetValueAtIndex(parsed, 0);
            if (e0 && CFGetTypeID(e0) == CFDictionaryGetTypeID()) {
                CFTypeRef sha = CFDictionaryGetValue((CFDictionaryRef)e0, CFSTR("SHA1Digest"));
                valid = sha && cert_sha1_matches(leaf, sha);
            }
        }
        CFRelease(parsed);
        return valid;
    }
    if (t->exceptions) { CFRelease(t->exceptions); t->exceptions = NULL; }
    t->evaluated = false;
    return !hadStored;
}

OSStatus SecTrustSetSignedCertificateTimestamps(SecTrustRef trust, CFArrayRef sctArray) {
    if (!trust) return ERR_PARAM;
    if (sctArray && CFGetTypeID(sctArray) != CFArrayGetTypeID()) return ERR_PARAM;
    return 0;
}

CFIndex SecTrustGetCertificateCount(SecTrustRef trust) {
    if (!trust) return 0;
    build_chain(trust);
    return trust->chainCount;
}

SecCertificateRef SecTrustGetCertificateAtIndex(SecTrustRef trust, CFIndex ix) {
    if (!trust) return NULL;
    build_chain(trust);
    if (ix < 0 || ix >= trust->chainCount) return NULL;
    return trust->chain[ix];
}

Boolean SecTrustGetAnchorCertificatesOnly(SecTrustRef trust) {
    return trust ? trust->anchorsOnly : false;
}

OSStatus SecTrustSetNetworkFetchAllowed(SecTrustRef trust, Boolean allowed) {
    if (!trust) return ERR_PARAM;
    trust->fetchSet = true;
    trust->fetchAllowed = allowed != 0;
    return 0;
}

OSStatus SecTrustGetNetworkFetchAllowed(SecTrustRef trust, Boolean *allowFetch) {
    if (!trust || !allowFetch) return ERR_PARAM;
    if (trust->fetchSet) {
        *allowFetch = trust->fetchAllowed;
        return 0;
    }
    bool hasSSL = false;
    if (trust->policies) {
        CFIndex pn = CFArrayGetCount(trust->policies);
        for (CFIndex i = 0; i < pn; i++) {
            SecPolicyRef p = (SecPolicyRef)CFArrayGetValueAtIndex(trust->policies, i);
            if (p && p->magic == SEC_MAGIC_POLICY && p->kind == 1) hasSSL = true;
        }
    }
    *allowFetch = hasSSL;
    return 0;
}

CFDataRef SecCertificateCopyNormalizedIssuerSequence(SecCertificateRef cert) {
    if (!sec_is_cert(cert) || !cert->issuer) return NULL;
    return sec_name_normalized_sequence(cert->issuer, cert->issuerLen);
}

CFDataRef SecCertificateCopyNormalizedSubjectSequence(SecCertificateRef cert) {
    if (!sec_is_cert(cert) || !cert->subject) return NULL;
    return sec_name_normalized_sequence(cert->subject, cert->subjectLen);
}

CFDictionaryRef SecPolicyCopyProperties(SecPolicyRef policy) {
    if (!policy) return NULL;
    struct __SecPolicy *p = (struct __SecPolicy *)policy;
    if (p->magic != SEC_MAGIC_POLICY && CFGetTypeID(policy) != SecPolicyGetTypeID()) return NULL;
    if (!p->oid) return NULL;
    CFMutableDictionaryRef d = CFDictionaryCreateMutable(kCFAllocatorDefault, 0, &kCFTypeDictionaryKeyCallBacks, &kCFTypeDictionaryValueCallBacks);
    if (!d) return NULL;
    CFStringRef oidStr = p->kind == 1 ? CFSTR("1.2.840.113635.100.1.3") : p->oid;
    CFDictionarySetValue(d, kSecPolicyOid, oidStr);
    CFStringRef nameKey = NULL;
    if (p->options) {
        if (CFDictionaryContainsKey(p->options, CFSTR("SSLHostname"))) nameKey = CFSTR("SSLHostname");
        else if (CFDictionaryContainsKey(p->options, CFSTR("EAPTrustedServerNames"))) nameKey = CFSTR("EAPTrustedServerNames");
        else if (CFDictionaryContainsKey(p->options, CFSTR("Email"))) nameKey = CFSTR("Email");
    }
    if (nameKey) {
        CFTypeRef nv = CFDictionaryGetValue(p->options, nameKey);
        if (nv) CFDictionarySetValue(d, kSecPolicyName, nv);
    }
    if (p->name && (CFEqual(p->name, CFSTR("sslClient")) || CFEqual(p->name, CFSTR("ipsecClient")) ||
                    CFEqual(p->name, CFSTR("eapClient"))))
        CFDictionarySetValue(d, kSecPolicyClient, kCFBooleanTrue);
    return d;
}

CFArrayRef SecTrustCopyCertificateChain(SecTrustRef trust) {
    if (!trust) return NULL;
    struct __SecTrust *t = (struct __SecTrust *)trust;
    if (t->magic != SEC_MAGIC_TRUST && CFGetTypeID(trust) != SecTrustGetTypeID()) return NULL;
    build_chain(trust);
    CFMutableArrayRef out = CFArrayCreateMutable(kCFAllocatorDefault, 0, &kCFTypeArrayCallBacks);
    if (!out) return NULL;
    if (t->chainCount > 0) {
        for (CFIndex i = 0; i < t->chainCount; i++) CFArrayAppendValue(out, t->chain[i]);
    } else if (t->certs) {
        CFIndex n = CFArrayGetCount(t->certs);
        for (CFIndex i = 0; i < n; i++) CFArrayAppendValue(out, CFArrayGetValueAtIndex(t->certs, i));
    }
    return out;
}

static CFStringRef cert_title(SecCertificateRef cert) {
    if (!cert) return CFStringCreateWithCString(kCFAllocatorDefault, "", kCFStringEncodingUTF8);
    if (cert->cn) return CFStringCreateWithCString(kCFAllocatorDefault, cert->cn, kCFStringEncodingUTF8);
    if (cert->subject && cert->subjectLen > 0) {
        CFDataRef d = CFDataCreate(kCFAllocatorDefault, cert->subject, cert->subjectLen);
        if (d) {
            CFStringRef s = CFStringCreateWithFormat(kCFAllocatorDefault, NULL, CFSTR("subject %@"), d);
            CFRelease(d);
            if (s) return s;
        }
    }
    return CFStringCreateWithCString(kCFAllocatorDefault, "", kCFStringEncodingUTF8);
}

static int cssm_priority(int code) {
    switch (code) {
    case -2147409652: case -2147408842: return 1;
    case -2147408894: case -2147408840: case -2147408841:
    case -2147408892: case -2147409643: case -2147408895: return 2;
    case -2147409654: return 3;
    case -2147409622: case -2147408849: return 4;
    default: return 5;
    }
}

static int trust_cssm_code(struct __SecTrust *t) {
    if (!t->evaluated || t->evalResult == 1 || t->evalResult == 4) return 0;
    static const char *const codeOrder[] = {
        "SSLHostname", "TemporalValidity", "KeyUsage", "ExtendedKeyUsage",
        "BasicConstraintsCA", "BasicConstraintsPathLen",
        "AnchorTrusted", "MissingIntermediate",
        "ServerAuthEKU", "OtherTrustValidityPeriod",
    };
    int bestCode = 0;
    int bestPri = 0xFF;
    for (CFIndex ci = 0; ci < t->chainCount && ci < 16; ci++) {
        if (t->failCount[ci] == 0) continue;
        CFMutableDictionaryRef checkdict = CFDictionaryCreateMutable(kCFAllocatorDefault, 0, &kCFTypeDictionaryKeyCallBacks, &kCFTypeDictionaryValueCallBacks);
        if (!checkdict) continue;
        for (size_t oi = 0; oi < sizeof codeOrder / sizeof codeOrder[0]; oi++) {
            for (int fi = 0; fi < t->failCount[ci]; fi++) {
                if (strcmp(t->fails[ci][fi].name, codeOrder[oi])) continue;
                CFStringRef nm = CFStringCreateWithCString(kCFAllocatorDefault, t->fails[ci][fi].name, kCFStringEncodingUTF8);
                if (nm) { CFDictionarySetValue(checkdict, nm, kCFBooleanFalse); CFRelease(nm); }
            }
        }
        const void *keys[8];
        CFIndex nkeys = CFDictionaryGetCount(checkdict);
        if (nkeys > 8) nkeys = 8;
        CFDictionaryGetKeysAndValues(checkdict, keys, NULL);
        for (CFIndex ki = 0; ki < nkeys; ki++) {
            char buf[96];
            if (!CFStringGetCString((CFStringRef)keys[ki], buf, sizeof buf, kCFStringEncodingUTF8)) continue;
            int code = (int)t->evalStatus;
            for (int fi = 0; fi < t->failCount[ci]; fi++) {
                if (!strcmp(t->fails[ci][fi].name, buf)) { code = t->fails[ci][fi].cssmCode; break; }
            }
            int pri = cssm_priority(code);
            if (pri < bestPri) { bestPri = pri; bestCode = code; }
        }
        CFRelease(checkdict);
        if (bestPri == 1) break;
    }
    return bestCode;
}

static const char *trust_error_string(SecTrustRef trust) {
    struct __SecTrust *t = (struct __SecTrust *)trust;
    if (!t->evaluated) return "No error.";
    switch (trust_cssm_code(t)) {
    case 0: return "No error.";
    case -2147409654: return "CSSMERR_TP_CERT_EXPIRED";
    case -2147409622: return "CSSMERR_TP_NOT_TRUSTED";
    case -2147408896: return "Host name mismatch";
    case -2147408889: return "Invalid Extended Key Usage for policy";
    case -2147409651: return "CSSMERR_TP_CERT_SUSPENDED";
    case -2147408890: return "Invalid Key Usage for policy";
    case -2147408893: return "Invalid BasicConstraints.CA";
    case -2147408887: return "PathLengthConstraint exceeded";
    case -2147409652: return "CSSMERR_TP_CERT_REVOKED";
    case -2147408842: return "Trust Setting: deny";
    case -2147408894: return "Basic Constraints extension required per policy, but not present";
    case -2147408840: return "Unknown critical Qualified Cert Statement ID";
    case -2147408841: return "Invalid empty SubjectName";
    case -2147408892: return "Invalid Authority Key ID";
    case -2147409643: return "CSSMERR_TP_INVALID_CERTIFICATE";
    case -2147408895: return "Non-understood extension with Critical flag true";
    case -2147408849: return "Illegal cert chain length for Code Signing";
    default: return "Policy requirements not met.";
    }
}

CFArrayRef SecTrustCopyProperties(SecTrustRef trust) {
    if (!trust) return NULL;
    struct __SecTrust *t = (struct __SecTrust *)trust;
    if (t->magic != SEC_MAGIC_TRUST && CFGetTypeID(trust) != SecTrustGetTypeID()) return NULL;
    evaluate_trust(t);
    CFMutableArrayRef out = CFArrayCreateMutable(kCFAllocatorDefault, 0, &kCFTypeArrayCallBacks);
    if (!out) return NULL;
    CFIndex n = t->chainCount > 0 ? t->chainCount : 0;
    for (CFIndex i = 0; i < n; i++) {
        CFMutableDictionaryRef d = CFDictionaryCreateMutable(kCFAllocatorDefault, 0, &kCFTypeDictionaryKeyCallBacks, &kCFTypeDictionaryValueCallBacks);
        if (!d) continue;
        CFStringRef title = cert_title(t->chain[i]);
        if (title) { CFDictionarySetValue(d, CFSTR("title"), title); CFRelease(title); }
        if (i == 0) {
            const char *es = trust_error_string(t);
            CFStringRef e = es ? CFStringCreateWithCString(kCFAllocatorDefault, es, kCFStringEncodingUTF8) : NULL;
            if (e) { CFDictionarySetValue(d, CFSTR("error"), e); CFRelease(e); }
        }
        CFArrayAppendValue(out, d);
        CFRelease(d);
    }
    return out;
}

static int trust_fail_code(struct __SecTrust *t, CFIndex certIx, CFStringRef name) {
    char buf[96];
    if (!CFStringGetCString(name, buf, sizeof buf, kCFStringEncodingUTF8)) return (int)t->evalStatus;
    for (int i = 0; i < t->failCount[certIx]; i++) {
        if (!strcmp(t->fails[certIx][i].name, buf)) return t->fails[certIx][i].cssmCode;
    }
    return (int)t->evalStatus;
}

CFDictionaryRef SecTrustCopyResult(SecTrustRef trust) {
    if (!trust) return NULL;
    struct __SecTrust *t = (struct __SecTrust *)trust;
    if (t->magic != SEC_MAGIC_TRUST && CFGetTypeID(trust) != SecTrustGetTypeID()) return NULL;
    evaluate_trust(trust);
    CFMutableDictionaryRef d = CFDictionaryCreateMutable(kCFAllocatorDefault, 0, &kCFTypeDictionaryKeyCallBacks, &kCFTypeDictionaryValueCallBacks);
    if (!d) return NULL;
    int value = (int)t->evalResult;
    CFNumberRef v = CFNumberCreate(kCFAllocatorDefault, kCFNumberIntType, &value);
    if (v) { CFDictionarySetValue(d, CFSTR("TrustResultValue"), v); CFRelease(v); }
    CFDateRef edate = CFDateCreate(kCFAllocatorDefault, t->evalAbsTime);
    if (edate) { CFDictionarySetValue(d, CFSTR("TrustEvaluationDate"), edate); CFRelease(edate); }
    CFMutableArrayRef details = CFArrayCreateMutable(kCFAllocatorDefault, 0, &kCFTypeArrayCallBacks);
    if (details) {
        CFIndex n = t->chainCount > 0 ? t->chainCount : 1;
        for (CFIndex i = 0; i < n; i++) {
            CFMutableDictionaryRef dd = CFDictionaryCreateMutable(kCFAllocatorDefault, 0, &kCFTypeDictionaryKeyCallBacks, &kCFTypeDictionaryValueCallBacks);
            if (!dd) continue;
            if (i < 16 && t->failCount[i] > 0) {
                static const char *const checkOrder[] = {
                    "SSLHostname", "TemporalValidity", "KeyUsage", "ExtendedKeyUsage",
                    "BasicConstraintsCA", "BasicConstraintsPathLen",
                    "AnchorTrusted", "MissingIntermediate",
                    "OtherTrustValidityPeriod", "ServerAuthEKU",
                };
                CFMutableDictionaryRef checkdict = CFDictionaryCreateMutable(kCFAllocatorDefault, 0, &kCFTypeDictionaryKeyCallBacks, &kCFTypeDictionaryValueCallBacks);
                static const char *const codeOrder[] = {
                    "SSLHostname", "TemporalValidity", "KeyUsage", "ExtendedKeyUsage",
                    "BasicConstraintsCA", "BasicConstraintsPathLen",
                    "AnchorTrusted", "MissingIntermediate",
                    "ServerAuthEKU", "OtherTrustValidityPeriod",
                };
                for (size_t oi = 0; oi < sizeof checkOrder / sizeof checkOrder[0]; oi++) {
                    for (int fi = 0; fi < t->failCount[i]; fi++) {
                        if (strcmp(t->fails[i][fi].name, checkOrder[oi])) continue;
                        CFStringRef nm = CFStringCreateWithCString(kCFAllocatorDefault, t->fails[i][fi].name, kCFStringEncodingUTF8);
                        if (nm) {
                            CFDictionarySetValue(dd, nm, kCFBooleanFalse);
                            CFRelease(nm);
                        }
                    }
                }
                for (size_t oi = 0; oi < sizeof codeOrder / sizeof codeOrder[0]; oi++) {
                    for (int fi = 0; fi < t->failCount[i]; fi++) {
                        if (strcmp(t->fails[i][fi].name, codeOrder[oi])) continue;
                        CFStringRef nm = CFStringCreateWithCString(kCFAllocatorDefault, t->fails[i][fi].name, kCFStringEncodingUTF8);
                        if (nm) {
                            if (checkdict) CFDictionarySetValue(checkdict, nm, kCFBooleanFalse);
                            CFRelease(nm);
                        }
                    }
                }
                CFMutableArrayRef codes = CFArrayCreateMutable(kCFAllocatorDefault, 0, &kCFTypeArrayCallBacks);
                if (codes && checkdict) {
                    const void *keys[8];
                    CFDictionaryGetKeysAndValues(checkdict, keys, NULL);
                    for (int fi = 0; fi < t->failCount[i]; fi++) {
                        int c = trust_fail_code(t, i, (CFStringRef)keys[fi]);
                        CFNumberRef cn = CFNumberCreate(kCFAllocatorDefault, kCFNumberIntType, &c);
                        if (cn) { CFArrayAppendValue(codes, cn); CFRelease(cn); }
                    }
                    if (CFArrayGetCount(codes) > 0) CFDictionarySetValue(dd, CFSTR("StatusCodes"), codes);
                }
                if (codes) CFRelease(codes);
                if (checkdict) CFRelease(checkdict);
            }
            CFArrayAppendValue(details, dd);
            CFRelease(dd);
        }
        CFDictionarySetValue(d, CFSTR("TrustResultDetails"), details);
        CFRelease(details);
    }
    return d;
}

OSStatus SecTrustSetOCSPResponse(SecTrustRef trust, CFDictionaryRef response) {
    if (!trust) return ERR_PARAM;
    struct __SecTrust *t = (struct __SecTrust *)trust;
    if (t->magic != SEC_MAGIC_TRUST && CFGetTypeID(trust) != SecTrustGetTypeID()) return ERR_PARAM;
    if (t->ocspResponses) { CFRelease(t->ocspResponses); t->ocspResponses = NULL; }
    t->evaluated = false;
    if (!response) return 0;
    CFTypeID tid = CFGetTypeID(response);
    if (tid == CFDataGetTypeID()) {
        const void *vals[1] = { response };
        t->ocspResponses = CFArrayCreate(kCFAllocatorDefault, vals, 1, &kCFTypeArrayCallBacks);
        return 0;
    }
    if (tid == CFArrayGetTypeID()) {
        t->ocspResponses = CFArrayCreateCopy(kCFAllocatorDefault, (CFArrayRef)response);
        return 0;
    }
    if (tid != CFDictionaryGetTypeID() || CFDictionaryGetCount(response) == 0) return ERR_PARAM;
    CFIndex n = CFDictionaryGetCount(response);
    const void **vals = malloc(sizeof(void *) * (size_t)n);
    CFMutableArrayRef arr = CFArrayCreateMutable(kCFAllocatorDefault, n, &kCFTypeArrayCallBacks);
    if (vals && arr) {
        CFDictionaryGetKeysAndValues(response, NULL, vals);
        for (CFIndex i = 0; i < n; i++) {
            if (vals[i] && CFGetTypeID(vals[i]) == CFDataGetTypeID()) CFArrayAppendValue(arr, vals[i]);
        }
        t->ocspResponses = arr;
    } else if (arr) {
        CFRelease(arr);
    }
    free(vals);
    return 0;
}

SecKeyRef SecTrustCopyPublicKey_ios(SecTrustRef trust) {
    return SecTrustCopyKey(trust);
}

OSStatus SecTrustAddToInputCertificates(SecTrustRef trust, CFTypeRef certificates) {
    if (!trust || !certificates) return ERR_PARAM;
    struct __SecTrust *t = (struct __SecTrust *)trust;
    if (t->magic != SEC_MAGIC_TRUST && CFGetTypeID(trust) != SecTrustGetTypeID()) return ERR_PARAM;
    CFArrayRef add = certs_array_from(certificates);
    if (!add) return ERR_PARAM;
    CFMutableArrayRef m = t->certs ? CFArrayCreateMutableCopy(kCFAllocatorDefault, 0, t->certs) : CFArrayCreateMutable(kCFAllocatorDefault, 0, &kCFTypeArrayCallBacks);
    for (CFIndex i = 0; m && i < CFArrayGetCount(add); i++) CFArrayAppendValue(m, CFArrayGetValueAtIndex(add, i));
    CFRelease(add);
    if (!m) return ERR_PARAM;
    if (t->certs) CFRelease(t->certs);
    t->certs = m;
    free(t->chain); t->chain = NULL; t->chainCount = 0; t->chainBuilt = false; t->chainComplete = false; t->evaluated = false;
    return 0;
}

OSStatus SecTrustSetPinningPolicyName(SecTrustRef trust, CFStringRef policyName) {
    if (!trust || !policyName) return ERR_PARAM;
    struct __SecTrust *t = (struct __SecTrust *)trust;
    if (t->pinningPolicyName) CFRelease(t->pinningPolicyName);
    t->pinningPolicyName = CFStringCreateCopy(kCFAllocatorDefault, policyName);
    return 0;
}

OSStatus SecTrustSetPinningException(SecTrustRef trust) {
    if (!trust) return ERR_PARAM;
    return 0;
}

OSStatus SecTrustSetTrustedLogs(SecTrustRef trust, CFArrayRef trustedLogs) {
    if (!trust) return ERR_PARAM;
    struct __SecTrust *t = (struct __SecTrust *)trust;
    if (t->trustedLogs) CFRelease(t->trustedLogs);
    t->trustedLogs = trustedLogs ? CFArrayCreateCopy(kCFAllocatorDefault, trustedLogs) : NULL;
    return 0;
}

CFArrayRef SecTrustGetTrustExceptionsArray(SecTrustRef trust) {
    if (!trust) return NULL;
    return NULL;
}

Boolean SecTrustFlushResponseCache(CFErrorRef *error) {
    if (error) *error = NULL;
    return true;
}

OSStatus SecTrustEvaluateFastAsync(SecTrustRef trust, dispatch_queue_t queue, SecTrustCallback result) {
    return SecTrustEvaluateAsync(trust, queue, result);
}

CFArrayRef SecTrustCopyProperties_ios(SecTrustRef trust) {
    return SecTrustCopyProperties(trust);
}

#define ERR_NO_TRUST_SETTINGS -25263
#define ERR_DATA_NOT_MODIFIABLE -25317

/* Per-domain Trust Settings store, keyed by the cert SHA-1 hash string.
 * Domains are the SecTrustSettingsDomain values: user=0, admin=1, system=2.
 * System settings are read-only and come from the built-in roots; user and
 * admin settings are a plist in the locations below (an Eden choice, Apple's
 * internal file layout is not part of the API contract). */
static void ts_mkdir_parent(const char *path) {
    char buf[1024];
    size_t n = strlen(path);
    if (n == 0 || n >= sizeof buf) return;
    memcpy(buf, path, n + 1);
    char *slash = strrchr(buf, '/');
    if (!slash) return;
    *slash = 0;
    for (char *p = buf + 1; *p; p++) {
        if (*p != '/') continue;
        *p = 0;
        mkdir(buf, 0755);
        *p = '/';
    }
    mkdir(buf, 0755);
}

static char *ts_store_path(uint32_t domain) {
    char buf[1024];
    const char *fixed = NULL;
    if (domain == 0) {
        const char *home = getenv("HOME");
        if (!home || !home[0]) home = "/tmp";
        snprintf(buf, sizeof buf, "%s/Library/Keychains/TrustSettings.plist", home);
    } else if (domain == 1) {
        fixed = "/Library/Security/Trust Settings/Admin.plist";
    } else {
        return NULL;
    }
    const char *src = fixed ? fixed : buf;
    char *out = malloc(strlen(src) + 1);
    if (out) strcpy(out, src);
    return out;
}

static CFMutableDictionaryRef ts_load(uint32_t domain) {
    char *path = ts_store_path(domain);
    if (!path) return NULL;
    CFMutableDictionaryRef db = NULL;
    FILE *f = fopen(path, "rb");
    if (f) {
        long n = -1;
        if (fseek(f, 0, SEEK_END) == 0) { n = ftell(f); rewind(f); }
        if (n > 0) {
            uint8_t *buf = malloc((size_t)n);
            if (buf && fread(buf, 1, (size_t)n, f) == (size_t)n) {
                CFDataRef d = CFDataCreate(kCFAllocatorDefault, buf, n);
                if (d) {
                    CFPropertyListRef pl = CFPropertyListCreateWithData(kCFAllocatorDefault, d, kCFPropertyListImmutable, NULL, NULL);
                    if (pl && CFGetTypeID(pl) == CFDictionaryGetTypeID())
                        db = CFDictionaryCreateMutableCopy(kCFAllocatorDefault, 0, pl);
                    if (pl) CFRelease(pl);
                    CFRelease(d);
                }
            }
            free(buf);
        }
        fclose(f);
    }
    free(path);
    if (!db) db = CFDictionaryCreateMutable(kCFAllocatorDefault, 0, &kCFTypeDictionaryKeyCallBacks, &kCFTypeDictionaryValueCallBacks);
    return db;
}

static bool ts_save(uint32_t domain, CFDictionaryRef db) {
    char *path = ts_store_path(domain);
    if (!path) return false;
    ts_mkdir_parent(path);
    CFDataRef d = CFPropertyListCreateData(kCFAllocatorDefault, db, kCFPropertyListXMLFormat_v1_0, 0, NULL);
    if (!d) { free(path); return false; }
    char tmp[1100];
    snprintf(tmp, sizeof tmp, "%s.tmp.%d", path, (int)getpid());
    bool ok = false;
    FILE *f = fopen(tmp, "wb");
    if (f) {
        ok = fwrite(CFDataGetBytePtr(d), 1, (size_t)CFDataGetLength(d), f) == (size_t)CFDataGetLength(d);
        if (fclose(f) != 0) ok = false;
        if (ok) ok = rename(tmp, path) == 0;
        if (!ok) unlink(tmp);
    }
    CFRelease(d);
    free(path);
    return ok;
}

static bool cert_in_roots(SecCertificateRef cert) {
    if (!cert || !cert->der) return false;
    CFIndex n = 0;
    SecCertificateRef *roots = sec_default_roots(&n);
    for (CFIndex i = 0; i < n; i++) {
        SecCertificateRef r = roots[i];
        if (r && r->der && CFDataGetLength(r->der) == CFDataGetLength(cert->der) &&
            memcmp(CFDataGetBytePtr(r->der), CFDataGetBytePtr(cert->der), CFDataGetLength(cert->der)) == 0)
            return true;
    }
    return false;
}

OSStatus SecTrustSettingsCopyTrustSettings(SecCertificateRef cert, uint32_t domain, CFArrayRef *trustSettings) {
    if (!trustSettings) return ERR_PARAM;
    *trustSettings = NULL;
    if (!cert || !cert->der) return ERR_PARAM;
    if (domain == 2) {
        if (!cert_in_roots(cert)) return ERR_NOT_FOUND;
        CFMutableDictionaryRef entry = CFDictionaryCreateMutable(kCFAllocatorDefault, 0, &kCFTypeDictionaryKeyCallBacks, &kCFTypeDictionaryValueCallBacks);
        long result = 1;
        CFNumberRef rn = CFNumberCreate(kCFAllocatorDefault, kCFNumberLongType, &result);
        CFStringRef rk = CFStringCreateWithCString(kCFAllocatorDefault, "kSecTrustSettingsResult", kCFStringEncodingUTF8);
        if (entry && rn && rk) CFDictionarySetValue(entry, rk, rn);
        const void *vals[1];
        vals[0] = entry;
        CFArrayRef arr = entry ? CFArrayCreate(kCFAllocatorDefault, vals, 1, &kCFTypeArrayCallBacks) : NULL;
        if (rk) CFRelease(rk);
        if (rn) CFRelease(rn);
        if (entry) CFRelease(entry);
        *trustSettings = arr;
        return arr ? 0 : ERR_PARAM;
    }
    CFMutableDictionaryRef db = ts_load(domain);
    if (!db) return ERR_PARAM;
    CFStringRef key = SecTrustSettingsCertHashStrFromCert(cert);
    CFTypeRef v = key ? CFDictionaryGetValue(db, key) : NULL;
    OSStatus st = ERR_NOT_FOUND;
    if (v && CFGetTypeID(v) == CFDictionaryGetTypeID()) {
        CFTypeRef ts = CFDictionaryGetValue((CFDictionaryRef)v, CFSTR("TrustSettings"));
        if (ts && CFGetTypeID(ts) == CFArrayGetTypeID()) {
            *trustSettings = (CFArrayRef)CFRetain(ts);
            st = 0;
        }
    }
    if (key) CFRelease(key);
    CFRelease(db);
    return st;
}

OSStatus SecTrustSettingsSetTrustSettings(SecCertificateRef cert, uint32_t domain, CFTypeRef settings) {
    if (!cert || !cert->der) return ERR_PARAM;
    if (settings && CFGetTypeID(settings) != CFDictionaryGetTypeID() && CFGetTypeID(settings) != CFArrayGetTypeID()) return ERR_PARAM;
    if (domain == 2) return ERR_DATA_NOT_MODIFIABLE;
    if (domain == 1 && geteuid() != 0) return -60005;
    CFMutableDictionaryRef db = ts_load(domain);
    if (!db) return ERR_PARAM;
    CFStringRef key = SecTrustSettingsCertHashStrFromCert(cert);
    if (!key) { CFRelease(db); return ERR_PARAM; }
    CFMutableDictionaryRef entry = CFDictionaryCreateMutable(kCFAllocatorDefault, 0, &kCFTypeDictionaryKeyCallBacks, &kCFTypeDictionaryValueCallBacks);
    if (!entry) { CFRelease(key); CFRelease(db); return ERR_PARAM; }
    if (settings && CFGetTypeID(settings) == CFArrayGetTypeID()) {
        CFDictionarySetValue(entry, CFSTR("TrustSettings"), settings);
    } else if (settings) {
        const void *vals[1] = { settings };
        CFArrayRef arr = CFArrayCreate(kCFAllocatorDefault, vals, 1, &kCFTypeArrayCallBacks);
        if (arr) { CFDictionarySetValue(entry, CFSTR("TrustSettings"), arr); CFRelease(arr); }
    } else {
        CFArrayRef empty = CFArrayCreate(kCFAllocatorDefault, NULL, 0, &kCFTypeArrayCallBacks);
        if (empty) { CFDictionarySetValue(entry, CFSTR("TrustSettings"), empty); CFRelease(empty); }
    }
    CFDateRef now = CFDateCreate(kCFAllocatorDefault, CFAbsoluteTimeGetCurrent());
    if (now) { CFDictionarySetValue(entry, CFSTR("ModificationDate"), now); CFRelease(now); }
    CFDictionarySetValue(entry, CFSTR("Cert"), cert->der);
    CFDictionarySetValue(db, key, entry);
    CFRelease(entry);
    OSStatus st = ts_save(domain, db) ? 0 : ERR_PARAM;
    CFRelease(key);
    CFRelease(db);
    return st;
}

OSStatus SecTrustSettingsRemoveTrustSettings(SecCertificateRef cert, uint32_t domain) {
    if (!cert || !cert->der) return ERR_PARAM;
    if (domain == 2) return ERR_DATA_NOT_MODIFIABLE;
    CFMutableDictionaryRef db = ts_load(domain);
    if (!db) return ERR_PARAM;
    CFStringRef key = SecTrustSettingsCertHashStrFromCert(cert);
    if (!key) { CFRelease(db); return ERR_PARAM; }
    OSStatus st = ERR_NOT_FOUND;
    if (CFDictionaryContainsKey(db, key)) {
        CFDictionaryRemoveValue(db, key);
        st = ts_save(domain, db) ? 0 : ERR_PARAM;
    }
    CFRelease(key);
    CFRelease(db);
    return st;
}

CFStringRef SecTrustSettingsCertHashStrFromData(const void *cert, size_t certLen) {
    if (!cert) return NULL;
    unsigned char md[20];
    CC_SHA1(cert, (uint32_t)certLen, md);
    static const char hx[] = "0123456789ABCDEF";
    char hex[41];
    for (int i = 0; i < 20; i++) {
        hex[2 * i] = hx[md[i] >> 4];
        hex[2 * i + 1] = hx[md[i] & 15];
    }
    hex[40] = 0;
    return CFStringCreateWithCString(kCFAllocatorDefault, hex, kCFStringEncodingUTF8);
}

CFStringRef SecTrustSettingsCertHashStrFromCert(SecCertificateRef certRef) {
    if (!certRef) return NULL;
    CFDataRef der = SecCertificateCopyData(certRef);
    if (!der) return NULL;
    CFStringRef s = SecTrustSettingsCertHashStrFromData(CFDataGetBytePtr(der), (size_t)CFDataGetLength(der));
    CFRelease(der);
    return s;
}

OSStatus SecTrustSettingsCopyCertificates(uint32_t domain, CFArrayRef *certArray) {
    if (!certArray) return ERR_PARAM;
    *certArray = NULL;
    if (domain == 2) {
        CFIndex n = 0;
        SecCertificateRef *roots = sec_default_roots(&n);
        CFMutableArrayRef out = CFArrayCreateMutable(kCFAllocatorDefault, 0, &kCFTypeArrayCallBacks);
        if (!out) return ERR_PARAM;
        for (CFIndex i = 0; i < n; i++) if (roots[i]) CFArrayAppendValue(out, roots[i]);
        *certArray = out;
        return 0;
    }
    CFMutableDictionaryRef db = ts_load(domain);
    if (!db) return ERR_PARAM;
    CFMutableArrayRef out = CFArrayCreateMutable(kCFAllocatorDefault, 0, &kCFTypeArrayCallBacks);
    if (!out) { CFRelease(db); return ERR_PARAM; }
    CFIndex n = CFDictionaryGetCount(db);
    const void **vs = malloc(sizeof(void *) * (n ? n : 1));
    CFDictionaryGetKeysAndValues(db, NULL, vs);
    for (CFIndex i = 0; i < n; i++) {
        CFTypeRef v = vs[i];
        if (!v || CFGetTypeID(v) != CFDictionaryGetTypeID()) continue;
        CFTypeRef der = CFDictionaryGetValue((CFDictionaryRef)v, CFSTR("Cert"));
        if (!der || CFGetTypeID(der) != CFDataGetTypeID()) continue;
        SecCertificateRef c = SecCertificateCreateWithData(kCFAllocatorDefault, (CFDataRef)der);
        if (c) { CFArrayAppendValue(out, c); CFRelease(c); }
    }
    free(vs);
    CFRelease(db);
    if (CFArrayGetCount(out) == 0) { CFRelease(out); return ERR_NO_TRUST_SETTINGS; }
    *certArray = out;
    return 0;
}

OSStatus SecTrustSettingsCopyModificationDate(SecCertificateRef cert, uint32_t domain, CFDateRef *date) {
    if (!cert || !date) return ERR_PARAM;
    *date = NULL;
    if (domain == 2) return ERR_NOT_FOUND;
    CFMutableDictionaryRef db = ts_load(domain);
    if (!db) return ERR_PARAM;
    CFStringRef key = SecTrustSettingsCertHashStrFromCert(cert);
    CFTypeRef v = key ? CFDictionaryGetValue(db, key) : NULL;
    CFDateRef out = NULL;
    if (v && CFGetTypeID(v) == CFDictionaryGetTypeID()) {
        CFTypeRef d = CFDictionaryGetValue((CFDictionaryRef)v, CFSTR("ModificationDate"));
        if (d && CFGetTypeID(d) == CFDateGetTypeID()) out = (CFDateRef)CFRetain(d);
    }
    if (key) CFRelease(key);
    CFRelease(db);
    if (!out) return ERR_NOT_FOUND;
    *date = out;
    return 0;
}

/* ---- B45: SecTrustStore ---- */

struct __SecTrustStore {
    SecRuntimeBase base;
    uint32_t magic;
    uint32_t domain;
};

#define TRUSTSTORE_MAGIC 0x74537431u

SecTrustStoreRef SecTrustStoreForDomain(uint32_t domain) {
    if (domain != 1 && domain != 2) return NULL;
    struct __SecTrustStore *ts = calloc(1, sizeof *ts);
    if (!ts) return NULL;
    ts->magic = TRUSTSTORE_MAGIC;
    ts->domain = domain;
    return (SecTrustStoreRef)ts;
}

static bool truststore_domain(SecTrustStoreRef store, uint32_t *domain) {
    if (!store || store->magic != TRUSTSTORE_MAGIC) return false;
    *domain = store->domain;
    return true;
}

Boolean SecTrustStoreContains(SecTrustStoreRef source, SecCertificateRef certificate) {
    uint32_t domain = 0;
    if (!certificate || !truststore_domain(source, &domain)) return false;
    if (domain == 1) return cert_in_roots(certificate);
    CFMutableDictionaryRef db = ts_load(0);
    if (!db) return false;
    CFStringRef key = SecTrustSettingsCertHashStrFromCert(certificate);
    Boolean found = key && CFDictionaryContainsKey(db, key);
    if (key) CFRelease(key);
    CFRelease(db);
    return found;
}

OSStatus SecTrustStoreCopyAll(SecTrustStoreRef ts, CFArrayRef *trustStoreContents) {
    uint32_t domain = 0;
    if (!trustStoreContents || !truststore_domain(ts, &domain)) return ERR_PARAM;
    *trustStoreContents = NULL;
    if (domain == 1) {
        CFIndex n = 0;
        SecCertificateRef *roots = sec_default_roots(&n);
        CFMutableArrayRef out = CFArrayCreateMutable(kCFAllocatorDefault, 0, &kCFTypeArrayCallBacks);
        if (!out) return ERR_PARAM;
        for (CFIndex i = 0; i < n; i++) if (roots[i]) CFArrayAppendValue(out, roots[i]);
        *trustStoreContents = out;
        return 0;
    }
    OSStatus st = SecTrustSettingsCopyCertificates(0, trustStoreContents);
    if (st == ERR_NO_TRUST_SETTINGS) {
        *trustStoreContents = CFArrayCreate(kCFAllocatorDefault, NULL, 0, &kCFTypeArrayCallBacks);
        return *trustStoreContents ? 0 : ERR_PARAM;
    }
    return st;
}

static void ac_der_put_len(CFMutableDataRef d, CFIndex len) {
    uint8_t b[4];
    if (len < 0x80) { b[0] = (uint8_t)len; CFDataAppendBytes(d, b, 1); return; }
    int n = 0;
    CFIndex x = len;
    while (x) { b[3 - n++] = (uint8_t)x; x >>= 8; }
    uint8_t h = (uint8_t)(0x80 | n);
    CFDataAppendBytes(d, &h, 1);
    CFDataAppendBytes(d, b + 4 - n, n);
}
static void ac_der_wrap(CFMutableDataRef d, uint8_t tag, const uint8_t *body, CFIndex n) {
    CFDataAppendBytes(d, &tag, 1);
    ac_der_put_len(d, n);
    if (n) CFDataAppendBytes(d, body, n);
}
static void ac_der_utf8(CFMutableDataRef d, CFStringRef s) {
    if (!s) return;
    CFIndex n = CFStringGetMaximumSizeForEncoding(CFStringGetLength(s), kCFStringEncodingUTF8) + 1;
    char *buf = malloc((size_t)n);
    if (!buf) return;
    if (CFStringGetCString(s, buf, n, kCFStringEncodingUTF8)) {
        CFMutableDataRef t = CFDataCreateMutable(kCFAllocatorDefault, 0);
        if (t) { ac_der_wrap(t, 0x0c, (const uint8_t *)buf, (CFIndex)strlen(buf)); CFDataAppendBytes(d, CFDataGetBytePtr(t), CFDataGetLength(t)); CFRelease(t); }
    }
    free(buf);
}
static int ac_key_rank(CFStringRef k) {
    /* Host order of the access-control constraint keys (probe: two identical
     * host runs); unknown keys sort after these, lexicographically. */
    static const char *order[] = {
        "oe", "odel", "od", "cbio", "cup", "pkofn", "pbioc", "pbioh",
        "oa", "ock", "okd", "osgn", "cpo", "prp", "dacl"
    };
    char buf[64];
    if (!k || CFGetTypeID(k) != CFStringGetTypeID()) return 1000;
    if (!CFStringGetCString(k, buf, sizeof buf, kCFStringEncodingUTF8)) return 1000;
    for (unsigned i = 0; i < sizeof order / sizeof order[0]; i++)
        if (strcmp(buf, order[i]) == 0) return (int)i;
    return 1000;
}
static int ac_cmp_keys(const void *a, const void *b) {
    CFStringRef ka = *(CFStringRef const *)a, kb = *(CFStringRef const *)b;
    int ra = ac_key_rank(ka), rb = ac_key_rank(kb);
    if (ra != rb) return ra < rb ? -1 : 1;
    CFComparisonResult r = CFStringCompare(ka, kb, 0);
    return r == kCFCompareLessThan ? -1 : (r == kCFCompareGreaterThan ? 1 : 0);
}
static void ac_der_value(CFMutableDataRef d, CFTypeRef v);
static void ac_der_entry(CFMutableDataRef d, CFStringRef k, CFTypeRef v) {
    if (!k || !v) return;
    CFMutableDataRef body = CFDataCreateMutable(kCFAllocatorDefault, 0);
    if (!body) return;
    ac_der_utf8(body, k);
    ac_der_value(body, v);
    ac_der_wrap(d, 0x30, CFDataGetBytePtr(body), CFDataGetLength(body));
    CFRelease(body);
}
static void ac_der_value(CFMutableDataRef d, CFTypeRef v) {
    if (!v) return;
    CFTypeID t = CFGetTypeID(v);
    if (t == CFStringGetTypeID()) {
        ac_der_utf8(d, (CFStringRef)v);
    } else if (t == CFBooleanGetTypeID()) {
        uint8_t body[1] = { CFBooleanGetValue((CFBooleanRef)v) ? 1 : 0 };
        ac_der_wrap(d, 0x01, body, 1);
    } else if (t == CFDataGetTypeID()) {
        ac_der_wrap(d, 0x04, CFDataGetBytePtr((CFDataRef)v), CFDataGetLength((CFDataRef)v));
    } else if (t == CFNumberGetTypeID()) {
        long long x = 0;
        CFNumberGetValue((CFNumberRef)v, kCFNumberLongLongType, &x);
        uint8_t b[8]; int n = 0;
        unsigned long long u = (unsigned long long)x;
        do { b[7 - n++] = (uint8_t)u; u >>= 8; } while (u);
        if (b[8 - n] & 0x80) b[7 - (++n)] = 0;
        ac_der_wrap(d, 0x02, b + 8 - n, n);
    } else if (t == CFDictionaryGetTypeID()) {
        CFIndex n = CFDictionaryGetCount((CFDictionaryRef)v);
        if (n <= 0) { ac_der_wrap(d, 0x31, NULL, 0); return; }
        CFStringRef *keys = malloc(sizeof(CFStringRef) * (size_t)n);
        CFMutableDataRef body = CFDataCreateMutable(kCFAllocatorDefault, 0);
        CFDictionaryGetKeysAndValues((CFDictionaryRef)v, (const void **)keys, NULL);
        qsort(keys, (size_t)n, sizeof(CFStringRef), ac_cmp_keys);
        for (CFIndex i = 0; i < n; i++) ac_der_entry(body, keys[i], CFDictionaryGetValue((CFDictionaryRef)v, keys[i]));
        ac_der_wrap(d, 0x31, CFDataGetBytePtr(body), CFDataGetLength(body));
        CFRelease(body);
        free(keys);
    } else if (t == CFArrayGetTypeID()) {
        CFIndex n = CFArrayGetCount((CFArrayRef)v);
        CFMutableDataRef body = CFDataCreateMutable(kCFAllocatorDefault, 0);
        for (CFIndex i = 0; i < n; i++) ac_der_value(body, CFArrayGetValueAtIndex((CFArrayRef)v, i));
        ac_der_wrap(d, 0x31, CFDataGetBytePtr(body), CFDataGetLength(body));
        CFRelease(body);
    }
}
static bool ac_der_read(const uint8_t **pp, const uint8_t *end, uint8_t *tag, const uint8_t **body, CFIndex *blen) {
    const uint8_t *p = *pp;
    if (p >= end) return false;
    uint8_t t = *p++;
    if (p >= end) return false;
    CFIndex n = *p++;
    if (n & 0x80) {
        int nb = (int)(n & 0x7f);
        if (nb == 0 || nb > 3 || p + nb > end) return false;
        n = 0;
        for (int i = 0; i < nb; i++) n = (n << 8) | *p++;
    }
    if (n < 0 || p + n > end) return false;
    *tag = t; *body = p; *blen = n; *pp = p + n;
    return true;
}
static CFTypeRef ac_der_decode_value(uint8_t tag, const uint8_t *b, CFIndex n) {
    if (tag == 0x0c) return CFStringCreateWithBytes(kCFAllocatorDefault, b, n, kCFStringEncodingUTF8, false);
    if (tag == 0x04) return CFDataCreate(kCFAllocatorDefault, b, n);
    if (tag == 0x01) return CFRetain(n > 0 && b[0] ? kCFBooleanTrue : kCFBooleanFalse);
    if (tag == 0x02) {
        long long x = 0;
        if (n > 8) return NULL;
        for (CFIndex i = 0; i < n; i++) x = (x << 8) | b[i];
        if (n > 0 && (b[0] & 0x80)) x -= (long long)1 << (8 * n);
        return CFNumberCreate(kCFAllocatorDefault, kCFNumberLongLongType, &x);
    }
    if (tag == 0x31) {
        CFMutableDictionaryRef d = CFDictionaryCreateMutable(kCFAllocatorDefault, 0, &kCFTypeDictionaryKeyCallBacks, &kCFTypeDictionaryValueCallBacks);
        const uint8_t *p = b, *end = b + n;
        while (p < end) {
            uint8_t t2; const uint8_t *b2; CFIndex n2;
            if (!ac_der_read(&p, end, &t2, &b2, &n2) || t2 != 0x30) { CFRelease(d); return NULL; }
            const uint8_t *q = b2, *qend = b2 + n2;
            uint8_t kt, vt; const uint8_t *kb, *vb; CFIndex kl, vl;
            if (!ac_der_read(&q, qend, &kt, &kb, &kl) || kt != 0x0c) { CFRelease(d); return NULL; }
            if (!ac_der_read(&q, qend, &vt, &vb, &vl)) { CFRelease(d); return NULL; }
            CFStringRef key = CFStringCreateWithBytes(kCFAllocatorDefault, kb, kl, kCFStringEncodingUTF8, false);
            CFTypeRef val = ac_der_decode_value(vt, vb, vl);
            if (!key || !val) { if (key) CFRelease(key); if (val) CFRelease(val); CFRelease(d); return NULL; }
            CFDictionarySetValue(d, key, val);
            CFRelease(key); CFRelease(val);
        }
        return d;
    }
    return NULL;
}
static bool ac_der_parse_top(const uint8_t *p, CFIndex n, CFStringRef *prot, CFMutableDictionaryRef *constraints, CFBooleanRef *bound) {
    const uint8_t *end = p + n, *body; CFIndex blen; uint8_t tag;
    if (!ac_der_read(&p, end, &tag, &body, &blen) || tag != 0x31 || p != end) return false;
    const uint8_t *q = body, *qend = body + blen;
    while (q < qend) {
        uint8_t t; const uint8_t *b; CFIndex l;
        if (!ac_der_read(&q, qend, &t, &b, &l) || t != 0x30) return false;
        const uint8_t *r = b, *rend = b + l;
        uint8_t kt, vt; const uint8_t *kb, *vb; CFIndex kl, vl;
        if (!ac_der_read(&r, rend, &kt, &kb, &kl) || kt != 0x0c) return false;
        if (!ac_der_read(&r, rend, &vt, &vb, &vl)) return false;
        CFStringRef key = CFStringCreateWithBytes(kCFAllocatorDefault, kb, kl, kCFStringEncodingUTF8, false);
        if (!key) return false;
        if (CFStringCompare(key, CFSTR("prot"), 0) == kCFCompareEqualTo && vt == 0x0c) {
            *prot = CFStringCreateWithBytes(kCFAllocatorDefault, vb, vl, kCFStringEncodingUTF8, false);
        } else if (CFStringCompare(key, CFSTR("acl"), 0) == kCFCompareEqualTo && vt == 0x31) {
            CFTypeRef v = ac_der_decode_value(vt, vb, vl);
            if (v && CFGetTypeID(v) == CFDictionaryGetTypeID()) *constraints = (CFMutableDictionaryRef)CFRetain(v);
            if (v) CFRelease(v);
        } else if (CFStringCompare(key, CFSTR("bound"), 0) == kCFCompareEqualTo && vt == 0x01) {
            *bound = (CFBooleanRef)(vl > 0 && vb[0] ? kCFBooleanTrue : kCFBooleanFalse);
        }
        CFRelease(key);
    }
    return true;
}

static bool ac_flags(uint64_t f, uint64_t bit) { return (f & bit) != 0; }

static CFMutableDictionaryRef ac_constraints_for_flags(uint64_t flags) {
    CFMutableDictionaryRef c = CFDictionaryCreateMutable(kCFAllocatorDefault, 0, &kCFTypeDictionaryKeyCallBacks, &kCFTypeDictionaryValueCallBacks);
    if (!c) return NULL;
    bool pk = ac_flags(flags, 1ull << 30);
    bool bio = ac_flags(flags, (1ull << 1) | (1ull << 3));
    bool biocur = ac_flags(flags, 1ull << 3);
    bool cup = ac_flags(flags, 1ull << 4);
    bool comp = ac_flags(flags, 1ull << 5);
    bool up = ac_flags(flags, 1ull << 0);
    bool pw = ac_flags(flags, 1ull << 31);
    bool orr = ac_flags(flags, 1ull << 14);
    bool andd = ac_flags(flags, 1ull << 15);
    CFStringRef cpo = CFStringCreateWithCString(kCFAllocatorDefault, "DeviceOwnerAuthentication", kCFStringEncodingUTF8);
    if (pk) {
        CFDictionarySetValue(c, CFSTR("oa"), kCFBooleanTrue);
        CFDictionarySetValue(c, CFSTR("odel"), kCFBooleanTrue);
        const char *ops[3] = {"ock", "okd", "osgn"};
        for (int i = 0; i < 3; i++) {
            CFMutableDictionaryRef d = CFDictionaryCreateMutable(kCFAllocatorDefault, 0, &kCFTypeDictionaryKeyCallBacks, &kCFTypeDictionaryValueCallBacks);
            if (cpo) CFDictionarySetValue(d, CFSTR("cpo"), cpo);
            CFStringRef k = CFStringCreateWithCString(kCFAllocatorDefault, ops[i], kCFStringEncodingUTF8);
            CFDictionarySetValue(c, k, d);
            CFRelease(k); CFRelease(d);
        }
    } else if (bio || cup || comp) {
        CFDictionarySetValue(c, CFSTR("oe"), kCFBooleanTrue);
        CFDictionarySetValue(c, CFSTR("odel"), kCFBooleanTrue);
        CFMutableDictionaryRef od = CFDictionaryCreateMutable(kCFAllocatorDefault, 0, &kCFTypeDictionaryKeyCallBacks, &kCFTypeDictionaryValueCallBacks);
        if (comp) CFDictionarySetValue(od, CFSTR("cwtch"), kCFBooleanTrue);
        if (bio) {
            CFMutableDictionaryRef cb = CFDictionaryCreateMutable(kCFAllocatorDefault, 0, &kCFTypeDictionaryKeyCallBacks, &kCFTypeDictionaryValueCallBacks);
            CFDataRef empty = CFDataCreate(kCFAllocatorDefault, NULL, 0);
            CFDictionarySetValue(cb, CFSTR("pbioc"), empty);
            if (biocur) CFDictionarySetValue(cb, CFSTR("pbioh"), empty);
            CFRelease(empty);
            CFDictionarySetValue(od, CFSTR("cbio"), cb);
            CFRelease(cb);
        }
        if (cup) CFDictionarySetValue(od, CFSTR("cup"), kCFBooleanTrue);
        if (bio && cup) {
            int v = orr ? 1 : (andd ? 2 : 1);
            CFNumberRef n = CFNumberCreate(kCFAllocatorDefault, kCFNumberIntType, &v);
            CFDictionarySetValue(od, CFSTR("pkofn"), n);
            CFRelease(n);
        }
        CFDictionarySetValue(c, CFSTR("od"), od);
        CFRelease(od);
    } else if (up) {
        CFDictionarySetValue(c, CFSTR("oe"), kCFBooleanTrue);
        CFDictionarySetValue(c, CFSTR("odel"), kCFBooleanTrue);
        CFMutableDictionaryRef od = CFDictionaryCreateMutable(kCFAllocatorDefault, 0, &kCFTypeDictionaryKeyCallBacks, &kCFTypeDictionaryValueCallBacks);
        if (cpo) CFDictionarySetValue(od, CFSTR("cpo"), cpo);
        CFDictionarySetValue(c, CFSTR("od"), od);
        CFRelease(od);
    } else {
        CFDictionarySetValue(c, CFSTR("dacl"), kCFBooleanTrue);
        if (pw) CFDictionarySetValue(c, CFSTR("prp"), kCFBooleanTrue);
    }
    if (pw && !CFDictionaryContainsKey(c, CFSTR("dacl"))) CFDictionarySetValue(c, CFSTR("dacl"), kCFBooleanTrue);
    if (cpo) CFRelease(cpo);
    return c;
}

static bool ac_default_bound(CFDictionaryRef constraints) {
    if (!constraints) return true;
    if (CFDictionaryGetCount(constraints) != 1) return false;
    CFTypeRef v = CFDictionaryGetValue(constraints, CFSTR("dacl"));
    return v == kCFBooleanTrue;
}

static SecAccessControlRef accesscontrol_new(CFStringRef protection, uint64_t flags) {
    ensure_types();
    SecAccessControlRef a = (SecAccessControlRef)_CFRuntimeCreateInstance(kCFAllocatorDefault, accessControlTypeID, sizeof(struct __SecAccessControl) - sizeof(SecRuntimeBase), NULL);
    if (!a) return NULL;
    a->magic = SEC_MAGIC_AC;
    a->protection = protection ? (CFStringRef)CFRetain(protection) : NULL;
    a->flags = flags;
    a->constraints = ac_constraints_for_flags(flags);
    a->bound = ac_default_bound(a->constraints);
    return a;
}

SecAccessControlRef SecAccessControlCreateWithFlags(CFAllocatorRef allocator, CFTypeRef protection, SecAccessControlCreateFlags flags, CFErrorRef *error) {
    (void)allocator;
    if (error) *error = NULL;
    bool bad = false;
    if (!protection || CFGetTypeID(protection) != CFStringGetTypeID()) bad = true;
    if (!bad) {
        static const CFStringRef *known[8];
        known[0] = kSecAttrAccessibleWhenUnlocked;
        known[1] = kSecAttrAccessibleAfterFirstUnlock;
        known[2] = kSecAttrAccessibleAlways;
        known[3] = kSecAttrAccessibleWhenPasscodeSetThisDeviceOnly;
        known[4] = kSecAttrAccessibleAfterFirstUnlockThisDeviceOnly;
        known[5] = kSecAttrAccessibleWhenUnlockedThisDeviceOnly;
        known[6] = kSecAttrAccessibleAlwaysThisDeviceOnly;
        known[7] = kSecAttrAccessibleWhenUnlocked;
        bool found = false;
        for (int i = 0; i < 7; i++) if (known[i] && CFEqual(protection, known[i])) found = true;
        if (!found) bad = true;
    }
    if ((flags & 1ull) && (flags & ((1ull << 1) | (1ull << 3)))) bad = true;
    if ((flags & 1ull) && (flags & ((1ull << 14) | (1ull << 15)))) bad = true;
    if ((flags & (1ull << 14)) && (flags & (1ull << 15))) bad = true;
    if (bad) {
        if (error) *error = CFErrorCreate(kCFAllocatorDefault, kCFErrorDomainOSStatus, ERR_PARAM, NULL);
        return NULL;
    }
    return accesscontrol_new((CFStringRef)protection, (uint64_t)flags);
}

static bool ac_is(CFTypeRef o) {
    if (!o) return false;
    if (((struct __SecAccessControl *)o)->magic == SEC_MAGIC_AC) return true;
    return CFGetTypeID(o) == SecAccessControlGetTypeID();
}

CFTypeRef SecAccessControlGetProtection(SecAccessControlRef ac) {
    if (!ac_is(ac)) return NULL;
    return ((struct __SecAccessControl *)ac)->protection;
}

CFDictionaryRef SecAccessControlGetConstraints(SecAccessControlRef ac) {
    if (!ac_is(ac)) return NULL;
    return ((struct __SecAccessControl *)ac)->constraints;
}

CFTypeRef SecAccessControlGetConstraint(SecAccessControlRef ac, CFTypeRef operation) {
    if (!ac_is(ac) || !operation) return NULL;
    struct __SecAccessControl *a = (struct __SecAccessControl *)ac;
    return a->constraints ? CFDictionaryGetValue(a->constraints, operation) : NULL;
}

static bool ac_valid_protection(CFTypeRef protection) {
    CFStringRef known[] = {
        kSecAttrAccessibleWhenUnlocked,
        kSecAttrAccessibleAfterFirstUnlock,
        kSecAttrAccessibleAlways,
        kSecAttrAccessibleWhenPasscodeSetThisDeviceOnly,
        kSecAttrAccessibleAfterFirstUnlockThisDeviceOnly,
        kSecAttrAccessibleWhenUnlockedThisDeviceOnly,
        kSecAttrAccessibleAlwaysThisDeviceOnly,
    };
    if (!protection) return false;
    for (size_t i = 0; i < sizeof known / sizeof known[0]; i++)
        if (known[i] && CFEqual(protection, known[i])) return true;
    return false;
}

SecAccessControlRef SecAccessControlCreate(CFAllocatorRef allocator, CFErrorRef *error) {
    (void)allocator;
    if (error) *error = NULL;
    return accesscontrol_new(NULL, 0);
}

bool SecAccessControlSetProtection(SecAccessControlRef ac, CFTypeRef protection, CFErrorRef *error) {
    if (error) *error = NULL;
    if (!ac_is(ac) || !ac_valid_protection(protection)) {
        if (error) *error = CFErrorCreate(kCFAllocatorDefault, kCFErrorDomainOSStatus, ERR_PARAM, NULL);
        return false;
    }
    struct __SecAccessControl *a = (struct __SecAccessControl *)ac;
    if (a->protection) CFRelease(a->protection);
    a->protection = (CFStringRef)CFRetain(protection);
    return true;
}

void SecAccessControlSetRequirePassword(SecAccessControlRef ac, bool require) {
    if (!ac_is(ac)) return;
    struct __SecAccessControl *a = (struct __SecAccessControl *)ac;
    if (require) {
        if (!a->constraints) a->constraints = CFDictionaryCreateMutable(kCFAllocatorDefault, 0, &kCFTypeDictionaryKeyCallBacks, &kCFTypeDictionaryValueCallBacks);
        if (a->constraints) CFDictionarySetValue(a->constraints, CFSTR("prp"), kCFBooleanTrue);
    } else if (a->constraints) {
        CFDictionaryRemoveValue(a->constraints, CFSTR("prp"));
    }
}

bool SecAccessControlAddConstraintForOperation(SecAccessControlRef ac, CFTypeRef operation, CFTypeRef constraint, CFErrorRef *error) {
    if (error) *error = NULL;
    if (!ac_is(ac) || !operation || !constraint) {
        if (error) *error = CFErrorCreate(kCFAllocatorDefault, kCFErrorDomainOSStatus, ERR_PARAM, NULL);
        return false;
    }
    struct __SecAccessControl *a = (struct __SecAccessControl *)ac;
    if (!a->constraints) a->constraints = CFDictionaryCreateMutable(kCFAllocatorDefault, 0, &kCFTypeDictionaryKeyCallBacks, &kCFTypeDictionaryValueCallBacks);
    if (!a->constraints) return false;
    CFDictionarySetValue(a->constraints, operation, constraint);
    return true;
}

CFDataRef SecAccessControlCopyConstraintData(SecAccessControlRef ac, CFTypeRef operation) {
    CFTypeRef v = SecAccessControlGetConstraint(ac, operation);
    if (!v) return NULL;
    CFMutableDataRef d = CFDataCreateMutable(kCFAllocatorDefault, 0);
    if (!d) return NULL;
    ac_der_value(d, v);
    return d;
}

void SecAccessControlSetConstraints(SecAccessControlRef ac, CFDictionaryRef constraints) {
    if (!ac_is(ac)) return;
    struct __SecAccessControl *a = (struct __SecAccessControl *)ac;
    CFMutableDictionaryRef n = constraints ? CFDictionaryCreateMutableCopy(kCFAllocatorDefault, 0, constraints) : NULL;
    if (a->constraints) CFRelease(a->constraints);
    a->constraints = n;
}

bool SecAccessControlGetRequirePassword(SecAccessControlRef ac) {
    if (!ac_is(ac)) return false;
    struct __SecAccessControl *a = (struct __SecAccessControl *)ac;
    return a->constraints && CFDictionaryContainsKey(a->constraints, CFSTR("prp"));
}

void SecAccessControlSetBound(SecAccessControlRef ac, bool bound) {
    if (ac_is(ac)) ((struct __SecAccessControl *)ac)->bound = bound;
}

bool SecAccessControlIsBound(SecAccessControlRef ac) {
    if (!ac_is(ac)) return false;
    return ((struct __SecAccessControl *)ac)->bound;
}

CFDataRef SecAccessControlCopyData(SecAccessControlRef ac) {
    if (!ac_is(ac)) return NULL;
    struct __SecAccessControl *a = (struct __SecAccessControl *)ac;
    CFMutableDataRef out = CFDataCreateMutable(kCFAllocatorDefault, 0);
    if (!out) return NULL;
    CFMutableDataRef body = CFDataCreateMutable(kCFAllocatorDefault, 0);
    if (!body) { CFRelease(out); return NULL; }
    if (a->bound != ac_default_bound(a->constraints)) ac_der_entry(body, CFSTR("bound"), a->bound ? kCFBooleanTrue : kCFBooleanFalse);
    ac_der_entry(body, CFSTR("prot"), a->protection);
    ac_der_entry(body, CFSTR("acl"), a->constraints);
    ac_der_wrap(out, 0x31, CFDataGetBytePtr(body), CFDataGetLength(body));
    CFRelease(body);
    return out;
}

SecAccessControlRef SecAccessControlCreateFromData(CFAllocatorRef allocator, CFDataRef data, CFErrorRef *error) {
    (void)allocator;
    if (error) *error = NULL;
    CFStringRef prot = NULL;
    CFMutableDictionaryRef constraints = NULL;
    CFBooleanRef bound = NULL;
    bool ok = data && ac_der_parse_top((const uint8_t *)CFDataGetBytePtr(data), CFDataGetLength(data), &prot, &constraints, &bound);
    if (!ok) {
        if (error) *error = CFErrorCreate(kCFAllocatorDefault, kCFErrorDomainOSStatus, ERR_PARAM, NULL);
        return NULL;
    }
    SecAccessControlRef a = accesscontrol_new(prot, 0);
    if (a) {
        struct __SecAccessControl *s = (struct __SecAccessControl *)a;
        if (s->constraints) CFRelease(s->constraints);
        s->constraints = constraints ? CFDictionaryCreateMutableCopy(kCFAllocatorDefault, 0, constraints) : NULL;
        s->bound = bound ? CFBooleanGetValue(bound) : ac_default_bound(s->constraints);
    }
    if (prot) CFRelease(prot);
    if (constraints) CFRelease(constraints);
    return a;
}

static SecTrustedApplicationRef trustedapp_new(CFStringRef pathStr) {
    ensure_types();
    SecTrustedApplicationRef a = (SecTrustedApplicationRef)_CFRuntimeCreateInstance(kCFAllocatorDefault, trustedAppTypeID, sizeof(struct __SecTrustedApplication) - sizeof(SecRuntimeBase), NULL);
    if (!a) return NULL;
    a->magic = SEC_MAGIC_TAPP;
    a->pathStr = pathStr ? (CFStringRef)CFRetain(pathStr) : NULL;
    return a;
}

OSStatus SecTrustedApplicationCreateFromPath(const char *path, SecTrustedApplicationRef *app) {
    if (!app) return ERR_PARAM;
    *app = NULL;
    CFStringRef s = path ? CFStringCreateWithCString(kCFAllocatorDefault, path, kCFStringEncodingUTF8) : NULL;
    *app = trustedapp_new(s);
    if (s) CFRelease(s);
    return *app ? 0 : ERR_PARAM;
}

static CSSM_ACL_AUTHORIZATION_TAG auth_tag_for_string(CFStringRef s);

static SecACLRef acl_new(SecAccessRef access, CFStringRef desc, CFArrayRef apps, SecKeychainPromptSelector sel) {
    ensure_types();
    SecACLRef a = (SecACLRef)_CFRuntimeCreateInstance(kCFAllocatorDefault, aclTypeID, sizeof(struct __SecACL) - sizeof(SecRuntimeBase), NULL);
    if (!a) return NULL;
    a->magic = SEC_MAGIC_ACL;
    a->desc = desc ? (CFStringRef)CFRetain(desc) : CFStringCreateWithCString(kCFAllocatorDefault, "", kCFStringEncodingUTF8);
    a->apps = apps ? CFArrayCreateCopy(kCFAllocatorDefault, apps) : NULL;
    a->sel = sel;
    a->selVersion = 257;
    a->access = access;
    const void *any = kSecACLAuthorizationAny;
    a->auths = CFArrayCreate(kCFAllocatorDefault, &any, 1, &kCFTypeArrayCallBacks);
    int one = 1;
    CFNumberRef n = CFNumberCreate(kCFAllocatorDefault, kCFNumberIntType, &one);
    if (n) {
        a->authTags = CFArrayCreate(kCFAllocatorDefault, (const void **)&n, 1, &kCFTypeArrayCallBacks);
        CFRelease(n);
    }
    return a;
}
static void acl_set_auths(SecACLRef acl, const void **vals, CFIndex n) {
    if (!acl) return;
    if (acl->auths) CFRelease(acl->auths);
    acl->auths = CFArrayCreate(kCFAllocatorDefault, vals, n, &kCFTypeArrayCallBacks);
    if (acl->authTags) CFRelease(acl->authTags);
    CFMutableArrayRef tags = CFArrayCreateMutable(kCFAllocatorDefault, n, &kCFTypeArrayCallBacks);
    for (CFIndex i = 0; tags && i < n; i++) {
        int v = (int)auth_tag_for_string((CFStringRef)vals[i]);
        CFNumberRef num = CFNumberCreate(kCFAllocatorDefault, kCFNumberIntType, &v);
        if (num) { CFArrayAppendValue(tags, num); CFRelease(num); }
    }
    acl->authTags = tags;
}

OSStatus SecAccessCreate(CFStringRef descriptor, CFArrayRef trustedlist, SecAccessRef *accessRef) {
    if (!accessRef) return ERR_PARAM;
    *accessRef = NULL;
    if (!descriptor) return 4;
    ensure_types();
    SecAccessRef a = (SecAccessRef)_CFRuntimeCreateInstance(kCFAllocatorDefault, accessTypeID, sizeof(struct __SecAccess) - sizeof(SecRuntimeBase), NULL);
    if (!a) return ERR_PARAM;
    a->magic = SEC_MAGIC_ACCESS;
    a->descriptor = descriptor ? (CFStringRef)CFRetain(descriptor) : CFStringCreateWithCString(kCFAllocatorDefault, "", kCFStringEncodingUTF8);
    a->acls = CFArrayCreateMutable(kCFAllocatorDefault, 0, &kCFTypeArrayCallBacks);
    if (!a->acls) { CFRelease(a); return ERR_PARAM; }
    CFArrayRef apps = NULL;
    if (trustedlist && CFGetTypeID(trustedlist) == CFArrayGetTypeID()) {
        apps = trustedlist;
    } else {
        SecTrustedApplicationRef tapp = trustedapp_new(NULL);
        if (tapp) {
            const void *vals[1] = { tapp };
            apps = CFArrayCreate(kCFAllocatorDefault, vals, 1, &kCFTypeArrayCallBacks);
            CFRelease(tapp);
        }
    }
    SecACLRef acl0 = acl_new(a, a->descriptor, apps, 0);
    SecACLRef acl1 = acl_new(a, a->descriptor, NULL, 0);
    CFArrayRef empty = CFArrayCreate(kCFAllocatorDefault, NULL, 0, &kCFTypeArrayCallBacks);
    SecACLRef acl2 = acl_new(a, a->descriptor, empty, 0);
    if (empty) CFRelease(empty);
    if (apps && apps != trustedlist) CFRelease(apps);
    const void *six[6] = { kSecACLAuthorizationDecrypt, kSecACLAuthorizationDerive, kSecACLAuthorizationExportClear, kSecACLAuthorizationExportWrapped, kSecACLAuthorizationMAC, kSecACLAuthorizationSign };
    const void *enc[1] = { kSecACLAuthorizationEncrypt };
    const void *chg[1] = { kSecACLAuthorizationChangeACL };
    acl_set_auths(acl0, six, 6);
    acl_set_auths(acl1, enc, 1);
    acl_set_auths(acl2, chg, 1);
    SecACLRef defs[3] = { acl0, acl1, acl2 };
    for (int i = 0; i < 3; i++) if (defs[i]) { CFArrayAppendValue(a->acls, defs[i]); CFRelease(defs[i]); }
    *accessRef = a;
    return 0;
}

OSStatus SecAccessCopyACLList(SecAccessRef accessRef, CFArrayRef *aclList) {
    if (!accessRef || !aclList) return ERR_PARAM;
    if (accessRef->magic != SEC_MAGIC_ACCESS && CFGetTypeID(accessRef) != SecAccessGetTypeID()) return ERR_PARAM;
    *aclList = accessRef->acls ? CFArrayCreateCopy(kCFAllocatorDefault, accessRef->acls) : NULL;
    return 0;
}

OSStatus SecAccessCopyOwnerAndACL(SecAccessRef accessRef, uid_t *userId, gid_t *groupId, SecAccessOwnerType *ownerType, CFArrayRef *aclList) {
    if (!accessRef) return ERR_PARAM;
    if (accessRef->magic != SEC_MAGIC_ACCESS && CFGetTypeID(accessRef) != SecAccessGetTypeID()) return ERR_PARAM;
    if (accessRef->ownerSet) {
        if (userId) *userId = accessRef->ownerUid;
        if (groupId) *groupId = accessRef->ownerGid;
        if (ownerType) *ownerType = accessRef->ownerType;
    }
    if (aclList) {
        CFMutableArrayRef out = CFArrayCreateMutable(kCFAllocatorDefault, 0, &kCFTypeArrayCallBacks);
        if (!out) return ERR_PARAM;
        if (accessRef->acls) {
            for (CFIndex i = 0; i < CFArrayGetCount(accessRef->acls); i++) {
                SecACLRef acl = (SecACLRef)CFArrayGetValueAtIndex(accessRef->acls, i);
                if (!acl || !acl->auths) continue;
                if (CFArrayContainsValue(acl->auths, CFRangeMake(0, CFArrayGetCount(acl->auths)), kSecACLAuthorizationChangeACL)) continue;
                for (CFIndex j = 0; j < CFArrayGetCount(acl->auths); j++) {
                    CFTypeRef v = CFArrayGetValueAtIndex(acl->auths, j);
                    if (v && CFGetTypeID(v) == CFStringGetTypeID()) CFArrayAppendValue(out, v);
                }
            }
        }
        if (CFArrayGetCount(out) > 0) *aclList = out;
        else { CFRelease(out); *aclList = NULL; }
    }
    return 0;
}

static bool access_is(CFTypeRef a) {
    if (!a) return false;
    if (((struct __SecAccess *)a)->magic == SEC_MAGIC_ACCESS) return true;
    return CFGetTypeID(a) == SecAccessGetTypeID();
}

/* CSSM authorization tag numbers from the SDK's cssmtype.h/cssmapple.h. */
static CFStringRef auth_string_for_tag(CSSM_ACL_AUTHORIZATION_TAG tag) {
    switch (tag) {
    case 1: return kSecACLAuthorizationAny;
    case 24: return kSecACLAuthorizationDecrypt;
    case 28: return kSecACLAuthorizationDerive;
    case 35: return kSecACLAuthorizationEncrypt;
    case 37: return kSecACLAuthorizationExportClear;
    case 38: return kSecACLAuthorizationExportWrapped;
    case 41: return kSecACLAuthorizationGenKey;
    case 47: return kSecACLAuthorizationImportClear;
    case 48: return kSecACLAuthorizationImportWrapped;
    case 57: return kSecACLAuthorizationLogin;
    case 59: return kSecACLAuthorizationMAC;
    case 115: return kSecACLAuthorizationSign;
    case 0x10000: return kSecACLAuthorizationChangeACL;
    case 0x10001: return kSecACLAuthorizationChangeOwner;
    case 0x10002: return kSecACLAuthorizationPartitionID;
    case 0x10003: return kSecACLAuthorizationIntegrity;
    }
    return NULL;
}

OSStatus SecAccessCopySelectedACLList(SecAccessRef accessRef, CSSM_ACL_AUTHORIZATION_TAG action, CFArrayRef *aclList) {
    if (!aclList || !access_is(accessRef)) return ERR_PARAM;
    *aclList = NULL;
    CFStringRef tag = auth_string_for_tag(action);
    if (!tag || !accessRef->acls) return 0;
    CFMutableArrayRef out = CFArrayCreateMutable(kCFAllocatorDefault, 0, &kCFTypeArrayCallBacks);
    if (!out) return ERR_PARAM;
    for (CFIndex i = 0; i < CFArrayGetCount(accessRef->acls); i++) {
        SecACLRef acl = (SecACLRef)CFArrayGetValueAtIndex(accessRef->acls, i);
        if (!acl || !acl->auths) continue;
        if (CFArrayContainsValue(acl->auths, CFRangeMake(0, CFArrayGetCount(acl->auths)), tag))
            CFArrayAppendValue(out, acl);
    }
    if (CFArrayGetCount(out) > 0) *aclList = out; else CFRelease(out);
    return 0;
}

CFArrayRef SecAccessCopyMatchingACLList(SecAccessRef accessRef, CFTypeRef authorizationTag) {
    if (!access_is(accessRef) || !authorizationTag) return NULL;
    CFMutableArrayRef out = CFArrayCreateMutable(kCFAllocatorDefault, 0, &kCFTypeArrayCallBacks);
    if (!out) return NULL;
    if (accessRef->acls) {
        for (CFIndex i = 0; i < CFArrayGetCount(accessRef->acls); i++) {
            SecACLRef acl = (SecACLRef)CFArrayGetValueAtIndex(accessRef->acls, i);
            if (!acl || !acl->auths) continue;
            if (CFArrayContainsValue(acl->auths, CFRangeMake(0, CFArrayGetCount(acl->auths)), authorizationTag))
                CFArrayAppendValue(out, acl);
        }
    }
    if (CFArrayGetCount(out) > 0) return out;
    CFRelease(out);
    return NULL;
}

static SecAccessRef access_new(CFStringRef descriptor) {
    ensure_types();
    SecAccessRef a = (SecAccessRef)_CFRuntimeCreateInstance(kCFAllocatorDefault, accessTypeID, sizeof(struct __SecAccess) - sizeof(SecRuntimeBase), NULL);
    if (!a) return NULL;
    a->magic = SEC_MAGIC_ACCESS;
    a->descriptor = descriptor ? (CFStringRef)CFRetain(descriptor) : CFStringCreateWithCString(kCFAllocatorDefault, "", kCFStringEncodingUTF8);
    a->acls = CFArrayCreateMutable(kCFAllocatorDefault, 0, &kCFTypeArrayCallBacks);
    if (!a->acls) { CFRelease(a); return NULL; }
    return a;
}

SecAccessRef SecAccessCreateWithOwnerAndACL(uid_t userId, gid_t groupId, SecAccessOwnerType ownerType, CFArrayRef acls, CFErrorRef *error) {
    if (error) *error = NULL;
    SecAccessRef a = access_new(NULL);
    if (!a) {
        if (error) *error = CFErrorCreate(kCFAllocatorDefault, kCFErrorDomainOSStatus, ERR_PARAM, NULL);
        return NULL;
    }
    a->ownerUid = (uint32_t)userId;
    a->ownerGid = (uint32_t)groupId;
    a->ownerType = (uint32_t)ownerType;
    a->ownerSet = true;
    CFMutableArrayRef tags = CFArrayCreateMutable(kCFAllocatorDefault, 0, &kCFTypeArrayCallBacks);
    if (acls && tags) {
        for (CFIndex i = 0; i < CFArrayGetCount(acls); i++) {
            CFTypeRef v = CFArrayGetValueAtIndex(acls, i);
            if (v && CFGetTypeID(v) == CFStringGetTypeID()) CFArrayAppendValue(tags, v);
        }
    }
    SecACLRef acl = acl_new(a, a->descriptor, NULL, 0);
    if (acl) {
        acl->notSimple = true;
        CFIndex n = tags ? CFArrayGetCount(tags) : 0;
        const void **vals = n ? malloc(sizeof(void *) * (size_t)n) : NULL;
        for (CFIndex i = 0; vals && i < n; i++) vals[i] = CFArrayGetValueAtIndex(tags, i);
        acl_set_auths(acl, vals, n);
        free(vals);
        CFArrayAppendValue(a->acls, acl);
        CFRelease(acl);
    }
    SecACLRef chg = acl_new(a, a->descriptor, NULL, 0);
    if (chg) {
        chg->notSimple = true;
        const void *one[1] = { kSecACLAuthorizationChangeACL };
        acl_set_auths(chg, one, 1);
        CFArrayAppendValue(a->acls, chg);
        CFRelease(chg);
    }
    if (tags) CFRelease(tags);
    return a;
}

OSStatus SecAccessCreateWithTrustedApplications(CFStringRef trustedApplicationsPListPath, CFStringRef accessLabel, Boolean allowAny, SecAccessRef *returnedAccess) {
    if (!returnedAccess) return ERR_PARAM;
    *returnedAccess = NULL;
    CFArrayRef trusted = NULL;
    if (!allowAny && trustedApplicationsPListPath) {
        char path[1024];
        if (CFStringGetCString(trustedApplicationsPListPath, path, sizeof path, kCFStringEncodingUTF8)) {
            CFMutableArrayRef apps = CFArrayCreateMutable(kCFAllocatorDefault, 0, &kCFTypeArrayCallBacks);
            CFDataRef data = NULL;
            FILE *f = fopen(path, "rb");
            if (f) {
                long n = -1;
                if (fseek(f, 0, SEEK_END) == 0) { n = ftell(f); rewind(f); }
                if (n > 0) {
                    uint8_t *buf = malloc((size_t)n);
                    if (buf && fread(buf, 1, (size_t)n, f) == (size_t)n) data = CFDataCreate(kCFAllocatorDefault, buf, n);
                    free(buf);
                }
                fclose(f);
            }
            if (data) {
                CFPropertyListRef pl = CFPropertyListCreateWithData(kCFAllocatorDefault, data, kCFPropertyListImmutable, NULL, NULL);
                if (pl && CFGetTypeID(pl) == CFArrayGetTypeID() && apps) {
                    for (CFIndex i = 0; i < CFArrayGetCount((CFArrayRef)pl); i++) {
                        CFTypeRef v = CFArrayGetValueAtIndex((CFArrayRef)pl, i);
                        if (!v || CFGetTypeID(v) != CFStringGetTypeID()) continue;
                        char pbuf[1024];
                        if (!CFStringGetCString((CFStringRef)v, pbuf, sizeof pbuf, kCFStringEncodingUTF8)) continue;
                        SecTrustedApplicationRef tapp = NULL;
                        if (SecTrustedApplicationCreateFromPath(pbuf, &tapp) == 0 && tapp) {
                            CFArrayAppendValue(apps, tapp);
                            CFRelease(tapp);
                        }
                    }
                }
                if (pl) CFRelease(pl);
                CFRelease(data);
            }
            trusted = apps;
        }
    }
    SecAccessRef acc = NULL;
    OSStatus st = SecAccessCreate(accessLabel, trusted, &acc);
    if (trusted) CFRelease(trusted);
    if (st == 0 && acc) *returnedAccess = acc;
    else if (acc) CFRelease(acc);
    return st;
}

OSStatus SecACLCreateWithSimpleContents(SecAccessRef access, CFArrayRef applicationList, CFStringRef description, SecKeychainPromptSelector promptSelector, SecACLRef *newAcl) {
    if (!access) return -25304;
    if (!newAcl) return ERR_PARAM;
    if (access->magic != SEC_MAGIC_ACCESS && CFGetTypeID(access) != SecAccessGetTypeID()) return ERR_PARAM;
    *newAcl = NULL;
    SecACLRef acl = acl_new(access, description, applicationList, promptSelector);
    if (!acl) return ERR_PARAM;
    if (access->acls) CFArrayAppendValue(access->acls, acl);
    *newAcl = acl;
    return 0;
}

OSStatus SecACLCopyContents(SecACLRef acl, CFArrayRef *applicationList, CFStringRef *description, SecKeychainPromptSelector *promptSelector) {
    if (!acl) return ERR_PARAM;
    if (acl->magic != SEC_MAGIC_ACL && CFGetTypeID(acl) != SecACLGetTypeID()) return ERR_PARAM;
    if (acl->notSimple) return -25240;
    if (applicationList) *applicationList = acl->apps ? CFArrayCreateCopy(kCFAllocatorDefault, acl->apps) : NULL;
    if (description) *description = acl->desc ? (CFStringRef)CFRetain(acl->desc) : NULL;
    if (promptSelector) *promptSelector = acl->sel;
    return 0;
}

OSStatus SecACLCreateFromSimpleContents(SecAccessRef access, CFArrayRef applicationList, CFStringRef description, const CSSM_ACL_KEYCHAIN_PROMPT_SELECTOR *promptSelector, SecACLRef *newAcl) {
    if (!access || !newAcl) return ERR_PARAM;
    if (access->magic != SEC_MAGIC_ACCESS && CFGetTypeID(access) != SecAccessGetTypeID()) return ERR_PARAM;
    *newAcl = NULL;
    SecACLRef acl = acl_new(access, description, applicationList, promptSelector ? promptSelector->flags : 0);
    if (!acl) return ERR_PARAM;
    acl->selVersion = promptSelector ? promptSelector->version : 0;
    if (access->acls) CFArrayAppendValue(access->acls, acl);
    *newAcl = acl;
    return 0;
}

OSStatus SecACLCopySimpleContents(SecACLRef acl, CFArrayRef *applicationList, CFStringRef *description, CSSM_ACL_KEYCHAIN_PROMPT_SELECTOR *promptSelector) {
    if (!acl) return ERR_PARAM;
    if (acl->magic != SEC_MAGIC_ACL && CFGetTypeID(acl) != SecACLGetTypeID()) return ERR_PARAM;
    if (applicationList) *applicationList = acl->apps ? CFArrayCreateCopy(kCFAllocatorDefault, acl->apps) : NULL;
    if (description) *description = acl->desc ? (CFStringRef)CFRetain(acl->desc) : NULL;
    if (promptSelector) { promptSelector->version = acl->selVersion; promptSelector->flags = acl->sel; }
    return 0;
}

OSStatus SecACLSetSimpleContents(SecACLRef acl, CFArrayRef applicationList, CFStringRef description, const CSSM_ACL_KEYCHAIN_PROMPT_SELECTOR *promptSelector) {
    return SecACLSetContents(acl, applicationList, description, promptSelector ? promptSelector->flags : 0);
}

static CSSM_ACL_AUTHORIZATION_TAG auth_tag_for_string(CFStringRef s) {
    if (!s) return 0;
    if (CFEqual(s, kSecACLAuthorizationAny)) return 1;
    if (CFEqual(s, kSecACLAuthorizationDecrypt)) return 24;
    if (CFEqual(s, kSecACLAuthorizationDerive)) return 28;
    if (CFEqual(s, kSecACLAuthorizationEncrypt)) return 35;
    if (CFEqual(s, kSecACLAuthorizationExportClear)) return 37;
    if (CFEqual(s, kSecACLAuthorizationExportWrapped)) return 38;
    if (CFEqual(s, kSecACLAuthorizationGenKey)) return 41;
    if (CFEqual(s, kSecACLAuthorizationImportClear)) return 47;
    if (CFEqual(s, kSecACLAuthorizationImportWrapped)) return 48;
    if (CFEqual(s, kSecACLAuthorizationLogin)) return 57;
    if (CFEqual(s, kSecACLAuthorizationMAC)) return 59;
    if (CFEqual(s, kSecACLAuthorizationSign)) return 115;
    if (CFEqual(s, kSecACLAuthorizationChangeACL)) return 0x10000;
    if (CFEqual(s, kSecACLAuthorizationChangeOwner)) return 0x10001;
    if (CFEqual(s, kSecACLAuthorizationPartitionID)) return 0x10002;
    if (CFEqual(s, kSecACLAuthorizationIntegrity)) return 0x10003;
    return 0;
}

OSStatus SecACLGetAuthorizations(SecACLRef acl, CSSM_ACL_AUTHORIZATION_TAG *tags, uint32_t *tagCount) {
    if (!acl || !tagCount) return ERR_PARAM;
    if (acl->magic != SEC_MAGIC_ACL && CFGetTypeID(acl) != SecACLGetTypeID()) return ERR_PARAM;
    CFArrayRef src = acl->authTags ? acl->authTags : acl->auths;
    CFIndex n = src ? CFArrayGetCount(src) : 0;
    if (!tags) { *tagCount = (uint32_t)n; return ERR_PARAM; }
    {
        uint32_t max = *tagCount;
        for (CFIndex i = 0; i < n && (uint32_t)i < max; i++) {
            CFTypeRef v = CFArrayGetValueAtIndex(src, i);
            if (v && CFGetTypeID(v) == CFNumberGetTypeID()) {
                int x = 0;
                CFNumberGetValue((CFNumberRef)v, kCFNumberIntType, &x);
                tags[i] = x;
            } else {
                tags[i] = auth_tag_for_string((CFStringRef)v);
            }
        }
    }
    *tagCount = (uint32_t)n;
    return 0;
}
OSStatus SecACLSetAuthorizations(SecACLRef acl, CSSM_ACL_AUTHORIZATION_TAG *tags, uint32_t tagCount) {
    if (!acl || (!tags && tagCount)) return ERR_PARAM;
    if (acl->magic != SEC_MAGIC_ACL && CFGetTypeID(acl) != SecACLGetTypeID()) return ERR_PARAM;
    CFMutableArrayRef arr = CFArrayCreateMutable(kCFAllocatorDefault, tagCount, &kCFTypeArrayCallBacks);
    CFMutableArrayRef raw = CFArrayCreateMutable(kCFAllocatorDefault, tagCount, &kCFTypeArrayCallBacks);
    if (!arr || !raw) { if (arr) CFRelease(arr); if (raw) CFRelease(raw); return ERR_PARAM; }
    for (uint32_t i = 0; i < tagCount; i++) {
        CFStringRef s = auth_string_for_tag(tags[i]);
        if (!s) s = kSecACLAuthorizationAny;
        CFArrayAppendValue(arr, s);
        CFNumberRef num = CFNumberCreate(kCFAllocatorDefault, kCFNumberIntType, &tags[i]);
        if (num) { CFArrayAppendValue(raw, num); CFRelease(num); }
    }
    if (acl->auths) CFRelease(acl->auths);
    acl->auths = arr;
    if (acl->authTags) CFRelease(acl->authTags);
    acl->authTags = raw;
    return 0;
}

OSStatus SecACLRemove(SecACLRef aclRef) {
    if (!aclRef) return ERR_PARAM;
    if (aclRef->magic != SEC_MAGIC_ACL && CFGetTypeID(aclRef) != SecACLGetTypeID()) return ERR_PARAM;
    return 0;
}
OSStatus SecACLSetContents(SecACLRef acl, CFArrayRef applicationList, CFStringRef description, SecKeychainPromptSelector promptSelector) {
    if (!acl) return ERR_PARAM;
    if (acl->magic != SEC_MAGIC_ACL && CFGetTypeID(acl) != SecACLGetTypeID()) return ERR_PARAM;
    if (acl->apps) CFRelease(acl->apps);
    acl->apps = applicationList ? CFArrayCreateCopy(kCFAllocatorDefault, applicationList) : NULL;
    if (acl->desc) CFRelease(acl->desc);
    acl->desc = description ? (CFStringRef)CFRetain(description) : CFStringCreateWithCString(kCFAllocatorDefault, "", kCFStringEncodingUTF8);
    acl->sel = promptSelector;
    return 0;
}
CFArrayRef SecACLCopyAuthorizations(SecACLRef acl) {
    if (!acl) return NULL;
    if (acl->magic != SEC_MAGIC_ACL && CFGetTypeID(acl) != SecACLGetTypeID()) return NULL;
    if (acl->auths) return CFArrayCreateCopy(kCFAllocatorDefault, acl->auths);
    return CFArrayCreate(kCFAllocatorDefault, NULL, 0, &kCFTypeArrayCallBacks);
}
OSStatus SecACLUpdateAuthorizations(SecACLRef acl, CFArrayRef authorizations) {
    if (!acl) return ERR_PARAM;
    if (acl->magic != SEC_MAGIC_ACL && CFGetTypeID(acl) != SecACLGetTypeID()) return ERR_PARAM;
    if (!authorizations || CFGetTypeID(authorizations) != CFArrayGetTypeID()) return ERR_PARAM;
    CFArrayRef copy = CFArrayCreateCopy(kCFAllocatorDefault, authorizations);
    if (!copy) return ERR_PARAM;
    if (acl->auths) CFRelease(acl->auths);
    acl->auths = copy;
    CFMutableArrayRef tags = CFArrayCreateMutable(kCFAllocatorDefault, CFArrayGetCount(copy), &kCFTypeArrayCallBacks);
    for (CFIndex i = 0; tags && i < CFArrayGetCount(copy); i++) {
        int v = (int)auth_tag_for_string((CFStringRef)CFArrayGetValueAtIndex(copy, i));
        CFNumberRef num = CFNumberCreate(kCFAllocatorDefault, kCFNumberIntType, &v);
        if (num) { CFArrayAppendValue(tags, num); CFRelease(num); }
    }
    if (acl->authTags) CFRelease(acl->authTags);
    acl->authTags = tags;
    return 0;
}
#if __has_include(<dispatch/dispatch.h>)
#include <dispatch/dispatch.h>
#else
typedef void *dispatch_queue_t;
#endif
typedef void (^EdenSecTrustCallback)(SecTrustRef trustRef, SecTrustResultType trustResult);
typedef void (^EdenSecTrustWithErrorCallback)(SecTrustRef trustRef, bool result, CFErrorRef error);

OSStatus SecTrustEvaluateAsync(SecTrustRef trust, dispatch_queue_t queue, EdenSecTrustCallback result) {
    if (!trust || !result) return ERR_PARAM;
    SecTrustResultType r = 0;
    (void)SecTrustEvaluate(trust, &r);
#if __has_include(<dispatch/dispatch.h>)
    dispatch_queue_t q = queue ? queue : dispatch_get_main_queue();
    CFRetain(trust);
    dispatch_async(q, ^{
        result(trust, r);
        CFRelease(trust);
    });
#else
    (void)queue;
    result(trust, r);
#endif
    return 0;
}

OSStatus SecTrustEvaluateAsyncWithError(SecTrustRef trust, dispatch_queue_t queue, EdenSecTrustWithErrorCallback result) {
    if (!trust || !result) return ERR_PARAM;
    CFErrorRef err = NULL;
    bool ok = SecTrustEvaluateWithError(trust, &err);
#if __has_include(<dispatch/dispatch.h>)
    dispatch_queue_t q = queue ? queue : dispatch_get_main_queue();
    CFRetain(trust);
    if (err) CFRetain(err);
    dispatch_async(q, ^{
        result(trust, ok, err);
        CFRelease(trust);
        if (err) CFRelease(err);
    });
#else
    (void)queue;
    result(trust, ok, err);
    if (err) CFRelease(err);
#endif
    return 0;
}

/* ---- B31: SecCertificate residual APIs ---- */

static CFDataRef normalized_content_cached(SecCertificateRef cert, bool issuer) {
    if (!sec_is_cert(cert)) return NULL;
    CFDataRef *slot = issuer ? &cert->normIssuer : &cert->normSubject;
    const uint8_t *name = issuer ? cert->issuer : cert->subject;
    CFIndex len = issuer ? cert->issuerLen : cert->subjectLen;
    if (!name) return NULL;
    if (!*slot) *slot = sec_name_normalized_content(name, len);
    return *slot;
}

CFDataRef SecCertificateCopyNormalizedIssuerContent(SecCertificateRef cert, CFErrorRef *error) {
    if (error) *error = NULL;
    if (!sec_is_cert(cert)) {
        if (error) *error = CFErrorCreate(kCFAllocatorDefault, kCFErrorDomainOSStatus, -67690, NULL);
        return NULL;
    }
    return sec_name_normalized_sequence(cert->issuer, cert->issuerLen);
}

CFDataRef SecCertificateCopyNormalizedSubjectContent(SecCertificateRef cert, CFErrorRef *error) {
    if (error) *error = NULL;
    if (!sec_is_cert(cert)) {
        if (error) *error = CFErrorCreate(kCFAllocatorDefault, kCFErrorDomainOSStatus, -67690, NULL);
        return NULL;
    }
    return sec_name_normalized_sequence(cert->subject, cert->subjectLen);
}

CFDataRef SecCertificateGetNormalizedIssuerContent(SecCertificateRef cert) {
    return normalized_content_cached(cert, true);
}

CFDataRef SecCertificateGetNormalizedSubjectContent(SecCertificateRef cert) {
    return normalized_content_cached(cert, false);
}

CFDataRef SecCertificateCopySerialNumber(SecCertificateRef cert) {
    if (!sec_is_cert(cert) || !cert->serial) return NULL;
    return CFDataCreate(kCFAllocatorDefault, cert->serial, cert->serialLen);
}

CFDataRef SecCertificateCopySerialNumber_ios(SecCertificateRef cert) {
    return SecCertificateCopySerialNumber(cert);
}

CFDataRef SecCertificateCopySerialNumber_legacy(SecCertificateRef cert, CFErrorRef *error);
CFDataRef SecCertificateCopySerialNumber_legacy(SecCertificateRef cert, CFErrorRef *error) __asm("_SecCertificateCopySerialNumber$LEGACYMAC");
CFDataRef SecCertificateCopySerialNumber_legacy(SecCertificateRef cert, CFErrorRef *error) {
    if (error) *error = NULL;
    CFDataRef d = SecCertificateCopySerialNumber(cert);
    if (!d && error) *error = CFErrorCreate(kCFAllocatorDefault, kCFErrorDomainOSStatus, -67690, NULL);
    return d;
}

CFAbsoluteTime SecCertificateNotValidBefore(SecCertificateRef cert) {
    if (!sec_is_cert(cert)) return 0;
    return (CFAbsoluteTime)cert->notBefore - 978307200.0;
}

CFAbsoluteTime SecCertificateNotValidAfter(SecCertificateRef cert) {
    if (!sec_is_cert(cert)) return 0;
    return (CFAbsoluteTime)cert->notAfter - 978307200.0;
}

OSStatus SecCertificateIsSelfSigned(SecCertificateRef cert, Boolean *isSelfSigned) {
    if (!isSelfSigned) return ERR_PARAM;
    *isSelfSigned = false;
    if (!sec_is_cert(cert)) return ERR_PARAM;
    if (!cert->subject || !cert->issuer) return ERR_PARAM;
    if (!name_equal(cert->subject, cert->subjectLen, cert->issuer, cert->issuerLen)) return 0;
    *isSelfSigned = sec_verify_signature(cert, cert) != 0;
    return 0;
}

bool SecCertificateIsCA(SecCertificateRef cert) {
    return sec_is_cert(cert) && cert->hasBC && cert->isCA;
}

bool SecCertificateIsSelfSignedCA(SecCertificateRef cert) {
    Boolean self = false;
    if (SecCertificateIsSelfSigned(cert, &self) != 0 || !self) return false;
    return SecCertificateIsCA(cert);
}

OSStatus SecCertificateGetData(SecCertificateRef cert, CSSM_DATA_PTR data) {
    if (!sec_is_cert(cert) || !data) return ERR_PARAM;
    data->Length = (size_t)CFDataGetLength(cert->der);
    data->Data = (uint8_t *)CFDataGetBytePtr(cert->der);
    return 0;
}

OSStatus SecCertificateGetType(SecCertificateRef cert, CSSM_CERT_TYPE *certificateType) {
    if (!sec_is_cert(cert) || !certificateType) return ERR_PARAM;
    *certificateType = CSSM_CERT_X_509v3;
    return 0;
}

OSStatus SecCertificateCreateFromData(const CSSM_DATA *data, CSSM_CERT_TYPE type, CSSM_CERT_ENCODING encoding, SecCertificateRef *certificate) {
    (void)encoding;
    if (!certificate) return ERR_PARAM;
    *certificate = NULL;
    if (!data || !data->Data || data->Length == 0) return ERR_PARAM;
    if (type != CSSM_CERT_X_509v3) return ERR_PARAM;
    *certificate = sec_cert_create_from_bytes(data->Data, (CFIndex)data->Length);
    return *certificate ? 0 : -26275;
}

typedef struct { CSSM_DATA type; uint32_t valueType; CSSM_DATA value; } eden_cssm_pair;
typedef struct { uint32_t numberOfPairs; eden_cssm_pair *pairs; } eden_cssm_rdn;
typedef struct { uint32_t numberOfRDNs; eden_cssm_rdn *rdns; } eden_cssm_name;
_Static_assert(sizeof(eden_cssm_pair) == 40, "cssm pair size");
_Static_assert(sizeof(eden_cssm_rdn) == 16, "cssm rdn size");
_Static_assert(sizeof(eden_cssm_name) == 16, "cssm name size");
_Static_assert(sizeof(SecAsn1AlgId) == 32, "cssm algid size");

static void cssm_name_free(void *p) {
    if (!p) return;
    eden_cssm_name *n = (eden_cssm_name *)p;
    for (uint32_t i = 0; i < n->numberOfRDNs; i++) {
        eden_cssm_rdn *r = &n->rdns[i];
        for (uint32_t j = 0; j < r->numberOfPairs; j++) {
            free(r->pairs[j].type.Data);
            free(r->pairs[j].value.Data);
        }
        free(r->pairs);
    }
    free(n->rdns);
    free(n);
}

static void cssm_alg_free(void *p) {
    if (!p) return;
    SecAsn1AlgId *a = (SecAsn1AlgId *)p;
    free(a->algorithm.Data);
    free(a->parameters.Data);
    free(a);
}

typedef struct { const uint8_t *p; const uint8_t *end; } eden_cur;
static bool eden_rd(eden_cur *c, int *tag, const uint8_t **content, CFIndex *clen, const uint8_t **whole, CFIndex *wlen) {
    if (c->p >= c->end) return false;
    const uint8_t *start = c->p;
    int t = *c->p++;
    CFIndex len = 0;
    if (c->p >= c->end) return false;
    uint8_t lb = *c->p++;
    if (lb & 0x80) {
        int nb = lb & 0x7f;
        if (nb == 0 || nb > 4 || c->p + nb > c->end) return false;
        len = 0;
        for (int i = 0; i < nb; i++) len = (len << 8) | *c->p++;
    } else len = lb;
    if (c->p + len > c->end) return false;
    if (tag) *tag = t;
    if (content) *content = c->p;
    if (clen) *clen = len;
    if (whole) *whole = start;
    if (wlen) *wlen = (CFIndex)(c->p + len - start);
    c->p += len;
    return true;
}

static uint8_t *eden_dup(const uint8_t *p, CFIndex n) {
    uint8_t *r = malloc(n ? (size_t)n : 1);
    if (r && n) memcpy(r, p, (size_t)n);
    return r;
}

static void *cssm_name_build(const uint8_t *der, CFIndex len) {
    if (!der || len == 0) return NULL;
    eden_cur top = { der, der + len };
    int tag; const uint8_t *content; CFIndex clen;
    if (!eden_rd(&top, &tag, &content, &clen, NULL, NULL) || tag != 0x30) return NULL;
    eden_cssm_name *nm = calloc(1, sizeof(*nm));
    if (!nm) return NULL;
    eden_cur seq = { content, content + clen };
    uint32_t capR = 0;
    while (seq.p < seq.end) {
        int stag; const uint8_t *scontent; CFIndex slen;
        if (!eden_rd(&seq, &stag, &scontent, &slen, NULL, NULL) || stag != 0x31) { cssm_name_free(nm); return NULL; }
        if (nm->numberOfRDNs >= capR) {
            capR = capR ? capR * 2 : 4;
            nm->rdns = realloc(nm->rdns, capR * sizeof(*nm->rdns));
            if (!nm->rdns) { nm->numberOfRDNs = 0; return NULL; }
        }
        eden_cssm_rdn *r = &nm->rdns[nm->numberOfRDNs];
        memset(r, 0, sizeof(*r));
        nm->numberOfRDNs++;
        eden_cur setc = { scontent, scontent + slen };
        uint32_t capP = 0;
        while (setc.p < setc.end) {
            int ptag; const uint8_t *pcontent; CFIndex plen;
            if (!eden_rd(&setc, &ptag, &pcontent, &plen, NULL, NULL) || ptag != 0x30) { cssm_name_free(nm); return NULL; }
            if (r->numberOfPairs >= capP) {
                capP = capP ? capP * 2 : 4;
                r->pairs = realloc(r->pairs, capP * sizeof(*r->pairs));
                if (!r->pairs) { cssm_name_free(nm); return NULL; }
            }
            eden_cssm_pair *pr = &r->pairs[r->numberOfPairs++];
            memset(pr, 0, sizeof(*pr));
            eden_cur pc = { pcontent, pcontent + plen };
            int otag, vtag; const uint8_t *ocontent, *vcontent; CFIndex olen, vlen;
            if (!eden_rd(&pc, &otag, &ocontent, &olen, NULL, NULL) || otag != 0x06) { cssm_name_free(nm); return NULL; }
            if (!eden_rd(&pc, &vtag, &vcontent, &vlen, NULL, NULL)) { cssm_name_free(nm); return NULL; }
            pr->type.Data = eden_dup(ocontent, olen);
            pr->type.Length = (size_t)olen;
            pr->valueType = (uint32_t)vtag;
            pr->value.Data = eden_dup(vcontent, vlen);
            pr->value.Length = (size_t)vlen;
            if (!pr->type.Data || !pr->value.Data) { cssm_name_free(nm); return NULL; }
        }
    }
    return nm;
}

static void *cssm_alg_build(SecCertificateRef cert) {
    struct __SecCertificate *c = (struct __SecCertificate *)cert;
    if (!c->der) return NULL;
    const uint8_t *der = CFDataGetBytePtr(c->der);
    CFIndex len = CFDataGetLength(c->der);
    eden_cur top = { der, der + len };
    int tag; const uint8_t *content; CFIndex clen;
    if (!eden_rd(&top, &tag, &content, &clen, NULL, NULL) || tag != 0x30) return NULL;
    eden_cur seq = { content, content + clen };
    int tbstag; const uint8_t *tbscontent; CFIndex tbslen;
    if (!eden_rd(&seq, &tbstag, &tbscontent, &tbslen, NULL, NULL) || tbstag != 0x30) return NULL;
    eden_cur tbs = { tbscontent, tbscontent + tbslen };
    int ftag;
    if (!eden_rd(&tbs, &ftag, NULL, NULL, NULL, NULL)) return NULL;
    if (ftag == 0xa0) { if (!eden_rd(&tbs, &ftag, NULL, NULL, NULL, NULL)) return NULL; }
    for (int skip = 0; skip < 4; skip++) if (!eden_rd(&tbs, NULL, NULL, NULL, NULL, NULL)) return NULL;
    int atag; const uint8_t *spkicontent; CFIndex spkilen;
    if (!eden_rd(&tbs, &atag, &spkicontent, &spkilen, NULL, NULL) || atag != 0x30) return NULL;
    eden_cur spki = { spkicontent, spkicontent + spkilen };
    const uint8_t *acontent; CFIndex alen;
    if (!eden_rd(&spki, &atag, &acontent, &alen, NULL, NULL) || atag != 0x30) return NULL;
    SecAsn1AlgId *a = calloc(1, sizeof(*a));
    if (!a) return NULL;
    eden_cur ac = { acontent, acontent + alen };
    int otag; const uint8_t *ocontent; CFIndex olen;
    if (!eden_rd(&ac, &otag, &ocontent, &olen, NULL, NULL) || otag != 0x06) { free(a); return NULL; }
    a->algorithm.Data = eden_dup(ocontent, olen);
    a->algorithm.Length = (size_t)olen;
    if (ac.p < ac.end) {
        int ptag; const uint8_t *pwhole; CFIndex pwholelen;
        if (eden_rd(&ac, &ptag, &ocontent, &olen, &pwhole, &pwholelen)) {
            a->parameters.Data = eden_dup(pwhole, pwholelen);
            a->parameters.Length = (size_t)pwholelen;
        }
    }
    return a;
}

OSStatus SecCertificateGetSubject(SecCertificateRef cert, const CSSM_X509_NAME **subject) {
    if (!cert) return -25304;
    if (!sec_is_cert(cert)) return ERR_PARAM;
    if (!subject) return 4;
    struct __SecCertificate *c = (struct __SecCertificate *)cert;
    if (!c->cssmSubject) c->cssmSubject = cssm_name_build(c->subject, c->subjectLen);
    *subject = (const CSSM_X509_NAME *)c->cssmSubject;
    return *subject ? 0 : ERR_PARAM;
}

OSStatus SecCertificateGetIssuer(SecCertificateRef cert, const CSSM_X509_NAME **issuer) {
    if (!cert) return -25304;
    if (!sec_is_cert(cert)) return ERR_PARAM;
    if (!issuer) return 4;
    struct __SecCertificate *c = (struct __SecCertificate *)cert;
    if (!c->cssmIssuer) c->cssmIssuer = cssm_name_build(c->issuer, c->issuerLen);
    *issuer = (const CSSM_X509_NAME *)c->cssmIssuer;
    return *issuer ? 0 : ERR_PARAM;
}

OSStatus SecCertificateGetAlgorithmID(SecCertificateRef cert, const CSSM_X509_ALGORITHM_IDENTIFIER **algid) {
    if (!cert) return -25304;
    if (!sec_is_cert(cert)) return ERR_PARAM;
    if (!algid) return 4;
    struct __SecCertificate *c = (struct __SecCertificate *)cert;
    if (!c->cssmAlg) c->cssmAlg = cssm_alg_build(cert);
    *algid = (const CSSM_X509_ALGORITHM_IDENTIFIER *)c->cssmAlg;
    return *algid ? 0 : ERR_PARAM;
}

OSStatus SecCertificateGetCLHandle(SecCertificateRef cert, CSSM_CL_HANDLE *clHandle) {
    if (!cert) return -25304;
    if (!sec_is_cert(cert)) return ERR_PARAM;
    if (!clHandle) return 4;
    *clHandle = 1;
    return 0;
}



/* ---- B31: SecPolicy residual APIs ---- */

OSStatus SecPolicyGetValue(SecPolicyRef policy, CSSM_DATA *value) {
    if (!policy || !value) return ERR_PARAM;
    struct __SecPolicy *p = (struct __SecPolicy *)policy;
    if (p->magic != SEC_MAGIC_POLICY && CFGetTypeID(policy) != SecPolicyGetTypeID()) return ERR_PARAM;
    CFDictionaryRef options = p->options;
    if (!options || CFGetTypeID(options) != CFDictionaryGetTypeID()) return ERR_PARAM;
    CFTypeRef name = NULL;
    if (CFDictionaryGetValueIfPresent(options, CFSTR("SSLHostname"), (const void **)&name) && name) {
    } else if (CFDictionaryGetValueIfPresent(options, CFSTR("EAPTrustedServerNames"), (const void **)&name) && name) {
    } else if (CFDictionaryGetValueIfPresent(options, CFSTR("Email"), (const void **)&name) && name) {
    }
    if (name && CFGetTypeID(name) == CFArrayGetTypeID()) name = CFArrayGetValueAtIndex((CFArrayRef)name, 0);
    if (name && CFGetTypeID(name) == CFStringGetTypeID()) {
        CFIndex max = CFStringGetMaximumSizeForEncoding(CFStringGetLength((CFStringRef)name), kCFStringEncodingUTF8) + 1;
        char *buf = malloc((size_t)max);
        if (buf && CFStringGetCString((CFStringRef)name, buf, max, kCFStringEncodingUTF8)) {
            CFDataRef data = CFDataCreate(kCFAllocatorDefault, (const UInt8 *)buf, (CFIndex)strlen(buf));
            free(buf);
            if (data) {
                /* Keep the buffer alive with the policy, as the old API contract promises. */
                CFDictionarySetValue((CFMutableDictionaryRef)options, CFSTR("policy_data"), data);
                value->Data = (uint8_t *)CFDataGetBytePtr(data);
                value->Length = (size_t)CFDataGetLength(data);
                CFRelease(data);
                return 0;
            }
        } else {
            free(buf);
        }
    }
    value->Data = NULL;
    value->Length = 0;
    return 0;
}

OSStatus SecPolicySetValue(SecPolicyRef policy, const CSSM_DATA *value) {
    if (!policy || !value) return ERR_PARAM;
    return ERR_PARAM;
}

OSStatus SecPolicySetProperties(SecPolicyRef policy, CFDictionaryRef properties) {
    if (!policy || !properties || CFGetTypeID(properties) != CFDictionaryGetTypeID()) return ERR_PARAM;
    struct __SecPolicy *p = (struct __SecPolicy *)policy;
    if (p->magic != SEC_MAGIC_POLICY && CFGetTypeID(policy) != SecPolicyGetTypeID()) return ERR_PARAM;
    CFTypeRef nv = CFDictionaryGetValue(properties, kSecPolicyName);
    if (nv && CFGetTypeID(nv) == CFStringGetTypeID() && p->kind == 1) {
        char *s = xstrdup_cf((CFStringRef)nv);
        if (s) { free(p->hostname); p->hostname = s; }
        SecPolicySetOptionsValue(policy, CFSTR("SSLHostname"), nv);
    }
    CFTypeRef cv = CFDictionaryGetValue(properties, CFSTR("SecPolicyClient"));
    if (cv && CFGetTypeID(cv) == CFBooleanGetTypeID()) p->client = CFBooleanGetValue((CFBooleanRef)cv);
    CFTypeRef fv = CFDictionaryGetValue(properties, CFSTR("SecPolicyRevocationFlags"));
    if (fv && CFGetTypeID(fv) == CFNumberGetTypeID()) {
        long n = 0;
        CFNumberGetValue((CFNumberRef)fv, kCFNumberLongType, &n);
        p->revFlags = (uint32_t)n;
    }
    return 0;
}

OSStatus SecPolicyGetTPHandle(SecPolicyRef policy, CSSM_TP_HANDLE *tpHandle) {
    if (!policy || !tpHandle) return ERR_PARAM;
    *tpHandle = 0;
    return -67585;
}

struct __SecPolicySearch {
    SecRuntimeBase base;
    uint32_t magic;
    CFDataRef oid;
    bool done;
};

static CFTypeID policySearchTypeID = 0;
static pthread_once_t policySearchOnce = PTHREAD_ONCE_INIT;

static void policysearch_finalize(CFTypeRef cf) {
    struct __SecPolicySearch *s = (struct __SecPolicySearch *)cf;
    if (s->oid) CFRelease(s->oid);
}

static void register_policysearch_type(void) {
    static const SecRuntimeClass cls = {0, "SecPolicySearch", NULL, NULL, policysearch_finalize, NULL, NULL, NULL, NULL, NULL, NULL, 0};
    policySearchTypeID = _CFRuntimeRegisterClass(&cls);
}

CFTypeID SecPolicySearchGetTypeID(void) {
    pthread_once(&policySearchOnce, register_policysearch_type);
    return policySearchTypeID;
}

OSStatus SecPolicySearchCreate(CSSM_CERT_TYPE certType, const CSSM_OID *policyOID, const CSSM_DATA *value, SecPolicySearchRef *searchRef) {
    (void)certType; (void)value;
    if (!searchRef) return ERR_PARAM;
    *searchRef = NULL;
    /* The host accepts a zero-length OID (e.g. "1") with a NULL data pointer. */
    if (!policyOID || (policyOID->Length && !policyOID->Data)) return ERR_PARAM;
    struct __SecPolicySearch *s = (struct __SecPolicySearch *)_CFRuntimeCreateInstance(kCFAllocatorDefault, SecPolicySearchGetTypeID(), sizeof(struct __SecPolicySearch) - sizeof(SecRuntimeBase), NULL);
    if (!s) return ERR_PARAM;
    s->magic = 0x5ec00031u;
    s->oid = CFDataCreate(kCFAllocatorDefault, policyOID->Data, (CFIndex)policyOID->Length);
    *searchRef = (SecPolicySearchRef)s;
    return 0;
}

OSStatus SecPolicySearchCopyNext(SecPolicySearchRef searchRef, SecPolicyRef *policyRef) {
    if (!searchRef || !policyRef) return ERR_PARAM;
    *policyRef = NULL;
    struct __SecPolicySearch *s = (struct __SecPolicySearch *)searchRef;
    if (s->magic != 0x5ec00031u) return ERR_PARAM;
    if (s->done || !s->oid) return -25241;
    /* Only these three policy OIDs are registered for search on the host;
       one result each, then errSecItemNotFound. */
    static const uint8_t basicOid[] = {0x2a,0x86,0x48,0x86,0xf7,0x63,0x64,0x01,0x02};
    static const uint8_t sslOid[] = {0x2a,0x86,0x48,0x86,0xf7,0x63,0x64,0x01,0x03};
    static const uint8_t masrOid[] = {0x2a,0x86,0x48,0x86,0xf7,0x63,0x64,0x01,0x13};
    const uint8_t *o = CFDataGetBytePtr(s->oid);
    CFIndex n = CFDataGetLength(s->oid);
    s->done = true;
    if (n == (CFIndex)sizeof basicOid && memcmp(o, basicOid, sizeof basicOid) == 0) {
        *policyRef = SecPolicyCreateBasicX509();
        return *policyRef ? 0 : ERR_PARAM;
    }
    if (n == (CFIndex)sizeof sslOid && memcmp(o, sslOid, sizeof sslOid) == 0) {
        *policyRef = SecPolicyCreateSSL(true, NULL);
        return *policyRef ? 0 : ERR_PARAM;
    }
    if (n == (CFIndex)sizeof masrOid && memcmp(o, masrOid, sizeof masrOid) == 0) {
        *policyRef = SecPolicyCreateWithProperties(CFSTR("1.2.840.113635.100.1.19"), NULL);
        return *policyRef ? 0 : ERR_PARAM;
    }
    return -25241;
}

/* ---- B31: SecTrust residual APIs ---- */

OSStatus SecTrustCopyInputCertificates(SecTrustRef trust, CFArrayRef *certificates) {
    if (!certificates) return ERR_PARAM;
    *certificates = NULL;
    if (!trust) return ERR_PARAM;
    struct __SecTrust *t = (struct __SecTrust *)trust;
    if (t->magic != SEC_MAGIC_TRUST && CFGetTypeID(trust) != SecTrustGetTypeID()) return ERR_PARAM;
    if (!t->certs) return 0;
    *certificates = CFArrayCreateCopy(kCFAllocatorDefault, t->certs);
    return *certificates ? 0 : ERR_PARAM;
}

struct EdenTrustEvidence {
    uint32_t statusBits;
    uint32_t numStatusCodes;
    int32_t *statusCodes;
    uint32_t index;
    uint32_t reserved;
    unsigned char dlDbHandle[16];
    void *uniqueRecord;
};

#ifdef __LP64__
_Static_assert(sizeof(struct EdenTrustEvidence) == 48, "evidence size");
_Static_assert(offsetof(struct EdenTrustEvidence, statusCodes) == 8, "evidence codes");
_Static_assert(offsetof(struct EdenTrustEvidence, index) == 16, "evidence index");
_Static_assert(offsetof(struct EdenTrustEvidence, dlDbHandle) == 24, "evidence dldb");
_Static_assert(offsetof(struct EdenTrustEvidence, uniqueRecord) == 40, "evidence unique");
#endif

static bool cert_in_array(CFArrayRef a, SecCertificateRef c) {
    if (!a || !c) return false;
    CFIndex n = CFArrayGetCount(a);
    for (CFIndex i = 0; i < n; i++) if (CFArrayGetValueAtIndex(a, i) == (CFTypeRef)c) return true;
    return false;
}

static void trust_build_evidence(struct __SecTrust *t) {
    trust_free_evidence(t);
    if (!t->chain || t->chainCount <= 0) return;
    CFIndex n = t->chainCount > 16 ? 16 : t->chainCount;
    struct EdenTrustEvidence *ev = calloc((size_t)n, sizeof *ev);
    if (!ev) return;
    static const char *const checkOrder[] = {
        "SSLHostname", "TemporalValidity", "KeyUsage", "ExtendedKeyUsage",
        "BasicConstraintsCA", "BasicConstraintsPathLen",
        "AnchorTrusted", "MissingIntermediate",
        "OtherTrustValidityPeriod", "ServerAuthEKU",
    };
    for (CFIndex i = 0; i < n; i++) {
        SecCertificateRef c = t->chain[i];
        uint32_t bits = 0;
        if (cert_in_array(t->certs, c)) bits |= 0x4u;
        if (i == t->chainCount - 1 && t->chainComplete) bits |= 0x8u;
        if (c && name_equal(c->subject, c->subjectLen, c->issuer, c->issuerLen)) bits |= 0x10u;
        int nc = i < 16 ? t->failCount[i] : 0;
        int32_t *codes = NULL;
        if (nc > 0) {
            codes = malloc(sizeof(int32_t) * (size_t)nc);
            if (codes) {
                int w = 0;
                for (size_t oi = 0; oi < sizeof checkOrder / sizeof checkOrder[0]; oi++) {
                    for (int fi = 0; fi < nc; fi++) {
                        if (strcmp(t->fails[i][fi].name, checkOrder[oi])) continue;
                        codes[w++] = t->fails[i][fi].cssmCode;
                        if (!strcmp(t->fails[i][fi].name, "TemporalValidity") && c) {
                            double cfnow = t->verifyDate ? CFDateGetAbsoluteTime(t->verifyDate) : CFAbsoluteTimeGetCurrent();
                            int64_t epoch = (int64_t)(cfnow + 978307200.0);
                            bits |= epoch < c->notBefore ? 0x2u : 0x1u;
                        }
                    }
                }
                for (int fi = 0; fi < nc; fi++) {
                    bool listed = false;
                    for (size_t oi = 0; oi < sizeof checkOrder / sizeof checkOrder[0]; oi++) if (!strcmp(t->fails[i][fi].name, checkOrder[oi])) listed = true;
                    if (!listed) codes[w++] = t->fails[i][fi].cssmCode;
                }
                nc = w;
            } else nc = 0;
        }
        t->statusCodes[i] = codes;
        ev[i].statusBits = bits;
        ev[i].numStatusCodes = (uint32_t)nc;
        ev[i].statusCodes = codes;
        ev[i].index = 0;
    }
    t->statusEvidence = ev;
}

OSStatus SecTrustGetResult(SecTrustRef trust, SecTrustResultType *result, CFArrayRef *certChain, CSSM_TP_APPLE_EVIDENCE_INFO **statusChain) {
    if (!trust) return ERR_PARAM;
    struct __SecTrust *t = (struct __SecTrust *)trust;
    if (t->magic != SEC_MAGIC_TRUST && CFGetTypeID(trust) != SecTrustGetTypeID()) return ERR_PARAM;
    evaluate_trust(t);
    if (result) *result = (SecTrustResultType)t->evalResult;
    if (certChain) {
        build_chain(t);
        CFMutableArrayRef a = CFArrayCreateMutable(kCFAllocatorDefault, 0, &kCFTypeArrayCallBacks);
        for (CFIndex i = 0; a && i < t->chainCount; i++) CFArrayAppendValue(a, t->chain[i]);
        *certChain = a;
    }
    if (statusChain) {
        build_chain(t);
        trust_build_evidence(t);
        *statusChain = (CSSM_TP_APPLE_EVIDENCE_INFO *)t->statusEvidence;
    }
    return 0;
}

OSStatus SecTrustGetTPHandle(SecTrustRef trust, CSSM_TP_HANDLE *handle) {
    if (!trust || !handle) return ERR_PARAM;
    *handle = 0;
    return -67585;
}

OSStatus SecTrustGetCssmResult(SecTrustRef trust, CSSM_TP_VERIFY_CONTEXT_RESULT_PTR *result) {
    (void)trust;
    if (result) *result = NULL;
    return -67585;
}

OSStatus SecTrustGetCssmResultCode(SecTrustRef trust, OSStatus *resultCode) {
    if (!trust || !resultCode) return ERR_PARAM;
    struct __SecTrust *t = (struct __SecTrust *)trust;
    if (t->magic != SEC_MAGIC_TRUST && CFGetTypeID(trust) != SecTrustGetTypeID()) return ERR_PARAM;
    evaluate_trust(t);
    *resultCode = trust_cssm_code(t);
    return 0;
}

OSStatus SecTrustSetParameters(SecTrustRef trust, CSSM_TP_ACTION action, CFDataRef actionData) {
    if (!trust) return ERR_PARAM;
    struct __SecTrust *t = (struct __SecTrust *)trust;
    t->action = action;
    t->actionSet = true;
    if (t->actionData) { CFRelease(t->actionData); t->actionData = NULL; }
    if (actionData) t->actionData = CFDataCreateCopy(kCFAllocatorDefault, actionData);
    t->evaluated = false;
    return 0;
}

OSStatus SecTrustSetKeychains(SecTrustRef trust, CFTypeRef keychainOrArray) {
    if (!trust) return ERR_PARAM;
    struct __SecTrust *t = (struct __SecTrust *)trust;
    if (keychainOrArray && CFGetTypeID(keychainOrArray) != CFArrayGetTypeID() && CFGetTypeID(keychainOrArray) != CFDictionaryGetTypeID()) {
        return ERR_PARAM;
    }
    if (t->keychains) CFRelease(t->keychains);
    t->keychains = keychainOrArray ? CFRetain(keychainOrArray) : NULL;
    return 0;
}

OSStatus SecTrustGetKeychainsAllowed(SecTrustRef trust, Boolean *allowed) {
    if (!trust || !allowed) return ERR_PARAM;
    struct __SecTrust *t = (struct __SecTrust *)trust;
    *allowed = t->keychainsAllowedSet ? t->keychainsAllowed : true;
    return 0;
}

OSStatus SecTrustSetKeychainsAllowed(SecTrustRef trust, Boolean allowed) {
    if (!trust) return ERR_PARAM;
    struct __SecTrust *t = (struct __SecTrust *)trust;
    t->keychainsAllowed = allowed != 0;
    t->keychainsAllowedSet = true;
    return 0;
}

CFDictionaryRef SecTrustCopyInfo(SecTrustRef trust) {
    if (!trust) return NULL;
    struct __SecTrust *t = (struct __SecTrust *)trust;
    SecCertificateRef leaf = SecTrustGetCertificateAtIndex(trust, 0);
    (void)t;
    CFMutableDictionaryRef d = CFDictionaryCreateMutable(kCFAllocatorDefault, 0, &kCFTypeDictionaryKeyCallBacks, &kCFTypeDictionaryValueCallBacks);
    if (!d) return NULL;
    if (leaf && sec_is_cert(leaf)) {
        struct __SecCertificate *c = (struct __SecCertificate *)leaf;
        CFDateRef nb = cert_date_copy(c->notBefore);
        CFDateRef na = cert_date_copy(c->notAfter);
        if (nb) { CFDictionarySetValue(d, CFSTR("TrustResultNotBefore"), nb); CFRelease(nb); }
        if (na) { CFDictionarySetValue(d, CFSTR("TrustResultNotAfter"), na); CFRelease(na); }
    }
    return d;
}

Boolean SecTrustIsExpiredOnly(SecTrustRef trust) {
    if (!trust) return false;
    struct __SecTrust *t = (struct __SecTrust *)trust;
    evaluate_trust(t);
    if (t->evalStatus != ERR_CERT_EXPIRED && t->evalStatus != ERR_CERT_NOT_YET) return false;
    uint32_t savedOptions = t->options;
    OSStatus savedStatus = t->evalStatus;
    CFIndex savedResult = t->evalResult;
    t->options |= 0x1u;
    t->evaluated = false;
    evaluate_trust(t);
    Boolean expiredOnly = (t->evalStatus == 0 && (t->evalResult == 4 || t->evalResult == 1));
    t->options = savedOptions;
    t->evalStatus = savedStatus;
    t->evalResult = savedResult;
    t->evaluated = true;
    return expiredOnly;
}

void SecTrustSetNeedsEvaluation(SecTrustRef trust) {
    if (!trust) return;
    struct __SecTrust *t = (struct __SecTrust *)trust;
    t->evaluated = false;
}

OSStatus SecTrustCopyExtendedResult(SecTrustRef trust, CFDictionaryRef *result) {
    if (!trust || !result) return ERR_PARAM;
    *result = SecTrustCopyResult(trust);
    return *result ? 0 : ERR_PARAM;
}

CFStringRef SecTrustCopyFailureDescription(SecTrustRef trust) {
    if (!trust) return NULL;
    struct __SecTrust *t = (struct __SecTrust *)trust;
    evaluate_trust(t);
    CFMutableStringRef reason = CFStringCreateMutable(kCFAllocatorDefault, 0);
    if (!reason) return NULL;
    if (t->evalStatus != 0 || (t->evalResult != 4 && t->evalResult != 1)) {
        CFStringRef em = SecCopyErrorMessageString(t->evalStatus, NULL);
        if (em) {
            CFStringAppendFormat(reason, NULL, CFSTR(" [leaf %@]"), em);
            CFRelease(em);
        } else {
            CFStringAppendFormat(reason, NULL, CFSTR(" [leaf %d]"), (int)t->evalStatus);
        }
    }
    return reason;
}

/* ---- B31: SecTrustedApplication residual APIs ---- */

OSStatus SecTrustedApplicationCopyData(SecTrustedApplicationRef appRef, CFDataRef *data) {
    if (!appRef || !data) return ERR_PARAM;
    *data = NULL;
    char buf[1024];
    if (!appRef->pathStr || !CFStringGetCString(appRef->pathStr, buf, sizeof buf, kCFStringEncodingUTF8)) return ERR_PARAM;
    CFMutableDataRef d = CFDataCreateMutable(kCFAllocatorDefault, 0);
    if (!d) return ERR_PARAM;
    CFDataAppendBytes(d, (const UInt8 *)buf, (CFIndex)strlen(buf) + 1);
    *data = d;
    return 0;
}

OSStatus SecTrustedApplicationSetData(SecTrustedApplicationRef appRef, CFDataRef data) {
    (void)data;
    if (!appRef) return ERR_PARAM;
    sec_unimpl_once("SecTrustedApplicationSetData");
    return 100002;
}

OSStatus SecTrustedApplicationCopyRequirement(SecTrustedApplicationRef appRef, SecRequirementRef *requirement) {
    if (!appRef || !requirement) return ERR_PARAM;
    *requirement = NULL;
    char buf[1024];
    if (!appRef->pathStr || !CFStringGetCString(appRef->pathStr, buf, sizeof buf, kCFStringEncodingUTF8)) return ERR_PARAM;
    CFStringRef text = CFStringCreateWithFormat(kCFAllocatorDefault, NULL, CFSTR("identifier \"%s\""), buf);
    OSStatus st = text ? SecRequirementCreateWithString(text, 0, requirement) : ERR_PARAM;
    if (text) CFRelease(text);
    return st;
}

OSStatus SecTrustedApplicationValidateWithPath(SecTrustedApplicationRef appRef, const char *path) {
    if (!appRef || !path) return ERR_PARAM;
    char buf[1024];
    if (!appRef->pathStr || !CFStringGetCString(appRef->pathStr, buf, sizeof buf, kCFStringEncodingUTF8)) return ERR_PARAM;
    return strcmp(buf, path) == 0 ? 0 : ERR_PARAM;
}

OSStatus SecTrustedApplicationCreateApplicationGroup(const char *groupName, SecRequirementRef requirement, SecTrustedApplicationRef *app) {
    (void)requirement;
    if (!groupName || !app) return ERR_PARAM;
    *app = NULL;
    CFStringRef s = CFStringCreateWithCString(kCFAllocatorDefault, groupName, kCFStringEncodingUTF8);
    *app = trustedapp_new(s);
    if (s) CFRelease(s);
    return *app ? 0 : ERR_PARAM;
}

/* ---- B31: SecTrustSettings external representations ---- */

OSStatus SecTrustSettingsCreateExternalRepresentation(SecTrustSettingsDomain domain, CFDataRef *trustSettings) {
    if (!trustSettings) return ERR_PARAM;
    *trustSettings = NULL;
    if (domain != kSecTrustSettingsDomainUser && domain != kSecTrustSettingsDomainAdmin) {
        sec_unimpl_once("SecTrustSettingsCreateExternalRepresentation system domain");
        return -25263;
    }
    static const char emptyPlist[] =
        "<?xml version=\"1.0\" encoding=\"UTF-8\"?>\n"
        "<!DOCTYPE plist PUBLIC \"-//Apple//DTD PLIST 1.0//EN\" \"http://www.apple.com/DTDs/PropertyList-1.0.dtd\">\n"
        "<plist version=\"1.0\">\n"
        "<dict>\n"
        "\t<key>trustList</key>\n"
        "\t<dict/>\n"
        "\t<key>trustVersion</key>\n"
        "\t<integer>1</integer>\n"
        "</dict>\n"
        "</plist>\n";
    _Static_assert(sizeof(emptyPlist) - 1 == 266, "empty trustsettings plist length");
    *trustSettings = CFDataCreate(kCFAllocatorDefault, (const UInt8 *)emptyPlist, (CFIndex)(sizeof(emptyPlist) - 1));
    return *trustSettings ? 0 : ERR_PARAM;
}

OSStatus SecTrustSettingsImportExternalRepresentation(SecTrustSettingsDomain domain, CFDataRef trustSettings) {
    (void)domain;
    if (!trustSettings || CFGetTypeID(trustSettings) != CFDataGetTypeID()) return ERR_PARAM;
    sec_unimpl_once("SecTrustSettingsImportExternalRepresentation");
    return -25263;
}
