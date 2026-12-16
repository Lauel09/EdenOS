// SPDX-License-Identifier: MPL-2.0
#include <Security/Security.h>
#include "sec_test_isolate.h"
#include <CoreFoundation/CoreFoundation.h>
#if !defined(EDEN_BUILD)
#include <Security/SecImportExport.h>
#include <Security/SecureTransport.h>
#include <Security/cssmapi.h>
#include <Security/cssmapple.h>
#endif
#include <stdio.h>
#include <string.h>
#include "B57-certs.h"

static void pr(const char *tag, int r) { printf("%s rc=%d\n", tag, r); }

static unsigned fnv(const unsigned char *p, size_t n) {
    unsigned h = 2166136261u;
    for (size_t i = 0; i < n; i++) { h ^= p[i]; h *= 16777619u; }
    return h;
}
static void pdump(const char *tag, CFDataRef d) {
    if (!d) { printf("%s null\n", tag); return; }
    printf("%s len=%ld fnv=%08x\n", tag, (long)CFDataGetLength(d), fnv(CFDataGetBytePtr(d), (size_t)CFDataGetLength(d)));
}

static const CSSM_VERSION gVer = {2, 0};
static const CSSM_GUID gCaller = {0xFADE, 0, 0, {1, 2, 3, 4, 5, 6, 7, 0}};
static const CSSM_GUID gBogus = {0x1111, 0x2222, 0x3333, {9, 9, 9, 9, 9, 9, 9, 9}};
static CSSM_PVC_MODE gPvc = CSSM_PVC_NONE;
static CSSM_MEMORY_FUNCS gMem;

