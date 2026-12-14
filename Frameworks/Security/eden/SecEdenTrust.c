#include "SecEden.h"
#include "Security.h"
#include <string.h>
#include <stdlib.h>
#include <stdio.h>
#include <pthread.h>
#include <sys/types.h>

#define ERR_PARAM -50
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
}

static void policy_finalize(CFTypeRef cf) {
    struct __SecPolicy *p = (struct __SecPolicy *)cf;
    free(p->hostname);
    free(p->oidStr);
}

static void trust_finalize(CFTypeRef cf) {
    struct __SecTrust *t = (struct __SecTrust *)cf;
    if (t->certs) CFRelease(t->certs);
    if (t->policies) CFRelease(t->policies);
    if (t->anchors) CFRelease(t->anchors);
    if (t->verifyDate) CFRelease(t->verifyDate);
    if (t->exceptions) CFRelease(t->exceptions);
    free(t->chain);
}

static void accesscontrol_finalize(CFTypeRef cf) {
    struct __SecAccessControl *a = (struct __SecAccessControl *)cf;
    if (a->protection) CFRelease(a->protection);
}
static void acl_finalize(CFTypeRef cf) {
    struct __SecACL *a = (struct __SecACL *)cf;
    if (a->desc) CFRelease(a->desc);
    if (a->apps) CFRelease(a->apps);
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
    static const SecRuntimeClass policyClass = {0, "SecPolicy", NULL, NULL, policy_finalize, NULL, NULL, NULL, NULL, NULL, NULL, 0};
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
    c->der = CFDataCreate(kCFAllocatorDefault, bytes, len);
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
    if (!cert) return ERR_PARAM;
    if (!cn) return 0;
    if (!cert->cn) { *cn = NULL; return ERR_NOT_FOUND; }
    *cn = CFStringCreateWithCString(kCFAllocatorDefault, cert->cn, kCFStringEncodingUTF8);
    return *cn ? 0 : ERR_PARAM;
}

CFStringRef SecCertificateCopySubjectSummary(SecCertificateRef cert) {
    if (!cert) return NULL;
    if (cert->cn) return CFStringCreateWithCString(kCFAllocatorDefault, cert->cn, kCFStringEncodingUTF8);
    return CFStringCreateWithCString(kCFAllocatorDefault, "", kCFStringEncodingUTF8);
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
    if (!sec_is_cert(cert) || !emailAddresses) return ERR_PARAM;
    CFMutableArrayRef a = CFArrayCreateMutable(kCFAllocatorDefault, 0, &kCFTypeArrayCallBacks);
    if (!a) return ERR_PARAM;
    for (int i = 0; i < cert->sanEmailCount; i++) {
        CFStringRef s = CFStringCreateWithCString(kCFAllocatorDefault, cert->sanEmails[i], kCFStringEncodingUTF8);
        if (s) { CFArrayAppendValue(a, s); CFRelease(s); }
    }
    *emailAddresses = a;
    return 0;
}

static char *xstrdup_cf(CFStringRef s) {
    char buf[512];
    if (!s || !CFStringGetCString(s, buf, sizeof buf, kCFStringEncodingUTF8)) return NULL;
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
    p->oidStr = xstrdup_cf(kind == 1 ? CFSTR("1.2.840.113635.100.1.3") : kind == 2 ? CFSTR("1.2.840.113635.100.1.21") : CFSTR("1.2.840.113635.100.1.2"));
    if (p->oidStr) p->oidDerLen = oid_str_to_der(p->oidStr, p->oidDer, (uint32_t)sizeof p->oidDer);
    return p;
}

