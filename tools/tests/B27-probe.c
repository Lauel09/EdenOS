/* SPDX-License-Identifier: MPL-2.0 */
/* B27 differential probe: code-signature introspection (SecCode/SecStaticCode/
   SecRequirement/SecTask). Same binary runs on host and guest; fixture dir is
   argv[1] (default /usr/local/share/B27). Deterministic output. */
#include <CoreFoundation/CoreFoundation.h>
#include <Security/Security.h>
#include "sec_test_isolate.h"
#include <mach/mach.h>
#include <mach-o/dyld.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
#if __has_include(<libproc.h>)
#include <libproc.h>
#else
#include <apple/libproc.h>
#endif

/* symbols exported by Security.framework but not in public headers */
OSStatus SecCodeCopyHost(SecCodeRef guest, SecCSFlags flags, SecCodeRef *host);
OSStatus SecCodeCreateWithPID(pid_t pid, SecCSFlags flags, SecCodeRef *code);
OSStatus SecCodeCreateWithAuditToken(audit_token_t token, SecCSFlags flags, SecCodeRef *code);
OSStatus SecCodeGetStatus(SecCodeRef code, SecCSFlags flags, uint32_t *status);
CFStringRef SecTaskCopyTeamIdentifier(SecTaskRef task, CFErrorRef *error);

static char gbuf[4][8192];
static int grot;
static const char *S(CFStringRef s) {
    if (!s) return "(null)";
    char *b = gbuf[grot++ & 3];
    b[0] = 0;
    if (!CFStringGetCString(s, b, sizeof gbuf[0], kCFStringEncodingUTF8)) return "(unconvertible)";
    return b;
}
static void hexout(const char *label, CFDataRef d) {
    if (!d) { printf("%s=(null)\n", label); return; }
    printf("%s.len=%ld ", label, (long)CFDataGetLength(d));
    const uint8_t *p = CFDataGetBytePtr(d);
    CFIndex n = CFDataGetLength(d);
    printf("hex=");
    for (CFIndex i = 0; i < n; i++) printf("%02x", p[i]);
    printf("\n");
}
static int64_t num(CFNumberRef n) {
    int64_t v = 0;
    if (!n) return 0;
    CFNumberGetValue(n, kCFNumberSInt64Type, &v);
    return v;
}
static void valstr(const char *label, CFTypeRef v) {
    if (!v) { printf("%s=(null)\n", label); return; }
    CFTypeID t = CFGetTypeID(v);
    if (t == CFStringGetTypeID()) printf("%s=%s\n", label, S((CFStringRef)v));
    else if (t == CFNumberGetTypeID()) printf("%s.num=%lld\n", label, (long long)num((CFNumberRef)v));
    else if (t == CFBooleanGetTypeID()) printf("%s.bool=%d\n", label, CFBooleanGetValue((CFBooleanRef)v));
    else if (t == CFDataGetTypeID()) hexout(label, (CFDataRef)v);
    else if (t == CFArrayGetTypeID()) {
        CFIndex n = CFArrayGetCount((CFArrayRef)v);
        printf("%s.array=%ld :", label, (long)n);
        for (CFIndex i = 0; i < n; i++) {
            CFTypeRef e = CFArrayGetValueAtIndex((CFArrayRef)v, i);
            if (e && CFGetTypeID(e) == CFStringGetTypeID()) printf(" %s", S((CFStringRef)e));
            else if (e && CFGetTypeID(e) == CFNumberGetTypeID()) printf(" %lld", (long long)num((CFNumberRef)e));
            else if (e && CFGetTypeID(e) == CFDataGetTypeID()) {
                const uint8_t *p = CFDataGetBytePtr((CFDataRef)e);
                printf(" [");
                for (CFIndex j = 0; j < CFDataGetLength((CFDataRef)e); j++) printf("%02x", p[j]);
                printf("]");
            } else if (e && CFGetTypeID(e) == CFURLGetTypeID()) { CFStringRef us = CFURLCopyLastPathComponent((CFURLRef)e); printf(" [url:%s]", S(us)); if (us) CFRelease(us); }
            else if (e && CFGetTypeID(e) == SecCertificateGetTypeID()) printf(" [cert:%s]", S(SecCertificateCopySubjectSummary((SecCertificateRef)e)));
            else if (e && CFGetTypeID(e) == SecRequirementGetTypeID()) {
                CFStringRef rs = NULL;
                SecRequirementCopyString((SecRequirementRef)e, 0, &rs);
                printf(" [req:%s]", S(rs));
                if (rs) CFRelease(rs);
            } else printf(" [other]");
        }
        printf("\n");
    } else if (t == CFDictionaryGetTypeID()) {
        CFIndex n = CFDictionaryGetCount((CFDictionaryRef)v);
        printf("%s.dict=%ld\n", label, (long)n);
        const void *ks[64];
        CFDictionaryGetKeysAndValues((CFDictionaryRef)v, ks, NULL);
        char saved[64][256];
        const void *skeys[64];
        for (CFIndex i = 0; i < n && i < 64; i++) {
            skeys[i] = ks[i];
            if (ks[i] && CFGetTypeID(ks[i]) == CFStringGetTypeID()) snprintf(saved[i], sizeof saved[i], "%s", S((CFStringRef)ks[i]));
            else if (ks[i] && CFGetTypeID(ks[i]) == CFNumberGetTypeID()) snprintf(saved[i], sizeof saved[i], "num%lld", (long long)num((CFNumberRef)ks[i]));
            else snprintf(saved[i], sizeof saved[i], "other");
        }
        for (CFIndex i = 1; i < n && i < 64; i++) {
            char tmp[256]; const void *tk = skeys[i];
            snprintf(tmp, sizeof tmp, "%s", saved[i]);
            int j = (int)i - 1;
            while (j >= 0 && strcmp(saved[j], tmp) > 0) { snprintf(saved[j + 1], sizeof saved[j + 1], "%s", saved[j]); skeys[j + 1] = skeys[j]; j--; }
            snprintf(saved[j + 1], sizeof saved[j + 1], "%s", tmp); skeys[j + 1] = tk;
        }
        for (CFIndex i = 0; i < n && i < 64; i++) {
            CFTypeRef e = CFDictionaryGetValue((CFDictionaryRef)v, skeys[i]);
            char lab[512];
            snprintf(lab, sizeof lab, "%s.%s", label, saved[i]);
            if (strcmp(saved[i], "status") == 0 && e) printf("%s.status.present=%d\n", label, e != NULL);
            else valstr(lab, e);
        }
    } else if (t == CFURLGetTypeID()) {
        CFStringRef s = CFURLCopyLastPathComponent((CFURLRef)v);
        printf("%s.url=%s\n", label, S(s));
        if (s) CFRelease(s);
    } else if (t == CFDateGetTypeID()) printf("%s.date=%.0f\n", label, CFDateGetAbsoluteTime((CFDateRef)v));
    else if (t == SecTrustGetTypeID()) printf("%s.trust=1\n", label);
    else if (t == SecRequirementGetTypeID()) {
        CFStringRef rs = NULL;
        int st = (int)SecRequirementCopyString((SecRequirementRef)v, 0, &rs);
        printf("%s.req=%d %s\n", label, st, S(rs));
        if (rs) CFRelease(rs);
    } else printf("%s.other.type=%lu\n", label, (unsigned long)t);
}

