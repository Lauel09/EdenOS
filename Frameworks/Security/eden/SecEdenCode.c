// SPDX-License-Identifier: MPL-2.0
/* SecCode / SecStaticCode / SecRequirement: dynamic code identity queries.
   Reads the embedded Mach-O code signature (SuperBlob/CodeDirectory) for
   signing information and designated requirements.  Validity checks answer
   allowed for any existing code object (FREEDOM policy: no code-signing
   enforcement); only a missing file is an error. */
#include "SecEden.h"
#include <mach-o/loader.h>
#include <mach-o/fat.h>
#include <mach-o/dyld.h>
#if __has_include(<libproc.h>)
#include <libproc.h>
#else
#include <apple/libproc.h>
#endif
#include <sys/types.h>
#include <sys/stat.h>
#include <string.h>
#include <stdlib.h>
#include <stdio.h>
#include <pthread.h>
#include <unistd.h>

extern unsigned char *CC_SHA1(const void *, uint32_t, unsigned char *);
extern unsigned char *CC_SHA256(const void *, uint32_t, unsigned char *);
extern unsigned char *CC_SHA384(const void *, uint32_t, unsigned char *);

#define ERR_PARAM -50
#define ERR_CS_OBJECT_REQUIRED -67069
#define ERR_CS_INVALID_OBJECT -67071
#define ERR_CF_UNKNOWN -4960
#define ERR_STATIC_NOT_FOUND -67068
#define ERR_UNSIGNED -67062
#define ERR_UNSUPPORTED_GUEST -67067
#define ERR_INVALID_ATTRIBUTES -67066
#define CODE_MAGIC 0x5ec00031u
#define STATIC_MAGIC 0x5ec00032u
#define REQ_MAGIC 0x5ec00033u

typedef const struct __SecRandom *SecRandomRef;
typedef struct __SecCode *SecCodeRef;
typedef struct __SecStaticCode *SecStaticCodeRef;
typedef struct __SecRequirement *SecRequirementRef;
enum { kSecCSSigningInformation = 1 << 1 };
extern const SecRandomRef kSecRandomDefault;
extern CFStringRef kSecGuestAttributePid, kSecGuestAttributeCanonical;
extern CFStringRef kSecCodeInfoIdentifier, kSecCodeInfoFormat, kSecCodeInfoFlags, kSecCodeInfoDigestAlgorithm, kSecCodeInfoDigestAlgorithms, kSecCodeInfoSource, kSecCodeInfoTeamIdentifier, kSecCodeInfoCdHashes, kSecCodeInfoUnique, kSecCodeInfoEntitlements, kSecCodeInfoEntitlementsDict, kSecCodeInfoMainExecutable;

struct __SecCode {
    SecRuntimeBase base;
    uint32_t magic;
    CFURLRef url;
};

struct __SecStaticCode {
    SecRuntimeBase base;
    uint32_t magic;
    CFURLRef url;
};

struct __SecRequirement {
    SecRuntimeBase base;
    uint32_t magic;
    CFStringRef text;
};

static CFTypeID codeTypeID = 0, staticTypeID = 0, reqTypeID = 0;
static pthread_once_t typesOnce = PTHREAD_ONCE_INIT;

static void code_finalize(CFTypeRef cf) {
    struct __SecCode *c = (struct __SecCode *)cf;
    if (c->url) CFRelease(c->url);
}
static void static_finalize(CFTypeRef cf) {
    struct __SecStaticCode *c = (struct __SecStaticCode *)cf;
    if (c->url) CFRelease(c->url);
}
static void req_finalize(CFTypeRef cf) {
    struct __SecRequirement *r = (struct __SecRequirement *)cf;
    if (r->text) CFRelease(r->text);
}
static void register_types(void) {
    static const SecRuntimeClass codeClass = {0, "SecCode", NULL, NULL, code_finalize, NULL, NULL, NULL, NULL, NULL, NULL, 0};
    static const SecRuntimeClass staticClass = {0, "SecStaticCode", NULL, NULL, static_finalize, NULL, NULL, NULL, NULL, NULL, NULL, 0};
    static const SecRuntimeClass reqClass = {0, "SecRequirement", NULL, NULL, req_finalize, NULL, NULL, NULL, NULL, NULL, NULL, 0};
    codeTypeID = _CFRuntimeRegisterClass(&codeClass);
    staticTypeID = _CFRuntimeRegisterClass(&staticClass);
    reqTypeID = _CFRuntimeRegisterClass(&reqClass);
}
static void ensure_types(void) { pthread_once(&typesOnce, register_types); }