static void sec_cssm(void) {
    CSSM_MODULE_HANDLE h = 0, hdl = 0, hcl = 0, htp = 0;
    pr("init", CSSM_Init(&gVer, CSSM_PRIVILEGE_SCOPE_NONE, &gCaller, CSSM_KEY_HIERARCHY_NONE, &gPvc, NULL));
    pr("init2", CSSM_Init(&gVer, CSSM_PRIVILEGE_SCOPE_NONE, &gCaller, CSSM_KEY_HIERARCHY_NONE, &gPvc, NULL));
    pr("init.nullver", CSSM_Init(NULL, CSSM_PRIVILEGE_SCOPE_NONE, &gCaller, CSSM_KEY_HIERARCHY_NONE, &gPvc, NULL));
    pr("init.nullguid", CSSM_Init(&gVer, CSSM_PRIVILEGE_SCOPE_NONE, NULL, CSSM_KEY_HIERARCHY_NONE, &gPvc, NULL));
    pr("init.nullpvc", CSSM_Init(&gVer, CSSM_PRIVILEGE_SCOPE_NONE, &gCaller, CSSM_KEY_HIERARCHY_NONE, NULL, NULL));
    CSSM_PRIVILEGE p = 12345;
    pr("getpriv", CSSM_GetPrivilege(&p));
    printf("getpriv.value=%llu\n", (unsigned long long)p);
    pr("getpriv.null", CSSM_GetPrivilege(NULL));
    pr("setpriv5", CSSM_SetPrivilege(5));
    p = 0;
    pr("getpriv2", CSSM_GetPrivilege(&p));
    printf("getpriv2.value=%llu\n", (unsigned long long)p);
    pr("load.null", CSSM_ModuleLoad(NULL, CSSM_KEY_HIERARCHY_NONE, NULL, NULL));
    memset(&gMem, 0, sizeof gMem);
    pr("attach.noload", CSSM_ModuleAttach(&gGuidAppleCSP, &gVer, &gMem, 0, CSSM_SERVICE_CSP, 0, CSSM_KEY_HIERARCHY_NONE, NULL, 0, NULL, &h));
    printf("attach.noload.h=%d\n", h != 0);
    pr("load.csp", CSSM_ModuleLoad(&gGuidAppleCSP, CSSM_KEY_HIERARCHY_NONE, NULL, NULL));
    pr("load.csp2", CSSM_ModuleLoad(&gGuidAppleCSP, CSSM_KEY_HIERARCHY_NONE, NULL, NULL));
    pr("load.filedl", CSSM_ModuleLoad(&gGuidAppleFileDL, CSSM_KEY_HIERARCHY_NONE, NULL, NULL));
    pr("load.x509cl", CSSM_ModuleLoad(&gGuidAppleX509CL, CSSM_KEY_HIERARCHY_NONE, NULL, NULL));
    pr("load.x509tp", CSSM_ModuleLoad(&gGuidAppleX509TP, CSSM_KEY_HIERARCHY_NONE, NULL, NULL));
    pr("load.bogus", CSSM_ModuleLoad(&gBogus, CSSM_KEY_HIERARCHY_NONE, NULL, NULL));
    pr("attach.csp", CSSM_ModuleAttach(&gGuidAppleCSP, &gVer, &gMem, 0, CSSM_SERVICE_CSP, 0, CSSM_KEY_HIERARCHY_NONE, NULL, 0, NULL, &h));
    printf("attach.csp.h=%d\n", h != 0);
    hdl = 0;
    pr("attach.csp.dl", CSSM_ModuleAttach(&gGuidAppleCSP, &gVer, &gMem, 0, CSSM_SERVICE_DL, 0, CSSM_KEY_HIERARCHY_NONE, NULL, 0, NULL, &hdl));
    printf("attach.csp.dl.h=%d\n", hdl != 0);
    hdl = 0;
    pr("attach.csp.nullmem", CSSM_ModuleAttach(&gGuidAppleCSP, &gVer, NULL, 0, CSSM_SERVICE_CSP, 0, CSSM_KEY_HIERARCHY_NONE, NULL, 0, NULL, &hdl));
    printf("attach.csp.nullmem.h=%d\n", hdl != 0);
    pr("attach.bogus", CSSM_ModuleAttach(&gBogus, &gVer, &gMem, 0, CSSM_SERVICE_CSP, 0, CSSM_KEY_HIERARCHY_NONE, NULL, 0, NULL, &hdl));
    CSSM_API_MEMORY_FUNCS mf;
    memset(&mf, 0xff, sizeof mf);
    pr("memfuncs", CSSM_GetAPIMemoryFunctions(h, &mf));
    printf("memfuncs.ptr=%d %d %d %d %d\n", mf.malloc_func != NULL, mf.free_func != NULL, mf.realloc_func != NULL, mf.calloc_func != NULL, mf.AllocRef != NULL);
    CSSM_GUID g;
    memset(&g, 0, sizeof g);
    pr("guidfrom", CSSM_GetModuleGUIDFromHandle(h, &g));
    printf("guidfrom.eq_csp=%d\n", memcmp(&g, &gGuidAppleCSP, sizeof g) == 0);
    CSSM_SUBSERVICE_UID su;
    memset(&su, 0, sizeof su);
    pr("subuid", CSSM_GetSubserviceUIDFromHandle(h, &su));
    printf("subuid.eq=%d type=%u id=%u ver=%u.%u\n", memcmp(&su.Guid, &gGuidAppleCSP, sizeof su.Guid) == 0, (unsigned)su.SubserviceType, (unsigned)su.SubserviceId, (unsigned)su.Version.Major, (unsigned)su.Version.Minor);
    uint32_t n = 77;
    pr("listmm", CSSM_ListAttachedModuleManagers(&n, NULL));
    printf("listmm.n=%u\n", (unsigned)n);
    pr("detach", CSSM_ModuleDetach(h));
    pr("detach2", CSSM_ModuleDetach(h));
    pr("invalid.detach0", CSSM_ModuleDetach(0));
    pr("invalid.guidfrom0", CSSM_GetModuleGUIDFromHandle(0, &g));
    pr("invalid.subuid0", CSSM_GetSubserviceUIDFromHandle(0, &su));
    pr("invalid.memfuncs0", CSSM_GetAPIMemoryFunctions(0, &mf));
    pr("null.guidfrom", CSSM_GetModuleGUIDFromHandle(0, NULL));
    pr("null.subuid", CSSM_GetSubserviceUIDFromHandle(0, NULL));
    pr("null.memfuncs", CSSM_GetAPIMemoryFunctions(0, NULL));
    pr("dl.attach", CSSM_ModuleAttach(&gGuidAppleFileDL, &gVer, &gMem, 0, CSSM_SERVICE_DL, 0, CSSM_KEY_HIERARCHY_NONE, NULL, 0, NULL, &hdl));
    printf("dl.h=%d\n", hdl != 0);
    memset(&su, 0, sizeof su);
    pr("dl.subuid", CSSM_GetSubserviceUIDFromHandle(hdl, &su));
    printf("dl.subuid.eq=%d type=%u id=%u\n", memcmp(&su.Guid, &gGuidAppleFileDL, sizeof su.Guid) == 0, (unsigned)su.SubserviceType, (unsigned)su.SubserviceId);
    pr("dl.detach", CSSM_ModuleDetach(hdl));
    pr("cl.attach", CSSM_ModuleAttach(&gGuidAppleX509CL, &gVer, &gMem, 0, CSSM_SERVICE_CL, 0, CSSM_KEY_HIERARCHY_NONE, NULL, 0, NULL, &hcl));
    printf("cl.h=%d\n", hcl != 0);
    memset(&su, 0, sizeof su);
    pr("cl.subuid", CSSM_GetSubserviceUIDFromHandle(hcl, &su));
    printf("cl.subuid.type=%u id=%u\n", (unsigned)su.SubserviceType, (unsigned)su.SubserviceId);
    pr("cl.detach", CSSM_ModuleDetach(hcl));
    pr("tp.attach", CSSM_ModuleAttach(&gGuidAppleX509TP, &gVer, &gMem, 0, CSSM_SERVICE_TP, 0, CSSM_KEY_HIERARCHY_NONE, NULL, 0, NULL, &htp));
    printf("tp.h=%d\n", htp != 0);
    memset(&su, 0, sizeof su);
    pr("tp.subuid", CSSM_GetSubserviceUIDFromHandle(htp, &su));
    printf("tp.subuid.type=%u id=%u\n", (unsigned)su.SubserviceType, (unsigned)su.SubserviceId);
    pr("tp.detach", CSSM_ModuleDetach(htp));
    pr("unload.csp", CSSM_ModuleUnload(&gGuidAppleCSP, NULL, NULL));
    pr("unload.csp2", CSSM_ModuleUnload(&gGuidAppleCSP, NULL, NULL));
    pr("unload.bogus", CSSM_ModuleUnload(&gBogus, NULL, NULL));
    pr("unload.filedl", CSSM_ModuleUnload(&gGuidAppleFileDL, NULL, NULL));
    pr("unload.x509cl", CSSM_ModuleUnload(&gGuidAppleX509CL, NULL, NULL));
    pr("unload.x509tp", CSSM_ModuleUnload(&gGuidAppleX509TP, NULL, NULL));
    pr("terminate", CSSM_Terminate());
    pr("terminate2", CSSM_Terminate());
    pr("init.after", CSSM_Init(&gVer, CSSM_PRIVILEGE_SCOPE_NONE, &gCaller, CSSM_KEY_HIERARCHY_NONE, &gPvc, NULL));
    pr("terminate3", CSSM_Terminate());
}

