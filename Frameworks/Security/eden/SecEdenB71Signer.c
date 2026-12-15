// SPDX-License-Identifier: MPL-2.0
/* SecCodeSigner: the signing-parameters object and the kSecCodeSigner* keys.
 * Create validates parameters exactly as the host framework does (pinned by
 * tools/tests/B71-probe.host.txt); the actual signing operation is not
 * implemented yet and reports itself through sec_unimpl_once. */
#include "SecEden.h"
#include "Security.h"
#include <CoreFoundation/CoreFoundation.h>
#include <pthread.h>
#include <string.h>

typedef struct __SecCodeSigner *SecCodeSignerRef;
typedef uint32_t SecCSFlags;

extern CFTypeID SecIdentityGetTypeID(void);

/* SDK: CSCommon.h */
enum {
    errSecCSUnimplementedE = -67072,
    errSecCSInvalidObjectRefE = -67071,
    errSecCSInvalidFlagsE = -67070,
    errSecCSInternalErrorE = -67048,
    errSecCSNotSupportedE = -67037,
    errSecCSInvalidPlatformE = -67005,
    errSecCSInvalidRuntimeVersionE = -66993,
    errSecCSBadDictionaryFormatE = -67058,
};

/* Host-accepted flag bits (probed: 0..11 and 24). */
#define SIGNER_FLAGS_MASK 0x1000fffu
#define EDIT_SIGNATURE_FLAG (1u << 10)
#define REMOVE_SIGNATURE_FLAG 1u
#define ADD_SIGNATURE_FLAGS_MASK 0x10000000u /* kSecCSReportProgress */

#define SIGNER_MAGIC 0x42373153u

struct __SecCodeSigner {
    SecRuntimeBase base;
    uint32_t magic;
    SecCSFlags opFlags;
    CFTypeRef identity;
    CFTypeRef detached;
    CFTypeRef signingTime;
    CFTypeRef requirements;
    CFTypeRef resourceRules;
    CFTypeRef applicationData;
    CFTypeRef entitlements;
    CFTypeRef pageSize;
    CFTypeRef digestAlgorithm;
    CFTypeRef sdkRoot;
    CFTypeRef timestampAuthentication;
    CFTypeRef timestampServer;
    CFStringRef identifier;
    CFStringRef teamID;
    CFStringRef identifierPrefix;
    CFStringRef runtimeVersion;
    uint32_t cdFlags;
    int64_t platform;
    bool dryRun;
    bool preserveAFSC;
    bool omitAdhocFlag;
    bool noMachO;
};