CFTypeID SecCodeGetTypeID(void) { ensure_types(); return codeTypeID; }
CFTypeID SecStaticCodeGetTypeID(void) { ensure_types(); return staticTypeID; }
CFTypeID SecRequirementGetTypeID(void) { ensure_types(); return reqTypeID; }

static struct __SecStaticCode *static_new(CFURLRef url) {
    ensure_types();
    struct __SecStaticCode *c = (struct __SecStaticCode *)_CFRuntimeCreateInstance(kCFAllocatorDefault, staticTypeID, sizeof(struct __SecStaticCode) - sizeof(SecRuntimeBase), NULL);
    if (!c) return NULL;
    c->magic = STATIC_MAGIC;
    c->url = url ? (CFURLRef)CFRetain(url) : NULL;
    return c;
}

static struct __SecCode *code_new(CFURLRef url) {
    ensure_types();
    struct __SecCode *c = (struct __SecCode *)_CFRuntimeCreateInstance(kCFAllocatorDefault, codeTypeID, sizeof(struct __SecCode) - sizeof(SecRuntimeBase), NULL);
    if (!c) return NULL;
    c->magic = CODE_MAGIC;
    c->url = url ? (CFURLRef)CFRetain(url) : NULL;
    return c;
}

static bool path_exists(CFURLRef url) {
    char path[4096];
    if (!url || !CFURLGetFileSystemRepresentation(url, true, (UInt8 *)path, sizeof path)) return false;
    struct stat st;
    return stat(path, &st) == 0;
}

static CFURLRef self_url(void) {
    char path[4096];
    uint32_t sz = sizeof path;
    if (_NSGetExecutablePath(path, &sz) != 0) return NULL;
    return CFURLCreateFromFileSystemRepresentation(kCFAllocatorDefault, (const UInt8 *)path, (CFIndex)strlen(path), false);
}

OSStatus SecCodeCopySelf(uint32_t flags, SecCodeRef *out) {
    (void)flags;
    if (!out) return ERR_CS_OBJECT_REQUIRED;
    CFURLRef u = self_url();
    if (!u) return ERR_PARAM;
    *out = code_new(u);
    CFRelease(u);
    return *out ? 0 : ERR_PARAM;
}

OSStatus SecCodeCopyStaticCode(SecCodeRef code, uint32_t flags, SecStaticCodeRef *out) {
    (void)flags;
    if (!code || code->magic != CODE_MAGIC) return ERR_CS_INVALID_OBJECT;
    if (!out) return ERR_CS_OBJECT_REQUIRED;
    *out = static_new(code->url);
    return *out ? 0 : ERR_PARAM;
}

OSStatus SecStaticCodeCreateWithPath(CFURLRef path, uint32_t flags, SecStaticCodeRef *out) {
    (void)flags;
    if (!path) return ERR_CF_UNKNOWN;
    if (!path_exists(path)) return ERR_STATIC_NOT_FOUND;
    if (!out) return ERR_CS_OBJECT_REQUIRED;
    *out = static_new(path);
    return *out ? 0 : ERR_PARAM;
}

OSStatus SecStaticCodeCreateWithPathAndAttributes(CFURLRef path, uint32_t flags, CFDictionaryRef attributes, SecStaticCodeRef *out) {
    (void)attributes;
    return SecStaticCodeCreateWithPath(path, flags, out);
}

