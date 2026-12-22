// SPDX-License-Identifier: MPL-2.0
/* B68 probe: generic SecPolicy object machinery (SecPolicyCreate and the
 * properties/options/accessor surface around it).
 * Host golden: tools/tests/B68-probe.host.txt (two identical runs). */
#include <Security/Security.h>
#include "sec_test_isolate.h"
#include <CoreFoundation/CoreFoundation.h>
#include <stdio.h>
#include <string.h>
#include <stdlib.h>
#include "B68PolicyChecks.h"

/* SPI whose prototypes live in non-public headers or are inferred from the
 * host's exported symbols (never from a guess: each is exercised here). */
extern SecPolicyRef SecPolicyCreate(CFStringRef oid, CFStringRef name, CFDictionaryRef options);
extern CFStringRef SecPolicyGetStringForOID(CSSM_OID *oid);
extern CFStringRef SecPolicyGetOidString(SecPolicyRef policy);
extern CFStringRef SecPolicyGetName(SecPolicyRef policy);
extern void SecPolicySetOptionsValue(SecPolicyRef policy, CFStringRef key, CFTypeRef value);
extern void SecPolicySetSSLHostname(SecPolicyRef policy, CFStringRef hostname);
extern CFStringRef SecPolicyGetCompatibilityOidString(SecPolicyRef policy);

static void hex(const unsigned char *p, size_t n) {
    if (!p) { printf("(null)"); return; }
    for (size_t i = 0; i < n; i++) printf("%02x", p[i]);
}

static void p_cf(CFTypeRef v);

static void p_str(CFStringRef s) {
    char buf[1024] = "?";
    if (!s) { printf("(null)"); return; }
    if (CFGetTypeID(s) != CFStringGetTypeID()) { printf("nontype:%lu", (unsigned long)CFGetTypeID(s)); return; }
    if (!CFStringGetCString(s, buf, sizeof buf, kCFStringEncodingUTF8)) printf("(unprintable)");
    else printf("%s", buf);
}

static int cf_cmp(const void *a, const void *b) {
    CFStringRef x = *(CFStringRef *)a, y = *(CFStringRef *)b;
    if (CFGetTypeID(x) != CFStringGetTypeID() || CFGetTypeID(y) != CFStringGetTypeID()) return 0;
    return CFStringCompare(x, y, 0) == kCFCompareLessThan ? -1 : 1;
}

static void p_dict(CFDictionaryRef d) {
    if (!d) { printf("(null)"); return; }
    CFIndex n = CFDictionaryGetCount(d);
    CFStringRef *keys = malloc(sizeof(CFStringRef) * (size_t)(n ? n : 1));
    CFDictionaryGetKeysAndValues(d, (const void **)keys, NULL);
    qsort(keys, (size_t)n, sizeof(CFStringRef), cf_cmp);
    printf("{");
    for (CFIndex i = 0; i < n; i++) {
        printf("%s", i ? ", " : "");
        p_str(keys[i]);
        printf("=");
        p_cf(CFDictionaryGetValue(d, keys[i]));
    }
    printf("}");
    free(keys);
}

static void p_array(CFArrayRef a) {
    printf("[");
    for (CFIndex i = 0; i < CFArrayGetCount(a); i++) {
        if (i) printf(", ");
        p_cf(CFArrayGetValueAtIndex(a, i));
    }
    printf("]");
}

static void p_cf(CFTypeRef v) {
    if (!v) { printf("(null)"); return; }
    CFTypeID t = CFGetTypeID(v);
    if (t == CFStringGetTypeID()) p_str((CFStringRef)v);
    else if (t == CFBooleanGetTypeID()) printf("%s", CFBooleanGetValue((CFBooleanRef)v) ? "true" : "false");
    else if (t == CFNumberGetTypeID()) { long long x = 0; CFNumberGetValue((CFNumberRef)v, kCFNumberLongLongType, &x); printf("num:%lld", x); }
    else if (t == CFDataGetTypeID()) { printf("data:"); hex(CFDataGetBytePtr((CFDataRef)v), (size_t)CFDataGetLength((CFDataRef)v)); }
    else if (t == CFArrayGetTypeID()) p_array((CFArrayRef)v);
    else if (t == CFDictionaryGetTypeID()) p_dict((CFDictionaryRef)v);
    else printf("type:%lu", (unsigned long)t);
}