static audit_token_t self_token(void) {
    audit_token_t tok;
    memset(&tok, 0, sizeof tok);
    mach_port_t port = MACH_PORT_NULL;
    if (mach_port_allocate(mach_task_self(), MACH_PORT_RIGHT_RECEIVE, &port) == KERN_SUCCESS) {
        mach_port_insert_right(mach_task_self(), port, port, MACH_MSG_TYPE_MAKE_SEND);
        mach_msg_header_t h;
        memset(&h, 0, sizeof h);
        h.msgh_bits = MACH_MSGH_BITS(MACH_MSG_TYPE_MAKE_SEND_ONCE, MACH_MSG_TYPE_MAKE_SEND);
        h.msgh_local_port = port;
        h.msgh_remote_port = port;
        h.msgh_size = sizeof h;
        h.msgh_id = 4242;
        if (mach_msg(&h, MACH_SEND_MSG, sizeof h, 0, MACH_PORT_NULL, MACH_MSG_TIMEOUT_NONE, MACH_PORT_NULL) == KERN_SUCCESS) {
            struct { mach_msg_header_t h; mach_msg_audit_trailer_t tr; } r;
            memset(&r, 0, sizeof r);
            kern_return_t kr = mach_msg(&r.h, MACH_RCV_MSG | MACH_RCV_TRAILER_TYPE(MACH_RCV_TRAILER_AUDIT) | MACH_RCV_TRAILER_ELEMENTS(MACH_RCV_TRAILER_AUDIT), 0, sizeof r, port, MACH_MSG_TIMEOUT_NONE, MACH_PORT_NULL);
            if (kr == KERN_SUCCESS && r.h.msgh_id == 4242) tok = r.tr.msgh_audit;
        }
        mach_port_destroy(mach_task_self(), port);
    }
    if (tok.val[5] != (unsigned int)getpid()) {
        memset(&tok, 0, sizeof tok);
        tok.val[5] = (unsigned int)getpid();
    }
    return tok;
}

