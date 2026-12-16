// SPDX-License-Identifier: MPL-2.0
/* B71 probe: the SecCodeSigner surface - the kSecCodeSigner* parameter keys,
 * SecCodeSignerGetTypeID, SecCodeSignerCreate's parameter validation and the
 * argument checks of SecCodeSignerAddSignature(WithErrors).
 * Every case prints a status by name and, for success, only stable facts
 * (type identity, retain/release, CFEqual) - never addresses or type ids.
 * Host golden: tools/tests/B71-probe.host.txt (two identical runs). */
#include <Security/Security.h>
#include "sec_test_isolate.h"
#include <CoreFoundation/CoreFoundation.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>

typedef struct __SecCodeSigner *SecCodeSignerRef;
typedef uint32_t SecCSFlags;

extern CFTypeID SecCodeSignerGetTypeID(void);
extern OSStatus SecCodeSignerCreate(CFDictionaryRef parameters, SecCSFlags flags, SecCodeSignerRef *signer);
extern OSStatus SecCodeSignerAddSignature(SecCodeSignerRef signer, SecStaticCodeRef code, SecCSFlags flags);
extern OSStatus SecCodeSignerAddSignatureWithErrors(SecCodeSignerRef signer, SecStaticCodeRef code, SecCSFlags flags, CFErrorRef *errors);

extern const CFStringRef kSecCodeSignerApplicationData, kSecCodeSignerDetached, kSecCodeSignerDigestAlgorithm,
    kSecCodeSignerDryRun, kSecCodeSignerEditCMS, kSecCodeSignerEditCpuSubtype, kSecCodeSignerEditCpuType,
    kSecCodeSignerEntitlements, kSecCodeSignerFlags, kSecCodeSignerForceLibraryEntitlements,
    kSecCodeSignerIdentifier, kSecCodeSignerIdentifierPrefix, kSecCodeSignerIdentity,
    kSecCodeSignerLaunchConstraintParent, kSecCodeSignerLaunchConstraintResponsible,
    kSecCodeSignerLaunchConstraintSelf, kSecCodeSignerLibraryConstraint, kSecCodeSignerOmitAdhocFlag,
    kSecCodeSignerPageSize, kSecCodeSignerPlatformIdentifier, kSecCodeSignerPreserveAFSC,
    kSecCodeSignerPreserveMetadata, kSecCodeSignerRequireTimestamp, kSecCodeSignerRequirements,
    kSecCodeSignerResourceRules, kSecCodeSignerRuntimeVersion, kSecCodeSignerSDKRoot,
    kSecCodeSignerSigningTime, kSecCodeSignerTeamIdentifier, kSecCodeSignerTimestampAuthentication,
    kSecCodeSignerTimestampOmitCertificates, kSecCodeSignerTimestampServer;

enum {
    B71_SUCCESS = 0,
    B71_INVALID_OBJECT = -67071,
    B71_INVALID_FLAGS = -67070,
    B71_OBJECT_REQUIRED = -67069,
    B71_UNIMPLEMENTED = -67072,
    B71_UNSIGNED = -67062,
    B71_SIGNATURE_FAILED = -67061,
    B71_BAD_DICT = -67058,
    B71_BAD_OBJECT = -67049,
    B71_INTERNAL = -67048,
    B71_NOT_SUPPORTED = -67037,
    B71_INVALID_PLATFORM = -67005,
    B71_INVALID_RUNTIME = -66993,
};