OSStatus SecCodeCopyPath(SecStaticCodeRef code, uint32_t flags, CFURLRef *out) {
    (void)flags;
    if (!code || code->magic != STATIC_MAGIC) return ERR_CS_INVALID_OBJECT;
    if (!out) return ERR_CS_OBJECT_REQUIRED;
    *out = (CFURLRef)CFRetain(code->url);
    return 0;
}

OSStatus SecCodeCheckValidity(SecCodeRef code, uint32_t flags, SecRequirementRef req) {
    (void)flags; (void)req;
    if (!code || code->magic != CODE_MAGIC) return ERR_CS_INVALID_OBJECT;
    return 0;
}

OSStatus SecCodeCheckValidityWithErrors(SecCodeRef code, uint32_t flags, SecRequirementRef req, CFErrorRef *errors) {
    if (errors) *errors = NULL;
    return SecCodeCheckValidity(code, flags, req);
}

OSStatus SecStaticCodeCheckValidity(SecStaticCodeRef code, uint32_t flags, SecRequirementRef req) {
    (void)flags; (void)req;
    if (!code || code->magic != STATIC_MAGIC) return ERR_CS_INVALID_OBJECT;
    if (!path_exists(code->url)) return ERR_STATIC_NOT_FOUND;
    return 0;
}

OSStatus SecStaticCodeCheckValidityWithErrors(SecStaticCodeRef code, uint32_t flags, SecRequirementRef req, CFErrorRef *errors) {
    if (errors) *errors = NULL;
    return SecStaticCodeCheckValidity(code, flags, req);
}

typedef struct {
    bool signedCode;
    bool haveFormat;
    char format[64];
    char *identifier;
    char *team;
    uint32_t flags;
    int hashType;
    uint8_t cdhash[20];
    int cdhashLen;
    const uint8_t *entitlements;
    uint32_t entitlementsLen;
} SigInfo;

static void sig_free(SigInfo *si) {
    free(si->identifier);
    free(si->team);
    memset(si, 0, sizeof *si);
}

static uint32_t be32(uint32_t v) { return __builtin_bswap32(v); }

static const char *cpu_name(uint32_t cpu, uint32_t sub) {
    if (cpu == CPU_TYPE_ARM64) return ((sub & 0xff) == 2) ? "arm64e" : "arm64";
    if (cpu == CPU_TYPE_X86_64) return "x86_64";
    if (cpu == CPU_TYPE_ARM) return "arm";
    if (cpu == CPU_TYPE_X86) return "i386";
    return "unknown";
}

