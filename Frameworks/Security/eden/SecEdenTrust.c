#include "SecEden.h"
#include <string.h>
#include <stdlib.h>
#include <stdio.h>
#include <pthread.h>

#define ERR_PARAM -50
#define ERR_UNIMPLEMENTED -4
#define ERR_CREATE_CHAIN -25318
#define ERR_NOT_TRUSTED -67843
#define ERR_NOT_FOUND -25300
#define ERR_CERT_EXPIRED -67818
#define ERR_CERT_NOT_YET -67819
#define ERR_NAME_NOT_ALLOWED -67900
#define ERR_CERT_VALIDITY_TOO_LONG -67901

static CFTypeID certTypeID = 0, policyTypeID = 0, trustTypeID = 0;
static pthread_once_t typesOnce = PTHREAD_ONCE_INIT;

static void cert_finalize(CFTypeRef cf) {
    struct __SecCertificate *c = (struct __SecCertificate *)cf;
    if (c->der) CFRelease(c->der);
    free(c->issuer); free(c->subject); free(c->rsaN); free(c->rsaE); free(c->cn); free(c->ecX); free(c->ecY); free(c->spkiDer); free(c->psi);
    if (c->sanDns) { for (int i = 0; i < c->sanCount; i++) free(c->sanDns[i]); free(c->sanDns); }
    if (c->sanEmails) { for (int i = 0; i < c->sanEmailCount; i++) free(c->sanEmails[i]); free(c->sanEmails); }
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
    free(t->chain);
}

static void register_types(void) {
    static const SecRuntimeClass certClass = {0, "SecCertificate", NULL, NULL, cert_finalize, NULL, NULL, NULL, NULL, NULL, NULL, 0};
    static const SecRuntimeClass policyClass = {0, "SecPolicy", NULL, NULL, policy_finalize, NULL, NULL, NULL, NULL, NULL, NULL, 0};
    static const SecRuntimeClass trustClass = {0, "SecTrust", NULL, NULL, trust_finalize, NULL, NULL, NULL, NULL, NULL, NULL, 0};
    certTypeID = _CFRuntimeRegisterClass(&certClass);
    policyTypeID = _CFRuntimeRegisterClass(&policyClass);
    trustTypeID = _CFRuntimeRegisterClass(&trustClass);
}

static void ensure_types(void) { pthread_once(&typesOnce, register_types); }