static const char *st_name(OSStatus st) {
    switch (st) {
    case B71_SUCCESS: return "success";
    case B71_UNIMPLEMENTED: return "errSecCSUnimplemented";
    case B71_INVALID_OBJECT: return "errSecCSInvalidObjectRef";
    case B71_INVALID_FLAGS: return "errSecCSInvalidFlags";
    case B71_OBJECT_REQUIRED: return "errSecCSObjectRequired";
    case B71_UNSIGNED: return "errSecCSUnsigned";
    case B71_SIGNATURE_FAILED: return "errSecCSSignatureFailed";
    case B71_BAD_DICT: return "errSecCSBadDictionaryFormat";
    case B71_BAD_OBJECT: return "errSecCSBadObjectFormat";
    case B71_INTERNAL: return "errSecCSInternalError";
    case B71_NOT_SUPPORTED: return "errSecCSNotSupported";
    case B71_INVALID_PLATFORM: return "errSecCSInvalidPlatform";
    case B71_INVALID_RUNTIME: return "errSecCSInvalidRuntimeVersion";
    default: return "other";
    }
}

static int nline;
static void outcome(const char *group, const char *tag, OSStatus st) {
    printf("%s %s status=%d %s\n", group, tag, (int)st, st_name(st));
    nline++;
}

static CFMutableDictionaryRef dict(void) {
    return CFDictionaryCreateMutable(NULL, 0, &kCFTypeDictionaryKeyCallBacks, &kCFTypeDictionaryValueCallBacks);
}
static CFNumberRef num(int v) { return CFNumberCreate(NULL, kCFNumberIntType, &v); }
static void dset(CFMutableDictionaryRef d, CFStringRef k, CFTypeRef v) {
    CFDictionarySetValue(d, k, v);
    CFRelease(v);
}

static void create_case(const char *tag, CFDictionaryRef params, SecCSFlags flags) {
    SecCodeSignerRef s = (SecCodeSignerRef)(void *)0x1;
    OSStatus st = SecCodeSignerCreate(params, flags, &s);
    if (st == B71_SUCCESS) {
        CFTypeID tid = CFGetTypeID(s);
        bool is_signer = tid == SecCodeSignerGetTypeID();
        bool is_code = tid == SecCodeGetTypeID();
        CFRetain(s);
        CFRelease(s);
        CFRelease(s);
        printf("create %s status=0 signer_type=%d code_type=%d retain_release=ok\n", tag, (int)is_signer, (int)is_code);
        nline++;
    } else {
        printf("create %s status=%d %s ref_untouched=%d\n", tag, (int)st, st_name(st),
               (int)(s == (SecCodeSignerRef)(void *)0x1));
        nline++;
    }
}