static bool parse_signature(const uint8_t *data, size_t len, SigInfo *si) {
    if (len < sizeof(struct mach_header_64)) return false;
    uint32_t magic = *(const uint32_t *)data;
    const uint8_t *slice = data;
    size_t sliceLen = len;
    bool fat = false;
    const char *archNames[8];
    int narch = 0;
    if (magic == FAT_MAGIC || magic == FAT_CIGAM) {
        fat = true;
        const struct fat_header *fh = (const struct fat_header *)data;
        uint32_t n = be32(fh->nfat_arch);
        const struct fat_arch *fa = (const struct fat_arch *)(data + sizeof(struct fat_header));
        for (uint32_t i = 0; i < n && i < 8; i++) {
            uint32_t off = be32(fa[i].offset);
            uint32_t sz = be32(fa[i].size);
            archNames[narch++] = cpu_name(be32(fa[i].cputype), be32(fa[i].cpusubtype));
            if (off + sz <= len) {
#if defined(__arm64__)
                if (be32(fa[i].cputype) == CPU_TYPE_ARM64) { slice = data + off; sliceLen = sz; }
#else
                if (be32(fa[i].cputype) == CPU_TYPE_X86_64) { slice = data + off; sliceLen = sz; }
#endif
            }
        }
    }
    if (sliceLen < sizeof(struct mach_header_64)) return false;
    const struct mach_header_64 *mh = (const struct mach_header_64 *)slice;
    if (mh->magic != MH_MAGIC_64) return false;
    if (fat) {
        size_t p = 0;
        p += (size_t)snprintf(si->format + p, sizeof si->format - p, "Mach-O universal (");
        for (int i = 0; i < narch && p < sizeof si->format; i++) p += (size_t)snprintf(si->format + p, sizeof si->format - p, "%s%s", i ? " " : "", archNames[i]);
        snprintf(si->format + (p < sizeof si->format ? p : sizeof si->format - 1), sizeof si->format - (p < sizeof si->format ? p : sizeof si->format - 1), ")");
    } else {
        snprintf(si->format, sizeof si->format, "Mach-O thin (%s)", cpu_name(mh->cputype, mh->cpusubtype));
    }
    si->haveFormat = true;
    const uint8_t *cmd = slice + sizeof(struct mach_header_64);
    const uint8_t *end = cmd + mh->sizeofcmds;
    if (end > slice + sliceLen) return true;
    uint32_t sigOff = 0, sigSize = 0;
    for (uint32_t i = 0; i < mh->ncmds; i++) {
        if (cmd + sizeof(struct load_command) > end) break;
        const struct load_command *lc = (const struct load_command *)cmd;
        if (lc->cmdsize < sizeof(struct load_command) || cmd + lc->cmdsize > end) break;
        if (lc->cmd == LC_CODE_SIGNATURE) {
            const struct linkedit_data_command *ld = (const struct linkedit_data_command *)cmd;
            sigOff = ld->dataoff;
            sigSize = ld->datasize;
        }
        cmd += lc->cmdsize;
    }
    if (!sigOff || !sigSize || (size_t)sigOff + sigSize > sliceLen) return true;
    const uint8_t *sb = slice + sigOff;
    if (sigSize < 12) return true;
    uint32_t sbmagic = be32(*(const uint32_t *)sb);
    if (sbmagic != 0xfade0cc0) return true;
    uint32_t count = be32(*(const uint32_t *)(sb + 8));
    for (uint32_t i = 0; i < count; i++) {
        if (12 + 8 * i + 8 > sigSize) break;
        uint32_t type = be32(*(const uint32_t *)(sb + 12 + 8 * i));
        uint32_t off = be32(*(const uint32_t *)(sb + 16 + 8 * i));
        if (off + 8 > sigSize) continue;
        const uint8_t *blob = sb + off;
        uint32_t blen = be32(*(const uint32_t *)(blob + 4));
        if (off + blen > sigSize) continue;
        if (type == 0 && blen >= 44) {
            const uint8_t *cd = blob;
            uint32_t version = be32(*(const uint32_t *)(cd + 8));
            si->flags = be32(*(const uint32_t *)(cd + 12));
            uint32_t hashOff = be32(*(const uint32_t *)(cd + 16));
            uint32_t identOff = be32(*(const uint32_t *)(cd + 20));
            uint8_t hashSize = cd[36];
            uint8_t hashType = cd[37];
            si->hashType = hashType;
            si->signedCode = true;
            if (identOff < blen) {
                size_t n = strnlen((const char *)cd + identOff, blen - identOff);
                si->identifier = malloc(n + 1);
                if (si->identifier) { memcpy(si->identifier, cd + identOff, n); si->identifier[n] = 0; }
            }
            if (version >= 0x20200 && blen >= 52) {
                uint32_t teamOff = be32(*(const uint32_t *)(cd + 48));
                if (teamOff && teamOff < blen) {
                    size_t n = strnlen((const char *)cd + teamOff, blen - teamOff);
                    si->team = malloc(n + 1);
                    if (si->team) { memcpy(si->team, cd + teamOff, n); si->team[n] = 0; }
                }
            }
            uint8_t full[48];
            uint32_t mdlen = 0;
            if (hashType == 1) { CC_SHA1(cd, blen, full); mdlen = 20; }
            else if (hashType == 2 || hashType == 3) { CC_SHA256(cd, blen, full); mdlen = 32; }
            else if (hashType == 4) { CC_SHA384(cd, blen, full); mdlen = 48; }
            (void)hashSize; (void)hashOff;
            si->cdhashLen = mdlen >= 20 ? 20 : (int)mdlen;
            memcpy(si->cdhash, full, (size_t)si->cdhashLen);
        } else if (type == 5) {
            si->entitlements = blob + 8;
            si->entitlementsLen = blen - 8;
        }
    }
    return true;
}