static const char *gdir = "/usr/local/share/B27";

static CFURLRef url_for(const char *name) {
    char path[1024];
    snprintf(path, sizeof path, "%s/%s", gdir, name);
    return CFURLCreateFromFileSystemRepresentation(NULL, (const UInt8 *)path, (CFIndex)strlen(path), false);
}

static void print_info(const char *tag, CFDictionaryRef info) {
    if (!info) { printf("%s.info=(null)\n", tag); return; }
    printf("%s.info.count=%ld\n", tag, (long)CFDictionaryGetCount(info));
    valstr(tag, (CFTypeRef)info);
}

static void fixture(const char *name) {
    char tag[128];
    snprintf(tag, sizeof tag, "fx.%s", name);
    CFURLRef u = url_for(name);
    SecStaticCodeRef sc = NULL;
    int st = (int)SecStaticCodeCreateWithPath(u, 0, &sc);
    printf("%s.create=%d has=%d\n", tag, st, sc != NULL);
    if (!sc) { if (u) CFRelease(u); return; }
    CFURLRef p = NULL;
    st = (int)SecCodeCopyPath(sc, 0, &p);
    printf("%s.path=%d ", tag, st);
    valstr("path", (CFTypeRef)p);
    if (p) CFRelease(p);
    static const struct { const char *n; uint32_t f; } flagsets[] = {
        { "none", 0 }, { "signing", kSecCSSigningInformation },
        { "req", kSecCSRequirementInformation }, { "dyn", kSecCSDynamicInformation },
        { "content", kSecCSContentInformation }, { "all", 0x1f },
    };
    for (size_t i = 0; i < sizeof flagsets / sizeof flagsets[0]; i++) {
        CFDictionaryRef info = NULL;
        int ist = (int)SecCodeCopySigningInformation(sc, flagsets[i].f, &info);
        printf("%s.info.%s=%d\n", tag, flagsets[i].n, ist);
        if (!ist && info) {
            char itag[160];
            snprintf(itag, sizeof itag, "%s.info.%s", tag, flagsets[i].n);
            print_info(itag, info);
            CFRelease(info);
        }
    }
    printf("%s.valid=%d\n", tag, (int)SecStaticCodeCheckValidity(sc, 0, NULL));
    printf("%s.valid.basic=%d\n", tag, (int)SecStaticCodeCheckValidity(sc, 0x3, NULL));
    printf("%s.valid.allarch=%d\n", tag, (int)SecStaticCodeCheckValidity(sc, 0x1, NULL));
    CFErrorRef err = NULL;
    int vst = (int)SecStaticCodeCheckValidityWithErrors(sc, 0, NULL, &err);
    printf("%s.validerr=%d err=%ld\n", tag, vst, err ? (long)CFErrorGetCode(err) : 0L);
    if (err) CFRelease(err);
    SecRequirementRef dr = NULL;
    st = (int)SecCodeCopyDesignatedRequirement(sc, 0, &dr);
    printf("%s.dr=%d has=%d\n", tag, st, dr != NULL);
    if (dr) {
        CFStringRef s = NULL;
        printf("%s.dr.string=%d %s\n", tag, (int)SecRequirementCopyString(dr, 0, &s), S(s));
        if (s) CFRelease(s);
        CFDataRef d = NULL;
        st = (int)SecRequirementCopyData(dr, 0, &d);
        char lab[160];
        snprintf(lab, sizeof lab, "%s.dr.data", tag);
        printf("%s.dr.copyst=%d\n", tag, st);
        hexout(lab, d);
        if (d) {
            SecRequirementRef r2 = NULL;
            int st2 = (int)SecRequirementCreateWithData(d, 0, &r2);
            printf("%s.dr.rt=%d\n", tag, st2);
            if (r2) {
                CFStringRef s2 = NULL;
                printf("%s.dr.rt.string=%d %s\n", tag, (int)SecRequirementCopyString(r2, 0, &s2), S(s2));
                if (s2) CFRelease(s2);
                CFRelease(r2);
            }
            CFRelease(d);
        }
        CFRelease(dr);
    }
    CFRelease(sc);
    if (u) CFRelease(u);
}