static void constants_dump(void) {
    static const struct { const char *name; const CFStringRef *key; } keys[] = {
        {"kSecCodeSignerApplicationData", &kSecCodeSignerApplicationData},
        {"kSecCodeSignerDetached", &kSecCodeSignerDetached},
        {"kSecCodeSignerDigestAlgorithm", &kSecCodeSignerDigestAlgorithm},
        {"kSecCodeSignerDryRun", &kSecCodeSignerDryRun},
        {"kSecCodeSignerEditCMS", &kSecCodeSignerEditCMS},
        {"kSecCodeSignerEditCpuSubtype", &kSecCodeSignerEditCpuSubtype},
        {"kSecCodeSignerEditCpuType", &kSecCodeSignerEditCpuType},
        {"kSecCodeSignerEntitlements", &kSecCodeSignerEntitlements},
        {"kSecCodeSignerFlags", &kSecCodeSignerFlags},
        {"kSecCodeSignerForceLibraryEntitlements", &kSecCodeSignerForceLibraryEntitlements},
        {"kSecCodeSignerIdentifier", &kSecCodeSignerIdentifier},
        {"kSecCodeSignerIdentifierPrefix", &kSecCodeSignerIdentifierPrefix},
        {"kSecCodeSignerIdentity", &kSecCodeSignerIdentity},
        {"kSecCodeSignerLaunchConstraintParent", &kSecCodeSignerLaunchConstraintParent},
        {"kSecCodeSignerLaunchConstraintResponsible", &kSecCodeSignerLaunchConstraintResponsible},
        {"kSecCodeSignerLaunchConstraintSelf", &kSecCodeSignerLaunchConstraintSelf},
        {"kSecCodeSignerLibraryConstraint", &kSecCodeSignerLibraryConstraint},
        {"kSecCodeSignerOmitAdhocFlag", &kSecCodeSignerOmitAdhocFlag},
        {"kSecCodeSignerPageSize", &kSecCodeSignerPageSize},
        {"kSecCodeSignerPlatformIdentifier", &kSecCodeSignerPlatformIdentifier},
        {"kSecCodeSignerPreserveAFSC", &kSecCodeSignerPreserveAFSC},
        {"kSecCodeSignerPreserveMetadata", &kSecCodeSignerPreserveMetadata},
        {"kSecCodeSignerRequireTimestamp", &kSecCodeSignerRequireTimestamp},
        {"kSecCodeSignerRequirements", &kSecCodeSignerRequirements},
        {"kSecCodeSignerResourceRules", &kSecCodeSignerResourceRules},
        {"kSecCodeSignerRuntimeVersion", &kSecCodeSignerRuntimeVersion},
        {"kSecCodeSignerSDKRoot", &kSecCodeSignerSDKRoot},
        {"kSecCodeSignerSigningTime", &kSecCodeSignerSigningTime},
        {"kSecCodeSignerTeamIdentifier", &kSecCodeSignerTeamIdentifier},
        {"kSecCodeSignerTimestampAuthentication", &kSecCodeSignerTimestampAuthentication},
        {"kSecCodeSignerTimestampOmitCertificates", &kSecCodeSignerTimestampOmitCertificates},
        {"kSecCodeSignerTimestampServer", &kSecCodeSignerTimestampServer},
    };
    for (size_t i = 0; i < sizeof(keys) / sizeof(keys[0]); i++) {
        CFStringRef v = *keys[i].key;
        if (v && CFGetTypeID(v) == CFStringGetTypeID()) {
            char buf[128] = "";
            CFStringGetCString(v, buf, sizeof buf, kCFStringEncodingUTF8);
            printf("const %s type=string value=%s\n", keys[i].name, buf);
        } else {
            printf("const %s type=%s\n", keys[i].name, v ? "other" : "null");
        }
        nline++;
    }
}