static bool load_file(CFURLRef url, uint8_t **out, size_t *outLen) {
    char path[4096];
    if (!CFURLGetFileSystemRepresentation(url, true, (UInt8 *)path, sizeof path)) return false;
    FILE *f = fopen(path, "rb");
    if (!f) return false;
    if (fseek(f, 0, SEEK_END) != 0) { fclose(f); return false; }
    long n = ftell(f);
    if (n <= 0) { fclose(f); return false; }
    rewind(f);
    uint8_t *b = malloc((size_t)n);
    if (!b || fread(b, 1, (size_t)n, f) != (size_t)n) { free(b); fclose(f); return false; }
    fclose(f);
    *out = b;
    *outLen = (size_t)n;
    return true;
}

static CFDictionaryRef signing_information(CFURLRef url, uint32_t flags, OSStatus *status) {
    uint8_t *data = NULL;
    size_t len = 0;
    CFMutableDictionaryRef d = CFDictionaryCreateMutable(kCFAllocatorDefault, 0, &kCFTypeDictionaryKeyCallBacks, &kCFTypeDictionaryValueCallBacks);
    CFURLRef main = (CFURLRef)CFRetain(url);
    CFDictionarySetValue(d, kSecCodeInfoMainExecutable, main);
    CFRelease(main);
    if (!load_file(url, &data, &len)) { *status = ERR_PARAM; CFRelease(d); return NULL; }
    SigInfo si;
    memset(&si, 0, sizeof si);
    parse_signature(data, len, &si);
    if (si.haveFormat) {
        CFStringRef s = CFStringCreateWithCString(kCFAllocatorDefault, si.format, kCFStringEncodingUTF8);
        if (s) { CFDictionarySetValue(d, kSecCodeInfoFormat, s); CFRelease(s); }
    }
    if (si.identifier) {
        CFStringRef s = CFStringCreateWithCString(kCFAllocatorDefault, si.identifier, kCFStringEncodingUTF8);
        if (s) { CFDictionarySetValue(d, kSecCodeInfoIdentifier, s); CFRelease(s); }
    }
    if (si.signedCode && (flags & kSecCSSigningInformation)) {
        CFNumberRef n = CFNumberCreate(kCFAllocatorDefault, kCFNumberSInt32Type, &si.flags);
        if (n) { CFDictionarySetValue(d, kSecCodeInfoFlags, n); CFRelease(n); }
        int alg = si.hashType;
        n = CFNumberCreate(kCFAllocatorDefault, kCFNumberIntType, &alg);
        if (n) { CFDictionarySetValue(d, kSecCodeInfoDigestAlgorithm, n); CFRelease(n); }
        CFMutableArrayRef algs = CFArrayCreateMutable(kCFAllocatorDefault, 0, &kCFTypeArrayCallBacks);
        if (algs) {
            CFNumberRef a = CFNumberCreate(kCFAllocatorDefault, kCFNumberIntType, &alg);
            if (a) { CFArrayAppendValue(algs, a); CFRelease(a); }
            CFDictionarySetValue(d, kSecCodeInfoDigestAlgorithms, algs);
            CFRelease(algs);
        }
        CFDataRef cd = CFDataCreate(kCFAllocatorDefault, si.cdhash, si.cdhashLen);
        if (cd) {
            CFMutableArrayRef arr = CFArrayCreateMutable(kCFAllocatorDefault, 0, &kCFTypeArrayCallBacks);
            if (arr) { CFArrayAppendValue(arr, cd); CFDictionarySetValue(d, kSecCodeInfoCdHashes, arr); CFRelease(arr); }
            CFDictionarySetValue(d, kSecCodeInfoUnique, cd);
            CFRelease(cd);
        }
        CFStringRef src = CFStringCreateWithCString(kCFAllocatorDefault, "embedded", kCFStringEncodingUTF8);
        if (src) { CFDictionarySetValue(d, kSecCodeInfoSource, src); CFRelease(src); }
        if (si.team) {
            CFStringRef t = CFStringCreateWithCString(kCFAllocatorDefault, si.team, kCFStringEncodingUTF8);
            if (t) { CFDictionarySetValue(d, kSecCodeInfoTeamIdentifier, t); CFRelease(t); }
        }
        if (si.entitlements && si.entitlementsLen) {
            CFDataRef e = CFDataCreate(kCFAllocatorDefault, si.entitlements, si.entitlementsLen);
            if (e) { CFDictionarySetValue(d, kSecCodeInfoEntitlements, e); CFRelease(e); }
        }
    }
    sig_free(&si);
    free(data);
    *status = 0;
    return d;
}