static void req_case(const char *label, const char *text) {
    CFStringRef t = CFStringCreateWithCString(NULL, text, kCFStringEncodingUTF8);
    SecRequirementRef r = NULL;
    CFErrorRef err = NULL;
    int st = (int)SecRequirementCreateWithStringAndErrors(t, 0, &err, &r);
    printf("req.%s=%d has=%d err=%ld\n", label, st, r != NULL, err ? (long)CFErrorGetCode(err) : 0L);
    if (err) {
        CFDictionaryRef ui = CFErrorCopyUserInfo(err);
        if (ui) {
            CFTypeRef v = CFDictionaryGetValue(ui, CFSTR("kSecCFErrorRequirementSyntax"));
            if (!v) v = CFDictionaryGetValue(ui, CFSTR("RequirementSyntax"));
            printf("req.%s.errinfo=%s\n", label, v ? S((CFStringRef)v) : "(none)");
            CFRelease(ui);
        }
        CFRelease(err);
    }
    if (r) {
        CFStringRef s = NULL;
        printf("req.%s.string=%d %s\n", label, (int)SecRequirementCopyString(r, 0, &s), S(s));
        if (s) CFRelease(s);
        CFDataRef d = NULL;
        st = (int)SecRequirementCopyData(r, 0, &d);
        char lab[128];
        snprintf(lab, sizeof lab, "req.%s.data", label);
        printf("req.%s.copyst=%d\n", label, st);
        hexout(lab, d);
        if (d) {
            SecRequirementRef r2 = NULL;
            int st2 = (int)SecRequirementCreateWithData(d, 0, &r2);
            printf("req.%s.rt=%d\n", label, st2);
            if (r2) {
                CFStringRef s2 = NULL;
                printf("req.%s.rt.string=%d %s\n", label, (int)SecRequirementCopyString(r2, 0, &s2), S(s2));
                if (s2) CFRelease(s2);
                CFDataRef d2 = NULL;
                printf("req.%s.rt.copyst=%d\n", label, (int)SecRequirementCopyData(r2, 0, &d2));
                if (d2 && d) printf("req.%s.rt.same=%d\n", label, (long)CFDataGetLength(d2) == (long)CFDataGetLength(d) && memcmp(CFDataGetBytePtr(d2), CFDataGetBytePtr(d), CFDataGetLength(d)) == 0);
                if (d2) CFRelease(d2);
                CFRelease(r2);
            }
            CFRelease(d);
        }
        CFRelease(r);
    }
    if (t) CFRelease(t);
}

static void section_reqs(void) {
    req_case("ident", "identifier \"com.example.B27\"");
    req_case("ident-adhoc", "adhoc and identifier \"com.example.B27\"");
    req_case("cdhash", "cdhash H\"0123456789abcdef0123456789abcdef01234567\"");
    req_case("ident-cdhash", "identifier \"com.example.B27\" and cdhash H\"0123456789abcdef0123456789abcdef01234567\"");
    req_case("team", "teamIdentifier \"ABCDE12345\"");
    req_case("anchor-apple", "anchor apple and identifier \"com.example.B27\"");
    req_case("anchor-generic", "anchor apple generic and identifier \"com.example.B27\"");
    req_case("anchor-trusted", "anchor apple trusted and identifier \"com.example.B27\"");
    req_case("designated", "designated => identifier \"com.example.B27\"");
    req_case("cert", "certificate leaf[field.OU] = \"ABCDE12345\"");
    req_case("cert1", "certificate 1[field.OU] = \"ABCDE12345\" and certificate leaf[field.OID.1.2.840.113635.100.6.2.1] = \"x\"");
    req_case("ent", "entitlement \"com.apple.security.app-sandbox\"");
    req_case("ent-val", "entitlement \"com.example.num\" = 7");
    req_case("ent-str", "entitlement \"com.example.str\" = \"hello\"");
    req_case("info", "info \"CFBundleIdentifier\" = \"com.example.B27\"");
    req_case("platform", "platform and identifier \"com.example.B27\"");
    req_case("binary", "binary");
    req_case("not", "not (identifier \"com.example.B27\")");
    req_case("or", "(identifier \"com.example.B27\" or identifier \"other\") and cdhash H\"0123456789abcdef0123456789abcdef01234567\"");
    req_case("true", "true");
    req_case("false", "false");
    req_case("bang", "!identifier \"com.example.B27\"");
    req_case("cert-exists", "certificate leaf[field.OU] exists");
    req_case("cert-subject", "certificate leaf[subject.CN] = \"x\"");
    req_case("anchor-alone", "anchor apple");
    req_case("empty", "");
    req_case("junk", "foo bar");
    req_case("short", "identifier");
    req_case("badnum", "identifier 5");
    req_case("trailing", "identifier \"x\" and");
    req_case("badhex", "cdhash H\"zz\"");
    req_case("oddhex", "cdhash H\"abc\"");
    req_case("badanchor", "anchor bogus and identifier \"x\"");
    req_case("paren", "(identifier \"x\"");
    /* create-from-data garbage */
    SecRequirementRef r = NULL;
    CFDataRef junk = CFDataCreate(NULL, (const UInt8 *)"not-a-requirement-blob", 22);
    printf("req.data.junk=%d\n", (int)SecRequirementCreateWithData(junk, 0, &r));
    if (r) CFRelease(r);
    CFRelease(junk);
    CFDataRef empty = CFDataCreate(NULL, (const UInt8 *)"", 0);
    r = NULL;
    printf("req.data.empty=%d\n", (int)SecRequirementCreateWithData(empty, 0, &r));
    if (r) CFRelease(r);
    CFRelease(empty);
}