static void create_matrix(void) {
    SecCodeSignerRef s1 = NULL, s2 = NULL;
    CFMutableDictionaryRef d;

    create_case("null-dict", NULL, 0);
    create_case("params-string", (CFDictionaryRef)CFSTR("x"), 0);
    d = dict();
    create_case("empty-dict", d, 0);
    dset(d, kSecCodeSignerIdentity, kCFNull);
    create_case("identity-null", d, 0);
    create_case("flags-0x7ff", d, 0x7ff);
    create_case("flags-0x800", d, 0x800);
    create_case("flags-0xfff", d, 0xfff);
    create_case("flags-0x1000", d, 0x1000);
    create_case("flags-0x1000000", d, 0x1000000);
    create_case("flags-0x2000000", d, 0x2000000);
    create_case("flags-edit", d, 1u << 10);
    create_case("flags-remove", d, 1u);
    create_case("flags-edit-cms", d, 1u << 10);
    SecCodeSignerRef a = NULL, b = NULL;
    if (SecCodeSignerCreate(d, 0, &a) == 0 && SecCodeSignerCreate(d, 0, &b) == 0) {
        printf("equal self=%d other=%d\n", (int)CFEqual(a, a), (int)CFEqual(a, b));
        nline++;
        CFRelease(a);
        CFRelease(b);
    }
    CFRelease(d);

    d = dict();
    dset(d, kSecCodeSignerIdentity, CFSTR("nope"));
    create_case("identity-string", d, 0);
    CFRelease(d);
    d = dict();
    dset(d, kSecCodeSignerIdentity, num(3));
    create_case("identity-number", d, 0);
    CFRelease(d);
    d = dict();
    dset(d, kSecCodeSignerIdentity, kCFNull);
    dset(d, kSecCodeSignerFlags, CFSTR("x"));
    create_case("flags-string", d, 0);
    CFRelease(d);
    d = dict();
    dset(d, kSecCodeSignerIdentity, kCFNull);
    dset(d, kSecCodeSignerFlags, num(0));
    create_case("flags-number-0", d, 0);
    CFRelease(d);
    d = dict();
    dset(d, kSecCodeSignerIdentity, kCFNull);
    dset(d, kSecCodeSignerSigningTime, CFSTR("x"));
    create_case("time-string", d, 0);
    CFRelease(d);
    d = dict();
    dset(d, kSecCodeSignerIdentity, kCFNull);
    dset(d, kSecCodeSignerSigningTime, kCFNull);
    create_case("time-null", d, 0);
    CFRelease(d);
    for (int p = -1; p <= 256; p += 257) {
        d = dict();
        dset(d, kSecCodeSignerIdentity, kCFNull);
        dset(d, kSecCodeSignerPlatformIdentifier, num(p));
        char tag[40];
        snprintf(tag, sizeof tag, "platform-%d", p);
        create_case(tag, d, 0);
        CFRelease(d);
    }
    d = dict();
    dset(d, kSecCodeSignerIdentity, kCFNull);
    dset(d, kSecCodeSignerPlatformIdentifier, num(255));
    create_case("platform-255", d, 0);
    CFRelease(d);
    d = dict();
    dset(d, kSecCodeSignerIdentity, kCFNull);
    dset(d, kSecCodeSignerRequirements, num(7));
    create_case("reqs-number", d, 0);
    CFRelease(d);
    d = dict();
    dset(d, kSecCodeSignerIdentity, kCFNull);
    dset(d, kSecCodeSignerRequirements, CFSTR("designated => anchor apple"));
    create_case("reqs-string", d, 0);
    CFRelease(d);
    d = dict();
    dset(d, kSecCodeSignerIdentity, kCFNull);
    dset(d, kSecCodeSignerDetached, num(7));
    create_case("detached-number", d, 0);
    CFRelease(d);
    d = dict();
    dset(d, kSecCodeSignerIdentity, kCFNull);
    CFMutableDataRef md = CFDataCreateMutable(NULL, 0);
    dset(d, kSecCodeSignerDetached, md);
    create_case("detached-mutabledata", d, 0);
    CFRelease(d);
    d = dict();
    dset(d, kSecCodeSignerIdentity, kCFNull);
    dset(d, kSecCodeSignerDetached, CFDataCreate(NULL, (const UInt8 *)"ab", 2));
    create_case("detached-data", d, 0);
    CFRelease(d);
    d = dict();
    dset(d, kSecCodeSignerIdentity, kCFNull);
    CFURLRef url = CFURLCreateWithFileSystemPath(NULL, CFSTR("/tmp/b71.sig"), kCFURLPOSIXPathStyle, 0);
    dset(d, kSecCodeSignerDetached, url);
    create_case("detached-url", d, 0);
    CFRelease(d);
    d = dict();
    dset(d, kSecCodeSignerIdentity, kCFNull);
    dset(d, kSecCodeSignerDetached, kCFNull);
    create_case("detached-null", d, 0);
    CFRelease(d);
    d = dict();
    dset(d, kSecCodeSignerIdentity, kCFNull);
    dset(d, kSecCodeSignerRuntimeVersion, CFSTR(""));
    create_case("runtime-empty", d, 0);
    CFRelease(d);
    d = dict();
    dset(d, kSecCodeSignerIdentity, kCFNull);
    dset(d, kSecCodeSignerRuntimeVersion, CFSTR("13.1.2"));
    create_case("runtime-13", d, 0);
    CFRelease(d);
    d = dict();
    dset(d, kSecCodeSignerIdentity, kCFNull);
    dset(d, kSecCodeSignerRuntimeVersion, CFSTR("256"));
    create_case("runtime-256", d, 0);
    CFRelease(d);
    d = dict();
    dset(d, kSecCodeSignerIdentity, kCFNull);
    dset(d, kSecCodeSignerRuntimeVersion, CFSTR("1.2.3.4"));
    create_case("runtime-4parts", d, 0);
    CFRelease(d);
    d = dict();
    dset(d, kSecCodeSignerIdentity, kCFNull);
    dset(d, kSecCodeSignerDigestAlgorithm, CFSTR("x"));
    create_case("digest-string", d, 0);
    CFRelease(d);
    d = dict();
    dset(d, kSecCodeSignerIdentity, kCFNull);
    dset(d, kSecCodeSignerForceLibraryEntitlements, num(1));
    create_case("forcelibent-number", d, 0);
    CFRelease(d);
    d = dict();
    dset(d, kSecCodeSignerIdentity, kCFNull);
    dset(d, kSecCodeSignerForceLibraryEntitlements, kCFBooleanTrue);
    create_case("forcelibent-bool", d, 0);
    CFRelease(d);
    d = dict();
    dset(d, kSecCodeSignerIdentity, kCFNull);
    dset(d, kSecCodeSignerTimestampAuthentication, num(1));
    create_case("timestampauth-number", d, 0);
    CFRelease(d);
    d = dict();
    dset(d, kSecCodeSignerIdentity, kCFNull);
    dset(d, kSecCodeSignerSDKRoot, num(1));
    create_case("sdkroot-number", d, 0);
    CFRelease(d);
    d = dict();
    dset(d, kSecCodeSignerIdentity, kCFNull);
    dset(d, CFSTR("no-macho"), num(1));
    create_case("nomacho-number", d, 0);
    CFRelease(d);
    d = dict();
    dset(d, kSecCodeSignerIdentity, num(1));
    create_case("edit-identity-number", d, 1u << 10);
    CFRelease(d);
    d = dict();
    dset(d, kSecCodeSignerIdentity, kCFNull);
    dset(d, kSecCodeSignerPageSize, CFSTR("x"));
    create_case("pagesize-string", d, 0);
    CFRelease(d);
    d = dict();
    dset(d, kSecCodeSignerIdentity, kCFNull);
    dset(d, kSecCodeSignerPageSize, num(4096));
    create_case("pagesize-4096", d, 0);
    CFRelease(d);
    d = dict();
    dset(d, kSecCodeSignerIdentity, kCFNull);
    dset(d, kSecCodeSignerDryRun, kCFBooleanTrue);
    create_case("dryrun-true", d, 0);
    CFRelease(d);
    d = dict();
    dset(d, kSecCodeSignerIdentity, kCFNull);
    dset(d, kSecCodeSignerIdentifier, num(1));
    create_case("identifier-number", d, 0);
    CFRelease(d);
    d = dict();
    dset(d, kSecCodeSignerIdentity, kCFNull);
    dset(d, kSecCodeSignerTeamIdentifier, num(1));
    create_case("team-number", d, 0);
    CFRelease(d);
    d = dict();
    dset(d, kSecCodeSignerIdentity, kCFNull);
    dset(d, kSecCodeSignerResourceRules, CFSTR("x"));
    create_case("resrules-string", d, 0);
    CFRelease(d);
    d = dict();
    dset(d, kSecCodeSignerIdentity, kCFNull);
    dset(d, kSecCodeSignerEntitlements, CFSTR("x"));
    create_case("entitlements-string", d, 0);
    CFRelease(d);
    d = dict();
    dset(d, kSecCodeSignerIdentity, kCFNull);
    dset(d, kSecCodeSignerApplicationData, CFSTR("x"));
    create_case("appdata-string", d, 0);
    CFRelease(d);
    d = dict();
    dset(d, kSecCodeSignerIdentity, kCFNull);
    dset(d, kSecCodeSignerTimestampServer, num(1));
    create_case("timestampserver-number", d, 0);
    CFRelease(d);
    d = dict();
    dset(d, kSecCodeSignerIdentity, kCFNull);
    dset(d, kSecCodeSignerRequireTimestamp, num(1));
    create_case("requiretimestamp-number", d, 0);
    CFRelease(d);
    d = dict();
    dset(d, kSecCodeSignerIdentity, kCFNull);
    dset(d, kSecCodeSignerPreserveAFSC, num(1));
    create_case("preserveafsc-number", d, 0);
    CFRelease(d);
    d = dict();
    dset(d, kSecCodeSignerIdentity, kCFNull);
    dset(d, kSecCodeSignerOmitAdhocFlag, num(1));
    create_case("omitadhoc-number", d, 0);
    CFRelease(d);
    d = dict();
    dset(d, kSecCodeSignerIdentity, kCFNull);
    dset(d, kSecCodeSignerEditCMS, num(1));
    create_case("editcms-number", d, 0);
    CFRelease(d);
    d = dict();
    dset(d, kSecCodeSignerIdentity, kCFNull);
    dset(d, CFSTR("bogus"), num(1));
    create_case("bogus-key", d, 0);
    CFRelease(d);
    d = dict();
    dset(d, kSecCodeSignerIdentity, kCFNull);
    create_case("remove-detached-create", d, 1u);
    CFMutableDataRef sig = CFDataCreateMutable(NULL, 0);
    dset(d, kSecCodeSignerDetached, sig);
    create_case("remove-detached-create2", d, 1u);
    CFRelease(d);
    (void)s1;
    (void)s2;
}