SecPolicyRef SecPolicyCreateBasicX509(void) { return policy_new(0, false, NULL); }
SecPolicyRef SecPolicyCreateSSL(Boolean server, CFStringRef hostname) { return policy_new(1, server != 0, hostname); }
SecPolicyRef SecPolicyCreateRevocation(uint64_t revocationFlags) {
    if (revocationFlags == 0) return NULL;
    SecPolicyRef p = policy_new(2, false, NULL);
    if (p) p->revFlags = (uint32_t)revocationFlags;
    return p;
}
static int policy_kind_for_oid(CFTypeRef oid) {
    static const char *oids[3] = {"1.2.840.113635.100.1.2", "1.2.840.113635.100.1.3", "1.2.840.113635.100.1.21"};
    if (!oid || CFGetTypeID(oid) != CFStringGetTypeID()) return -1;
    char buf[128];
    if (!CFStringGetCString((CFStringRef)oid, buf, sizeof buf, kCFStringEncodingUTF8)) return -1;
    for (int i = 0; i < 3; i++) if (strcmp(buf, oids[i]) == 0) return i;
    return -1;
}
SecPolicyRef SecPolicyCreateWithOID(CFTypeRef policyOID) {
    int kind = policy_kind_for_oid(policyOID);
    if (kind < 0) return NULL;
    SecPolicyRef p = policy_new(kind, true, NULL);
    if (p) p->client = false;
    return p;
}
SecPolicyRef SecPolicyCreateWithProperties(CFTypeRef policyIdentifier, CFDictionaryRef properties) {
    int kind = policy_kind_for_oid(policyIdentifier);
    if (kind < 0) return NULL;
    CFStringRef name = NULL;
    bool client = false;
    uint32_t flags = 0;
    if (properties && CFGetTypeID(properties) == CFDictionaryGetTypeID()) {
        CFTypeRef nv = CFDictionaryGetValue(properties, CFSTR("SecPolicyName"));
        if (nv && CFGetTypeID(nv) == CFStringGetTypeID()) name = (CFStringRef)nv;
        CFTypeRef cv = CFDictionaryGetValue(properties, CFSTR("SecPolicyClient"));
        if (cv && CFGetTypeID(cv) == CFBooleanGetTypeID() && CFBooleanGetValue(cv)) client = true;
        CFTypeRef fv = CFDictionaryGetValue(properties, CFSTR("SecPolicyRevocationFlags"));
        if (fv && CFGetTypeID(fv) == CFNumberGetTypeID()) { long long x = 0; CFNumberGetValue((CFNumberRef)fv, kCFNumberLongLongType, &x); flags = (uint32_t)x; }
    }
    SecPolicyRef p = policy_new(kind, !(kind == 1 && client), name);
    if (!p) return NULL;
    p->client = (kind == 1 && client);
    p->server = !p->client;
    p->revFlags = flags;
    return p;
}
OSStatus SecPolicyGetOID(SecPolicyRef policy, CSSM_OID *oid) {
    if (!policy || !oid) return ERR_PARAM;
    struct __SecPolicy *p = (struct __SecPolicy *)policy;
    if (p->magic != SEC_MAGIC_POLICY && CFGetTypeID(policy) != SecPolicyGetTypeID()) return ERR_PARAM;
    oid->Length = p->oidDerLen;
    oid->Data = p->oidDerLen ? p->oidDer : NULL;
    return 0;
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
    if (!trust) return ERR_PARAM;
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
    if (trust->anchors) CFRelease(trust->anchors);
    trust->anchors = anchors ? CFArrayCreateCopy(kCFAllocatorDefault, anchors) : NULL;
    trust->anchorsSet = anchors != NULL;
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
    if (!trust) return ERR_PARAM;
    if (trust->verifyDate) CFRelease(trust->verifyDate);
    trust->verifyDate = date ? (CFDateRef)CFRetain(date) : NULL;
    trust->evaluated = false;
    return 0;
}

static int b64val(int c) {
    if (c >= 'A' && c <= 'Z') return c - 'A';
    if (c >= 'a' && c <= 'z') return c - 'a' + 26;
    if (c >= '0' && c <= '9') return c - '0' + 52;
    if (c == '+') return 62;
    if (c == '/') return 63;
    return -1;
}

static SecCertificateRef *default_roots_cache = NULL;
static CFIndex default_roots_count = 0;
static bool default_roots_loaded = false;