static void ent_print(const char *label, SecTaskRef t) {
    static const char *ents[] = {
        "com.apple.security.get-task-allow", "com.apple.security.app-sandbox",
        "com.example.B27.string", "com.example.B27.number", "com.example.B27.boolfalse",
        "com.apple.security.cs.debugger", "com.example.absent",
    };
    for (size_t i = 0; i < sizeof ents / sizeof ents[0]; i++) {
        CFStringRef k = CFStringCreateWithCString(NULL, ents[i], kCFStringEncodingUTF8);
        CFErrorRef err = NULL;
        CFTypeRef v = SecTaskCopyValueForEntitlement(t, k, &err);
        char lab[256];
        snprintf(lab, sizeof lab, "%s.ent.%s", label, ents[i]);
        printf("%s.err=%ld ", lab, err ? (long)CFErrorGetCode(err) : 0L);
        if (err) CFRelease(err);
        valstr(lab, v);
        if (v) CFRelease(v);
        if (k) CFRelease(k);
    }
    CFErrorRef err = NULL;
    CFStringRef ident = SecTaskCopySigningIdentifier(t, &err);
    printf("%s.signingid=%s err=%ld\n", label, S(ident), err ? (long)CFErrorGetCode(err) : 0L);
    if (err) { CFRelease(err); err = NULL; }
    if (ident) CFRelease(ident);
    CFStringRef team = SecTaskCopyTeamIdentifier(t, &err);
    printf("%s.team=%s err=%ld\n", label, S(team), err ? (long)CFErrorGetCode(err) : 0L);
    if (err) { CFRelease(err); err = NULL; }
    if (team) CFRelease(team);
    const void *ks[3];
    CFStringRef k1 = CFSTR("com.apple.security.get-task-allow");
    CFStringRef k2 = CFSTR("com.example.absent");
    CFStringRef k3 = CFSTR("com.example.B27.string");
    ks[0] = k1; ks[1] = k2; ks[2] = k3;
    CFArrayRef arr = CFArrayCreate(NULL, ks, 3, &kCFTypeArrayCallBacks);
    CFDictionaryRef d = SecTaskCopyValuesForEntitlements(t, arr, &err);
    printf("%s.values.err=%ld ", label, err ? (long)CFErrorGetCode(err) : 0L);
    if (err) CFRelease(err);
    valstr(label, (CFTypeRef)d);
    if (d) CFRelease(d);
    if (arr) CFRelease(arr);
}