static void add_matrix(void) {
    CFMutableDictionaryRef d = dict();
    dset(d, kSecCodeSignerIdentity, kCFNull);
    dset(d, kSecCodeSignerDryRun, kCFBooleanTrue);
    SecCodeSignerRef s = NULL;
    OSStatus st = SecCodeSignerCreate(d, 0, &s);
    outcome("create", "for-add", st);
    CFRelease(d);
    if (st != 0) return;

    outcome("add", "null-null", SecCodeSignerAddSignature(NULL, NULL, 0));
    outcome("add", "null-code", SecCodeSignerAddSignature(s, NULL, 0));

    CFURLRef u = CFURLCreateWithFileSystemPath(NULL, CFSTR("/bin/echo"), kCFURLPOSIXPathStyle, 0);
    SecStaticCodeRef code = NULL;
    OSStatus cs = SecStaticCodeCreateWithPath(u, 0, &code);
    outcome("static", "echo", cs);
    CFRelease(u);
    if (cs == 0) {
        outcome("add", "bad-flags", SecCodeSignerAddSignature(s, code, 0x80000000u));
        outcome("add", "flags-0x1000", SecCodeSignerAddSignature(s, code, 0x1000));
        CFErrorRef err = NULL;
        outcome("add", "null-err-out", SecCodeSignerAddSignatureWithErrors(NULL, code, 0, &err));
        if (err) CFRelease(err);
        CFRelease(code);
    }

    CFRelease(s);

    d = dict();
    dset(d, kSecCodeSignerIdentity, kCFNull);
    CFMutableDataRef sig = CFDataCreateMutable(NULL, 0);
    dset(d, kSecCodeSignerDetached, sig);
    s = NULL;
    st = SecCodeSignerCreate(d, 1u, &s);
    outcome("create", "remove-detached", st);
    CFRelease(d);
    if (st == 0) {
        u = CFURLCreateWithFileSystemPath(NULL, CFSTR("/bin/echo"), kCFURLPOSIXPathStyle, 0);
        code = NULL;
        cs = SecStaticCodeCreateWithPath(u, 0, &code);
        if (cs == 0) {
            outcome("add", "remove-detached", SecCodeSignerAddSignature(s, code, 0));
            CFRelease(code);
        }
        CFRelease(u);
        CFRelease(s);
    }
}

int main(int argc, char **argv) { sec_test_disable_ui();
    bool all = argc < 2 || strcmp(argv[1], "all") == 0;
    if (all || strcmp(argv[1], "const") == 0) constants_dump();
    if (all || strcmp(argv[1], "create") == 0) create_matrix();
    if (all || strcmp(argv[1], "add") == 0) add_matrix();
    return 0;
}