SecCertificateRef *sec_default_roots(CFIndex *count_out) {
    if (!default_roots_loaded) {
        default_roots_loaded = true;
        FILE *f = fopen("/etc/ssl/cert.pem", "rb");
        if (!f) {
            sec_unimpl_once("default roots /etc/ssl/cert.pem missing");
        } else {
            fseek(f, 0, SEEK_END);
            long sz = ftell(f);
            fseek(f, 0, SEEK_SET);
            if (sz > 0) {
                char *pem = malloc(sz + 1);
                if (pem && fread(pem, 1, sz, f) == (size_t)sz) {
                    pem[sz] = 0;
                    const char *p = pem;
                    while ((p = strstr(p, "-----BEGIN CERTIFICATE-----")) != NULL) {
                        p += strlen("-----BEGIN CERTIFICATE-----");
                        const char *e = strstr(p, "-----END CERTIFICATE-----");
                        if (!e) break;
                        size_t cap = 8192, n = 0;
                        uint8_t *der = malloc(cap);
                        int acc = 0, nacc = 0;
                        for (const char *q = p; q < e && der; q++) {
                            int v = b64val((unsigned char)*q);
                            if (v < 0) continue;
                            acc = (acc << 6) | v;
                            nacc += 6;
                            if (nacc >= 8) {
                                nacc -= 8;
                                if (n >= cap) { cap *= 2; der = realloc(der, cap); if (!der) break; }
                                der[n++] = (uint8_t)(acc >> nacc);
                            }
                        }
                        if (der && n > 0) {
                            SecCertificateRef c = sec_cert_create_from_bytes(der, n);
                            if (c) {
                                SecCertificateRef *nl = realloc(default_roots_cache, sizeof(SecCertificateRef) * (default_roots_count + 1));
                                if (nl) { default_roots_cache = nl; default_roots_cache[default_roots_count++] = c; }
                                else CFRelease(c);
                            }
                        }
                        free(der);
                        p = e + strlen("-----END CERTIFICATE-----");
                    }
                }
                free(pem);
            }
            fclose(f);
        }
    }
    if (count_out) *count_out = default_roots_count;
    return default_roots_cache;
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
    CFIndex cap = 0;
    CFIndex inputn = CFArrayGetCount(t->certs);
    if (inputn == 0) return;
    bool use_default = !t->anchorsOnly;
    bool explicit_anchors = t->anchorsSet;
    CFIndex defn = 0;
    SecCertificateRef *defroots = use_default ? sec_default_roots(&defn) : NULL;
    bool *used = calloc(inputn + defn + (t->anchors ? CFArrayGetCount(t->anchors) : 0) + 1, sizeof(bool));
    CFIndex anchorn = t->anchors ? CFArrayGetCount(t->anchors) : 0;
    CFIndex pooln = (inputn - 1) + anchorn + defn;
    SecCertificateRef *pool = malloc(sizeof(SecCertificateRef) * (pooln ? pooln : 1));
    bool *poolIsAnchor = calloc(pooln ? pooln : 1, sizeof(bool));
    CFIndex pi = 0;
    for (CFIndex i = 1; i < inputn; i++) pool[pi++] = (SecCertificateRef)CFArrayGetValueAtIndex(t->certs, i);
    if (t->anchors) for (CFIndex i = 0; i < anchorn; i++) { pool[pi] = (SecCertificateRef)CFArrayGetValueAtIndex(t->anchors, i); poolIsAnchor[pi] = true; pi++; }
    if (use_default) for (CFIndex i = 0; i < defn; i++) { pool[pi] = defroots[i]; poolIsAnchor[pi] = true; pi++; }
    (void)explicit_anchors;
    cap = pooln + 1;
    t->chain = malloc(sizeof(SecCertificateRef) * cap);
    t->chain[t->chainCount++] = (SecCertificateRef)CFArrayGetValueAtIndex(t->certs, 0);
    if (der_in_anchors(t, t->chain[0], use_default)) t->chainComplete = true;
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
            if (cand && name_equal(cand->subject, cand->subjectLen, cur->issuer, cur->issuerLen)) { found = (int)i; break; }
        }
        if (found < 0) break;
        if (!sec_verify_signature(cur, pool[found])) break;
        used[found] = true;
        t->chain[t->chainCount++] = pool[found];
        if (poolIsAnchor[found] || der_in_anchors(t, pool[found], use_default)) t->chainComplete = true;
    }
    free(used); free(pool); free(poolIsAnchor);
}

static bool hostname_matches(const char *pat, const char *host) {
    if (!pat || !host) return false;
    if (pat[0] == '*' && pat[1] == '.') {
        const char *suffix = pat + 1;
        size_t hlen = strlen(host), slen = strlen(suffix);
        if (hlen <= slen) return false;
        if (strcmp(host + hlen - slen, suffix) != 0) return false;
        const char *label_end = host + hlen - slen;
        if (label_end == host) return false;
        for (const char *p = host; p < label_end; p++) if (*p == '.') return false;
        return true;
    }
    return strcasecmp(pat, host) == 0;
}

static void fail_trust(SecTrustRef t, OSStatus status, CFIndex result) {
    t->evalStatus = status;
    t->evalResult = result;
}