const CFStringRef kSecCodeSignerApplicationData = CFSTR("application-specific");
const CFStringRef kSecCodeSignerDetached = CFSTR("detached");
const CFStringRef kSecCodeSignerDigestAlgorithm = CFSTR("digest-algorithm");
const CFStringRef kSecCodeSignerDryRun = CFSTR("dryrun");
const CFStringRef kSecCodeSignerEditCMS = CFSTR("edit-cms");
const CFStringRef kSecCodeSignerEditCpuSubtype = CFSTR("edit-cpu-subtype");
const CFStringRef kSecCodeSignerEditCpuType = CFSTR("edit-cpu-type");
const CFStringRef kSecCodeSignerEntitlements = CFSTR("entitlements");
const CFStringRef kSecCodeSignerFlags = CFSTR("flags");
const CFStringRef kSecCodeSignerForceLibraryEntitlements = CFSTR("force-library-entitlements");
const CFStringRef kSecCodeSignerIdentifier = CFSTR("identifier");
const CFStringRef kSecCodeSignerIdentifierPrefix = CFSTR("identifier-prefix");
const CFStringRef kSecCodeSignerIdentity = CFSTR("signer");
const CFStringRef kSecCodeSignerLaunchConstraintParent = CFSTR("lwcr-parent");
const CFStringRef kSecCodeSignerLaunchConstraintResponsible = CFSTR("lwcr-responsible");
const CFStringRef kSecCodeSignerLaunchConstraintSelf = CFSTR("lwcr-self");
const CFStringRef kSecCodeSignerLibraryConstraint = CFSTR("lwcr-library");
const CFStringRef kSecCodeSignerOmitAdhocFlag = CFSTR("omit-adhoc-flag");
const CFStringRef kSecCodeSignerPageSize = CFSTR("pagesize");
const CFStringRef kSecCodeSignerPlatformIdentifier = CFSTR("platform-identifier");
const CFStringRef kSecCodeSignerPreserveAFSC = CFSTR("preserve-afsc");
const CFStringRef kSecCodeSignerPreserveMetadata = CFSTR("preserve-metadata");
const CFStringRef kSecCodeSignerRequireTimestamp = CFSTR("timestamp-required");
const CFStringRef kSecCodeSignerRequirements = CFSTR("requirements");
const CFStringRef kSecCodeSignerResourceRules = CFSTR("resource-rules");
const CFStringRef kSecCodeSignerRuntimeVersion = CFSTR("runtime-version");
const CFStringRef kSecCodeSignerSDKRoot = CFSTR("sdkroot");
const CFStringRef kSecCodeSignerSigningTime = CFSTR("signing-time");
const CFStringRef kSecCodeSignerTeamIdentifier = CFSTR("teamidentifier");
const CFStringRef kSecCodeSignerTimestampAuthentication = CFSTR("timestamp-authentication");
const CFStringRef kSecCodeSignerTimestampOmitCertificates = CFSTR("timestamp-omit-certificates");
const CFStringRef kSecCodeSignerTimestampServer = CFSTR("timestamp-url");

static CFTypeID signerTypeID;
static pthread_once_t signerOnce = PTHREAD_ONCE_INIT;

static void signer_finalize(CFTypeRef cf) {
    struct __SecCodeSigner *s = (struct __SecCodeSigner *)cf;
    CFTypeRef refs[] = {s->identity, s->detached, s->signingTime, s->requirements, s->resourceRules,
                        s->applicationData, s->entitlements, s->pageSize, s->digestAlgorithm, s->sdkRoot,
                        s->timestampAuthentication, s->timestampServer};
    for (size_t i = 0; i < sizeof(refs) / sizeof(refs[0]); i++)
        if (refs[i]) CFRelease(refs[i]);
    if (s->identifier) CFRelease(s->identifier);
    if (s->teamID) CFRelease(s->teamID);
    if (s->identifierPrefix) CFRelease(s->identifierPrefix);
    if (s->runtimeVersion) CFRelease(s->runtimeVersion);
}

static void signer_register(void) {
    static const SecRuntimeClass signerClass = {0, "SecCodeSigner", NULL, NULL, signer_finalize, NULL, NULL, NULL, NULL, NULL, NULL, 0};
    signerTypeID = _CFRuntimeRegisterClass(&signerClass);
}

CFTypeID SecCodeSignerGetTypeID(void) {
    pthread_once(&signerOnce, signer_register);
    return signerTypeID;
}

static CFTypeRef dict_get(CFDictionaryRef dict, CFStringRef key) {
    CFTypeRef v = NULL;
    if (!dict) return NULL;
    if (!CFDictionaryGetValueIfPresent(dict, key, (const void **)&v)) return NULL;
    return v;
}

/* get<T>: a present value of the wrong type is a bad dictionary. */
static bool get_typed(CFDictionaryRef dict, CFStringRef key, CFTypeID type, CFTypeRef *out) {
    CFTypeRef v = dict_get(dict, key);
    if (!v) return true;
    if (CFGetTypeID(v) != type) return false;
    *out = v;
    return true;
}

static bool get_bool(CFDictionaryRef dict, CFStringRef key, bool *out) {
    CFTypeRef v = NULL;
    if (!get_typed(dict, key, CFBooleanGetTypeID(), &v)) return false;
    if (v) *out = CFBooleanGetValue((CFBooleanRef)v);
    return true;
}