CFTypeID SecCertificateGetTypeID(void) { ensure_types(); return certTypeID; }
CFTypeID SecPolicyGetTypeID(void) { ensure_types(); return policyTypeID; }
CFTypeID SecTrustGetTypeID(void) { ensure_types(); return trustTypeID; }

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
OSStatus SecPolicyGetOID(SecPolicyRef policy, CFStringRef *oid) {
    if (!policy || !oid) return ERR_PARAM;
    struct __SecPolicy *p = (struct __SecPolicy *)policy;
    if (p->magic != SEC_MAGIC_POLICY && CFGetTypeID(policy) != SecPolicyGetTypeID()) return ERR_PARAM;
    const char *s = p->oidStr ? p->oidStr : (p->kind == 1 ? "1.2.840.113635.100.1.3" : p->kind == 2 ? "1.2.840.113635.100.1.21" : "1.2.840.113635.100.1.2");
    *oid = CFStringCreateWithCString(kCFAllocatorDefault, s, kCFStringEncodingUTF8);
    return *oid ? 0 : ERR_PARAM;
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
    bool use_default = !t->anchorsSet && !t->anchorsOnly;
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
        if (poolIsAnchor[found]) t->chainComplete = true;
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

static void evaluate_trust(SecTrustRef t) {
    if (t->evaluated) return;
    build_chain(t);
    t->evaluated = true;
    t->evalStatus = 0;
    t->evalResult = 4;
    if (!t->chainComplete) {
        SecCertificateRef leaf = t->chainCount > 0 ? t->chain[0] : NULL;
        bool selfIssued = leaf && name_equal(leaf->subject, leaf->subjectLen, leaf->issuer, leaf->issuerLen);
        t->evalStatus = selfIssued ? ERR_NOT_TRUSTED : ERR_CREATE_CHAIN;
        t->evalResult = 5;
        return;
    }
    double cfnow = t->verifyDate ? CFDateGetAbsoluteTime(t->verifyDate) : CFAbsoluteTimeGetCurrent();
    int64_t epoch = (int64_t)(cfnow + 978307200.0);
    const int64_t CF_TO_EPOCH = 978307200;
    (void)CF_TO_EPOCH;
    for (CFIndex i = 0; i < t->chainCount; i++) {
        SecCertificateRef c = t->chain[i];
        if (epoch < c->notBefore) { t->evalStatus = ERR_CERT_NOT_YET; t->evalResult = 5; return; }
        if (epoch > c->notAfter) { t->evalStatus = ERR_CERT_EXPIRED; t->evalResult = 5; return; }
    }
    for (CFIndex i = 1; i < t->chainCount; i++) {
        SecCertificateRef issuer = t->chain[i];
        if (issuer->hasBC && !issuer->isCA) { t->evalStatus = ERR_CREATE_CHAIN; t->evalResult = 5; return; }
        if (issuer->hasKU && !(issuer->kuByte0 & 0x04)) { t->evalStatus = ERR_CREATE_CHAIN; t->evalResult = 5; return; }
        if (issuer->hasBC && issuer->bcPathLen >= 0) {
            CFIndex below = 0;
            for (CFIndex j = 1; j < i; j++) below++;
            if (below > issuer->bcPathLen) { t->evalStatus = ERR_CREATE_CHAIN; t->evalResult = 5; return; }
        }
    }
    if (t->policies) {
        CFIndex pn = CFArrayGetCount(t->policies);
        for (CFIndex i = 0; i < pn; i++) {
            SecPolicyRef p = (SecPolicyRef)CFArrayGetValueAtIndex(t->policies, i);
            if (!p || (p->magic != SEC_MAGIC_POLICY && CFGetTypeID(p) != SecPolicyGetTypeID())) continue;
            if (p->kind == 1 && t->chainCount > 0 && t->chain[0]->notAfter - t->chain[0]->notBefore > (int64_t)398 * 86400) { t->evalStatus = ERR_CERT_VALIDITY_TOO_LONG; t->evalResult = 5; return; }
            if (p->kind == 1 && p->hostname) {
                SecCertificateRef leaf = t->chain[0];
                bool ok = false;
                for (int s = 0; s < leaf->sanCount; s++) if (hostname_matches(leaf->sanDns[s], p->hostname)) ok = true;
                if (!ok && leaf->sanCount == 0 && leaf->cn) ok = hostname_matches(leaf->cn, p->hostname);
                if (!ok) { t->evalStatus = ERR_NAME_NOT_ALLOWED; t->evalResult = 5; return; }
            }
        }
    }
}

Boolean SecTrustEvaluateWithError(SecTrustRef trust, CFErrorRef *error) {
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
    evaluate_trust(trust);
    *result = (SecTrustResultType)trust->evalResult;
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
    (void)allowed;
    if (!trust) return ERR_PARAM;
    sec_unimpl_once("SecTrustSetNetworkFetchAllowed");
    return 0;
}

Boolean SecTrustGetNetworkFetchAllowed(SecTrustRef trust) {
    (void)trust;
    sec_unimpl_once("SecTrustGetNetworkFetchAllowed");
    return false;
}

CFDataRef SecCertificateCopyNormalizedIssuerSequence(SecCertificateRef cert) {
    return SecCertificateCopyIssuerSequence(cert);
}

CFDataRef SecCertificateCopyNormalizedSubjectSequence(SecCertificateRef cert) {
    return SecCertificateCopySubjectSequence(cert);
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

CFArrayRef SecTrustCopyProperties(SecTrustRef trust) {
    if (!trust) return NULL;
    struct __SecTrust *t = (struct __SecTrust *)trust;
    if (t->magic != SEC_MAGIC_TRUST && CFGetTypeID(trust) != SecTrustGetTypeID()) return NULL;
    evaluate_trust(trust);
    CFMutableArrayRef out = CFArrayCreateMutable(kCFAllocatorDefault, 0, &kCFTypeArrayCallBacks);
    if (!out) return NULL;
    CFIndex n = t->chainCount > 0 ? t->chainCount : 0;
    for (CFIndex i = 0; i < n; i++) {
        CFMutableDictionaryRef d = CFDictionaryCreateMutable(kCFAllocatorDefault, 0, &kCFTypeDictionaryKeyCallBacks, &kCFTypeDictionaryValueCallBacks);
        if (!d) continue;
        CFStringRef title = cert_title(t->chain[i]);
        if (title) { CFDictionarySetValue(d, CFSTR("title"), title); CFRelease(title); }
        if (i == 0) {
            const char *err = (t->evalStatus == 0 && t->evalResult == 4) ? "No error." : "CSSMERR_TP_NOT_TRUSTED";
            CFStringRef e = CFStringCreateWithCString(kCFAllocatorDefault, err, kCFStringEncodingUTF8);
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
    evaluate_trust(trust);
    CFMutableDictionaryRef d = CFDictionaryCreateMutable(kCFAllocatorDefault, 0, &kCFTypeDictionaryKeyCallBacks, &kCFTypeDictionaryValueCallBacks);
    if (!d) return NULL;
    int value = t->evalResult;
    CFNumberRef v = CFNumberCreate(kCFAllocatorDefault, kCFNumberIntType, &value);
    if (v) { CFDictionarySetValue(d, CFSTR("TrustResultValue"), v); CFRelease(v); }
    CFMutableArrayRef details = CFArrayCreateMutable(kCFAllocatorDefault, 0, &kCFTypeArrayCallBacks);
    if (details) {
        CFIndex n = t->chainCount > 0 ? t->chainCount : 1;
        if (t->evalStatus != 0 || t->evalResult != 4) n = 1;
        for (CFIndex i = 0; i < n; i++) {
            CFMutableDictionaryRef dd = CFDictionaryCreateMutable(kCFAllocatorDefault, 0, &kCFTypeDictionaryKeyCallBacks, &kCFTypeDictionaryValueCallBacks);
            if (!dd) continue;
            if (t->evalStatus != 0 || t->evalResult != 4) {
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