static void section_task_and_code(void) {
    printf("task.typeid=%d code.typeid=%d static.typeid=%d req.typeid=%d\n",
           SecTaskGetTypeID() != 0, SecCodeGetTypeID() != 0, SecStaticCodeGetTypeID() != 0, SecRequirementGetTypeID() != 0);
    printf("task.typeid.distinct=%d%d%d\n", SecTaskGetTypeID() != SecCodeGetTypeID(), SecCodeGetTypeID() != SecStaticCodeGetTypeID(), SecStaticCodeGetTypeID() != SecRequirementGetTypeID());
    SecTaskRef self = SecTaskCreateFromSelf(NULL);
    printf("task.self=%d\n", self != NULL);
    if (self) { ent_print("task.self", self); CFRelease(self); }
    audit_token_t tok = self_token();
    printf("task.token.pidmatch=%d\n", (int)tok.val[5] == (int)getpid());
    SecTaskRef tt = SecTaskCreateWithAuditToken(NULL, tok);
    printf("task.audit=%d\n", tt != NULL);
    if (tt) { ent_print("task.audit", tt); CFRelease(tt); }
    audit_token_t zero;
    memset(&zero, 0, sizeof zero);
    SecTaskRef tz = SecTaskCreateWithAuditToken(NULL, zero);
    printf("task.zero=%d\n", tz != NULL);
    if (tz) {
        CFErrorRef err = NULL;
        CFTypeRef v = SecTaskCopyValueForEntitlement(tz, CFSTR("com.apple.security.get-task-allow"), &err);
        printf("task.zero.ent=%s err=%ld\n", v ? "set" : "(null)", err ? (long)CFErrorGetCode(err) : 0L);
        if (err) CFRelease(err);
        if (v) CFRelease(v);
        CFRelease(tz);
    }
    /* SecCode from pid / audit token */
    SecCodeRef bypid = NULL;
    printf("code.bypid=%d has=%d\n", (int)SecCodeCreateWithPID(getpid(), 0, &bypid), bypid != NULL);
    if (bypid) {
        uint32_t cst = 0;
        int gst = (int)SecCodeGetStatus(bypid, 0, &cst);
        printf("code.bypid.getstatus=%d status.present=%d valid=%d\n", gst, cst != 0, (int)SecCodeCheckValidity(bypid, 0, NULL));
        SecCodeRef host = NULL;
        printf("code.bypid.host=%d has=%d\n", (int)SecCodeCopyHost(bypid, 0, &host), host != NULL);
        if (host) CFRelease(host);
        CFRelease(bypid);
    }
    SecCodeRef bytok = NULL;
    printf("code.bytoken=%d has=%d\n", (int)SecCodeCreateWithAuditToken(tok, 0, &bytok), bytok != NULL);
    if (bytok) CFRelease(bytok);
    SecCodeRef badpid = NULL;
    printf("code.badpid=%d has=%d\n", (int)SecCodeCreateWithPID(999999, 0, &badpid), badpid != NULL);
    if (badpid) CFRelease(badpid);
    /* SecCodeCopyPath / SigningInformation accepting SecCode */
    SecCodeRef selfc = NULL;
    int st = (int)SecCodeCopySelf(0, &selfc);
    uint32_t sst2 = 0;
    int sgst = selfc ? (int)SecCodeGetStatus(selfc, 0, &sst2) : 0;
    printf("code.self=%d getstatus=%d status.present=%d\n", st, sgst, sst2 != 0);
    if (selfc) {
        CFURLRef p = NULL;
        st = (int)SecCodeCopyPath((SecStaticCodeRef)selfc, 0, &p);
        printf("code.self.pathfromcode=%d ", st);
        valstr("path", (CFTypeRef)p);
        if (p) CFRelease(p);
        CFDictionaryRef info = NULL;
        st = (int)SecCodeCopySigningInformation((SecStaticCodeRef)selfc, kSecCSSigningInformation | kSecCSRequirementInformation | kSecCSDynamicInformation, &info);
        printf("code.self.infofromcode=%d\n", st);
        if (info) { print_info("code.self.info", info); CFRelease(info); }
        SecRequirementRef dr = NULL;
        st = (int)SecCodeCopyDesignatedRequirement((SecStaticCodeRef)selfc, 0, &dr);
        printf("code.self.drfromcode=%d\n", st);
        if (dr) {
            CFStringRef s = NULL;
            printf("code.self.dr.string=%d %s\n", (int)SecRequirementCopyString(dr, 0, &s), S(s));
            if (s) CFRelease(s);
            CFRelease(dr);
        }
        SecCodeRef host = NULL;
        printf("code.self.host=%d has=%d\n", (int)SecCodeCopyHost(selfc, 0, &host), host != NULL);
        if (host) CFRelease(host);
        CFRelease(selfc);
    }
    printf("code.nullpath=%d\n", (int)SecCodeCopyPath(NULL, 0, NULL));
    printf("code.self.nullout=%d\n", (int)SecCodeCopySelf(0, NULL));
    printf("code.valid.null=%d\n", (int)SecCodeCheckValidity(NULL, 0, NULL));
    printf("code.staticvalid.null=%d\n", (int)SecStaticCodeCheckValidity(NULL, 0, NULL));
    printf("code.info.null=%d\n", (int)SecCodeCopySigningInformation(NULL, 0, NULL));
    SecStaticCodeRef sc = NULL;
    printf("static.create.null=%d\n", (int)SecStaticCodeCreateWithPath(NULL, 0, &sc));
    /* validity with requirements against self fixture adhoc-ent */
    CFURLRef u = url_for("adhoc-ent");
    sc = NULL;
    st = (int)SecStaticCodeCreateWithPath(u, 0, &sc);
    if (!st && sc) {
        const char *texts[] = { "identifier \"com.example.B27-probe\"", "identifier \"nope\"", "cdhash H\"0000000000000000000000000000000000000000\"", "adhoc" };
        for (size_t i = 0; i < sizeof texts / sizeof texts[0]; i++) {
            SecRequirementRef r = NULL;
            int rst = (int)SecRequirementCreateWithString(CFStringCreateWithCString(NULL, texts[i], kCFStringEncodingUTF8), 0, &r);
            CFErrorRef err = NULL;
            int vst = (int)SecStaticCodeCheckValidityWithErrors(sc, 0, r, &err);
            printf("valid.req%zu.create=%d st=%d err=%ld\n", i, rst, vst, err ? (long)CFErrorGetCode(err) : 0L);
            if (err) CFRelease(err);
            if (r) CFRelease(r);
        }
        printf("valid.depth.flags3.st=%d\n", (int)SecStaticCodeCheckValidity(sc, 0x3, NULL));
        printf("valid.depth.flags1f.st=%d\n", (int)SecStaticCodeCheckValidity(sc, 0x1f, NULL));
        CFRelease(sc);
    }
    if (u) CFRelease(u);
}