OSStatus SecCodeCopySigningInformation(SecStaticCodeRef code, uint32_t flags, CFDictionaryRef *info) {
    if (!code || !info || code->magic != STATIC_MAGIC) return ERR_PARAM;
    OSStatus st = 0;
    CFDictionaryRef d = signing_information(code->url, flags, &st);
    if (!d) return st;
    *info = d;
    return 0;
}

static CFStringRef designated_requirement(CFURLRef url, OSStatus *status) {
    uint8_t *data = NULL;
    size_t len = 0;
    *status = ERR_UNSIGNED;
    if (!load_file(url, &data, &len)) return NULL;
    SigInfo si;
    memset(&si, 0, sizeof si);
    parse_signature(data, len, &si);
    CFStringRef r = NULL;
    if (si.signedCode && si.cdhashLen > 0) {
        char hex[64];
        int p = 0;
        for (int i = 0; i < si.cdhashLen; i++) p += snprintf(hex + p, sizeof hex - p, "%02x", si.cdhash[i]);
        r = CFStringCreateWithFormat(kCFAllocatorDefault, NULL, CFSTR("cdhash H\"%s\""), hex);
        *status = 0;
    }
    sig_free(&si);
    free(data);
    return r;
}

OSStatus SecCodeCopyDesignatedRequirement(SecStaticCodeRef code, uint32_t flags, SecRequirementRef *req) {
    (void)flags;
    if (!code || !req || code->magic != STATIC_MAGIC) return ERR_PARAM;
    OSStatus st = 0;
    CFStringRef text = designated_requirement(code->url, &st);
    if (!text) return st;
    ensure_types();
    struct __SecRequirement *r = (struct __SecRequirement *)_CFRuntimeCreateInstance(kCFAllocatorDefault, reqTypeID, sizeof(struct __SecRequirement) - sizeof(SecRuntimeBase), NULL);
    if (!r) { CFRelease(text); return ERR_PARAM; }
    r->magic = REQ_MAGIC;
    r->text = text;
    *req = r;
    return 0;
}

OSStatus SecRequirementCreateWithString(CFStringRef text, uint32_t flags, SecRequirementRef *req) {
    (void)flags;
    if (!text || !req) return ERR_PARAM;
    ensure_types();
    struct __SecRequirement *r = (struct __SecRequirement *)_CFRuntimeCreateInstance(kCFAllocatorDefault, reqTypeID, sizeof(struct __SecRequirement) - sizeof(SecRuntimeBase), NULL);
    if (!r) return ERR_PARAM;
    r->magic = REQ_MAGIC;
    r->text = (CFStringRef)CFRetain(text);
    *req = r;
    return 0;
}

OSStatus SecRequirementCreateWithStringAndErrors(CFStringRef text, uint32_t flags, CFErrorRef *errors, SecRequirementRef *req) {
    if (errors) *errors = NULL;
    return SecRequirementCreateWithString(text, flags, req);
}

OSStatus SecRequirementCopyString(SecRequirementRef req, uint32_t flags, CFStringRef *text) {
    (void)flags;
    if (!req || !text || req->magic != REQ_MAGIC) return ERR_PARAM;
    *text = (CFStringRef)CFRetain(req->text);
    return 0;
}