static void *pmalloc(CSSM_SIZE s, void *ref) { (void)ref; return malloc(s); }
static void pfree(void *p, void *ref) { (void)ref; free(p); }
static void *prealloc(void *p, CSSM_SIZE s, void *ref) { (void)ref; return realloc(p, s); }
static void *pcalloc(uint32_t n, CSSM_SIZE s, void *ref) { (void)ref; return calloc(n, s); }

static void sec_cssm2(void) {
    CSSM_MODULE_HANDLE h = 0, h2 = 0;
    CSSM_GUID g;
    memset(&g, 0, sizeof g);
    memset(&gMem, 0, sizeof gMem);
    pr("boot.init", CSSM_Init(&gVer, CSSM_PRIVILEGE_SCOPE_NONE, &gCaller, CSSM_KEY_HIERARCHY_NONE, &gPvc, NULL));
    printf("boot.pvc=%u\n", (unsigned)gPvc);
    pr("ref.load1", CSSM_ModuleLoad(&gGuidAppleX509TP, CSSM_KEY_HIERARCHY_NONE, NULL, NULL));
    pr("ref.load2", CSSM_ModuleLoad(&gGuidAppleX509TP, CSSM_KEY_HIERARCHY_NONE, NULL, NULL));
    pr("ref.unload1", CSSM_ModuleUnload(&gGuidAppleX509TP, NULL, NULL));
    pr("ref.unload2", CSSM_ModuleUnload(&gGuidAppleX509TP, NULL, NULL));
    pr("ref.unload3", CSSM_ModuleUnload(&gGuidAppleX509TP, NULL, NULL));
    pr("ref.load3", CSSM_ModuleLoad(&gGuidAppleCSP, CSSM_KEY_HIERARCHY_NONE, NULL, NULL));
    pr("ref.attach", CSSM_ModuleAttach(&gGuidAppleCSP, &gVer, &gMem, 0, CSSM_SERVICE_CSP, 0, CSSM_KEY_HIERARCHY_NONE, NULL, 0, NULL, &h));
    printf("ref.h=%d\n", h != 0);
    pr("ref.guidfrom.null", CSSM_GetModuleGUIDFromHandle(h, NULL));
    pr("ref.subuid.null", CSSM_GetSubserviceUIDFromHandle(h, NULL));
    pr("ref.memfuncs.null", CSSM_GetAPIMemoryFunctions(h, NULL));
    CSSM_MEMORY_FUNCS rm, mf;
    rm.malloc_func = pmalloc;
    rm.free_func = pfree;
    rm.realloc_func = prealloc;
    rm.calloc_func = pcalloc;
    rm.AllocRef = NULL;
    pr("ref.attach.mem", CSSM_ModuleAttach(&gGuidAppleCSP, &gVer, &rm, 0, CSSM_SERVICE_CSP, 0, CSSM_KEY_HIERARCHY_NONE, NULL, 0, NULL, &h2));
    printf("ref.attach.mem.h=%d\n", h2 != 0);
    memset(&mf, 0, sizeof mf);
    pr("ref.memfuncs.echo", CSSM_GetAPIMemoryFunctions(h2, &mf));
    printf("ref.memfuncs.eq=%d %d %d %d %d\n", mf.malloc_func == pmalloc, mf.free_func == pfree, mf.realloc_func == prealloc, mf.calloc_func == pcalloc, mf.AllocRef == NULL);
    pr("ref.detach", CSSM_ModuleDetach(h));
    pr("ref.detach2", CSSM_ModuleDetach(h2));
    pr("ref.unload4", CSSM_ModuleUnload(&gGuidAppleCSP, NULL, NULL));
    pr("ref.term1", CSSM_Terminate());
    pr("ref.term2", CSSM_Terminate());
    pr("ref.init2", CSSM_Init(&gVer, CSSM_PRIVILEGE_SCOPE_NONE, &gCaller, CSSM_KEY_HIERARCHY_NONE, &gPvc, NULL));
    pr("ref.load5", CSSM_ModuleLoad(&gGuidAppleCSP, CSSM_KEY_HIERARCHY_NONE, NULL, NULL));
    h = 0;
    pr("ref.attach3", CSSM_ModuleAttach(&gGuidAppleCSP, &gVer, &gMem, 0, CSSM_SERVICE_CSP, 0, CSSM_KEY_HIERARCHY_NONE, NULL, 0, NULL, &h));
    printf("ref.attach3.h=%d\n", h != 0);
    pr("ref.term.attached", CSSM_Terminate());
    pr("ref.detach3", CSSM_ModuleDetach(h));
    pr("ref.unload5", CSSM_ModuleUnload(&gGuidAppleCSP, NULL, NULL));
    pr("ref.term3", CSSM_Terminate());
}