static CFMutableDictionaryRef mdict(void) {
    return CFDictionaryCreateMutable(kCFAllocatorDefault, 0, &kCFTypeDictionaryKeyCallBacks, &kCFTypeDictionaryValueCallBacks);
}

static void dump_policy(const char *label, SecPolicyRef p) {
    printf("%s=", label);
    if (!p) { printf("null\n"); return; }
    printf("ok typeid_eq=%d", CFGetTypeID(p) == SecPolicyGetTypeID());
    CSSM_OID oid = { 0, NULL };
    OSStatus rc = SecPolicyGetOID(p, &oid);
    printf(" oidrc=%d oid=", (int)rc);
    hex(oid.Data, oid.Length);
    printf(" oidstr="); p_str(SecPolicyGetOidString(p));
    printf(" name="); p_str(SecPolicyGetName(p));
    printf(" compat="); p_str(SecPolicyGetCompatibilityOidString(p));
    printf(" props=");
    CFDictionaryRef d = SecPolicyCopyProperties(p);
    p_dict(d);
    if (d) CFRelease(d);
    printf("\n");
}

static unsigned oid_der(const char *s, unsigned char *out) {
    char *end = NULL;
    unsigned long a = strtoul(s, &end, 10);
    if (end == s || *end != '.') return 0;
    unsigned long b = strtoul(end + 1, &end, 10);
    unsigned n = 0;
    out[n++] = (unsigned char)(a * 40 + b);
    while (*end == '.') {
        unsigned long v = strtoul(end + 1, &end, 10);
        unsigned char tmp[8];
        int k = 0;
        do { tmp[k++] = (unsigned char)(v & 0x7f); v >>= 7; } while (v && k < 8);
        while (k-- > 0) out[n++] = (unsigned char)(tmp[k] | (k ? 0x80 : 0));
    }
    return n;
}

static void t_create_combos(void) {
    CFStringRef oid = kSecPolicyAppleSSL;
    CFStringRef nm = CFSTR("sslServer");
    CFMutableDictionaryRef d = mdict();
    struct { const char *label; CFStringRef o; CFStringRef n; CFDictionaryRef p; } cs[] = {
        { "null,null,null", NULL, NULL, NULL },
        { "oid,null,null", oid, NULL, NULL },
        { "null,name,null", NULL, nm, NULL },
        { "null,null,opts", NULL, NULL, d },
        { "oid,name,null", oid, nm, NULL },
        { "oid,null,opts", oid, NULL, d },
        { "oid,name,opts", oid, nm, d },
    };
    for (size_t i = 0; i < sizeof cs / sizeof cs[0]; i++) dump_policy(cs[i].label, SecPolicyCreate(cs[i].o, cs[i].n, cs[i].p));
    CFRelease(d);
}

static void t_identity(void) {
    CFMutableDictionaryRef da = mdict(), db = mdict();
    CFDictionarySetValue(da, CFSTR("k"), CFSTR("v"));
    CFDictionarySetValue(db, CFSTR("k"), CFSTR("v"));
    SecPolicyRef p1 = SecPolicyCreate(kSecPolicyAppleSSL, CFSTR("sslServer"), da);
    SecPolicyRef p2 = SecPolicyCreate(kSecPolicyAppleSSL, CFSTR("sslServer"), db);
    SecPolicyRef p3 = SecPolicyCreate(kSecPolicyAppleSSL, NULL, da);
    SecPolicyRef p4 = SecPolicyCreate(kSecPolicyAppleSSL, CFSTR("sslClient"), da);
    printf("equal.same=%d %d hash.same=%d %d\n",
        (int)CFEqual(p1, p2), (int)CFEqual(p2, p1), (int)(CFHash(p1) == CFHash(p2)), (int)(CFHash(p1) == CFHash(p1)));
    printf("equal.namenull=%d %d\n", (int)CFEqual(p1, p3), (int)CFEqual(p3, p1));
    printf("equal.namediff=%d %d\n", (int)CFEqual(p1, p4), (int)CFEqual(p4, p1));
    CFRelease(p1); CFRelease(p2); CFRelease(p3); CFRelease(p4);
    CFRelease(da); CFRelease(db);
}