static bool parse_runtime_version(CFStringRef str) {
    char buf[64];
    if (!CFStringGetCString(str, buf, sizeof buf, kCFStringEncodingUTF8)) return false;
    int parts = 0;
    const char *p = buf;
    while (*p) {
        int value = 0, digits = 0;
        while (*p >= '0' && *p <= '9') {
            value = value * 10 + (*p - '0');
            digits++;
            p++;
        }
        if (!digits || digits > 3 || value > 255) return false;
        parts++;
        if (*p == '.') {
            p++;
            if (!*p) return false;
        } else if (*p) {
            return false;
        }
    }
    return parts >= 1 && parts <= 3;
}

OSStatus SecCodeSignerCreate(CFDictionaryRef parameters, SecCSFlags flags, SecCodeSignerRef *signer) {
    if (!signer) return errSecCSInvalidObjectRefE;
    if (flags & ~SIGNER_FLAGS_MASK) return errSecCSInvalidFlagsE;
    if (!parameters) return errSecCSBadDictionaryFormatE;
    if (CFGetTypeID(parameters) != CFDictionaryGetTypeID()) return errSecCSInternalErrorE;

    bool editing = (flags & EDIT_SIGNATURE_FLAG) != 0;
    bool removing = (flags & REMOVE_SIGNATURE_FLAG) != 0;

    CFTypeRef v = NULL;
    if (!get_typed(parameters, kSecCodeSignerEditCpuType, CFNumberGetTypeID(), &v)) return errSecCSBadDictionaryFormatE;
    if (!get_typed(parameters, kSecCodeSignerEditCpuSubtype, CFNumberGetTypeID(), &v)) return errSecCSBadDictionaryFormatE;
    if (!get_typed(parameters, kSecCodeSignerEditCMS, CFDataGetTypeID(), &v)) return errSecCSBadDictionaryFormatE;

    bool dryRun = false, preserveAFSC = false;
    if (!get_bool(parameters, kSecCodeSignerDryRun, &dryRun)) return errSecCSBadDictionaryFormatE;
    CFTypeRef sdkRoot = NULL;
    if (!get_typed(parameters, kSecCodeSignerSDKRoot, CFURLGetTypeID(), &sdkRoot)) return errSecCSBadDictionaryFormatE;
    if (!get_bool(parameters, kSecCodeSignerPreserveAFSC, &preserveAFSC)) return errSecCSBadDictionaryFormatE;

    struct __SecCodeSigner *s = (struct __SecCodeSigner *)_CFRuntimeCreateInstance(
        kCFAllocatorDefault, SecCodeSignerGetTypeID(), sizeof(struct __SecCodeSigner) - sizeof(SecRuntimeBase), NULL);
    if (!s) return errSecCSInternalErrorE;
    s->magic = SIGNER_MAGIC;
    s->opFlags = flags;
    s->dryRun = dryRun;
    s->preserveAFSC = preserveAFSC;
    s->sdkRoot = sdkRoot ? (CFTypeRef)CFRetain(sdkRoot) : NULL;

    if (!editing) {
        /* Everything below is irrelevant for signature editing. */
        CFTypeRef identity = dict_get(parameters, kSecCodeSignerIdentity);
        if (identity && !CFEqual(identity, kCFNull) && CFGetTypeID(identity) != SecIdentityGetTypeID()) {
            CFRelease(s);
            return errSecCSInvalidObjectRefE;
        }

        CFTypeRef flagsValue = NULL;
        if (!get_typed(parameters, kSecCodeSignerFlags, CFNumberGetTypeID(), &flagsValue)) {
            CFRelease(s);
            return errSecCSBadDictionaryFormatE;
        }

        CFTypeRef digest = dict_get(parameters, kSecCodeSignerDigestAlgorithm);
        if (digest) {
            CFTypeID t = CFGetTypeID(digest);
            bool ok = t == CFNumberGetTypeID();
            if (!ok && t == CFArrayGetTypeID()) {
                ok = true;
                for (CFIndex i = 0; i < CFArrayGetCount((CFArrayRef)digest); i++)
                    if (CFGetTypeID(CFArrayGetValueAtIndex((CFArrayRef)digest, i)) != CFNumberGetTypeID()) ok = false;
            }
            if (!ok) {
                CFRelease(s);
                return errSecCSInternalErrorE;
            }
        }

        CFTypeRef preserveMetadata = NULL;
        if (!get_typed(parameters, kSecCodeSignerPreserveMetadata, CFNumberGetTypeID(), &preserveMetadata)) {
            CFRelease(s);
            return errSecCSBadDictionaryFormatE;
        }

        CFTypeRef signingTime = dict_get(parameters, kSecCodeSignerSigningTime);
        if (signingTime && signingTime != kCFNull && CFGetTypeID(signingTime) != CFDateGetTypeID()) {
            CFRelease(s);
            return errSecCSInvalidObjectRefE;
        }

        CFStringRef identifier = NULL, teamID = NULL, prefix = NULL, runtimeVersion = NULL;
        if (!get_typed(parameters, kSecCodeSignerIdentifier, CFStringGetTypeID(), (CFTypeRef *)&identifier) ||
            !get_typed(parameters, kSecCodeSignerTeamIdentifier, CFStringGetTypeID(), (CFTypeRef *)&teamID) ||
            !get_typed(parameters, kSecCodeSignerIdentifierPrefix, CFStringGetTypeID(), (CFTypeRef *)&prefix)) {
            CFRelease(s);
            return errSecCSBadDictionaryFormatE;
        }

        int64_t platform = 0;
        CFTypeRef platformValue = NULL;
        if (!get_typed(parameters, kSecCodeSignerPlatformIdentifier, CFNumberGetTypeID(), &platformValue)) {
            CFRelease(s);
            return errSecCSBadDictionaryFormatE;
        }
        if (platformValue) {
            CFNumberGetValue((CFNumberRef)platformValue, kCFNumberSInt64Type, &platform);
            if (platform < 0 || platform > 255) {
                CFRelease(s);
                return errSecCSInvalidPlatformE;
            }
        }

        CFTypeRef requirements = dict_get(parameters, kSecCodeSignerRequirements);
        if (requirements && CFGetTypeID(requirements) != CFDataGetTypeID() &&
            CFGetTypeID(requirements) != CFStringGetTypeID()) {
            CFRelease(s);
            return errSecCSInvalidObjectRefE;
        }

        bool noMachO = false;
        if (!get_bool(parameters, CFSTR("no-macho"), &noMachO)) {
            CFRelease(s);
            return errSecCSBadDictionaryFormatE;
        }

        CFTypeRef pageSize = NULL;
        if (!get_typed(parameters, kSecCodeSignerPageSize, CFNumberGetTypeID(), &pageSize)) {
            CFRelease(s);
            return errSecCSBadDictionaryFormatE;
        }

        CFTypeRef detached = dict_get(parameters, kSecCodeSignerDetached);
        if (detached) {
            CFTypeID t = CFGetTypeID(detached);
            if (t != CFURLGetTypeID() && t != CFDataGetTypeID() && t != CFNullGetTypeID()) {
                CFRelease(s);
                return errSecCSInvalidObjectRefE;
            }
        }

        CFTypeRef resourceRules = NULL, applicationData = NULL, entitlements = NULL;
        if (!get_typed(parameters, kSecCodeSignerResourceRules, CFDictionaryGetTypeID(), &resourceRules) ||
            !get_typed(parameters, kSecCodeSignerApplicationData, CFDataGetTypeID(), &applicationData) ||
            !get_typed(parameters, kSecCodeSignerEntitlements, CFDataGetTypeID(), &entitlements)) {
            CFRelease(s);
            return errSecCSBadDictionaryFormatE;
        }

        bool wantTimestamp = false, noTimestampCerts = false, omitAdhocFlag = false, forceLibraryEntitlements = false;
        if (!get_bool(parameters, kSecCodeSignerRequireTimestamp, &wantTimestamp) ||
            !get_bool(parameters, kSecCodeSignerTimestampOmitCertificates, &noTimestampCerts) ||
            !get_bool(parameters, kSecCodeSignerOmitAdhocFlag, &omitAdhocFlag) ||
            !get_bool(parameters, kSecCodeSignerForceLibraryEntitlements, &forceLibraryEntitlements)) {
            CFRelease(s);
            return errSecCSBadDictionaryFormatE;
        }

        CFTypeRef timestampAuthentication = NULL, timestampServer = NULL;
        if (!get_typed(parameters, kSecCodeSignerTimestampAuthentication, SecIdentityGetTypeID(), &timestampAuthentication) ||
            !get_typed(parameters, kSecCodeSignerTimestampServer, CFURLGetTypeID(), &timestampServer)) {
            CFRelease(s);
            return errSecCSBadDictionaryFormatE;
        }

        if (!get_typed(parameters, kSecCodeSignerRuntimeVersion, CFStringGetTypeID(), (CFTypeRef *)&runtimeVersion)) {
            CFRelease(s);
            return errSecCSBadDictionaryFormatE;
        }
        if (runtimeVersion && !parse_runtime_version(runtimeVersion)) {
            CFRelease(s);
            return errSecCSInvalidRuntimeVersionE;
        }

        if (!identity && !removing) {
            CFRelease(s);
            return errSecCSInvalidObjectRefE;
        }

        s->identity = identity ? (CFTypeRef)CFRetain(identity) : NULL;
        s->detached = detached ? (CFTypeRef)CFRetain(detached) : NULL;
        s->signingTime = signingTime ? (CFTypeRef)CFRetain(signingTime) : NULL;
        s->requirements = requirements ? (CFTypeRef)CFRetain(requirements) : NULL;
        s->resourceRules = resourceRules ? (CFTypeRef)CFRetain(resourceRules) : NULL;
        s->applicationData = applicationData ? (CFTypeRef)CFRetain(applicationData) : NULL;
        s->entitlements = entitlements ? (CFTypeRef)CFRetain(entitlements) : NULL;
        s->pageSize = pageSize ? (CFTypeRef)CFRetain(pageSize) : NULL;
        s->digestAlgorithm = digest ? (CFTypeRef)CFRetain(digest) : NULL;
        s->timestampAuthentication = timestampAuthentication ? (CFTypeRef)CFRetain(timestampAuthentication) : NULL;
        s->timestampServer = timestampServer ? (CFTypeRef)CFRetain(timestampServer) : NULL;
        s->identifier = identifier ? (CFStringRef)CFRetain(identifier) : NULL;
        s->teamID = teamID ? (CFStringRef)CFRetain(teamID) : NULL;
        s->identifierPrefix = prefix ? (CFStringRef)CFRetain(prefix) : NULL;
        s->runtimeVersion = runtimeVersion ? (CFStringRef)CFRetain(runtimeVersion) : NULL;
        if (flagsValue) CFNumberGetValue((CFNumberRef)flagsValue, kCFNumberSInt32Type, &s->cdFlags);
        s->platform = platform;
        s->omitAdhocFlag = omitAdhocFlag;
        s->noMachO = noMachO;
    }

    *signer = s;
    return 0;
}

OSStatus SecCodeSignerAddSignatureWithErrors(SecCodeSignerRef signer, SecStaticCodeRef code, SecCSFlags flags, CFErrorRef *errors) {
    if (!signer || !code) return errSecCSInvalidObjectRefE;
    if (flags & ~ADD_SIGNATURE_FLAGS_MASK) return errSecCSInvalidFlagsE;
    struct __SecCodeSigner *s = (struct __SecCodeSigner *)signer;
    if (s->magic != SIGNER_MAGIC) return errSecCSInvalidObjectRefE;
    if (s->detached && (s->opFlags & REMOVE_SIGNATURE_FLAG)) return errSecCSNotSupportedE;
    sec_unimpl_once("SecCodeSignerAddSignature");
    return errSecCSUnimplementedE;
}

OSStatus SecCodeSignerAddSignature(SecCodeSignerRef signer, SecStaticCodeRef code, SecCSFlags flags) {
    return SecCodeSignerAddSignatureWithErrors(signer, code, flags, NULL);
}