static SecCertificateRef cert_ref(void) {
    CFDataRef d = CFDataCreate(NULL, kB57PkCertDer, sizeof kB57PkCertDer);
    SecCertificateRef c = SecCertificateCreateWithData(NULL, d);
    CFRelease(d);
    return c;
}

static void sec_kcexport(void) {
    SecCertificateRef c = cert_ref();
    printf("kce.cert_null=%d\n", c == NULL);
    if (!c) return;
    CFDataRef out = NULL;
    pr("kce.x509", (int)SecKeychainItemExport(c, kSecFormatX509Cert, 0, NULL, &out));
    pdump("kce.x509.data", out);
    if (out) CFRelease(out);
    out = NULL;
    pr("kce.pem", (int)SecKeychainItemExport(c, kSecFormatPEMSequence, kSecItemPemArmour, NULL, &out));
    if (out) {
        printf("kce.pem.text=<<%s>>\n", (const char *)CFDataGetBytePtr(out));
        SecExternalFormat fmt = kSecFormatUnknown;
        SecExternalItemType it = kSecItemTypeUnknown;
        CFArrayRef items = NULL;
        int st2 = (int)SecKeychainItemImport(out, NULL, &fmt, &it, 0, NULL, NULL, &items);
        printf("kci.pem rc=%d fmt=%u item=%u count=%ld\n", st2, fmt, it, items ? (long)CFArrayGetCount(items) : -1L);
        if (items) CFRelease(items);
        CFRelease(out);
    } else {
        printf("kce.pem.text=(null)\n");
    }
    out = NULL;
    pr("kce.pkcs7", (int)SecKeychainItemExport(c, kSecFormatPKCS7, 0, NULL, &out));
    pdump("kce.pkcs7.data", out);
    if (out) CFRelease(out);
    out = NULL;
    pr("kce.openssl", (int)SecKeychainItemExport(c, kSecFormatOpenSSL, 0, NULL, &out));
    pdump("kce.openssl.data", out);
    if (out) CFRelease(out);
    out = NULL;
    pr("kce.unknown", (int)SecKeychainItemExport(c, kSecFormatUnknown, 0, NULL, &out));
    pdump("kce.unknown.data", out);
    if (out) CFRelease(out);
    CFMutableArrayRef arr = CFArrayCreateMutable(NULL, 0, &kCFTypeArrayCallBacks);
    CFArrayAppendValue(arr, c);
    CFArrayAppendValue(arr, c);
    out = NULL;
    pr("kce.arr.pem", (int)SecKeychainItemExport(arr, kSecFormatPEMSequence, kSecItemPemArmour, NULL, &out));
    if (out) {
        const char *t = (const char *)CFDataGetBytePtr(out);
        int n = 0;
        for (const char *q = t; (q = strstr(q, "-----BEGIN")); q++) n++;
        printf("kce.arr.pem.blocks=%d fnv=%08x\n", n, fnv(CFDataGetBytePtr(out), (size_t)CFDataGetLength(out)));
        CFRelease(out);
    }
    CFRelease(arr);
    CFRelease(c);
}