static void t_options(void) {
    CFMutableDictionaryRef d = mdict();
    CFDictionarySetValue(d, CFSTR("SSLHostname"), CFSTR("first.example"));
    SecPolicyRef p = SecPolicyCreate(kSecPolicyAppleSSL, CFSTR("sslServer"), d);
    CFDictionarySetValue(d, CFSTR("SSLHostname"), CFSTR("second.example"));
    printf("opts.after_external_mutate=");
    CFDictionaryRef props = SecPolicyCopyProperties(p);
    p_dict(props);
    if (props) CFRelease(props);
    printf("\n");
    SecPolicySetOptionsValue(p, CFSTR("Email"), CFSTR("third@example"));
    printf("opts.after_set=");
    props = SecPolicyCopyProperties(p);
    p_dict(props);
    if (props) CFRelease(props);
    printf("\n");
    CFRelease(d);
    printf("opts.after_input_release=");
    props = SecPolicyCopyProperties(p);
    p_dict(props);
    if (props) CFRelease(props);
    printf("\n");
    SecPolicySetSSLHostname(p, CFSTR("host.example"));
    printf("sethost=");
    props = SecPolicyCopyProperties(p);
    p_dict(props);
    if (props) CFRelease(props);
    CSSM_DATA v = { 0, NULL };
    OSStatus rc = SecPolicyGetValue(p, &v);
    printf(" sethost.getvalue rc=%d len=%u data=", (int)rc, (unsigned)v.Length);
    hex(v.Data, v.Length);
    printf("\n");
    SecPolicySetSSLHostname(p, NULL);
    printf("sethost.null=");
    props = SecPolicyCopyProperties(p);
    p_dict(props);
    if (props) CFRelease(props);
    printf("\n");
    CFRelease(p);
}

static void t_props(void) {
    SecPolicyRef ps[8];
    int n = 0;
    ps[n++] = SecPolicyCreateBasicX509();
    ps[n++] = SecPolicyCreateSSL(true, CFSTR("example.com"));
    ps[n++] = SecPolicyCreateSSL(false, NULL);
    ps[n++] = SecPolicyCreateSSL(true, NULL);
    ps[n++] = SecPolicyCreateRevocation(0);
    ps[n++] = SecPolicyCreateRevocation(1 | 2 | 4);
    CFMutableDictionaryRef d = mdict();
    CFDictionarySetValue(d, kSecPolicyName, CFSTR("named.example"));
    CFDictionarySetValue(d, kSecPolicyClient, kCFBooleanTrue);
    ps[n++] = SecPolicyCreate(kSecPolicyAppleSSL, CFSTR("sslServer"), d);
    ps[n++] = SecPolicyCreate(kSecPolicyAppleX509Basic, CFSTR("basicX509"), d);
    const char *labels[] = { "props.x509", "props.sslserver", "props.sslclient", "props.sslserver.noname", "props.rev0", "props.rev7", "props.create.ssl.named", "props.create.x509.named" };
    for (int i = 0; i < n; i++) dump_policy(labels[i], ps[i]);
    for (int i = 0; i < n; i++) if (ps[i]) CFRelease(ps[i]);
    CFRelease(d);
}