static void evaluate_core(SecTrustRef t) {
    build_chain(t);
    t->evalStatus = 0;
    t->evalResult = 4;
    double cfnow = t->verifyDate ? CFDateGetAbsoluteTime(t->verifyDate) : CFAbsoluteTimeGetCurrent();
    int64_t epoch = (int64_t)(cfnow + 978307200.0);
    bool allowExpired = (t->options & 0x1u) != 0;
    bool allowExpiredRoot = (t->options & 0x8u) != 0;
    for (CFIndex i = 0; i < t->chainCount; i++) {
        SecCertificateRef c = t->chain[i];
        bool isAnchor = t->chainComplete && i == t->chainCount - 1;
        if (allowExpired || (isAnchor && allowExpiredRoot)) continue;
        if (epoch < c->notBefore) { fail_trust(t, ERR_CERT_NOT_YET, 5); return; }
        if (epoch > c->notAfter) { fail_trust(t, ERR_CERT_EXPIRED, 5); return; }
    }
    if (!t->chainComplete) {
        SecCertificateRef leaf = t->chainCount > 0 ? t->chain[0] : NULL;
        bool selfIssuedLeaf = leaf && name_equal(leaf->subject, leaf->subjectLen, leaf->issuer, leaf->issuerLen);
        SecCertificateRef last = t->chainCount > 0 ? t->chain[t->chainCount - 1] : NULL;
        bool selfIssuedRoot = last && name_equal(last->subject, last->subjectLen, last->issuer, last->issuerLen);
        /* AnchorTrusted vs MissingIntermediate (SecPolicyChecks.list). */
        fail_trust(t, (selfIssuedLeaf || selfIssuedRoot) ? ERR_NOT_TRUSTED : ERR_CREATE_CHAIN, 5);
        return;
    }
    for (CFIndex i = 1; i < t->chainCount; i++) {
        SecCertificateRef issuer = t->chain[i];
        if (issuer->hasBC && !issuer->isCA) { fail_trust(t, ERR_NO_BASIC_CONSTRAINTS_CA, 5); return; }
        if (issuer->hasKU && !(issuer->kuByte0 & 0x04)) { fail_trust(t, ERR_INVALID_KEY_USAGE, 5); return; }
        if (issuer->hasBC && issuer->bcPathLen >= 0) {
            CFIndex below = 0;
            for (CFIndex j = 1; j < i; j++) below++;
            if (below > issuer->bcPathLen) { fail_trust(t, ERR_PATH_LEN, 5); return; }
        }
    }
    if (t->policies) {
        CFIndex pn = CFArrayGetCount(t->policies);
        for (CFIndex i = 0; i < pn; i++) {
            SecPolicyRef p = (SecPolicyRef)CFArrayGetValueAtIndex(t->policies, i);
            if (!p || (p->magic != SEC_MAGIC_POLICY && CFGetTypeID(p) != SecPolicyGetTypeID())) continue;
            if (p->kind == 1 && t->chainCount > 0) {
                SecCertificateRef leaf = t->chain[0];
                if (leaf->hasBC && leaf->isCA && !(t->options & 0x2u)) { fail_trust(t, ERR_CERT_IS_CA, 5); return; }
                if (leaf->hasEKU && !(leaf->ekuMask & 64u)) {
                    uint32_t need = p->server ? 1u : 2u;
                    if (!(leaf->ekuMask & need)) { fail_trust(t, ERR_INVALID_EKU, 5); return; }
                }
                if (leaf->hasKU) {
                    bool kuok = p->server ? ((leaf->kuByte0 & 0x80) || (leaf->kuByte0 & 0x20)) : (leaf->kuByte0 & 0x80);
                    if (!kuok) { fail_trust(t, ERR_INVALID_KEY_USAGE, 5); return; }
                }
            }
            if (p->kind == 1 && t->chainCount > 0 && t->chain[0]->notAfter - t->chain[0]->notBefore > (int64_t)398 * 86400) { fail_trust(t, ERR_CERT_VALIDITY_TOO_LONG, 5); return; }
            if (p->kind == 1 && p->hostname) {
                SecCertificateRef leaf = t->chain[0];
                bool ok = false;
                for (int s = 0; s < leaf->sanCount; s++) if (hostname_matches(leaf->sanDns[s], p->hostname)) ok = true;
                for (int s = 0; s < leaf->sanIpCount; s++) if (hostname_matches(leaf->sanIps[s], p->hostname)) ok = true;
                if (!ok && leaf->sanCount == 0 && leaf->cn) ok = hostname_matches(leaf->cn, p->hostname);
                if (!ok) { fail_trust(t, ERR_NAME_MISMATCH, 5); return; }
            }
        }
    }
}

static void evaluate_trust(SecTrustRef t) {
    if (t->evaluated) return;
    evaluate_core(t);
    t->evaluated = true;
    /* Only recoverable failures can be overridden by exceptions (SecPolicyChecks.list). */
    if (t->evalResult == 5 && t->exceptions && t->chainCount > 0 && t->chain[0]->der) {
        SecCertificateRef leaf0 = t->chain[0];
        if (CFDataGetLength(t->exceptions) == CFDataGetLength(leaf0->der) &&
            memcmp(CFDataGetBytePtr(t->exceptions), CFDataGetBytePtr(leaf0->der), CFDataGetLength(leaf0->der)) == 0) {
            t->evalResult = 1;
        }
    }
}

bool SecTrustEvaluateWithError(SecTrustRef trust, CFErrorRef *error) {
    if (error) *error = NULL;
    if (!trust) return false;
    evaluate_trust(trust);
    if (trust->evalStatus == 0 && trust->evalResult == 4) return true;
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
    *result = (SecTrustResultType)(trust->evaluated ? trust->evalResult : 0);
    return 0;
}