static void guest_case(const char *label, SecCodeRef host, CFDictionaryRef attrs) {
    SecCodeRef g = NULL;
    int st = (int)SecCodeCopyGuestWithAttributes(host, attrs, 0, &g);
    printf("guest.%s=%d has=%d\n", label, st, g != NULL);
    if (g) {
        SecStaticCodeRef sc = NULL;
        int sst = (int)SecCodeCopyStaticCode(g, 0, &sc);
        printf("guest.%s.static=%d\n", label, sst);
        if (sc) {
            CFURLRef p = NULL;
            printf("guest.%s.path=%d ", label, (int)SecCodeCopyPath(sc, 0, &p));
            valstr("path", (CFTypeRef)p);
            if (p) CFRelease(p);
            CFDictionaryRef info = NULL;
            int ist = (int)SecCodeCopySigningInformation(sc, 0, &info);
            printf("guest.%s.ident=%d %s\n", label, ist, info ? S((CFStringRef)CFDictionaryGetValue(info, kSecCodeInfoIdentifier)) : "(null)");
            if (info) CFRelease(info);
            CFRelease(sc);
        }
        CFRelease(g);
    }
}

static CFDictionaryRef dict1(CFStringRef k, CFTypeRef v) {
    const void *ks[1] = { k };
    const void *vs[1] = { v };
    return CFDictionaryCreate(NULL, ks, vs, 1, &kCFTypeDictionaryKeyCallBacks, &kCFTypeDictionaryValueCallBacks);
}