static void sec_sslpeer(void) {
    SSLContextRef ctx = SSLCreateContext(NULL, kSSLClientSide, kSSLStreamType);
    printf("ssl.ctx_null=%d\n", ctx == NULL);
    if (!ctx) return;
    size_t n = 77;
    pr("ssl.peerlen.unset", (int)SSLCopyRequestedPeerNameLength(ctx, &n));
    printf("ssl.peerlen.unset.n=%zu\n", n);
    char ubuf[64];
    memset(ubuf, 0, sizeof ubuf);
    size_t ucap = sizeof ubuf;
    pr("ssl.peername.unset", (int)SSLCopyRequestedPeerName(ctx, ubuf, &ucap));
    printf("ssl.peername.unset='%s' cap=%zu\n", ubuf, ucap);
    pr("ssl.setpeer", (int)SSLSetPeerDomainName(ctx, "example.com", 11));
    n = 0;
    pr("ssl.peerlen.set", (int)SSLCopyRequestedPeerNameLength(ctx, &n));
    printf("ssl.peerlen.set.n=%zu\n", n);
    char buf[64];
    memset(buf, 0, sizeof buf);
    size_t cap = sizeof buf;
    pr("ssl.peername.set", (int)SSLCopyRequestedPeerName(ctx, buf, &cap));
    printf("ssl.peername.set='%s' cap=%zu\n", buf, cap);
    memset(buf, 0, sizeof buf);
    cap = 4;
    pr("ssl.peername.small", (int)SSLCopyRequestedPeerName(ctx, buf, &cap));
    printf("ssl.peername.small='%s' cap=%zu\n", buf, cap);
    CFRelease(ctx);
}

int main(int argc, char **argv) { sec_test_disable_ui();
    setvbuf(stdout, NULL, _IONBF, 0);
    const char *one = argc > 1 ? argv[1] : "all";
    if (!strcmp(one, "all") || !strcmp(one, "cssm")) sec_cssm();
    if (!strcmp(one, "cssm2")) sec_cssm2();
    if (!strcmp(one, "all") || !strcmp(one, "kcexport")) sec_kcexport();
    if (!strcmp(one, "all") || !strcmp(one, "sslpeer")) sec_sslpeer();
    return 0;
}