CFAbsoluteTime SecTrustGetVerifyTime(SecTrustRef trust) {
    if (!trust) return 0;
    return trust->verifyDate ? CFDateGetAbsoluteTime(trust->verifyDate) : CFAbsoluteTimeGetCurrent();
}

OSStatus SecTrustSetOptions(SecTrustRef trust, SecTrustOptionFlags options) {
    if (!trust) return ERR_PARAM;
    trust->options = options;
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
    if (!trust || !trust->evaluated || trust->evalResult != 5) return NULL;
    SecCertificateRef leaf = trust_leaf_cert(trust);
    if (!leaf || !leaf->der) return NULL;
    return CFDataCreateCopy(kCFAllocatorDefault, leaf->der);
}

bool SecTrustSetExceptions(SecTrustRef trust, CFDataRef exceptions) {
    if (!trust) return false;
    if (!exceptions) {
        if (trust->exceptions) { CFRelease(trust->exceptions); trust->exceptions = NULL; }
        trust->evaluated = false;
        return true;
    }
    SecCertificateRef leaf = trust_leaf_cert(trust);
    if (!leaf || !leaf->der) return false;
    if (CFDataGetLength(exceptions) != CFDataGetLength(leaf->der)) return false;
    if (memcmp(CFDataGetBytePtr(exceptions), CFDataGetBytePtr(leaf->der), CFDataGetLength(leaf->der)) != 0) return false;
    if (trust->exceptions) CFRelease(trust->exceptions);
    trust->exceptions = CFDataCreateCopy(kCFAllocatorDefault, exceptions);
    trust->evaluated = false;
    return trust->exceptions != NULL;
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
    CFMutableDictionaryRef d = CFDictionaryCreateMutable(kCFAllocatorDefault, 0, &kCFTypeDictionaryKeyCallBacks, &kCFTypeDictionaryValueCallBacks);
    if (!d) return NULL;
    const char *oids = p->oidStr ? p->oidStr : (p->kind == 1 ? "1.2.840.113635.100.1.3" : p->kind == 2 ? "1.2.840.113635.100.1.21" : "1.2.840.113635.100.1.2");
    CFStringRef oid = CFStringCreateWithCString(kCFAllocatorDefault, oids, kCFStringEncodingUTF8);
    if (oid) { CFDictionarySetValue(d, kSecPolicyOid, oid); CFRelease(oid); }
    if (p->kind == 1 && p->hostname) {
        CFStringRef hn = CFStringCreateWithCString(kCFAllocatorDefault, p->hostname, kCFStringEncodingUTF8);
        if (hn) { CFDictionarySetValue(d, kSecPolicyName, hn); CFRelease(hn); }
    }
    if (p->kind == 1 && p->client) CFDictionarySetValue(d, CFSTR("SecPolicyClient"), kCFBooleanTrue);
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

static const char *trust_error_string(SecTrustRef t) {
    if (!t->evaluated || (t->evalStatus == 0 && (t->evalResult == 4 || t->evalResult == 1))) return "No error.";
    switch (t->evalStatus) {
    case ERR_NOT_TRUSTED: return "Root certificate is not trusted.";
    case ERR_CREATE_CHAIN: return "Unable to build chain to root certificate.";
    case ERR_NAME_MISMATCH: return "Hostname mismatch.";
    case ERR_CERT_EXPIRED:
    case ERR_CERT_NOT_YET: return "One or more certificates have expired or are not valid yet.";
    default: return "Policy requirements not met.";
    }
}

CFArrayRef SecTrustCopyProperties(SecTrustRef trust) {
    if (!trust) return NULL;
    struct __SecTrust *t = (struct __SecTrust *)trust;
    if (t->magic != SEC_MAGIC_TRUST && CFGetTypeID(trust) != SecTrustGetTypeID()) return NULL;
    build_chain(trust);
    CFMutableArrayRef out = CFArrayCreateMutable(kCFAllocatorDefault, 0, &kCFTypeArrayCallBacks);
    if (!out) return NULL;
    CFIndex n = t->chainCount > 0 ? t->chainCount : 0;
    for (CFIndex i = 0; i < n; i++) {
        CFMutableDictionaryRef d = CFDictionaryCreateMutable(kCFAllocatorDefault, 0, &kCFTypeDictionaryKeyCallBacks, &kCFTypeDictionaryValueCallBacks);
        if (!d) continue;
        CFStringRef title = cert_title(t->chain[i]);
        if (title) { CFDictionarySetValue(d, CFSTR("title"), title); CFRelease(title); }
        if (i == 0) {
            CFStringRef e = CFStringCreateWithCString(kCFAllocatorDefault, trust_error_string(t), kCFStringEncodingUTF8);
            if (e) { CFDictionarySetValue(d, CFSTR("error"), e); CFRelease(e); }
        }
        CFArrayAppendValue(out, d);
        CFRelease(d);
    }
    return out;
}

CFDictionaryRef SecTrustCopyResult(SecTrustRef trust) {
    if (!trust) return NULL;
    struct __SecTrust *t = (struct __SecTrust *)trust;
    if (t->magic != SEC_MAGIC_TRUST && CFGetTypeID(trust) != SecTrustGetTypeID()) return NULL;
    CFMutableDictionaryRef d = CFDictionaryCreateMutable(kCFAllocatorDefault, 0, &kCFTypeDictionaryKeyCallBacks, &kCFTypeDictionaryValueCallBacks);
    if (!d) return NULL;
    int value = t->evaluated ? t->evalResult : 0;
    CFNumberRef v = CFNumberCreate(kCFAllocatorDefault, kCFNumberIntType, &value);
    if (v) { CFDictionarySetValue(d, CFSTR("TrustResultValue"), v); CFRelease(v); }
    CFMutableArrayRef details = CFArrayCreateMutable(kCFAllocatorDefault, 0, &kCFTypeArrayCallBacks);
    if (details) {
        CFIndex n = t->evaluated ? (t->chainCount > 0 ? t->chainCount : 1) : 0;
        bool failed = t->evaluated && (t->evalStatus != 0 || (t->evalResult != 4 && t->evalResult != 1));
        for (CFIndex i = 0; i < n; i++) {
            CFMutableDictionaryRef dd = CFDictionaryCreateMutable(kCFAllocatorDefault, 0, &kCFTypeDictionaryKeyCallBacks, &kCFTypeDictionaryValueCallBacks);
            if (!dd) continue;
            if (i == 0 && failed) {
                CFDictionarySetValue(dd, CFSTR("AnchorTrusted"), kCFBooleanFalse);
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
    if (!response) return 0;
    if (CFGetTypeID(response) != CFDictionaryGetTypeID() || CFDictionaryGetCount(response) == 0) return ERR_PARAM;
    sec_unimpl_once("SecTrustSetOCSPResponse revocation checking");
    return 0;
}

#define ERR_NO_TRUST_SETTINGS -25263
OSStatus SecTrustSettingsCopyTrustSettings(SecCertificateRef cert, uint32_t domain, CFArrayRef *trustSettings) {
    if (!trustSettings) return ERR_PARAM;
    *trustSettings = NULL;
    if (!cert || !cert->der) return ERR_PARAM;
    if (domain != 2) return ERR_NOT_FOUND;
    CFIndex n = 0;
    SecCertificateRef *roots = sec_default_roots(&n);
    for (CFIndex i = 0; i < n; i++) {
        SecCertificateRef r = roots[i];
        if (r && r->der && CFDataGetLength(r->der) == CFDataGetLength(cert->der) &&
            memcmp(CFDataGetBytePtr(r->der), CFDataGetBytePtr(cert->der), CFDataGetLength(cert->der)) == 0) {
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
    }
    return ERR_NOT_FOUND;
}

OSStatus SecTrustSettingsSetTrustSettings(SecCertificateRef cert, uint32_t domain, CFTypeRef settings) {
    (void)settings;
    if (!cert) return ERR_PARAM;
    (void)domain;
    sec_unimpl_once("SecTrustSettingsSetTrustSettings");
    return ERR_UNIMPLEMENTED;
}

OSStatus SecTrustSettingsRemoveTrustSettings(SecCertificateRef cert, uint32_t domain) {
    (void)domain;
    if (!cert) return ERR_PARAM;
    return ERR_NOT_FOUND;
}

OSStatus SecTrustSettingsCopyCertificates(uint32_t domain, CFArrayRef *certArray) {
    if (!certArray) return ERR_PARAM;
    *certArray = NULL;
    if (domain != 2) return ERR_NO_TRUST_SETTINGS;
    CFIndex n = 0;
    SecCertificateRef *roots = sec_default_roots(&n);
    CFMutableArrayRef out = CFArrayCreateMutable(kCFAllocatorDefault, 0, &kCFTypeArrayCallBacks);
    if (!out) return ERR_PARAM;
    for (CFIndex i = 0; i < n; i++) if (roots[i]) CFArrayAppendValue(out, roots[i]);
    *certArray = out;
    return 0;
}

OSStatus SecTrustSettingsCopyModificationDate(SecCertificateRef cert, uint32_t domain, CFDateRef *date) {
    (void)domain;
    if (!cert || !date) return ERR_PARAM;
    *date = NULL;
    return ERR_NOT_FOUND;
}

static SecAccessControlRef accesscontrol_new(CFStringRef protection, uint64_t flags) {
    ensure_types();
    SecAccessControlRef a = (SecAccessControlRef)_CFRuntimeCreateInstance(kCFAllocatorDefault, accessControlTypeID, sizeof(struct __SecAccessControl) - sizeof(SecRuntimeBase), NULL);
    if (!a) return NULL;
    a->magic = SEC_MAGIC_AC;
    a->protection = protection ? (CFStringRef)CFRetain(protection) : NULL;
    a->flags = flags;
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
    if (bad) {
        if (error) *error = CFErrorCreate(kCFAllocatorDefault, kCFErrorDomainOSStatus, ERR_PARAM, NULL);
        return NULL;
    }
    return accesscontrol_new((CFStringRef)protection, (uint64_t)flags);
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

static SecACLRef acl_new(SecAccessRef access, CFStringRef desc, CFArrayRef apps, SecKeychainPromptSelector sel) {
    ensure_types();
    SecACLRef a = (SecACLRef)_CFRuntimeCreateInstance(kCFAllocatorDefault, aclTypeID, sizeof(struct __SecACL) - sizeof(SecRuntimeBase), NULL);
    if (!a) return NULL;
    a->magic = SEC_MAGIC_ACL;
    a->desc = desc ? (CFStringRef)CFRetain(desc) : CFStringCreateWithCString(kCFAllocatorDefault, "", kCFStringEncodingUTF8);
    a->apps = apps ? CFArrayCreateCopy(kCFAllocatorDefault, apps) : NULL;
    a->sel = sel;
    a->access = access;
    return a;
}

OSStatus SecAccessCreate(CFStringRef descriptor, CFArrayRef trustedlist, SecAccessRef *accessRef) {
    if (!accessRef) return ERR_PARAM;
    *accessRef = NULL;
    ensure_types();
    SecAccessRef a = (SecAccessRef)_CFRuntimeCreateInstance(kCFAllocatorDefault, accessTypeID, sizeof(struct __SecAccess) - sizeof(SecRuntimeBase), NULL);
    if (!a) return ERR_PARAM;
    a->magic = SEC_MAGIC_ACCESS;
    a->descriptor = descriptor ? (CFStringRef)CFRetain(descriptor) : CFStringCreateWithCString(kCFAllocatorDefault, "", kCFStringEncodingUTF8);
    a->acls = CFArrayCreateMutable(kCFAllocatorDefault, 0, &kCFTypeArrayCallBacks);
    if (!a->acls) { CFRelease(a); return ERR_PARAM; }
    SecACLRef acl0 = acl_new(a, a->descriptor, NULL, 0);
    CFArrayRef empty = CFArrayCreate(kCFAllocatorDefault, NULL, 0, &kCFTypeArrayCallBacks);
    SecACLRef acl1 = acl_new(a, a->descriptor, empty, 0);
    if (empty) CFRelease(empty);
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
    SecACLRef acl2 = acl_new(a, a->descriptor, apps, 0);
    if (apps && apps != trustedlist) CFRelease(apps);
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
    if (userId) *userId = 0;
    if (groupId) *groupId = 0;
    if (ownerType) *ownerType = 0;
    if (aclList) {
        CFMutableArrayRef out = CFArrayCreateMutable(kCFAllocatorDefault, 0, &kCFTypeArrayCallBacks);
        if (!out) return ERR_PARAM;
        for (int i = 0; i < 7; i++) {
            CFDataRef blob = CFDataCreate(kCFAllocatorDefault, NULL, 0);
            if (blob) { CFArrayAppendValue(out, blob); CFRelease(blob); }
        }
        *aclList = out;
    }
    return 0;
}

OSStatus SecACLCreateWithSimpleContents(SecAccessRef access, CFArrayRef applicationList, CFStringRef description, SecKeychainPromptSelector promptSelector, SecACLRef *newAcl) {
    if (!access || !newAcl) return ERR_PARAM;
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
    if (applicationList) *applicationList = acl->apps ? CFArrayCreateCopy(kCFAllocatorDefault, acl->apps) : NULL;
    if (description) *description = acl->desc ? (CFStringRef)CFRetain(acl->desc) : NULL;
    if (promptSelector) *promptSelector = acl->sel;
    return 0;
}

OSStatus SecACLRemove(SecACLRef aclRef) {
    if (!aclRef) return ERR_PARAM;
    if (aclRef->magic != SEC_MAGIC_ACL && CFGetTypeID(aclRef) != SecACLGetTypeID()) return ERR_PARAM;
    SecAccessRef access = aclRef->access;
    if (access && access->magic == SEC_MAGIC_ACCESS && access->acls && CFGetTypeID(access->acls) == CFArrayGetTypeID()) {
        CFIndex n = CFArrayGetCount(access->acls);
        for (CFIndex i = 0; i < n; i++) {
            if (CFArrayGetValueAtIndex(access->acls, i) == aclRef) {
                CFArrayRemoveValueAtIndex(access->acls, i);
                break;
            }
        }
    }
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

OSStatus SecCertificateGetSubject(SecCertificateRef cert, const CSSM_X509_NAME **subject) {
    if (!sec_is_cert(cert) || !subject) return ERR_PARAM;
    *subject = NULL;
    sec_unimpl_once("SecCertificateGetSubject CSSM name");
    return ERR_PARAM;
}

OSStatus SecCertificateGetIssuer(SecCertificateRef cert, const CSSM_X509_NAME **issuer) {
    if (!sec_is_cert(cert) || !issuer) return ERR_PARAM;
    *issuer = NULL;
    sec_unimpl_once("SecCertificateGetIssuer CSSM name");
    return ERR_PARAM;
}

OSStatus SecCertificateGetAlgorithmID(SecCertificateRef cert, const CSSM_X509_ALGORITHM_IDENTIFIER **algid) {
    if (!sec_is_cert(cert)) return ERR_PARAM;
    if (algid) *algid = NULL;
    sec_unimpl_once("SecCertificateGetAlgorithmID CSSM algid");
    return ERR_PARAM;
}

OSStatus SecCertificateGetCLHandle(SecCertificateRef cert, CSSM_CL_HANDLE *clHandle) {
    if (!sec_is_cert(cert) || !clHandle) return ERR_PARAM;
    *clHandle = 0;
    sec_unimpl_once("SecCertificateGetCLHandle CSSM handle");
    return ERR_PARAM;
}



/* ---- B31: SecPolicy residual APIs ---- */

OSStatus SecPolicyGetValue(SecPolicyRef policy, CSSM_DATA *value) {
    if (!policy || !value) return ERR_PARAM;
    struct __SecPolicy *p = (struct __SecPolicy *)policy;
    if (p->magic != SEC_MAGIC_POLICY && CFGetTypeID(policy) != SecPolicyGetTypeID()) return ERR_PARAM;
    value->Length = 0;
    value->Data = NULL;
    return 0;
}

OSStatus SecPolicySetValue(SecPolicyRef policy, const CSSM_DATA *value) {
    if (!policy || !value) return ERR_PARAM;
    sec_unimpl_once("SecPolicySetValue");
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
    sec_unimpl_once("SecPolicyGetTPHandle");
    return -67585;
}

struct __SecPolicySearch {
    SecRuntimeBase base;
    uint32_t magic;
    CFDataRef oid;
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
    if (!policyOID || !policyOID->Data) return ERR_PARAM;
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

OSStatus SecTrustGetResult(SecTrustRef trust, SecTrustResultType *result, CFArrayRef *certChain, CSSM_TP_APPLE_EVIDENCE_INFO **statusChain) {
    if (!trust) return ERR_PARAM;
    struct __SecTrust *t = (struct __SecTrust *)trust;
    if (t->magic != SEC_MAGIC_TRUST && CFGetTypeID(trust) != SecTrustGetTypeID()) return ERR_PARAM;
    if (result) *result = (SecTrustResultType)(t->evaluated ? t->evalResult : 0);
    if (certChain) {
        build_chain(t);
        CFMutableArrayRef a = CFArrayCreateMutable(kCFAllocatorDefault, 0, &kCFTypeArrayCallBacks);
        for (CFIndex i = 0; a && i < t->chainCount; i++) CFArrayAppendValue(a, t->chain[i]);
        *certChain = a;
    }
    if (statusChain) *statusChain = NULL;
    return 0;
}

OSStatus SecTrustGetCssmResult(SecTrustRef trust, CSSM_TP_VERIFY_CONTEXT_RESULT_PTR *result) {
    if (!trust || !result) return ERR_PARAM;
    *result = NULL;
    sec_unimpl_once("SecTrustGetCssmResult");
    return -67585;
}

OSStatus SecTrustGetCssmResultCode(SecTrustRef trust, OSStatus *resultCode) {
    if (!trust || !resultCode) return ERR_PARAM;
    struct __SecTrust *t = (struct __SecTrust *)trust;
    *resultCode = t->evaluated ? t->evalStatus : 0;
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
    return NULL;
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
    (void)domain;
    return -25263;
}

OSStatus SecTrustSettingsImportExternalRepresentation(SecTrustSettingsDomain domain, CFDataRef trustSettings) {
    (void)domain;
    if (!trustSettings || CFGetTypeID(trustSettings) != CFDataGetTypeID()) return ERR_PARAM;
    sec_unimpl_once("SecTrustSettingsImportExternalRepresentation");
    return -25263;
}