static void t_oidmap(void) {
    unsigned char buf[64];
    char s[64];
    for (int a = 0; a <= 80; a++) {
        snprintf(s, sizeof s, "1.2.840.113635.100.1.%d", a);
        CSSM_OID o = { oid_der(s, buf), buf };
        CFStringRef r = SecPolicyGetStringForOID(&o);
        printf("oidmap.%d=", a);
        p_str(r);
        printf("\n");
    }
    static const char *extra[] = { "1.2.840.113635.100.1.21.1", "1.2.840.113635.100.1.21.2", "1.2.840.113549.1.1.1", "2.5.29.15", "1.2.3.4" };
    for (size_t i = 0; i < sizeof extra / sizeof extra[0]; i++) {
        CSSM_OID o = { oid_der(extra[i], buf), buf };
        CFStringRef r = SecPolicyGetStringForOID(&o);
        printf("oidmap.%s=", extra[i]);
        p_str(r);
        printf("\n");
    }
    printf("oidmap.null=");
    p_str(SecPolicyGetStringForOID(NULL));
    printf("\n");
}

static void t_misc(void) {
    printf("props.null=");
    p_dict(SecPolicyCopyProperties(NULL));
    printf("\n");
    printf("gets.oid.null=%d\n", (int)SecPolicyGetOID(NULL, NULL));
    CSSM_OID o = { 0, NULL };
    printf("gets.oid.nulloid=%d len=%u\n", (int)SecPolicyGetOID(NULL, &o), (unsigned)o.Length);
    printf("typeid.eq=%d\n", (int)(SecPolicyGetTypeID() == SecPolicyGetTypeID()));
    SecPolicyRef p = SecPolicyCreateSSL(true, CFSTR("h"));
    printf("equal.ssl.same=%d\n", (int)CFEqual(p, p));
    CFStringRef c = SecPolicyGetCompatibilityOidString(p);
    printf("compat.sslserver="); p_str(c); printf("\n");
    SecPolicyRef q = SecPolicyCreateSSL(false, NULL);
    c = SecPolicyGetCompatibilityOidString(q);
    printf("compat.sslclient="); p_str(c); printf("\n");
    SecPolicyRef x = SecPolicyCreateBasicX509();
    c = SecPolicyGetCompatibilityOidString(x);
    printf("compat.x509="); p_str(c); printf("\n");
    SecPolicyRef r = SecPolicyCreateRevocation(3);
    c = SecPolicyGetCompatibilityOidString(r);
    printf("compat.rev="); p_str(c); printf("\n");
    CFRelease(p); CFRelease(q); CFRelease(x); CFRelease(r);
    SecPolicyRef g = SecPolicyCreate(CFSTR("1.2.3.4.5"), NULL, mdict());
    printf("generic.bogus.oidstr="); p_str(SecPolicyGetOidString(g));
    CSSM_OID go = { 0, NULL };
    printf(" generic.bogus.oidrc=%d len=%u", (int)SecPolicyGetOID(g, &go), (unsigned)go.Length);
    CFStringRef gc = SecPolicyGetCompatibilityOidString(g);
    printf(" compat="); p_str(gc);
    printf("\n");
    SecPolicySetSSLHostname(g, CFSTR("g.example"));
    CFDictionaryRef gp = SecPolicyCopyProperties(g);
    printf("generic.bogus.sethost="); p_dict(gp);
    printf("\n");
    if (gp) CFRelease(gp);
    CFRelease(g);
    SecPolicyRef g2 = SecPolicyCreate(CFSTR("1.2.840.113635.100.1.3.9"), CFSTR("sslClient"), mdict());
    printf("generic.suffix.compat="); p_str(SecPolicyGetCompatibilityOidString(g2));
    printf(" props="); gp = SecPolicyCopyProperties(g2); p_dict(gp); if (gp) CFRelease(gp);
    printf("\n");
    CFRelease(g2);
    SecPolicyRef g4 = SecPolicyCreate(kSecPolicyAppleX509Basic, NULL, mdict());
    SecPolicySetOptionsValue(g4, CFSTR("SSLHostname"), CFSTR("x.example"));
    printf("x509.withhost.props="); gp = SecPolicyCopyProperties(g4); p_dict(gp); if (gp) CFRelease(gp);
    printf("\n");
    CFRelease(g4);
    SecPolicyRef g5 = SecPolicyCreate(kSecPolicyAppleX509Basic, NULL, mdict());
    CFMutableArrayRef emails = CFArrayCreateMutable(kCFAllocatorDefault, 0, &kCFTypeArrayCallBacks);
    CFArrayAppendValue(emails, CFSTR("a@b.example"));
    CFArrayAppendValue(emails, CFSTR("c@d.example"));
    SecPolicySetOptionsValue(g5, CFSTR("Email"), emails);
    SecPolicySetOptionsValue(g5, CFSTR("EAPTrustedServerNames"), CFSTR("eap.example"));
    printf("multi.props="); gp = SecPolicyCopyProperties(g5); p_dict(gp); if (gp) CFRelease(gp);
    CSSM_DATA mv = { 0, NULL };
    OSStatus mrc = SecPolicyGetValue(g5, &mv);
    printf(" multi.getvalue rc=%d len=%u data=", (int)mrc, (unsigned)mv.Length); hex(mv.Data, mv.Length);
    printf("\n");
    CFRelease(emails);
    CFRelease(g5);
    printf("getvalue.null=%d\n", (int)SecPolicyGetValue(NULL, NULL));
    SecPolicyRef bx = SecPolicyCreateBasicX509();
    CSSM_DATA bv = { 123, (uint8_t *)"x" };
    OSStatus brc = SecPolicyGetValue(bx, &bv);
    printf("getvalue.basic rc=%d len=%u data=%p\n", (int)brc, (unsigned)bv.Length, (void *)bv.Data);
    CFRelease(bx);
    SecPolicyRef gn = SecPolicyCreate(CFSTR("1.2.840.113635.100.1.2"), NULL, mdict());
    CSSM_DATA gv = { 0, NULL };
    printf("getvalue.generic.noname rc=%d len=%u\n", (int)SecPolicyGetValue(gn, &gv), (unsigned)gv.Length);
    CFRelease(gn);
    const char *privnames[] = { "sslServer", "sslClient", "basicX509", "revocation", "SMIME", "eapServer" };
    for (size_t i = 0; i < sizeof privnames / sizeof privnames[0]; i++) {
        CFStringRef o = CFStringCreateWithCString(kCFAllocatorDefault, privnames[i], kCFStringEncodingUTF8);
        SecPolicyRef pp = SecPolicyCreate(o, NULL, mdict());
        CSSM_OID po = { 0, NULL };
        OSStatus prc = SecPolicyGetOID(pp, &po);
        printf("privoid.%s rc=%d len=%u oid=", privnames[i], (int)prc, (unsigned)po.Length);
        hex(po.Data, po.Length);
        printf("\n");
        CFRelease(pp);
        CFRelease(o);
    }
}

static void t_checks(void) {
#define X(n) do { extern CFStringRef kSecPolicyCheck##n; printf("check.%s=", #n); p_str(kSecPolicyCheck##n); printf("\n"); } while (0);
    B68_CHECKS(X)
#undef X
}

int main(int argc, char **argv) { sec_test_disable_ui();
    setvbuf(stdout, NULL, _IONBF, 0);
    const char *one = argc > 1 ? argv[1] : "all";
    int doall = !strcmp(one, "all");
    if (doall || !strcmp(one, "create")) t_create_combos();
    if (doall || !strcmp(one, "identity")) t_identity();
    if (doall || !strcmp(one, "options")) t_options();
    if (doall || !strcmp(one, "props")) t_props();
    if (doall || !strcmp(one, "oidmap")) t_oidmap();
    if (doall || !strcmp(one, "misc")) t_misc();
    if (doall || !strcmp(one, "checks")) t_checks();
    return 0;
}