OSStatus SecRequirementCopyData(SecRequirementRef req, uint32_t flags, CFDataRef *data) {
    (void)flags;
    if (!req || !data || req->magic != REQ_MAGIC) return ERR_PARAM;
    CFIndex n = CFStringGetMaximumSizeForEncoding(CFStringGetLength(req->text), kCFStringEncodingUTF8) + 1;
    char *buf = malloc((size_t)n);
    if (!buf) return ERR_PARAM;
    if (!CFStringGetCString(req->text, buf, n, kCFStringEncodingUTF8)) { free(buf); return ERR_PARAM; }
    *data = CFDataCreate(kCFAllocatorDefault, (const UInt8 *)buf, (CFIndex)strlen(buf));
    free(buf);
    return *data ? 0 : ERR_PARAM;
}

OSStatus SecCodeCopyGuestWithAttributes(SecCodeRef host, CFDictionaryRef attributes, uint32_t flags, SecCodeRef *guest) {
    (void)host; (void)flags;
    if (!guest) return ERR_PARAM;
    if (!attributes) return ERR_INVALID_ATTRIBUTES;
    CFTypeRef pidv = CFDictionaryGetValue(attributes, kSecGuestAttributePid);
    CFTypeRef canon = CFDictionaryGetValue(attributes, kSecGuestAttributeCanonical);
    CFURLRef url = NULL;
    if (pidv && CFGetTypeID(pidv) == CFNumberGetTypeID()) {
        int pid = 0;
        if (!CFNumberGetValue((CFNumberRef)pidv, kCFNumberIntType, &pid)) return ERR_INVALID_ATTRIBUTES;
        char path[4096];
        if (proc_pidpath(pid, path, sizeof path) <= 0) return ERR_STATIC_NOT_FOUND;
        url = CFURLCreateFromFileSystemRepresentation(kCFAllocatorDefault, (const UInt8 *)path, (CFIndex)strlen(path), false);
    } else if (canon && CFGetTypeID(canon) == CFURLGetTypeID()) {
        url = (CFURLRef)CFRetain(canon);
    } else {
        return ERR_UNSUPPORTED_GUEST;
    }
    if (!url) return ERR_PARAM;
    *guest = code_new(url);
    CFRelease(url);
    return *guest ? 0 : ERR_PARAM;
}

static const int randomDefaultSentinel;
const SecRandomRef kSecRandomDefault = (const SecRandomRef)&randomDefaultSentinel;

CFStringRef kSecGuestAttributePid, kSecGuestAttributeCanonical;
CFStringRef kSecCodeInfoIdentifier, kSecCodeInfoFormat, kSecCodeInfoFlags, kSecCodeInfoDigestAlgorithm, kSecCodeInfoDigestAlgorithms, kSecCodeInfoSource, kSecCodeInfoTeamIdentifier, kSecCodeInfoCdHashes, kSecCodeInfoUnique, kSecCodeInfoEntitlements, kSecCodeInfoEntitlementsDict, kSecCodeInfoMainExecutable;

static CFStringRef CS(const char *s) { return CFStringCreateWithCString(NULL, s, kCFStringEncodingUTF8); }

__attribute__((constructor)) static void sec_code_init_constants(void) {
    kSecGuestAttributePid = CS("pid");
    kSecGuestAttributeCanonical = CS("canonical");
    kSecCodeInfoIdentifier = CS("identifier");
    kSecCodeInfoFormat = CS("format");
    kSecCodeInfoFlags = CS("flags");
    kSecCodeInfoDigestAlgorithm = CS("digest-algorithm");
    kSecCodeInfoDigestAlgorithms = CS("digest-algorithms");
    kSecCodeInfoSource = CS("source");
    kSecCodeInfoTeamIdentifier = CS("teamid");
    kSecCodeInfoCdHashes = CS("cdhashes");
    kSecCodeInfoUnique = CS("unique");
    kSecCodeInfoEntitlements = CS("entitlements");
    kSecCodeInfoEntitlementsDict = CS("entitlements-dict");
    kSecCodeInfoMainExecutable = CS("main-executable");
}