static void section_guest(void) {
    CFNumberRef pn = CFNumberCreate(NULL, kCFNumberIntType, &(int){0});
    pid_t pid = getpid();
    pn = CFNumberCreate(NULL, kCFNumberIntType, &pid);
    guest_case("pid-self", NULL, dict1(kSecGuestAttributePid, pn));
    int bad = 999999;
    CFNumberRef bn = CFNumberCreate(NULL, kCFNumberIntType, &bad);
    guest_case("pid-missing", NULL, dict1(kSecGuestAttributePid, bn));
    guest_case("pid-string", NULL, dict1(kSecGuestAttributePid, CFSTR("1234")));
    char path[4096];
    uint32_t sz = sizeof path;
    _NSGetExecutablePath(path, &sz);
    CFURLRef selfu = CFURLCreateFromFileSystemRepresentation(NULL, (const UInt8 *)path, (CFIndex)strlen(path), false);
    guest_case("canonical-self", NULL, dict1(kSecGuestAttributeCanonical, selfu));
    CFURLRef missu = CFURLCreateWithFileSystemPath(NULL, CFSTR("/nonexistent/B27"), kCFURLPOSIXPathStyle, false);
    guest_case("canonical-missing", NULL, dict1(kSecGuestAttributeCanonical, missu));
    guest_case("canonical-string", NULL, dict1(kSecGuestAttributeCanonical, CFSTR("/bin/ls")));
    guest_case("empty", NULL, CFDictionaryCreate(NULL, NULL, NULL, 0, &kCFTypeDictionaryKeyCallBacks, &kCFTypeDictionaryValueCallBacks));
    guest_case("bogus", NULL, dict1(CFSTR("bogus-key"), pn));
    SecCodeRef selfc = NULL;
    SecCodeCopySelf(0, &selfc);
    guest_case("host-self-pid", selfc, dict1(kSecGuestAttributePid, pn));
    audit_token_t tok = self_token();
    CFDataRef tokd = CFDataCreate(NULL, (const UInt8 *)&tok, sizeof tok);
    guest_case("audit-self", NULL, dict1(kSecGuestAttributeAudit, tokd));
    if (selfc) CFRelease(selfc);
    CFRelease(pn); CFRelease(bn); CFRelease(selfu); CFRelease(missu); CFRelease(tokd);
}

#define PCONST(label, ref) printf("const.%s=%s\n", label, S(ref))
static void section_constants(void) {
    PCONST("ident", kSecCodeInfoIdentifier); PCONST("format", kSecCodeInfoFormat);
    PCONST("flags", kSecCodeInfoFlags); PCONST("alg", kSecCodeInfoDigestAlgorithm);
    PCONST("algs", kSecCodeInfoDigestAlgorithms); PCONST("source", kSecCodeInfoSource);
    PCONST("team", kSecCodeInfoTeamIdentifier); PCONST("cdhashes", kSecCodeInfoCdHashes);
    PCONST("unique", kSecCodeInfoUnique); PCONST("ent", kSecCodeInfoEntitlements);
    PCONST("entdict", kSecCodeInfoEntitlementsDict); PCONST("main", kSecCodeInfoMainExecutable);
    PCONST("certs", kSecCodeInfoCertificates); PCONST("cms", kSecCodeInfoCMS);
    PCONST("dr", kSecCodeInfoDesignatedRequirement); PCONST("implicitdr", kSecCodeInfoImplicitDesignatedRequirement);
    PCONST("reqs", kSecCodeInfoRequirements); PCONST("reqdata", kSecCodeInfoRequirementData);
    PCONST("platform", kSecCodeInfoPlatformIdentifier); PCONST("runtimever", kSecCodeInfoRuntimeVersion);
    PCONST("status", kSecCodeInfoStatus); PCONST("time", kSecCodeInfoTime);
    PCONST("trust", kSecCodeInfoTrust); PCONST("changed", kSecCodeInfoChangedFiles);
    PCONST("guest.pid", kSecGuestAttributePid); PCONST("guest.canonical", kSecGuestAttributeCanonical);
    PCONST("guest.hash", kSecGuestAttributeHash); PCONST("guest.machport", kSecGuestAttributeMachPort);
    PCONST("guest.audit", kSecGuestAttributeAudit); PCONST("guest.dyn", kSecGuestAttributeDynamicCode);
    PCONST("guest.dynplist", kSecGuestAttributeDynamicCodeInfoPlist);
    PCONST("guest.arch", kSecGuestAttributeArchitecture); PCONST("guest.subarch", kSecGuestAttributeSubarchitecture);
    PCONST("attr.arch", kSecCodeAttributeArchitecture); PCONST("attr.subarch", kSecCodeAttributeSubarchitecture);
    PCONST("attr.offset", kSecCodeAttributeUniversalFileOffset); PCONST("attr.bundlever", kSecCodeAttributeBundleVersion);
}

static const char *fixtures[] = { "adhoc", "adhoc-ent", "adhoc-req", "adhoc-runtime", "unsigned", "fat", "apple", "text" };

int main(int argc, char **argv) { sec_test_disable_ui();
    setvbuf(stdout, NULL, _IOLBF, 0);
    if (argc > 1) gdir = argv[1];
    printf("B27-probe start\n");
    section_constants();
    for (size_t i = 0; i < sizeof fixtures / sizeof fixtures[0]; i++) fixture(fixtures[i]);
    section_reqs();
    section_task_and_code();
    section_guest();
    printf("B27-probe done\n");
    return 0;
}
