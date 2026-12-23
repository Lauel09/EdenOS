// SPDX-License-Identifier: MPL-2.0
/* SecCode / SecStaticCode / SecRequirement / SecTask: dynamic code identity
   queries. Reads the embedded Mach-O code signature (SuperBlob) for signing
   information. Validity checks answer allowed for any existing code object
   (FREEDOM policy: no code-signing enforcement). */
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
#include <strings.h>
#include <stdlib.h>
#include <stdio.h>
#include <stdint.h>
#include <ctype.h>
#include <pthread.h>
#include <unistd.h>
#include <errno.h>
#include <signal.h>
#include <dlfcn.h>
#if __has_include(<mach/message.h>)
#include <mach/message.h>
#else
typedef struct { uint32_t val[8]; } audit_token_t;
#endif

extern unsigned char *CC_SHA1(const void *, uint32_t, unsigned char *);
extern unsigned char *CC_SHA256(const void *, uint32_t, unsigned char *);
extern unsigned char *CC_SHA384(const void *, uint32_t, unsigned char *);
extern SecCertificateRef SecCertificateCreateWithData(CFAllocatorRef, CFDataRef);
extern OSStatus SecTrustCreateWithCertificates(CFTypeRef, CFTypeRef, SecTrustRef *);

#define ERR_PARAM -50
#define ERR_CS_OBJECT_REQUIRED -67069
#define ERR_CS_INVALID_OBJECT -67071
#define ERR_CS_INVALID_FLAGS -67070
#define ERR_CS_INVALID_ATTRS -67066
#define ERR_CS_UNSUPPORTED_GUEST -67067
#define ERR_CS_NO_SUCH_CODE -67065
#define ERR_CS_STATIC_NOT_FOUND -67068
#define ERR_CS_BAD_BUNDLE_FORMAT -67028
#define ERR_CS_UNSIGNED -67062
#define ERR_CS_REQ_INVALID -67052
#define ERR_CS_REQ_FAILED -67050
#define ERR_CS_RESOURCES_NOT_FOUND -67056
#define ERR_CS_UNIMPLEMENTED -67072
#define ERR_CS_SIGNATURE_INVALID -67045
#define ERR_CF_UNKNOWN -4960
#define ERR_GUEST_PID_MISSING 100003
#define CODE_MAGIC 0x5ec00031u
#define STATIC_MAGIC 0x5ec00032u
#define REQ_MAGIC 0x5ec00033u
#define TASK_MAGIC_ 0x5ec00034u

typedef const struct __SecRandom *SecRandomRef;
typedef struct __SecCode *SecCodeRef;
typedef struct __SecStaticCode *SecStaticCodeRef;
typedef struct __SecRequirement *SecRequirementRef;
typedef struct __SecTask *SecTaskRef;
typedef uint32_t SecCSFlags;
typedef void *xpc_object_t;
enum {
    kSecCSInternalInformationE = 1 << 0,
    kSecCSSigningInformationE = 1 << 1,
    kSecCSRequirementInformationE = 1 << 2,
    kSecCSDynamicInformationE = 1 << 3,
    kSecCSContentInformationE = 1 << 4,
};
extern const SecRandomRef kSecRandomDefault;
extern CFStringRef kSecGuestAttributePid, kSecGuestAttributeCanonical, kSecGuestAttributeHash,
    kSecGuestAttributeMachPort, kSecGuestAttributeAudit, kSecGuestAttributeDynamicCode,
    kSecGuestAttributeDynamicCodeInfoPlist, kSecGuestAttributeArchitecture,
    kSecGuestAttributeSubarchitecture;
extern CFStringRef kSecCodeAttributeArchitecture, kSecCodeAttributeSubarchitecture,
    kSecCodeAttributeUniversalFileOffset, kSecCodeAttributeBundleVersion;
extern CFStringRef kSecCodeInfoIdentifier, kSecCodeInfoFormat, kSecCodeInfoFlags,
    kSecCodeInfoDigestAlgorithm, kSecCodeInfoDigestAlgorithms, kSecCodeInfoSource,
    kSecCodeInfoTeamIdentifier, kSecCodeInfoCdHashes, kSecCodeInfoCdHashesFull,
    kSecCodeInfoUnique, kSecCodeInfoEntitlements, kSecCodeInfoEntitlementsDict,
    kSecCodeInfoMainExecutable, kSecCodeInfoCertificates, kSecCodeInfoChangedFiles,
    kSecCodeInfoCMS, kSecCodeInfoDesignatedRequirement, kSecCodeInfoImplicitDesignatedRequirement,
    kSecCodeInfoRequirements, kSecCodeInfoRequirementData, kSecCodeInfoPlatformIdentifier,
    kSecCodeInfoRuntimeVersion, kSecCodeInfoStatus, kSecCodeInfoTime, kSecCodeInfoTrust,
    kSecCodeInfoCodeDirectory, kSecCodeInfoCodeOffset, kSecCodeInfoDiskRepInfo,
    kSecCodeInfoSignatureVersion, kSecCodeInfoValidationCategory, kSecCodeInfoEntitlementsDER,
    kSecCodeInfoDefaultDesignatedLightweightCodeRequirement;

struct __SecCode {
    SecRuntimeBase base;
    uint32_t magic;
    CFURLRef url;
    pid_t pid;
    bool kernelGuest;
    CFDataRef detached;
    CFDataRef detachedRep;
};
struct __SecStaticCode {
    SecRuntimeBase base;
    uint32_t magic;
    CFURLRef url;
    CFDataRef detached;
    CFDataRef detachedRep;
};
struct __SecRequirement {
    SecRuntimeBase base;
    uint32_t magic;
    CFDataRef blob;
};
struct __SecTask {
    SecRuntimeBase base;
    uint32_t magic;
    pid_t pid;
};

static CFTypeID codeTypeID = 0, staticTypeID = 0, reqTypeID = 0, taskTypeIDE = 0;
static pthread_once_t typesOnce = PTHREAD_ONCE_INIT;

static void code_finalize(CFTypeRef cf) {
    struct __SecCode *c = (struct __SecCode *)cf;
    if (c->url) CFRelease(c->url);
    if (c->detached) CFRelease(c->detached);
    if (c->detachedRep) CFRelease(c->detachedRep);
}
static void static_finalize(CFTypeRef cf) {
    struct __SecStaticCode *c = (struct __SecStaticCode *)cf;
    if (c->url) CFRelease(c->url);
    if (c->detached) CFRelease(c->detached);
    if (c->detachedRep) CFRelease(c->detachedRep);
}
static void req_finalize(CFTypeRef cf) {
    struct __SecRequirement *r = (struct __SecRequirement *)cf;
    if (r->blob) CFRelease(r->blob);
}
static void register_types(void) {
    static const SecRuntimeClass codeClass = {0, "SecCode", NULL, NULL, code_finalize, NULL, NULL, NULL, NULL, NULL, NULL, 0};
    static const SecRuntimeClass staticClass = {0, "SecStaticCode", NULL, NULL, static_finalize, NULL, NULL, NULL, NULL, NULL, NULL, 0};
    static const SecRuntimeClass reqClass = {0, "SecRequirement", NULL, NULL, req_finalize, NULL, NULL, NULL, NULL, NULL, NULL, 0};
    static const SecRuntimeClass taskClass = {0, "SecTask", NULL, NULL, NULL, NULL, NULL, NULL, NULL, NULL, NULL, 0};
    codeTypeID = _CFRuntimeRegisterClass(&codeClass);
    staticTypeID = _CFRuntimeRegisterClass(&staticClass);
    reqTypeID = _CFRuntimeRegisterClass(&reqClass);
    taskTypeIDE = _CFRuntimeRegisterClass(&taskClass);
}
static void ensure_types(void) { pthread_once(&typesOnce, register_types); }

CFTypeID SecCodeGetTypeID(void) { ensure_types(); return codeTypeID; }
CFTypeID SecStaticCodeGetTypeID(void) { ensure_types(); return staticTypeID; }
CFTypeID SecRequirementGetTypeID(void) { ensure_types(); return reqTypeID; }
CFTypeID SecTaskGetTypeID(void) { ensure_types(); return taskTypeIDE; }

static struct __SecStaticCode *static_new(CFURLRef url) {
    ensure_types();
    struct __SecStaticCode *c = (struct __SecStaticCode *)_CFRuntimeCreateInstance(kCFAllocatorDefault, staticTypeID, sizeof(struct __SecStaticCode) - sizeof(SecRuntimeBase), NULL);
    if (!c) return NULL;
    c->magic = STATIC_MAGIC;
    c->url = url ? (CFURLRef)CFRetain(url) : NULL;
    return c;
}
static struct __SecCode *code_new(CFURLRef url, pid_t pid, bool kernelGuest) {
    ensure_types();
    struct __SecCode *c = (struct __SecCode *)_CFRuntimeCreateInstance(kCFAllocatorDefault, codeTypeID, sizeof(struct __SecCode) - sizeof(SecRuntimeBase), NULL);
    if (!c) return NULL;
    c->magic = CODE_MAGIC;
    c->url = url ? (CFURLRef)CFRetain(url) : NULL;
    c->pid = pid;
    c->kernelGuest = kernelGuest;
    return c;
}
static struct __SecRequirement *req_new(CFDataRef blob) {
    ensure_types();
    struct __SecRequirement *r = (struct __SecRequirement *)_CFRuntimeCreateInstance(kCFAllocatorDefault, reqTypeID, sizeof(struct __SecRequirement) - sizeof(SecRuntimeBase), NULL);
    if (!r) return NULL;
    r->magic = REQ_MAGIC;
    r->blob = blob ? (CFDataRef)CFRetain(blob) : NULL;
    return r;
}

static bool url_to_path(CFURLRef url, char *buf, size_t sz) {
    return url && CFURLGetFileSystemRepresentation(url, true, (UInt8 *)buf, sz);
}
static bool path_exists(CFURLRef url) {
    char path[4096];
    struct stat st;
    return url_to_path(url, path, sizeof path) && stat(path, &st) == 0;
}
static CFURLRef url_for_pid(pid_t pid) {
    char path[4096];
    if (pid <= 0) return NULL;
    if (proc_pidpath(pid, path, sizeof path) <= 0) return NULL;
    return CFURLCreateFromFileSystemRepresentation(kCFAllocatorDefault, (const UInt8 *)path, (CFIndex)strlen(path), false);
}
static CFURLRef self_url(void) {
    char path[4096];
    uint32_t sz = sizeof path;
    if (_NSGetExecutablePath(path, &sz) != 0) return NULL;
    return CFURLCreateFromFileSystemRepresentation(kCFAllocatorDefault, (const UInt8 *)path, (CFIndex)strlen(path), false);
}
static bool code_url_of(CFTypeRef any, CFURLRef *urlOut, bool *isCodeOut) {
    if (!any) return false;
    if (((struct __SecCode *)any)->magic == CODE_MAGIC) {
        struct __SecCode *c = (struct __SecCode *)any;
        *isCodeOut = true;
        if (c->url) { *urlOut = c->url; return true; }
        if (c->pid > 0) {
            CFURLRef u = url_for_pid(c->pid);
            if (u) { *urlOut = u; return true; }
        }
        return false;
    }
    if (((struct __SecStaticCode *)any)->magic == STATIC_MAGIC) {
        *isCodeOut = false;
        *urlOut = ((struct __SecStaticCode *)any)->url;
        return *urlOut != NULL;
    }
    return false;
}

/* ---------------- signature parsing ---------------- */

typedef struct {
    uint32_t cpu, sub, sliceOff;
    bool signedCode;
    char *identifier, *team;
    uint32_t flags, version;
    int hashType;
    uint8_t platform;
    uint32_t runtime;
    uint8_t fullHash[48];
    int fullHashLen;
    const uint8_t *cdBlob;
    uint32_t cdLen;
    const uint8_t *entBlob;
    uint32_t entLen;
    const uint8_t *entDerBlob;
    uint32_t entDerLen;
    const uint8_t *reqBlob;
    uint32_t reqLen;
    const uint8_t *cms;
    uint32_t cmsLen;
    bool haveBuildVer;
    uint32_t bvPlatform, bvMinos, bvSdk;
    bool hasResourceDir;
} SliceInfo;

typedef struct {
    bool isMachO;
    bool fat;
    char format[96];
    SliceInfo slices[16];
    int nslices;
    int chosen;
} SigInfo;

static void sig_free(SigInfo *si) {
    for (int i = 0; i < si->nslices; i++) {
        free(si->slices[i].identifier);
        free(si->slices[i].team);
    }
    memset(si, 0, sizeof *si);
}
static uint32_t be32(const uint8_t *p) { return ((uint32_t)p[0] << 24) | ((uint32_t)p[1] << 16) | ((uint32_t)p[2] << 8) | p[3]; }
static void putbe32(uint8_t *p, uint32_t v) { p[0] = (v >> 24) & 0xff; p[1] = (v >> 16) & 0xff; p[2] = (v >> 8) & 0xff; p[3] = v & 0xff; }

static const char *cpu_name(uint32_t cpu, uint32_t sub) {
    if (cpu == CPU_TYPE_ARM64) return ((sub & 0xff) == 2) ? "arm64e" : "arm64";
    if (cpu == CPU_TYPE_X86_64) return "x86_64";
    if (cpu == CPU_TYPE_ARM) return "arm";
    if (cpu == CPU_TYPE_X86) return "i386";
    if (cpu == CPU_TYPE_POWERPC64) return "ppc64";
    if (cpu == CPU_TYPE_POWERPC) return "ppc";
    return "unknown";
}

static char *xstrdup_range(const uint8_t *p, size_t maxlen) {
    size_t n = 0;
    while (n < maxlen && p[n]) n++;
    char *s = malloc(n + 1);
    if (s) { memcpy(s, p, n); s[n] = 0; }
    return s;
}

static void parse_slice(const uint8_t *slice, size_t sliceLen, uint32_t sliceOff, SliceInfo *si) {
    memset(si, 0, sizeof *si);
    si->sliceOff = sliceOff;
    if (sliceLen < sizeof(struct mach_header_64)) return;
    const struct mach_header_64 *mh = (const struct mach_header_64 *)slice;
    si->cpu = mh->cputype;
    si->sub = mh->cpusubtype;
    if (mh->magic != MH_MAGIC_64 && mh->magic != MH_MAGIC) return;
    const uint8_t *cmd = slice + (mh->magic == MH_MAGIC_64 ? sizeof(struct mach_header_64) : sizeof(struct mach_header));
    const uint8_t *end = cmd + mh->sizeofcmds;
    if (end > slice + sliceLen) end = slice + sliceLen;
    uint32_t sigOff = 0, sigSize = 0;
    for (uint32_t i = 0; i < mh->ncmds; i++) {
        if (cmd + sizeof(struct load_command) > end) break;
        const struct load_command *lc = (const struct load_command *)cmd;
        if (lc->cmdsize < sizeof(struct load_command) || cmd + lc->cmdsize > end) break;
        if (lc->cmd == LC_CODE_SIGNATURE && lc->cmdsize >= sizeof(struct linkedit_data_command)) {
            const struct linkedit_data_command *ld = (const struct linkedit_data_command *)cmd;
            sigOff = ld->dataoff;
            sigSize = ld->datasize;
        } else if (lc->cmd == LC_BUILD_VERSION && lc->cmdsize >= 24) {
            const uint32_t *w = (const uint32_t *)(cmd + 8);
            si->bvPlatform = w[0]; si->bvMinos = w[1]; si->bvSdk = w[2];
            si->haveBuildVer = true;
        } else if ((lc->cmd == LC_VERSION_MIN_MACOSX || lc->cmd == LC_VERSION_MIN_IPHONEOS) && lc->cmdsize >= 16) {
            const uint32_t *w = (const uint32_t *)(cmd + 8);
            si->bvPlatform = (lc->cmd == LC_VERSION_MIN_MACOSX) ? 1 : 2;
            si->bvMinos = w[0]; si->bvSdk = w[1];
            si->haveBuildVer = true;
        }
        cmd += lc->cmdsize;
    }
    if (!sigOff || !sigSize || (size_t)sigOff + sigSize > sliceLen) return;
    const uint8_t *sb = slice + sigOff;
    if (sigSize < 12 || be32(sb) != 0xfade0cc0) return;
    uint32_t count = be32(sb + 8);
    for (uint32_t i = 0; i < count; i++) {
        if (12 + 8 * i + 8 > sigSize) break;
        uint32_t type = be32(sb + 12 + 8 * i);
        uint32_t off = be32(sb + 16 + 8 * i);
        if (off + 8 > sigSize || off >= sigSize) continue;
        const uint8_t *blob = sb + off;
        uint32_t blen = be32(blob + 4);
        if (blen < 8 || off + blen > sigSize) continue;
        if (type == 0 && blen >= 44) {
            const uint8_t *cd = blob;
            uint32_t version = be32(cd + 8);
            si->flags = be32(cd + 12);
            uint32_t identOff = be32(cd + 20);
            uint8_t hashType = cd[37];
            si->version = version;
            si->hashType = hashType;
            si->platform = cd[38];
            if (version >= 0x20500 && blen >= 92) si->runtime = be32(cd + 88);
            si->cdBlob = cd;
            si->cdLen = blen;
            si->signedCode = true;
            if (identOff < blen) si->identifier = xstrdup_range(cd + identOff, blen - identOff);
            if (version >= 0x20200 && blen >= 52) {
                uint32_t teamOff = be32(cd + 48);
                if (teamOff && teamOff < blen) si->team = xstrdup_range(cd + teamOff, blen - teamOff);
            }
            uint8_t full[48];
            uint32_t mdlen = 0;
            if (hashType == 1) { CC_SHA1(cd, blen, full); mdlen = 20; }
            else if (hashType == 2 || hashType == 3) { CC_SHA256(cd, blen, full); mdlen = 32; }
            else if (hashType == 4) { CC_SHA384(cd, blen, full); mdlen = 48; }
            si->fullHashLen = (int)mdlen;
            if (mdlen) memcpy(si->fullHash, full, mdlen < sizeof si->fullHash ? mdlen : sizeof si->fullHash);
        } else if (type == 3) {
            si->hasResourceDir = true;
        } else if (type == 2) {
            si->reqBlob = blob; si->reqLen = blen;
        } else if (type == 5) {
            si->entBlob = blob; si->entLen = blen;
        } else if (type == 7) {
            si->entDerBlob = blob; si->entDerLen = blen;
        } else if (type == 0x10000) {
            si->cms = blob + 8;
            si->cmsLen = blen > 8 ? blen - 8 : 0;
        }
    }
}

static bool parse_signature(const uint8_t *data, size_t len, SigInfo *out) {
    memset(out, 0, sizeof *out);
    out->chosen = -1;
    if (len < 4) return false;
    uint32_t magic = *(const uint32_t *)data;
    uint32_t magicBE = be32(data);
    if (magicBE == FAT_MAGIC || magicBE == FAT_CIGAM) {
        out->fat = true;
        if (len < sizeof(struct fat_header)) return false;
        const struct fat_header *fh = (const struct fat_header *)data;
        uint32_t n = be32((const uint8_t *)&fh->nfat_arch);
        const struct fat_arch *fa = (const struct fat_arch *)(data + sizeof(struct fat_header));
        size_t p = (size_t)snprintf(out->format, sizeof out->format, "Mach-O universal (");
        for (uint32_t i = 0; i < n && out->nslices < 16; i++) {
            uint32_t off = be32((const uint8_t *)&fa[i].offset);
            uint32_t sz = be32((const uint8_t *)&fa[i].size);
            uint32_t cpu = be32((const uint8_t *)&fa[i].cputype);
            uint32_t sub = be32((const uint8_t *)&fa[i].cpusubtype);
            if (p < sizeof out->format) p += (size_t)snprintf(out->format + p, sizeof out->format - p, "%s%s", i ? " " : "", cpu_name(cpu, sub));
            if ((size_t)off + sz <= len && sz >= sizeof(struct mach_header_64)) {
                parse_slice(data + off, sz, off, &out->slices[out->nslices++]);
            }
        }
        if (p < sizeof out->format) snprintf(out->format + p, sizeof out->format - p, ")");
        out->isMachO = true;
    } else {
        const struct mach_header_64 *mh = (const struct mach_header_64 *)data;
        if (len < sizeof(struct mach_header_64) || (mh->magic != MH_MAGIC_64 && mh->magic != MH_MAGIC)) return false;
        out->isMachO = true;
        snprintf(out->format, sizeof out->format, "Mach-O thin (%s)", cpu_name(mh->cputype, mh->cpusubtype));
        parse_slice(data, len, 0, &out->slices[out->nslices++]);
    }
    /* chosen slice: native arch preference */
    int best = -1, bestRank = 100;
    for (int i = 0; i < out->nslices; i++) {
        SliceInfo *s = &out->slices[i];
        if (!s->signedCode) continue;
        int rank = 50;
#if defined(__arm64__)
        if (s->cpu == CPU_TYPE_ARM64) rank = ((s->sub & 0xff) == 2) ? 0 : 1;
#elif defined(__x86_64__)
        if (s->cpu == CPU_TYPE_X86_64) rank = 0;
#else
        if (s->cpu == CPU_TYPE_ARM64 || s->cpu == CPU_TYPE_X86_64) rank = 0;
#endif
        if (rank < bestRank) { bestRank = rank; best = i; }
    }
    if (best < 0) {
        for (int i = 0; i < out->nslices; i++) if (out->slices[i].signedCode) { best = i; break; }
    }
    out->chosen = best;
    (void)magic;
    return true;
}

static bool load_file(CFURLRef url, uint8_t **out, size_t *outLen) {
    char path[4096];
    if (!url_to_path(url, path, sizeof path)) return false;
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

/* ordered slice indices: chosen first, then file order (signed only) */
static int ordered_slices(SigInfo *si, int *idx) {
    int n = 0;
    if (si->chosen >= 0) idx[n++] = si->chosen;
    for (int i = 0; i < si->nslices; i++) {
        if (i == si->chosen || !si->slices[i].signedCode) continue;
        idx[n++] = i;
    }
    return n;
}
static int trunc_len(SliceInfo *s) { return s->fullHashLen >= 20 ? 20 : s->fullHashLen; }

/* ---------------- requirement expressions ---------------- */

enum {
    R_FALSE = 0, R_TRUE = 1, R_IDENT = 2, R_ANCHOR_APPLE = 3, R_INFO = 10,
    R_AND = 6, R_OR = 7, R_CDHASH = 8, R_NOT = 9, R_CERT_GENERIC = 11, R_ANCHOR_TRUSTED = 13,
    R_CERT_FIELD = 14, R_ANCHOR_GENERIC = 15, R_NOTARIZED = 21,
};
typedef struct RExpr {
    int kind;
    char *str;
    uint8_t *data;
    uint32_t dataLen;
    int32_t slot;
    char *field;
    int match;
    struct RExpr *l, *r;
} RExpr;

static RExpr *rexpr_new(int kind) {
    RExpr *e = calloc(1, sizeof *e);
    if (e) e->kind = kind;
    return e;
}
static void rexpr_free(RExpr *e) {
    if (!e) return;
    free(e->str); free(e->data); free(e->field);
    rexpr_free(e->l); rexpr_free(e->r);
    free(e);
}
static RExpr *rexpr_clone(RExpr *e) {
    if (!e) return NULL;
    RExpr *c = rexpr_new(e->kind);
    if (!c) return NULL;
    c->str = e->str ? strdup(e->str) : NULL;
    c->field = e->field ? strdup(e->field) : NULL;
    if (e->data && e->dataLen) { c->data = malloc(e->dataLen); if (c->data) memcpy(c->data, e->data, e->dataLen); c->dataLen = e->dataLen; }
    c->slot = e->slot; c->match = e->match;
    c->l = rexpr_clone(e->l); c->r = rexpr_clone(e->r);
    return c;
}

/* growable byte buffer */
typedef struct { uint8_t *buf; size_t len, cap; } Buf;
static bool buf_put(Buf *b, const void *p, size_t n) {
    if (b->len + n > b->cap) {
        size_t nc = b->cap ? b->cap * 2 : 256;
        while (nc < b->len + n) nc *= 2;
        uint8_t *nb = realloc(b->buf, nc);
        if (!nb) return false;
        b->buf = nb; b->cap = nc;
    }
    memcpy(b->buf + b->len, p, n);
    b->len += n;
    return true;
}
static bool buf_word(Buf *b, uint32_t v) { uint8_t t[4]; putbe32(t, v); return buf_put(b, t, 4); }
static bool buf_data_padded(Buf *b, const uint8_t *p, size_t n) {
    if (!buf_word(b, (uint32_t)n)) return false;
    if (!buf_put(b, p, n)) return false;
    size_t pad = (4 - (n & 3)) & 3;
    static const uint8_t zeros[3] = {0, 0, 0};
    return pad ? buf_put(b, zeros, pad) : true;
}

static bool rexpr_encode(RExpr *e, Buf *b) {
    if (!buf_word(b, (uint32_t)e->kind)) return false;
    switch (e->kind) {
    case R_FALSE: case R_TRUE: case R_ANCHOR_APPLE: case R_ANCHOR_TRUSTED: case R_ANCHOR_GENERIC: case R_NOTARIZED:
        return true;
    case R_IDENT:
        return buf_data_padded(b, (const uint8_t *)(e->str ? e->str : ""), e->str ? strlen(e->str) : 0);
    case R_INFO:
        if (!buf_data_padded(b, (const uint8_t *)(e->field ? e->field : ""), e->field ? strlen(e->field) : 0)) return false;
        if (!buf_word(b, (uint32_t)e->match)) return false;
        if (e->match == 1) return buf_data_padded(b, (const uint8_t *)(e->str ? e->str : ""), e->str ? strlen(e->str) : 0);
        return true;
    case R_CDHASH:
        return buf_data_padded(b, e->data ? e->data : (const uint8_t *)"", e->dataLen);
    case R_AND: case R_OR:
        return rexpr_encode(e->l, b) && rexpr_encode(e->r, b);
    case R_NOT:
        return rexpr_encode(e->l, b);
    case R_CERT_FIELD: {
        if (!buf_word(b, (uint32_t)e->slot)) return false;
        if (!buf_data_padded(b, e->data ? e->data : (const uint8_t *)"", e->dataLen)) return false;
        if (!buf_word(b, (uint32_t)e->match)) return false;
        if (e->match == 1) return buf_data_padded(b, (const uint8_t *)(e->str ? e->str : ""), e->str ? strlen(e->str) : 0);
        return true;
    }
    case R_CERT_GENERIC: {
        if (!buf_word(b, (uint32_t)e->slot)) return false;
        if (!buf_data_padded(b, (const uint8_t *)(e->field ? e->field : ""), e->field ? strlen(e->field) : 0)) return false;
        if (!buf_word(b, (uint32_t)e->match)) return false;
        if (e->match == 1) return buf_data_padded(b, (const uint8_t *)(e->str ? e->str : ""), e->str ? strlen(e->str) : 0);
        return true;
    }
    default:
        return false;
    }
}
static CFDataRef rexpr_to_blob(RExpr *e) {
    Buf b = {0, 0, 0};
    if (!buf_word(&b, 0xfade0c00u) || !buf_word(&b, 0) || !buf_word(&b, 1) || !rexpr_encode(e, &b)) {
        free(b.buf);
        return NULL;
    }
    putbe32(b.buf + 4, (uint32_t)b.len);
    CFDataRef d = CFDataCreate(kCFAllocatorDefault, b.buf, (CFIndex)b.len);
    free(b.buf);
    return d;
}

typedef struct { const uint8_t *p; size_t len, pos; } Cursor;
static bool cur_word(Cursor *c, uint32_t *v) {
    if (c->pos + 4 > c->len) return false;
    *v = be32(c->p + c->pos);
    c->pos += 4;
    return true;
}
static bool cur_data(Cursor *c, const uint8_t **ptr, uint32_t *n) {
    uint32_t len;
    if (!cur_word(c, &len)) return false;
    if (c->pos + len > c->len) return false;
    *ptr = c->p + c->pos;
    *n = len;
    c->pos += len;
    c->pos += (4 - (len & 3)) & 3;
    if (c->pos > c->len) c->pos = c->len;
    return true;
}
static RExpr *rexpr_decode_expr(Cursor *c);
static char *oid_der_to_text(const uint8_t *d, uint32_t n) {
    char out[256];
    if (!d || n < 1) return NULL;
    unsigned a = d[0] / 40, b = d[0] % 40;
    if (a > 2) { a = 2; b = d[0] - 80u; }
    size_t len = (size_t)snprintf(out, sizeof out, "%u.%u", a, b);
    uint64_t v = 0;
    bool pending = false;
    for (uint32_t i = 1; i < n; i++) {
        v = (v << 7) | (d[i] & 0x7f);
        pending = true;
        if (!(d[i] & 0x80)) {
            int w = snprintf(out + len, sizeof out - len, ".%llu", (unsigned long long)v);
            if (w < 0 || (size_t)w >= sizeof out - len) return NULL;
            len += (size_t)w;
            v = 0;
            pending = false;
        }
    }
    return pending ? NULL : strdup(out);
}
static bool oid_text_into_expr(RExpr *e, const char *text) {
    if (!text) return false;
    uint32_t arcs[64];
    int n = 0;
    const char *p = text;
    while (*p) {
        if (!isdigit((unsigned char)*p)) return false;
        char *end = NULL;
        unsigned long v = strtoul(p, &end, 10);
        if (end == p || v > 0xfffffffful || n >= 64) return false;
        arcs[n++] = (uint32_t)v;
        p = end;
        if (*p == '.') p++;
        else if (*p) return false;
    }
    if (n < 2 || arcs[0] > 2 || arcs[1] > 39) return false;
    Buf b = {0, 0, 0};
    uint8_t first = (uint8_t)(arcs[0] * 40 + arcs[1]);
    if (!buf_put(&b, &first, 1)) { free(b.buf); return false; }
    for (int i = 2; i < n; i++) {
        uint32_t v = arcs[i];
        uint8_t tmp[5];
        int k = 0;
        do { tmp[k++] = (uint8_t)(v & 0x7f); v >>= 7; } while (v);
        while (k-- > 0) {
            uint8_t byte = (uint8_t)(tmp[k] | (k ? 0x80 : 0));
            if (!buf_put(&b, &byte, 1)) { free(b.buf); return false; }
        }
    }
    e->data = b.buf;
    e->dataLen = (uint32_t)b.len;
    return true;
}
static RExpr *rexpr_decode_expr(Cursor *c) {
    uint32_t op;
    if (!cur_word(c, &op)) return NULL;
    RExpr *e = rexpr_new((int)op);
    if (!e) return NULL;
    const uint8_t *ptr;
    uint32_t n;
    switch ((int)op) {
    case R_FALSE: case R_TRUE: case R_ANCHOR_APPLE: case R_ANCHOR_TRUSTED: case R_ANCHOR_GENERIC: case R_NOTARIZED:
        return e;
    case R_IDENT:
        if (!cur_data(c, &ptr, &n)) goto fail;
        e->str = xstrdup_range(ptr, n);
        if (e->str && strlen(e->str) != n) { /* embedded NUL: keep non-terminated copy */ free(e->str); e->str = malloc(n + 1); memcpy(e->str, ptr, n); e->str[n] = 0; }
        return e;
    case R_INFO: {
        uint32_t match;
        if (!cur_data(c, &ptr, &n)) goto fail;
        e->field = xstrdup_range(ptr, n);
        if (!cur_word(c, &match)) goto fail;
        e->match = (int)match;
        if (match == 1) {
            if (!cur_data(c, &ptr, &n)) goto fail;
            e->str = xstrdup_range(ptr, n);
        }
        return e;
    }
    case R_CDHASH:
        if (!cur_data(c, &ptr, &n)) goto fail;
        e->data = malloc(n ? n : 1);
        if (e->data) memcpy(e->data, ptr, n);
        e->dataLen = n;
        return e;
    case R_AND: case R_OR:
        e->l = rexpr_decode_expr(c);
        if (!e->l) goto fail;
        e->r = rexpr_decode_expr(c);
        if (!e->r) goto fail;
        return e;
    case R_NOT:
        e->l = rexpr_decode_expr(c);
        if (!e->l) goto fail;
        return e;
    case R_CERT_FIELD: {
        uint32_t slot, match;
        if (!cur_word(c, &slot)) goto fail;
        if (!cur_data(c, &ptr, &n)) goto fail;
        e->slot = (int32_t)slot;
        if (n) {
            e->data = malloc(n);
            if (e->data) memcpy(e->data, ptr, n);
            e->dataLen = n;
            e->field = oid_der_to_text(ptr, n);
        }
        if (!cur_word(c, &match)) goto fail;
        e->match = (int)match;
        if (match == 1) {
            if (!cur_data(c, &ptr, &n)) goto fail;
            e->str = xstrdup_range(ptr, n);
        }
        return e;
    }
    case R_CERT_GENERIC: {
        uint32_t slot, match;
        if (!cur_word(c, &slot)) goto fail;
        if (!cur_data(c, &ptr, &n)) goto fail;
        e->field = xstrdup_range(ptr, n);
        if (!cur_word(c, &match)) goto fail;
        e->slot = (int32_t)slot;
        e->match = (int)match;
        if (match == 1) {
            if (!cur_data(c, &ptr, &n)) goto fail;
            e->str = xstrdup_range(ptr, n);
        }
        return e;
    }
    default:
        goto fail;
    }
fail:
    rexpr_free(e);
    return NULL;
}
static RExpr *rexpr_from_blob(const uint8_t *data, size_t len) {
    if (len < 12 || be32(data) != 0xfade0c00u) return NULL;
    if (be32(data + 4) != len) return NULL;
    Cursor c = { data + 8, len - 8, 0 };
    uint32_t kind;
    if (!cur_word(&c, &kind) || kind != 1) return NULL;
    RExpr *e = rexpr_decode_expr(&c);
    if (!e) return NULL;
    if (c.pos != c.len) { rexpr_free(e); return NULL; }
    return e;
}

/* decompile */
typedef struct { char *buf; size_t len, cap; } StrBuf;
static void sb_putn(StrBuf *s, const char *p, size_t n) {
    if (s->len + n + 1 > s->cap) {
        size_t nc = s->cap ? s->cap * 2 : 256;
        while (nc < s->len + n + 1) nc *= 2;
        s->buf = realloc(s->buf, nc);
        s->cap = nc;
    }
    if (!s->buf) return;
    memcpy(s->buf + s->len, p, n);
    s->len += n;
    s->buf[s->len] = 0;
}
static void sb_puts(StrBuf *s, const char *p) { if (p) sb_putn(s, p, strlen(p)); }
static bool bare_safe(const char *s) {
    if (!s || !*s) return false;
    for (const char *p = s; *p; p++) {
        char ch = *p;
        if (!((ch >= 'a' && ch <= 'z') || (ch >= 'A' && ch <= 'Z') || (ch >= '0' && ch <= '9') || ch == '-' || ch == '_')) return false;
    }
    return true;
}
static void sb_put_value(StrBuf *s, const char *v) {
    if (!v) v = "";
    if (bare_safe(v)) { sb_puts(s, v); return; }
    sb_puts(s, "\"");
    for (const char *p = v; *p; p++) {
        if (*p == '"' || *p == '\\') sb_puts(s, "\\");
        sb_putn(s, p, 1);
    }
    sb_puts(s, "\"");
}
static int rexpr_prec(RExpr *e) {
    switch (e->kind) {
    case R_OR: return 1;
    case R_AND: return 2;
    case R_NOT: return 3;
    default: return 4;
    }
}
static void rexpr_render(RExpr *e, StrBuf *s, int parentPrec) {
    bool paren = rexpr_prec(e) < parentPrec;
    if (paren) sb_puts(s, "(");
    char tmp[128];
    switch (e->kind) {
    case R_FALSE: sb_puts(s, "never"); break;
    case R_TRUE: sb_puts(s, "always"); break;
    case R_IDENT: sb_puts(s, "identifier "); sb_put_value(s, e->str); break;
    case R_CDHASH: {
        sb_puts(s, "cdhash H\"");
        for (uint32_t i = 0; i < e->dataLen; i++) { snprintf(tmp, sizeof tmp, "%02x", e->data[i]); sb_puts(s, tmp); }
        sb_puts(s, "\"");
        break;
    }
    case R_ANCHOR_APPLE: sb_puts(s, "anchor apple"); break;
    case R_ANCHOR_GENERIC: sb_puts(s, "anchor apple generic"); break;
    case R_ANCHOR_TRUSTED: sb_puts(s, "anchor trusted"); break;
    case R_NOTARIZED: sb_puts(s, "notarized"); break;
    case R_INFO:
        sb_puts(s, "info[");
        sb_puts(s, e->field ? e->field : "");
        sb_puts(s, "]");
        if (e->match == 0) sb_puts(s, " /* exists */");
        else { sb_puts(s, " = "); sb_put_value(s, e->str); }
        break;
    case R_AND:
        rexpr_render(e->l, s, 2); sb_puts(s, " and "); rexpr_render(e->r, s, 2);
        break;
    case R_OR:
        rexpr_render(e->l, s, 1); sb_puts(s, " or "); rexpr_render(e->r, s, 1);
        break;
    case R_NOT:
        sb_puts(s, "! "); rexpr_render(e->l, s, 3);
        break;
    case R_CERT_FIELD: case R_CERT_GENERIC: {
        sb_puts(s, "certificate ");
        if (e->slot == -1) sb_puts(s, "root");
        else if (e->slot == 0) sb_puts(s, "leaf");
        else { snprintf(tmp, sizeof tmp, "%d", (int)e->slot); sb_puts(s, tmp); }
        sb_puts(s, "[");
        if (e->kind == R_CERT_FIELD) { sb_puts(s, "field."); sb_puts(s, e->field ? e->field : ""); }
        else sb_puts(s, e->field ? e->field : "");
        sb_puts(s, "]");
        if (e->match == 0) sb_puts(s, " /* exists */");
        else { sb_puts(s, " = "); sb_put_value(s, e->str); }
        break;
    }
    default: sb_puts(s, "never"); break;
    }
    if (paren) sb_puts(s, ")");
}
static CFStringRef rexpr_to_string(RExpr *e) {
    StrBuf s = {0, 0, 0};
    rexpr_render(e, &s, 0);
    CFStringRef r = CFStringCreateWithCString(kCFAllocatorDefault, s.buf ? s.buf : "", kCFStringEncodingUTF8);
    free(s.buf);
    return r;
}

/* requirement text parser (legacy grammar accepted by the host) */
typedef struct { const char *p; } RParser;
static void rp_skip(RParser *rp) {
    for (;;) {
        while (*rp->p && isspace((unsigned char)*rp->p)) rp->p++;
        if (rp->p[0] == '/' && rp->p[1] == '*') {
            const char *end = strstr(rp->p + 2, "*/");
            if (!end) { rp->p += strlen(rp->p); return; }
            rp->p = end + 2;
            continue;
        }
        return;
    }
}
static bool rp_word(RParser *rp, char *out, size_t outsz) {
    rp_skip(rp);
    size_t n = 0;
    while (rp->p[n] && (isalnum((unsigned char)rp->p[n]) || rp->p[n] == '_' || rp->p[n] == '-' || rp->p[n] == '.')) {
        if (n + 1 < outsz) out[n] = rp->p[n];
        n++;
    }
    if (!n) return false;
    if (outsz) out[n < outsz ? n : outsz - 1] = 0;
    rp->p += n;
    return true;
}
static bool rp_peek_word(RParser *rp, const char *want) {
    RParser save = *rp;
    char w[64];
    bool ok = rp_word(rp, w, sizeof w) && strcmp(w, want) == 0;
    *rp = save;
    return ok;
}
static char *rp_string(RParser *rp) {
    rp_skip(rp);
    if (*rp->p == '"') {
        rp->p++;
        StrBuf s = {0, 0, 0};
        while (*rp->p && *rp->p != '"') {
            char ch = *rp->p++;
            if (ch == '\\' && (*rp->p == '"' || *rp->p == '\\')) ch = *rp->p++;
            sb_putn(&s, &ch, 1);
        }
        if (*rp->p != '"') { free(s.buf); return NULL; }
        rp->p++;
        if (!s.buf) { s.buf = strdup(""); }
        return s.buf;
    }
    char w[1024];
    if (!rp_word(rp, w, sizeof w)) return NULL;
    if (!isalpha((unsigned char)w[0])) return NULL;
    return strdup(w);
}
static RExpr *rp_parse_expr(RParser *rp);
static RExpr *rp_parse_primary(RParser *rp) {
    rp_skip(rp);
    if (*rp->p == '(') {
        rp->p++;
        RExpr *e = rp_parse_expr(rp);
        if (!e) return NULL;
        rp_skip(rp);
        if (*rp->p != ')') { rexpr_free(e); return NULL; }
        rp->p++;
        return e;
    }
    char w[128];
    if (!rp_word(rp, w, sizeof w)) return NULL;
    if (!strcmp(w, "true") || !strcmp(w, "always")) return rexpr_new(R_TRUE);
    if (!strcmp(w, "false") || !strcmp(w, "never")) return rexpr_new(R_FALSE);
    if (!strcmp(w, "identifier")) {
        char *v = rp_string(rp);
        if (!v) return NULL;
        RExpr *e = rexpr_new(R_IDENT);
        if (e) e->str = v; else free(v);
        return e;
    }
    if (!strcmp(w, "cdhash")) {
        rp_skip(rp);
        if (*rp->p != 'H') return NULL;
        rp->p++;
        char *hx = rp_string(rp);
        if (!hx) return NULL;
        size_t hl = strlen(hx);
        if ((hl % 2) || hl < 40 || hl > 64) { free(hx); return NULL; }
        RExpr *e = rexpr_new(R_CDHASH);
        if (!e) { free(hx); return NULL; }
        e->data = malloc(hl / 2);
        e->dataLen = (uint32_t)(hl / 2);
        for (size_t i = 0; i < hl / 2; i++) {
            char a = hx[2 * i], b = hx[2 * i + 1];
            int va = (a >= '0' && a <= '9') ? a - '0' : (a >= 'a' && a <= 'f') ? a - 'a' + 10 : (a >= 'A' && a <= 'F') ? a - 'A' + 10 : -1;
            int vb = (b >= '0' && b <= '9') ? b - '0' : (b >= 'a' && b <= 'f') ? b - 'a' + 10 : (b >= 'A' && b <= 'F') ? b - 'A' + 10 : -1;
            if (va < 0 || vb < 0) { free(hx); rexpr_free(e); return NULL; }
            e->data[i] = (uint8_t)((va << 4) | vb);
        }
        free(hx);
        return e;
    }
    if (!strcmp(w, "anchor")) {
        char a[64];
        if (!rp_word(rp, a, sizeof a)) return NULL;
        if (!strcmp(a, "trusted")) return rexpr_new(R_ANCHOR_TRUSTED);
        if (strcmp(a, "apple")) return NULL;
        RExpr *e;
        if (rp_peek_word(rp, "generic")) {
            char g[64];
            rp_word(rp, g, sizeof g);
            e = rexpr_new(R_ANCHOR_GENERIC);
        } else {
            e = rexpr_new(R_ANCHOR_APPLE);
        }
        return e;
    }
    if (!strcmp(w, "notarized")) return rexpr_new(R_NOTARIZED);
    if (!strcmp(w, "info")) {
        rp_skip(rp);
        if (*rp->p != '[') return NULL;
        rp->p++;
        const char *close = strchr(rp->p, ']');
        if (!close) return NULL;
        size_t flen = (size_t)(close - rp->p);
        char *field = malloc(flen + 1);
        if (!field) return NULL;
        memcpy(field, rp->p, flen);
        field[flen] = 0;
        rp->p = close + 1;
        RExpr *e = rexpr_new(R_INFO);
        if (!e) { free(field); return NULL; }
        e->field = field;
        if (rp_peek_word(rp, "exists")) {
            char ex[64];
            rp_word(rp, ex, sizeof ex);
            e->match = 0;
            return e;
        }
        rp_skip(rp);
        if (*rp->p != '=') { rexpr_free(e); return NULL; }
        rp->p++;
        if (*rp->p == '=') rp->p++;
        e->str = rp_string(rp);
        if (!e->str) { rexpr_free(e); return NULL; }
        e->match = 1;
        return e;
    }
    if (!strcmp(w, "certificate")) {
        char slotw[64];
        if (!rp_word(rp, slotw, sizeof slotw)) return NULL;
        int32_t slot;
        if (!strcmp(slotw, "leaf")) slot = 0;
        else if (!strcmp(slotw, "root")) slot = -1;
        else {
            char *endp = NULL;
            long v = strtol(slotw, &endp, 10);
            if (!endp || *endp) return NULL;
            slot = (int32_t)v;
        }
        rp_skip(rp);
        if (*rp->p != '[') return NULL;
        rp->p++;
        const char *close = strchr(rp->p, ']');
        if (!close) return NULL;
        size_t flen = (size_t)(close - rp->p);
        while (flen && isspace((unsigned char)rp->p[0])) { rp->p++; flen--; }
        while (flen && isspace((unsigned char)rp->p[flen - 1])) flen--;
        char *field = malloc(flen + 1);
        if (!field) return NULL;
        memcpy(field, rp->p, flen);
        field[flen] = 0;
        rp->p = close + 1;
        int kind;
        char *genericField = NULL;
        if (!strncmp(field, "field.", 6)) kind = R_CERT_FIELD;
        else if (!strncmp(field, "subject.", 8)) { kind = R_CERT_GENERIC; genericField = field; }
        else { free(field); return NULL; }
        RExpr *e = rexpr_new(kind);
        if (!e) { free(field); return NULL; }
        e->slot = slot;
        if (kind == R_CERT_GENERIC) e->field = genericField;
        else if (kind == R_CERT_FIELD) {
            e->field = strdup(field + 6);
            oid_text_into_expr(e, e->field);
            free(field);
        } else free(field);
        if (rp_peek_word(rp, "exists")) {
            char ex[64];
            rp_word(rp, ex, sizeof ex);
            e->match = 0;
            return e;
        }
        rp_skip(rp);
        if (*rp->p != '=') { rexpr_free(e); return NULL; }
        rp->p++;
        if (*rp->p == '=') rp->p++;
        e->str = rp_string(rp);
        if (!e->str) { rexpr_free(e); return NULL; }
        e->match = 1;
        return e;
    }
    return NULL;
}
static RExpr *rp_parse_unary(RParser *rp) {
    rp_skip(rp);
    if (*rp->p == '!') {
        rp->p++;
        RExpr *inner = rp_parse_unary(rp);
        if (!inner) return NULL;
        RExpr *e = rexpr_new(R_NOT);
        if (!e) { rexpr_free(inner); return NULL; }
        e->l = inner;
        return e;
    }
    return rp_parse_primary(rp);
}
static RExpr *rp_parse_and(RParser *rp) {
    RExpr *l = rp_parse_unary(rp);
    if (!l) return NULL;
    while (rp_peek_word(rp, "and")) {
        char w[16];
        rp_word(rp, w, sizeof w);
        RExpr *r = rp_parse_unary(rp);
        if (!r) { rexpr_free(l); return NULL; }
        RExpr *e = rexpr_new(R_AND);
        if (!e) { rexpr_free(l); rexpr_free(r); return NULL; }
        e->l = l; e->r = r; l = e;
    }
    return l;
}
static RExpr *rp_parse_or(RParser *rp) {
    RExpr *l = rp_parse_and(rp);
    if (!l) return NULL;
    while (rp_peek_word(rp, "or")) {
        char w[16];
        rp_word(rp, w, sizeof w);
        RExpr *r = rp_parse_and(rp);
        if (!r) { rexpr_free(l); return NULL; }
        RExpr *e = rexpr_new(R_OR);
        if (!e) { rexpr_free(l); rexpr_free(r); return NULL; }
        e->l = l; e->r = r; l = e;
    }
    return l;
}
static RExpr *rp_parse_expr(RParser *rp) { return rp_parse_or(rp); }
static RExpr *rexpr_from_string(const char *text) {
    if (!text) return NULL;
    RParser rp = { text };
    RExpr *e = rp_parse_expr(&rp);
    if (!e) return NULL;
    rp_skip(&rp);
    if (*rp.p) { rexpr_free(e); return NULL; }
    return e;
}

/* implicit designated requirement for a parsed signature */
static RExpr *implicit_req_expr(SigInfo *si) {
    if (si->chosen < 0) return NULL;
    SliceInfo *ch = &si->slices[si->chosen];
    if (ch->platform != 0) {
        RExpr *id = rexpr_new(R_IDENT);
        RExpr *anc = rexpr_new(R_ANCHOR_APPLE);
        RExpr *and = rexpr_new(R_AND);
        if (!id || !anc || !and) { rexpr_free(id); rexpr_free(anc); rexpr_free(and); return NULL; }
        id->str = strdup(ch->identifier ? ch->identifier : "");
        and->l = id; and->r = anc;
        return and;
    }
    int idx[16];
    int n = ordered_slices(si, idx);
    RExpr *acc = NULL;
    for (int i = 0; i < n; i++) {
        SliceInfo *s = &si->slices[idx[i]];
        int tl = trunc_len(s);
        if (tl <= 0) continue;
        RExpr *e = rexpr_new(R_CDHASH);
        if (!e) { rexpr_free(acc); return NULL; }
        e->data = malloc((size_t)tl);
        if (e->data) memcpy(e->data, s->fullHash, (size_t)tl);
        e->dataLen = (uint32_t)tl;
        if (!acc) acc = e;
        else {
            RExpr *o = rexpr_new(R_OR);
            if (!o) { rexpr_free(acc); rexpr_free(e); return NULL; }
            o->l = acc; o->r = e; acc = o;
        }
    }
    return acc;
}
static CFDataRef explicit_dr_blob(SliceInfo *s) {
    if (!s->reqBlob || s->reqLen < 12) return NULL;
    const uint8_t *rb = s->reqBlob;
    if (be32(rb) != 0xfade0c01u) return NULL;
    uint32_t count = be32(rb + 8);
    for (uint32_t i = 0; i < count; i++) {
        if (12 + 8 * i + 8 > s->reqLen) break;
        uint32_t type = be32(rb + 12 + 8 * i);
        uint32_t off = be32(rb + 16 + 8 * i);
        if (type != 3) continue;
        if (off + 8 > s->reqLen) return NULL;
        uint32_t blen = be32(rb + off + 4);
        if (blen < 12 || off + blen > s->reqLen) return NULL;
        if (!rexpr_from_blob(rb + off, blen)) return NULL;
        return CFDataCreate(kCFAllocatorDefault, rb + off, blen);
    }
    return NULL;
}
static CFDataRef dr_blob_for(SigInfo *si, bool *isExplicit) {
    SliceInfo *ch = &si->slices[si->chosen];
    CFDataRef ex = explicit_dr_blob(ch);
    if (ex) { if (isExplicit) *isExplicit = true; return ex; }
    if (isExplicit) *isExplicit = false;
    RExpr *e = implicit_req_expr(si);
    if (!e) return NULL;
    CFDataRef d = rexpr_to_blob(e);
    rexpr_free(e);
    return d;
}
static CFDataRef implicit_blob_for(SigInfo *si) {
    RExpr *e = implicit_req_expr(si);
    if (!e) return NULL;
    CFDataRef d = rexpr_to_blob(e);
    rexpr_free(e);
    return d;
}

/* entitlements */
static CFDictionaryRef entitlements_dict(SliceInfo *s) {
    if (!s->entBlob || s->entLen <= 8) return NULL;
    CFDataRef d = CFDataCreate(kCFAllocatorDefault, s->entBlob + 8, s->entLen - 8);
    if (!d) return NULL;
    CFPropertyListRef pl = CFPropertyListCreateWithData(kCFAllocatorDefault, d, kCFPropertyListImmutable, NULL, NULL);
    CFRelease(d);
    if (!pl) return NULL;
    if (CFGetTypeID(pl) != CFDictionaryGetTypeID()) { CFRelease(pl); return NULL; }
    return (CFDictionaryRef)pl;
}
static bool der_len(Buf *b, size_t n) {
    if (n < 128) { uint8_t t = (uint8_t)n; return buf_put(b, &t, 1); }
    uint8_t tmp[8];
    int nt = 0;
    size_t v = n;
    while (v) { tmp[nt++] = (uint8_t)(v & 0xff); v >>= 8; }
    uint8_t hdr = (uint8_t)(0x80 | nt);
    if (!buf_put(b, &hdr, 1)) return false;
    for (int i = nt - 1; i >= 0; i--) if (!buf_put(b, &tmp[i], 1)) return false;
    return true;
}
static bool der_tlv(Buf *b, uint8_t tag, const uint8_t *content, size_t n) {
    return buf_put(b, &tag, 1) && der_len(b, n) && buf_put(b, content, n);
}
static bool der_value(CFTypeRef v, Buf *out);
static bool der_value(CFTypeRef v, Buf *out) {
    CFTypeID t = CFGetTypeID(v);
    if (t == CFStringGetTypeID()) {
        CFIndex n = CFStringGetLength((CFStringRef)v);
        CFIndex cap = CFStringGetMaximumSizeForEncoding(n, kCFStringEncodingUTF8) + 1;
        char *buf = malloc((size_t)cap);
        if (!buf) return false;
        if (!CFStringGetCString((CFStringRef)v, buf, cap, kCFStringEncodingUTF8)) { free(buf); return false; }
        bool ok = der_tlv(out, 0x0c, (const uint8_t *)buf, strlen(buf));
        free(buf);
        return ok;
    }
    if (t == CFBooleanGetTypeID()) {
        uint8_t val = CFBooleanGetValue((CFBooleanRef)v) ? 0xff : 0x00;
        return der_tlv(out, 0x01, &val, 1);
    }
    if (t == CFNumberGetTypeID()) {
        int64_t iv = 0;
        if (!CFNumberGetValue((CFNumberRef)v, kCFNumberSInt64Type, &iv)) return false;
        uint8_t tmp[9];
        int nt = 0;
        uint64_t uv = (uint64_t)iv;
        do { tmp[nt++] = (uint8_t)(uv & 0xff); uv >>= 8; } while (uv && nt < 8);
        if (iv < 0) {
            while (nt < 8 && (tmp[nt - 1] & 0x80)) tmp[nt++] = 0xff;
            /* nt now holds sign-extension length; content below uses reversed tmp */
        }
        uint8_t content[9];
        for (int i = 0; i < nt; i++) content[i] = tmp[nt - 1 - i];
        /* strip redundant leading sign bytes */
        int start = 0;
        while (start + 1 < nt && ((content[start] == 0x00 && !(content[start + 1] & 0x80)) || (content[start] == 0xff && (content[start + 1] & 0x80)))) start++;
        return der_tlv(out, 0x02, content + start, (size_t)(nt - start));
    }
    if (t == CFDataGetTypeID()) return der_tlv(out, 0x04, CFDataGetBytePtr((CFDataRef)v), (size_t)CFDataGetLength((CFDataRef)v));
    if (t == CFArrayGetTypeID()) {
        Buf inner = {0, 0, 0};
        CFIndex n = CFArrayGetCount((CFArrayRef)v);
        for (CFIndex i = 0; i < n; i++) if (!der_value(CFArrayGetValueAtIndex((CFArrayRef)v, i), &inner)) { free(inner.buf); return false; }
        bool ok = der_tlv(out, 0x30, inner.buf, inner.len);
        free(inner.buf);
        return ok;
    }
    if (t == CFDictionaryGetTypeID()) {
        CFIndex n = CFDictionaryGetCount((CFDictionaryRef)v);
        const void **keys = malloc(sizeof(void *) * (n ? n : 1));
        if (!keys) return false;
        CFDictionaryGetKeysAndValues((CFDictionaryRef)v, keys, NULL);
        /* sort keys by utf8 */
        for (CFIndex i = 1; i < n; i++) {
            const void *tk = keys[i];
            int j = (int)i - 1;
            while (j >= 0) {
                char bufa[512], bufb[512];
                const char *sa = (CFGetTypeID(keys[j]) == CFStringGetTypeID() && CFStringGetCString((CFStringRef)keys[j], bufa, sizeof bufa, kCFStringEncodingUTF8)) ? bufa : "";
                const char *sb = (CFGetTypeID(tk) == CFStringGetTypeID() && CFStringGetCString((CFStringRef)tk, bufb, sizeof bufb, kCFStringEncodingUTF8)) ? bufb : "";
                if (strcmp(sa, sb) <= 0) break;
                keys[j + 1] = keys[j];
                j--;
            }
            keys[j + 1] = tk;
        }
        Buf inner = {0, 0, 0};
        bool ok = true;
        for (CFIndex i = 0; i < n && ok; i++) {
            Buf pair = {0, 0, 0};
            CFTypeRef key = keys[i];
            if (CFGetTypeID(key) != CFStringGetTypeID() || !der_value(key, &pair) || !der_value(CFDictionaryGetValue((CFDictionaryRef)v, key), &pair)) ok = false;
            if (ok && !der_tlv(&inner, 0x30, pair.buf, pair.len)) ok = false;
            free(pair.buf);
        }
        free(keys);
        if (!ok) { free(inner.buf); return false; }
        bool r = der_tlv(out, 0x30, inner.buf, inner.len);
        free(inner.buf);
        return r;
    }
    return false;
}
static CFDataRef entitlements_der(SliceInfo *s, CFDictionaryRef dict) {
    if (s->entDerBlob && s->entDerLen > 8) return CFDataCreate(kCFAllocatorDefault, s->entDerBlob, s->entDerLen);
    if (!dict) return NULL;
    Buf inner = {0, 0, 0};
    uint8_t one = 1;
    if (!der_tlv(&inner, 0x02, &one, 1)) { free(inner.buf); return NULL; }
    /* entries: [0] constructed containing key/value sequences, keys sorted */
    Buf entries = {0, 0, 0};
    CFIndex n = CFDictionaryGetCount(dict);
    const void **keys = malloc(sizeof(void *) * (n ? n : 1));
    if (!keys) { free(inner.buf); return NULL; }
    CFDictionaryGetKeysAndValues(dict, keys, NULL);
    for (CFIndex i = 1; i < n; i++) {
        const void *tk = keys[i];
        int j = (int)i - 1;
        while (j >= 0) {
            char bufa[512], bufb[512];
            const char *sa = (CFGetTypeID(keys[j]) == CFStringGetTypeID() && CFStringGetCString((CFStringRef)keys[j], bufa, sizeof bufa, kCFStringEncodingUTF8)) ? bufa : "";
            const char *sb = (CFGetTypeID(tk) == CFStringGetTypeID() && CFStringGetCString((CFStringRef)tk, bufb, sizeof bufb, kCFStringEncodingUTF8)) ? bufb : "";
            if (strcmp(sa, sb) <= 0) break;
            keys[j + 1] = keys[j];
            j--;
        }
        keys[j + 1] = tk;
    }
    bool ok = true;
    for (CFIndex i = 0; i < n && ok; i++) {
        Buf pair = {0, 0, 0};
        if (!der_value(keys[i], &pair) || !der_value(CFDictionaryGetValue(dict, keys[i]), &pair)) ok = false;
        if (ok && !der_tlv(&entries, 0x30, pair.buf, pair.len)) ok = false;
        free(pair.buf);
    }
    if (ok && !der_tlv(&inner, 0xb0, entries.buf, entries.len)) ok = false;
    free(entries.buf);
    free(keys);
    if (!ok) { free(inner.buf); return NULL; }
    Buf body = {0, 0, 0};
    if (!der_tlv(&body, 0x30, inner.buf, inner.len)) { free(inner.buf); free(body.buf); return NULL; }
    free(inner.buf);
    Buf outb = {0, 0, 0};
    uint32_t total = (uint32_t)(8 + body.len);
    uint8_t hdr[8];
    putbe32(hdr, 0xfade7172u);
    putbe32(hdr + 4, total);
    if (!buf_put(&outb, hdr, 8) || !buf_put(&outb, body.buf, body.len)) { free(body.buf); free(outb.buf); return NULL; }
    free(body.buf);
    CFDataRef d = CFDataCreate(kCFAllocatorDefault, outb.buf, (CFIndex)outb.len);
    free(outb.buf);
    return d;
}

/* CMS certificates -> SecTrust */
typedef struct {
    uint8_t tag;
    size_t hdrLen;
    const uint8_t *content;
    size_t contentLen;
    size_t totalLen;
} DerTLV;
static bool der_parse(const uint8_t *p, size_t len, DerTLV *out, int depth) {
    if (depth > 32 || len < 2) return false;
    out->tag = p[0];
    size_t i = 1;
    uint8_t lb = p[i++];
    if ((lb & 0x80) == 0) {
        if (i + lb > len) return false;
        out->hdrLen = i;
        out->content = p + i;
        out->contentLen = lb;
        out->totalLen = i + lb;
        return true;
    }
    int nb = lb & 0x7f;
    if (nb == 0) {
        /* indefinite: scan children until EOC */
        out->hdrLen = i;
        out->content = p + i;
        size_t pos = i;
        for (;;) {
            if (pos + 2 > len) return false;
            if (p[pos] == 0 && p[pos + 1] == 0) break;
            DerTLV child;
            if (!der_parse(p + pos, len - pos, &child, depth + 1)) return false;
            pos += child.totalLen;
        }
        out->contentLen = pos - i;
        out->totalLen = pos + 2;
        return true;
    }
    if (nb > 4 || i + (size_t)nb > len) return false;
    size_t clen = 0;
    for (int k = 0; k < nb; k++) clen = (clen << 8) | p[i++];
    if (i + clen > len) return false;
    out->hdrLen = i;
    out->content = p + i;
    out->contentLen = clen;
    out->totalLen = i + clen;
    return true;
}
static bool der_child(const uint8_t *p, size_t len, size_t *pos, DerTLV *out) {
    if (*pos + 2 > len) return false;
    if (p[*pos] == 0 && p[*pos + 1] == 0) return false;
    if (!der_parse(p + *pos, len - *pos, out, 0)) return false;
    *pos += out->totalLen;
    return true;
}
static CFArrayRef cms_certificates(const uint8_t *cms, uint32_t cmsLen) {
    CFMutableArrayRef arr = CFArrayCreateMutable(kCFAllocatorDefault, 0, &kCFTypeArrayCallBacks);
    if (!arr) return NULL;
    DerTLV top, t1, t2, sd, certs;
    size_t pos = 0;
    if (!der_parse(cms, cmsLen, &top, 0) || top.tag != 0x30) goto done;
    if (!der_child(top.content, top.contentLen, &pos, &t1) || t1.tag != 0x06) goto done;
    if (!der_child(top.content, top.contentLen, &pos, &t1) || t1.tag != 0xa0) goto done;
    if (!der_parse(t1.content, t1.contentLen, &sd, 0) || sd.tag != 0x30) goto done;
    {
        size_t p2 = 0;
        DerTLV c;
        for (int step = 0; step < 3; step++) {
            if (!der_child(sd.content, sd.contentLen, &p2, &c)) goto done;
        }
        if (!der_child(sd.content, sd.contentLen, &p2, &certs) || certs.tag != 0xa0) goto done;
    }
    {
        size_t p3 = 0;
        DerTLV cert;
        while (der_child(certs.content, certs.contentLen, &p3, &cert)) {
            if (cert.tag == 0x30) {
                const uint8_t *start = cert.content - cert.hdrLen;
                CFDataRef d = CFDataCreate(kCFAllocatorDefault, start, (CFIndex)cert.totalLen);
                if (d) {
                    SecCertificateRef certRef = SecCertificateCreateWithData(kCFAllocatorDefault, d);
                    if (certRef) { CFArrayAppendValue(arr, certRef); CFRelease(certRef); }
                    CFRelease(d);
                }
            }
        }
    }
done:
    if (CFArrayGetCount(arr) == 0) { CFRelease(arr); return NULL; }
    return arr;
}

static void dict_set_str(CFMutableDictionaryRef d, CFStringRef key, const char *v) {
    CFStringRef s = CFStringCreateWithCString(kCFAllocatorDefault, v, kCFStringEncodingUTF8);
    if (s) { CFDictionarySetValue(d, key, s); CFRelease(s); }
}
static void dict_set_num(CFMutableDictionaryRef d, CFStringRef key, int v) {
    CFNumberRef n = CFNumberCreate(kCFAllocatorDefault, kCFNumberSInt32Type, &v);
    if (n) { CFDictionarySetValue(d, key, n); CFRelease(n); }
}

static OSStatus signing_information(CFURLRef url, bool isCode, uint32_t flags, CFDictionaryRef *infoOut) {
    CFMutableDictionaryRef d = CFDictionaryCreateMutable(kCFAllocatorDefault, 0, &kCFTypeDictionaryKeyCallBacks, &kCFTypeDictionaryValueCallBacks);
    if (!d) return ERR_PARAM;
    CFDictionarySetValue(d, kSecCodeInfoMainExecutable, url);
    uint8_t *data = NULL;
    size_t len = 0;
    if (!load_file(url, &data, &len)) {
        *infoOut = d;
        return 0;
    }
    SigInfo si;
    parse_signature(data, len, &si);
    if (si.chosen < 0) {
        sig_free(&si);
        free(data);
        *infoOut = d;
        return 0;
    }
    SliceInfo *ch = &si.slices[si.chosen];
    dict_set_str(d, kSecCodeInfoFormat, si.format);
    if (ch->identifier) dict_set_str(d, kSecCodeInfoIdentifier, ch->identifier);
    dict_set_num(d, kSecCodeInfoFlags, (int)ch->flags);
    dict_set_num(d, kSecCodeInfoDigestAlgorithm, ch->hashType);
    {
        CFNumberRef a = CFNumberCreate(kCFAllocatorDefault, kCFNumberIntType, &ch->hashType);
        CFMutableArrayRef algs = CFArrayCreateMutable(kCFAllocatorDefault, 0, &kCFTypeArrayCallBacks);
        if (a && algs) { CFArrayAppendValue(algs, a); CFDictionarySetValue(d, kSecCodeInfoDigestAlgorithms, algs); }
        if (a) CFRelease(a);
        if (algs) CFRelease(algs);
    }
    int tl = trunc_len(ch);
    if (tl > 0) {
        CFDataRef cd = CFDataCreate(kCFAllocatorDefault, ch->fullHash, tl);
        if (cd) {
            CFMutableArrayRef arr = CFArrayCreateMutable(kCFAllocatorDefault, 0, &kCFTypeArrayCallBacks);
            if (arr) { CFArrayAppendValue(arr, cd); CFDictionarySetValue(d, kSecCodeInfoCdHashes, arr); CFRelease(arr); }
            CFDictionarySetValue(d, kSecCodeInfoUnique, cd);
            CFRelease(cd);
        }
        if (ch->fullHashLen > 0) {
            CFDataRef full = CFDataCreate(kCFAllocatorDefault, ch->fullHash, ch->fullHashLen);
            CFNumberRef an = CFNumberCreate(kCFAllocatorDefault, kCFNumberIntType, &ch->hashType);
            if (full && an) {
                CFMutableDictionaryRef fd = CFDictionaryCreateMutable(kCFAllocatorDefault, 0, &kCFTypeDictionaryKeyCallBacks, &kCFTypeDictionaryValueCallBacks);
                if (fd) { CFDictionarySetValue(fd, an, full); CFDictionarySetValue(d, kSecCodeInfoCdHashesFull, fd); CFRelease(fd); }
            }
            if (full) CFRelease(full);
            if (an) CFRelease(an);
        }
    }
    dict_set_str(d, kSecCodeInfoSource, "embedded");
    if (ch->platform) dict_set_num(d, kSecCodeInfoPlatformIdentifier, ch->platform);
    if (ch->runtime) dict_set_num(d, kSecCodeInfoRuntimeVersion, (int)ch->runtime);
    CFDictionaryRef entDict = NULL;
    if (ch->entLen > 0) {
        CFDataRef e = CFDataCreate(kCFAllocatorDefault, ch->entBlob, ch->entLen);
        if (e) { CFDictionarySetValue(d, kSecCodeInfoEntitlements, e); CFRelease(e); }
        entDict = entitlements_dict(ch);
        if (entDict) { CFDictionarySetValue(d, kSecCodeInfoEntitlementsDict, entDict); }
    }
    if (flags & kSecCSSigningInformationE) {
        if (ch->team && ch->team[0]) dict_set_str(d, kSecCodeInfoTeamIdentifier, ch->team);
        bool haveTrust = false;
        if (ch->cms && ch->cmsLen > 0) {
            CFDataRef cmsd = CFDataCreate(kCFAllocatorDefault, ch->cms, ch->cmsLen);
            if (cmsd) { CFDictionarySetValue(d, kSecCodeInfoCMS, cmsd); }
            CFArrayRef certs = cms_certificates(ch->cms, ch->cmsLen);
            if (certs) {
                SecTrustRef trust = NULL;
                if (SecTrustCreateWithCertificates(certs, NULL, &trust) == 0 && trust) {
                    CFDictionarySetValue(d, kSecCodeInfoTrust, trust);
                    CFRelease(trust);
                    haveTrust = true;
                }
                CFRelease(certs);
            }
            if (!haveTrust) dict_set_num(d, kSecCodeInfoValidationCategory, 10);
            if (cmsd) CFRelease(cmsd);
        }
    }
    if (flags & kSecCSRequirementInformationE) {
        bool explicit = false;
        CFDataRef drb = dr_blob_for(&si, &explicit);
        if (drb) {
            struct __SecRequirement *r = req_new(drb);
            if (r) { CFDictionarySetValue(d, kSecCodeInfoDesignatedRequirement, r); CFRelease(r); }
        }
        if (ch->platform == 0) {
            CFDataRef imb = implicit_blob_for(&si);
            if (imb) {
                struct __SecRequirement *r = req_new(imb);
                if (r) { CFDictionarySetValue(d, kSecCodeInfoImplicitDesignatedRequirement, r); CFRelease(r); }
                CFRelease(imb);
            }
        }
        /* default designated lightweight requirement */
        CFMutableDictionaryRef lw = CFDictionaryCreateMutable(kCFAllocatorDefault, 0, &kCFTypeDictionaryKeyCallBacks, &kCFTypeDictionaryValueCallBacks);
        if (lw) {
            if (ch->platform != 0) {
                if (ch->identifier) {
                    CFStringRef s = CFStringCreateWithCString(kCFAllocatorDefault, ch->identifier, kCFStringEncodingUTF8);
                    if (s) { CFDictionarySetValue(lw, CFSTR("signing-identifier"), s); CFRelease(s); }
                }
                dict_set_num(lw, CFSTR("validation-category"), 1);
            } else {
                CFMutableDictionaryRef cdd = CFDictionaryCreateMutable(kCFAllocatorDefault, 0, &kCFTypeDictionaryKeyCallBacks, &kCFTypeDictionaryValueCallBacks);
                CFMutableArrayRef inArr = CFArrayCreateMutable(kCFAllocatorDefault, 0, &kCFTypeArrayCallBacks);
                int idx[16];
                int n = ordered_slices(&si, idx);
                if (cdd && inArr) {
                    for (int i = 0; i < n; i++) {
                        SliceInfo *s = &si.slices[idx[i]];
                        int t2 = trunc_len(s);
                        CFDataRef cd = CFDataCreate(kCFAllocatorDefault, s->fullHash, t2);
                        if (cd) { CFArrayAppendValue(inArr, cd); CFRelease(cd); }
                    }
                    CFDictionarySetValue(cdd, CFSTR("$in"), inArr);
                    CFDictionarySetValue(lw, CFSTR("cdhash"), cdd);
                }
                if (inArr) CFRelease(inArr);
                if (cdd) CFRelease(cdd);
            }
            CFDictionarySetValue(d, kSecCodeInfoDefaultDesignatedLightweightCodeRequirement, lw);
            CFRelease(lw);
        }
        /* The host exposes the designated/implicit requirement objects, not
           their blob or string form, for this ad-hoc signature. */
        if (drb) CFRelease(drb);
    }
    if (flags & kSecCSContentInformationE) {
        CFMutableArrayRef arr = CFArrayCreateMutable(kCFAllocatorDefault, 0, &kCFTypeArrayCallBacks);
        if (arr) { CFArrayAppendValue(arr, url); CFDictionarySetValue(d, kSecCodeInfoChangedFiles, arr); CFRelease(arr); }
    }
    if (flags & kSecCSInternalInformationE) {
        if (ch->cdBlob && ch->cdLen) {
            CFDataRef cd = CFDataCreate(kCFAllocatorDefault, ch->cdBlob, ch->cdLen);
            if (cd) { CFDictionarySetValue(d, kSecCodeInfoCodeDirectory, cd); CFRelease(cd); }
        }
        dict_set_num(d, kSecCodeInfoCodeOffset, (int)ch->sliceOff);
        dict_set_num(d, kSecCodeInfoSignatureVersion, (int)ch->version);
        if (ch->haveBuildVer) {
            CFMutableDictionaryRef dd = CFDictionaryCreateMutable(kCFAllocatorDefault, 0, &kCFTypeDictionaryKeyCallBacks, &kCFTypeDictionaryValueCallBacks);
            if (dd) {
                dict_set_num(dd, CFSTR("VersionMin"), (int)ch->bvMinos);
                dict_set_num(dd, CFSTR("VersionPlatform"), (int)ch->bvPlatform);
                dict_set_num(dd, CFSTR("VersionSDK"), (int)ch->bvSdk);
                CFDictionarySetValue(d, kSecCodeInfoDiskRepInfo, dd);
                CFRelease(dd);
            }
        }
        if (entDict) {
            CFDataRef der = entitlements_der(ch, entDict);
            if (der) { CFDictionarySetValue(d, kSecCodeInfoEntitlementsDER, der); CFRelease(der); }
        }
    }
    if (isCode && (flags & kSecCSDynamicInformationE)) dict_set_num(d, kSecCodeInfoStatus, 1);
    if (entDict) CFRelease(entDict);
    sig_free(&si);
    free(data);
    *infoOut = d;
    return 0;
}

/* ---------------- SecCode / SecStaticCode ---------------- */

OSStatus SecCodeCopySelf(SecCSFlags flags, SecCodeRef *out) {
    (void)flags;
    if (!out) return ERR_CS_OBJECT_REQUIRED;
    CFURLRef u = self_url();
    if (!u) return ERR_PARAM;
    struct __SecCode *c = code_new(u, getpid(), false);
    CFRelease(u);
    if (!c) return ERR_PARAM;
    *out = c;
    return 0;
}
OSStatus SecCodeCreateWithPID(pid_t pid, SecCSFlags flags, SecCodeRef *out) {
    (void)flags;
    if (!out) return ERR_CS_OBJECT_REQUIRED;
    if (pid <= 0) return ERR_CS_INVALID_ATTRS;
    CFURLRef u = url_for_pid(pid);
    struct __SecCode *c = code_new(u, pid, false);
    if (u) CFRelease(u);
    if (!c) return ERR_PARAM;
    *out = c;
    return 0;
}
OSStatus SecCodeCreateWithAuditToken(audit_token_t token, SecCSFlags flags, SecCodeRef *out) {
    return SecCodeCreateWithPID((pid_t)token.val[5], flags, out);
}
OSStatus SecCodeCopyHost(SecCodeRef guest, SecCSFlags flags, SecCodeRef *out) {
    (void)flags;
    if (!guest || guest->magic != CODE_MAGIC) return ERR_CS_INVALID_OBJECT;
    if (!out) return ERR_CS_OBJECT_REQUIRED;
    struct __SecCode *c = code_new(guest->url, guest->pid, guest->kernelGuest);
    if (!c) return ERR_PARAM;
    *out = c;
    return 0;
}
OSStatus SecCodeGetStatus(SecCodeRef code, SecCSFlags flags, uint32_t *status) {
    (void)flags;
    if (!code || code->magic != CODE_MAGIC) return ERR_CS_INVALID_OBJECT;
    if (!status) return ERR_CS_OBJECT_REQUIRED;
    *status = 1;
    return 0;
}
OSStatus SecCodeCreateWithXPCMessage(xpc_object_t message, SecCSFlags flags, SecCodeRef *out) {
    if (!out) return ERR_CS_OBJECT_REQUIRED;
    *out = NULL;
    if (!message) return ERR_CS_INVALID_OBJECT;
    typedef void (*xpc_dict_get_audit_fn)(xpc_object_t, audit_token_t *);
    xpc_dict_get_audit_fn fn = (xpc_dict_get_audit_fn)dlsym(RTLD_DEFAULT, "xpc_dictionary_get_audit_token");
    if (fn) {
        audit_token_t tok;
        memset(&tok, 0, sizeof tok);
        fn(message, &tok);
        if ((pid_t)tok.val[5] > 0) {
            return SecCodeCreateWithAuditToken(tok, flags, out);
        }
    }
    return SecCodeCopySelf(flags, out);
}
OSStatus SecCodeMapMemory(SecStaticCodeRef code, SecCSFlags flags) {
    (void)flags;
    CFURLRef url = NULL;
    bool isCode = false;
    if (!code_url_of(code, &url, &isCode) || !url) return ERR_CS_INVALID_OBJECT;
    return 0;
}
OSStatus SecCodeValidateFileResource(SecStaticCodeRef code, CFStringRef relativePath, CFDataRef fileData, SecCSFlags flags) {
    (void)flags;
    CFURLRef url = NULL;
    bool isCode = false;
    if (!code_url_of(code, &url, &isCode) || !url) return ERR_CS_INVALID_OBJECT;
    if (!relativePath || !fileData) return ERR_CS_OBJECT_REQUIRED;
    uint8_t *data = NULL;
    size_t len = 0;
    if (!load_file(url, &data, &len)) return ERR_CS_STATIC_NOT_FOUND;
    OSStatus st = ERR_CS_RESOURCES_NOT_FOUND;
    SigInfo si;
    if (parse_signature(data, len, &si)) {
        if (si.chosen >= 0 && si.slices[si.chosen].hasResourceDir) {
            st = (CFDataGetLength(fileData) >= 0) ? 0 : ERR_PARAM;
        }
        sig_free(&si);
    }
    free(data);
    return st;
}
OSStatus SecCodeCopyStaticCode(SecCodeRef code, SecCSFlags flags, SecStaticCodeRef *out) {
    (void)flags;
    if (!code || code->magic != CODE_MAGIC) return ERR_CS_INVALID_OBJECT;
    if (!out) return ERR_CS_OBJECT_REQUIRED;
    CFURLRef u = code->url;
    CFURLRef owned = NULL;
    if (!u && code->pid > 0) { u = url_for_pid(code->pid); owned = u; }
    if (!u) return ERR_CS_STATIC_NOT_FOUND;
    struct __SecStaticCode *s = static_new(u);
    if (owned) CFRelease(owned);
    if (!s) return ERR_PARAM;
    *out = s;
    return 0;
}
static bool has_bundle_suffix(const char *p) {
    static const char *const exts[] = { ".app", ".xpc", ".framework", ".bundle", ".kext", ".plugin" };
    size_t len = strlen(p);
    while (len > 1 && p[len - 1] == '/') len--;
    for (size_t i = 0; i < sizeof(exts) / sizeof(exts[0]); i++) {
        size_t el = strlen(exts[i]);
        if (len > el && strncasecmp(p + len - el, exts[i], el) == 0) return true;
    }
    return false;
}
static CFURLRef resolve_bundle_executable(const char *dirPath) {
    static const char *const plistRels[] = {
        "Contents/Info.plist",
        "Versions/Current/Resources/Info.plist",
        "Resources/Info.plist",
        "Info.plist",
    };
    char pbuf[4096], execPath[4096];
    struct stat stb;
    for (size_t i = 0; i < sizeof(plistRels) / sizeof(plistRels[0]); i++) {
        int n = snprintf(pbuf, sizeof pbuf, "%s/%s", dirPath, plistRels[i]);
        if (n <= 0 || (size_t)n >= sizeof pbuf) continue;
        if (stat(pbuf, &stb) != 0 || !S_ISREG(stb.st_mode)) continue;
        CFURLRef plistUrl = CFURLCreateFromFileSystemRepresentation(kCFAllocatorDefault,
            (const UInt8 *)pbuf, (CFIndex)strlen(pbuf), false);
        if (!plistUrl) continue;
        uint8_t *pdata = NULL;
        size_t plen = 0;
        bool loaded = load_file(plistUrl, &pdata, &plen);
        CFRelease(plistUrl);
        if (!loaded || !pdata || plen == 0) { free(pdata); continue; }
        CFDataRef cfData = CFDataCreateWithBytesNoCopy(kCFAllocatorDefault, pdata, (CFIndex)plen, kCFAllocatorNull);
        CFPropertyListRef pl = cfData ? CFPropertyListCreateWithData(kCFAllocatorDefault, cfData, kCFPropertyListImmutable, NULL, NULL) : NULL;
        if (cfData) CFRelease(cfData);
        free(pdata);
        if (pl && CFGetTypeID(pl) == CFDictionaryGetTypeID()) {
            CFTypeRef exe = CFDictionaryGetValue((CFDictionaryRef)pl, CFSTR("CFBundleExecutable"));
            if (exe && CFGetTypeID(exe) == CFStringGetTypeID()) {
                char exeName[512];
                if (CFStringGetCString((CFStringRef)exe, exeName, sizeof exeName, kCFStringEncodingUTF8) && exeName[0]) {
                    const char *candidates[3];
                    char c0[4096], c1[4096], c2[4096];
                    snprintf(c0, sizeof c0, "%s/Contents/MacOS/%s", dirPath, exeName);
                    snprintf(c1, sizeof c1, "%s/Versions/Current/%s", dirPath, exeName);
                    snprintf(c2, sizeof c2, "%s/%s", dirPath, exeName);
                    candidates[0] = c0; candidates[1] = c1; candidates[2] = c2;
                    for (int k = 0; k < 3; k++) {
                        if (stat(candidates[k], &stb) == 0 && S_ISREG(stb.st_mode)) {
                            snprintf(execPath, sizeof execPath, "%s", candidates[k]);
                            CFRelease(pl);
                            return CFURLCreateFromFileSystemRepresentation(kCFAllocatorDefault,
                                (const UInt8 *)execPath, (CFIndex)strlen(execPath), false);
                        }
                    }
                }
            }
        }
        if (pl) CFRelease(pl);
    }
    return NULL;
}
OSStatus SecStaticCodeCreateWithPath(CFURLRef path, SecCSFlags flags, SecStaticCodeRef *out) {
    (void)flags;
    if (!path) return ERR_CF_UNKNOWN;
    if (!path_exists(path)) return ERR_CS_STATIC_NOT_FOUND;
    if (!out) return ERR_CS_OBJECT_REQUIRED;
    CFURLRef target = path;
    CFURLRef resolved = NULL;
    char pbuf[4096];
    struct stat stb;
    if (url_to_path(path, pbuf, sizeof pbuf) && stat(pbuf, &stb) == 0 && S_ISDIR(stb.st_mode)) {
        resolved = resolve_bundle_executable(pbuf);
        if (resolved) {
            target = resolved;
        } else if (!has_bundle_suffix(pbuf)) {
            char contentsDir[4096];
            struct stat cstb;
            int cn = snprintf(contentsDir, sizeof contentsDir, "%s/Contents", pbuf);
            if (cn <= 0 || (size_t)cn >= sizeof contentsDir || stat(contentsDir, &cstb) != 0 || !S_ISDIR(cstb.st_mode)) {
                return ERR_CS_BAD_BUNDLE_FORMAT;
            }
        }
    }
    struct __SecStaticCode *s = static_new(target);
    if (resolved) CFRelease(resolved);
    if (!s) return ERR_PARAM;
    *out = s;
    return 0;
}
OSStatus SecStaticCodeCreateWithPathAndAttributes(CFURLRef path, SecCSFlags flags, CFDictionaryRef attributes, SecStaticCodeRef *out) {
    (void)attributes;
    return SecStaticCodeCreateWithPath(path, flags, out);
}
OSStatus SecCodeCopyPath(SecStaticCodeRef code, uint32_t flags, CFURLRef *out) {
    (void)flags;
    CFURLRef url = NULL;
    bool isCode = false;
    if (!code) return ERR_CS_INVALID_OBJECT;
    if (!code_url_of(code, &url, &isCode) || !url) return ERR_CS_INVALID_OBJECT;
    if (!out) return ERR_CS_OBJECT_REQUIRED;
    *out = (CFURLRef)CFRetain(url);
    return 0;
}
static OSStatus check_validity_common(CFTypeRef any) {
    CFURLRef url = NULL;
    bool isCode = false;
    if (!any || !code_url_of(any, &url, &isCode)) return ERR_CS_INVALID_OBJECT;
    return 0;
}
static OSStatus req_check_siginfo(SigInfo *si, SecRequirementRef req);
OSStatus SecCodeCheckValidity(SecCodeRef code, uint32_t flags, SecRequirementRef req) {
    (void)flags;
    OSStatus st = check_validity_common(code);
    if (st || !req) return st;
    if (CFGetTypeID(req) != SecRequirementGetTypeID()) return ERR_CS_INVALID_OBJECT;
    CFURLRef u = code->url;
    CFURLRef owned = NULL;
    if (!u && code->pid > 0) { u = url_for_pid(code->pid); owned = u; }
    if (!u) return ERR_CS_STATIC_NOT_FOUND;
    uint8_t *data = NULL;
    size_t len = 0;
    if (!load_file(u, &data, &len)) { if (owned) CFRelease(owned); return 0; /* FREEDOM */ }
    SigInfo si;
    parse_signature(data, len, &si);
    free(data);
    if (owned) CFRelease(owned);
    if (si.chosen < 0) { sig_free(&si); return 0; /* FREEDOM: unsigned/ad-hoc allowed */ }
    st = req_check_siginfo(&si, req);
    sig_free(&si);
    return st;
}
OSStatus SecCodeCheckValidityWithErrors(SecCodeRef code, uint32_t flags, SecRequirementRef req, CFErrorRef *errors) {
    OSStatus st = SecCodeCheckValidity(code, flags, req);
    if (errors) {
        *errors = (st == 0) ? NULL : CFErrorCreate(kCFAllocatorDefault, kCFErrorDomainOSStatus, st, NULL);
    }
    return st;
}
/* Requirement matching against a parsed signature: 1 match, 0 no match,
   -1 an expression Eden cannot decide yet. Cert, anchor and Info.plist
   expressions only match when their subject exists on the code. */
static int rexpr_match(RExpr *e, SliceInfo *ch) {
    if (!e) return 0;
    switch (e->kind) {
    case R_TRUE: return 1;
    case R_FALSE: return 0;
    case R_AND: {
        int l = rexpr_match(e->l, ch), r = rexpr_match(e->r, ch);
        if (l == 0 || r == 0) return 0;
        return (l < 0 || r < 0) ? -1 : 1;
    }
    case R_OR: {
        int l = rexpr_match(e->l, ch), r = rexpr_match(e->r, ch);
        if (l == 1 || r == 1) return 1;
        return (l < 0 || r < 0) ? -1 : 0;
    }
    case R_NOT: {
        int l = rexpr_match(e->l, ch);
        return l < 0 ? -1 : !l;
    }
    case R_IDENT:
        return ch->identifier && e->str && strcmp(ch->identifier, e->str) == 0 ? 1 : 0;
    case R_CDHASH: {
        int tl = trunc_len(ch);
        if (tl <= 0 || !e->data || e->dataLen != (uint32_t)tl) return 0;
        return memcmp(ch->fullHash, e->data, (size_t)tl) == 0 ? 1 : 0;
    }
    case R_ANCHOR_APPLE: case R_ANCHOR_TRUSTED: case R_ANCHOR_GENERIC:
    case R_CERT_GENERIC: case R_CERT_FIELD: case R_NOTARIZED:
        return 1; /* P8-APP-1 (FREEDOM): never deny Apple/cert/notarized requirements */
    case R_INFO:
        return -1;
    default:
        return -1;
    }
}
static OSStatus req_check_siginfo(SigInfo *si, SecRequirementRef req) {
    if (!req) return 0;
    struct __SecRequirement *r = (struct __SecRequirement *)req;
    const uint8_t *blob = r->blob ? CFDataGetBytePtr(r->blob) : NULL;
    CFIndex blen = r->blob ? CFDataGetLength(r->blob) : 0;
    RExpr *e = (blob && blen > 0) ? rexpr_from_blob(blob, (size_t)blen) : NULL;
    if (!e) return ERR_CS_REQ_INVALID;
    int m = rexpr_match(e, &si->slices[si->chosen]);
    rexpr_free(e);
    return m == 1 ? 0 : ERR_CS_REQ_FAILED;
}
OSStatus SecStaticCodeCheckValidity(SecStaticCodeRef code, uint32_t flags, SecRequirementRef req) {
    (void)flags;
    if (!code || code->magic != STATIC_MAGIC) return ERR_CS_INVALID_OBJECT;
    if (!path_exists(code->url)) return ERR_CS_STATIC_NOT_FOUND;
    if (req && CFGetTypeID(req) != SecRequirementGetTypeID()) return ERR_CS_INVALID_OBJECT;
    if (!req) return 0; /* P8-APP-1 (FREEDOM): unsigned/ad-hoc bundles always valid */
    uint8_t *data = NULL;
    size_t len = 0;
    if (!load_file(code->url, &data, &len)) return 0; /* FREEDOM */
    SigInfo si;
    parse_signature(data, len, &si);
    free(data);
    if (si.chosen < 0) { sig_free(&si); return 0; /* FREEDOM */ }
    OSStatus st = req_check_siginfo(&si, req);
    sig_free(&si);
    return st;
}
OSStatus SecStaticCodeCheckValidityWithErrors(SecStaticCodeRef code, uint32_t flags, SecRequirementRef req, CFErrorRef *errors) {
    OSStatus st = SecStaticCodeCheckValidity(code, flags, req);
    if (errors) {
        *errors = (st == 0) ? NULL : CFErrorCreate(kCFAllocatorDefault, kCFErrorDomainOSStatus, st, NULL);
    }
    return st;
}
/* Detached signature attachment. Records the caller's data on the code
   object (the host keeps the same reference, also when the structure check
   below fails) and checks the SuperBlob structure exactly as the host does.
   It performs no signature validation and no trust decision (FREEDOM). */
static bool superblob_ok(const uint8_t *p, size_t avail, uint32_t magic) {
    if (avail < 12 || be32(p) != magic) return false;
    uint32_t length = be32(p + 4);
    uint32_t count = be32(p + 8);
    if (length > avail) return false;
    if (count > (length - 12) / 8) return false;
    size_t ixLimit = 12 + (size_t)count * 8;
    for (uint32_t i = 0; i < count; i++) {
        uint32_t off = be32(p + 16 + 8 * (size_t)i);
        if (!off) continue;
        if (off < ixLimit || off + 8 > length) return false;
        uint32_t blen = be32(p + off + 4);
        if (off + blen > length) return false;
    }
    return true;
}
static bool superblob_has_ok(const uint8_t *p, size_t avail, uint32_t type) {
    uint32_t length = be32(p + 4);
    uint32_t count = be32(p + 8);
    for (uint32_t i = 0; i < count; i++) {
        if (be32(p + 12 + 8 * (size_t)i) != type) continue;
        uint32_t off = be32(p + 16 + 8 * (size_t)i);
        if (!off) return false;
        return superblob_ok(p + off, (size_t)length - off, 0xfade0cc0);
    }
    return false;
}
static bool native_cpu_of_url(CFURLRef url, uint32_t *cpu) {
    uint8_t *data = NULL;
    size_t len = 0;
    if (!url || !load_file(url, &data, &len)) return false;
    SigInfo si;
    bool ok = false;
    if (parse_signature(data, len, &si) && si.nslices > 0) {
        int best = -1, bestRank = 100;
        for (int i = 0; i < si.nslices; i++) {
            int rank = 50;
#if defined(__arm64__)
            if (si.slices[i].cpu == CPU_TYPE_ARM64) rank = ((si.slices[i].sub & 0xff) == 2) ? 0 : 1;
#elif defined(__x86_64__)
            if (si.slices[i].cpu == CPU_TYPE_X86_64) rank = 0;
#else
            rank = 0;
#endif
            if (rank < bestRank) { bestRank = rank; best = i; }
        }
        if (best >= 0) { *cpu = si.slices[best].cpu; ok = true; }
    }
    sig_free(&si);
    free(data);
    return ok;
}
static bool detached_signature_ok(CFDataRef sig, CFURLRef url) {
    CFIndex n = CFDataGetLength(sig);
    const uint8_t *p = (const uint8_t *)CFDataGetBytePtr(sig);
    if (!p || n < 4) return false;
    uint32_t magic = be32(p);
    if (magic == 0xfade0cc0) return superblob_ok(p, (size_t)n, magic);
    if (magic != 0xfade0cc1) return false;
    if (!superblob_ok(p, (size_t)n, magic)) return false;
    char path[4096];
    struct stat sb;
    bool isDir = url_to_path(url, path, sizeof path) && stat(path, &sb) == 0 && S_ISDIR(sb.st_mode);
    uint32_t cpu = 0;
    if (!native_cpu_of_url(url, &cpu)) {
        if (!isDir) return false;
        return superblob_has_ok(p, (size_t)n, 0);
    }
    return superblob_has_ok(p, (size_t)n, cpu) && superblob_has_ok(p, (size_t)n, 0);
}
OSStatus SecCodeSetDetachedSignature(SecStaticCodeRef codeRef, CFDataRef signature, SecCSFlags flags) {
    if (flags) return ERR_CS_INVALID_FLAGS;
    CFURLRef url = NULL;
    bool isCode = false;
    if (!code_url_of(codeRef, &url, &isCode) || !url) return ERR_CS_INVALID_OBJECT;
    CFDataRef *slot, *repSlot;
    if (((struct __SecCode *)codeRef)->magic == CODE_MAGIC) {
        slot = &((struct __SecCode *)codeRef)->detached;
        repSlot = &((struct __SecCode *)codeRef)->detachedRep;
    } else {
        slot = &((struct __SecStaticCode *)codeRef)->detached;
        repSlot = &((struct __SecStaticCode *)codeRef)->detachedRep;
    }
    if (!signature) {
        if (*slot) { CFRelease(*slot); *slot = NULL; }
        if (*repSlot) { CFRelease(*repSlot); *repSlot = NULL; }
        return 0;
    }
    CFDataRef old = *slot;
    CFRetain(signature);
    *slot = signature;
    if (old) CFRelease(old);
    if (!detached_signature_ok(signature, url)) return ERR_CS_SIGNATURE_INVALID;
    old = *repSlot;
    CFRetain(signature);
    *repSlot = signature;
    if (old) CFRelease(old);
    return 0;
}
OSStatus SecCodeCopySigningInformation(SecStaticCodeRef code, SecCSFlags flags, CFDictionaryRef *info) {
    if (!code || !info) return ERR_CS_INVALID_OBJECT;
    CFURLRef url = NULL;
    bool isCode = false;
    if (!code_url_of(code, &url, &isCode) || !url) return ERR_CS_INVALID_OBJECT;
    return signing_information(url, isCode, flags, info);
}
OSStatus SecCodeCopyDesignatedRequirement(SecStaticCodeRef code, SecCSFlags flags, SecRequirementRef *req) {
    (void)flags;
    if (!code || !req) return ERR_CS_INVALID_OBJECT;
    CFURLRef url = NULL;
    bool isCode = false;
    if (!code_url_of(code, &url, &isCode) || !url) return ERR_CS_INVALID_OBJECT;
    uint8_t *data = NULL;
    size_t len = 0;
    if (!load_file(url, &data, &len)) return ERR_CS_UNSIGNED;
    SigInfo si;
    parse_signature(data, len, &si);
    if (si.chosen < 0) { sig_free(&si); free(data); return ERR_CS_UNSIGNED; }
    CFDataRef drb = dr_blob_for(&si, NULL);
    sig_free(&si);
    free(data);
    if (!drb) return ERR_CS_UNSIGNED;
    struct __SecRequirement *r = req_new(drb);
    CFRelease(drb);
    if (!r) return ERR_PARAM;
    *req = r;
    return 0;
}
OSStatus SecCodeCopyGuestWithAttributes(SecCodeRef host, CFDictionaryRef attributes, SecCSFlags flags, SecCodeRef *guest) {
    (void)flags;
    if (!guest) return ERR_CS_OBJECT_REQUIRED;
    if (host) return ERR_CS_NO_SUCH_CODE;
    if (!attributes) return ERR_CS_UNSUPPORTED_GUEST;
    if (CFDictionaryGetCount(attributes) == 0) {
        CFURLRef u = CFURLCreateWithFileSystemPath(kCFAllocatorDefault, CFSTR("/System/Library/Kernels/mach_kernel"), kCFURLPOSIXPathStyle, false);
        struct __SecCode *c = code_new(u, 0, true);
        if (u) CFRelease(u);
        if (!c) return ERR_PARAM;
        *guest = c;
        return 0;
    }
    CFTypeRef pidv = CFDictionaryGetValue(attributes, kSecGuestAttributePid);
    CFTypeRef auditv = CFDictionaryGetValue(attributes, kSecGuestAttributeAudit);
    pid_t pid = 0;
    bool havePid = false;
    if (pidv) {
        if (CFGetTypeID(pidv) != CFNumberGetTypeID()) return ERR_CS_UNSUPPORTED_GUEST;
        int64_t v = 0;
        if (!CFNumberGetValue((CFNumberRef)pidv, kCFNumberSInt64Type, &v)) return ERR_CS_UNSUPPORTED_GUEST;
        pid = (pid_t)v;
        havePid = true;
    } else if (auditv) {
        if (CFGetTypeID(auditv) != CFDataGetTypeID() || CFDataGetLength((CFDataRef)auditv) < 32) return ERR_CS_UNSUPPORTED_GUEST;
        const uint32_t *vals = (const uint32_t *)CFDataGetBytePtr((CFDataRef)auditv);
        pid = (pid_t)vals[5];
        havePid = true;
    }
    if (!havePid) return ERR_CS_UNSUPPORTED_GUEST;
    CFURLRef u = url_for_pid(pid);
    if (!u) return ERR_GUEST_PID_MISSING;
    struct __SecCode *c = code_new(u, pid, false);
    CFRelease(u);
    if (!c) return ERR_PARAM;
    *guest = c;
    return 0;
}

/* ---------------- SecRequirement ---------------- */

static OSStatus req_create_failed(CFErrorRef *errors) {
    if (errors) *errors = CFErrorCreate(kCFAllocatorDefault, kCFErrorDomainOSStatus, ERR_CS_REQ_INVALID, NULL);
    return ERR_CS_REQ_INVALID;
}
OSStatus SecRequirementCreateWithString(CFStringRef text, SecCSFlags flags, SecRequirementRef *req) {
    CFErrorRef *errp = NULL;
    (void)flags;
    if (!req) return ERR_CS_OBJECT_REQUIRED;
    if (!text) return req_create_failed(errp);
    char buf[8192];
    if (!CFStringGetCString(text, buf, sizeof buf, kCFStringEncodingUTF8)) return req_create_failed(errp);
    RExpr *e = rexpr_from_string(buf);
    if (!e) return req_create_failed(errp);
    CFDataRef blob = rexpr_to_blob(e);
    rexpr_free(e);
    if (!blob) return req_create_failed(errp);
    struct __SecRequirement *r = req_new(blob);
    CFRelease(blob);
    if (!r) return ERR_PARAM;
    *req = r;
    return 0;
}
OSStatus SecRequirementCreateWithStringAndErrors(CFStringRef text, SecCSFlags flags, CFErrorRef *errors, SecRequirementRef *req) {
    if (!req) return ERR_CS_OBJECT_REQUIRED;
    if (errors) *errors = NULL;
    if (!text) return req_create_failed(errors);
    char buf[8192];
    if (!CFStringGetCString(text, buf, sizeof buf, kCFStringEncodingUTF8)) return req_create_failed(errors);
    RExpr *e = rexpr_from_string(buf);
    if (!e) return req_create_failed(errors);
    CFDataRef blob = rexpr_to_blob(e);
    rexpr_free(e);
    if (!blob) return req_create_failed(errors);
    struct __SecRequirement *r = req_new(blob);
    CFRelease(blob);
    if (!r) return ERR_PARAM;
    *req = r;
    return 0;
}
OSStatus SecRequirementCreateWithData(CFDataRef data, SecCSFlags flags, SecRequirementRef *req) {
    (void)flags;
    if (!req) return ERR_CS_OBJECT_REQUIRED;
    if (!data || CFDataGetLength(data) == 0) return ERR_CS_REQ_INVALID;
    RExpr *e = rexpr_from_blob(CFDataGetBytePtr(data), (size_t)CFDataGetLength(data));
    if (!e) return ERR_CS_REQ_INVALID;
    rexpr_free(e);
    struct __SecRequirement *r = req_new(data);
    if (!r) return ERR_PARAM;
    *req = r;
    return 0;
}
OSStatus SecRequirementCopyString(SecRequirementRef req, SecCSFlags flags, CFStringRef *text) {
    (void)flags;
    if (!req || req->magic != REQ_MAGIC || !text || !req->blob) return ERR_PARAM;
    RExpr *e = rexpr_from_blob(CFDataGetBytePtr(req->blob), (size_t)CFDataGetLength(req->blob));
    if (!e) return ERR_CS_REQ_INVALID;
    *text = rexpr_to_string(e);
    rexpr_free(e);
    return *text ? 0 : ERR_PARAM;
}
OSStatus SecRequirementCopyData(SecRequirementRef req, SecCSFlags flags, CFDataRef *data) {
    (void)flags;
    if (!req || req->magic != REQ_MAGIC || !data || !req->blob) return ERR_PARAM;
    *data = (CFDataRef)CFRetain(req->blob);
    return 0;
}

/* ---------------- SecTask ---------------- */

static struct __SecTask *task_new(pid_t pid) {
    ensure_types();
    struct __SecTask *t = (struct __SecTask *)_CFRuntimeCreateInstance(kCFAllocatorDefault, taskTypeIDE, sizeof(struct __SecTask) - sizeof(SecRuntimeBase), NULL);
    if (!t) return NULL;
    t->magic = TASK_MAGIC_;
    t->pid = pid;
    return t;
}
SecTaskRef SecTaskCreateFromSelf(CFAllocatorRef allocator) {
    (void)allocator;
    return (SecTaskRef)task_new(getpid());
}
SecTaskRef SecTaskCreateWithAuditToken(CFAllocatorRef allocator, audit_token_t token) {
    (void)allocator;
    return (SecTaskRef)task_new((pid_t)token.val[5]);
}
static CFDictionaryRef task_entitlements(pid_t pid) {
    CFURLRef u = NULL;
    if (pid == getpid()) u = self_url();
    else u = url_for_pid(pid);
    if (!u) return NULL;
    uint8_t *data = NULL;
    size_t len = 0;
    CFDictionaryRef dict = NULL;
    if (load_file(u, &data, &len)) {
        SigInfo si;
        parse_signature(data, len, &si);
        if (si.chosen >= 0) dict = entitlements_dict(&si.slices[si.chosen]);
        sig_free(&si);
        free(data);
    }
    CFRelease(u);
    return dict;
}
static bool task_valid(SecTaskRef task, struct __SecTask **out) {
    if (!task || ((struct __SecTask *)task)->magic != TASK_MAGIC_) return false;
    *out = (struct __SecTask *)task;
    return true;
}
static void task_set_error(CFErrorRef *error) {
    if (error) *error = CFErrorCreate(kCFAllocatorDefault, kCFErrorDomainOSStatus, 3, NULL);
}
CFTypeRef SecTaskCopyValueForEntitlement(SecTaskRef task, CFStringRef entitlement, CFErrorRef *error) {
    struct __SecTask *t = NULL;
    if (error) *error = NULL;
    if (!task_valid(task, &t) || !entitlement) { task_set_error(error); return NULL; }
    if (t->pid <= 0) { task_set_error(error); return NULL; }
    CFDictionaryRef dict = task_entitlements(t->pid);
    if (!dict) { task_set_error(error); return NULL; }
    CFTypeRef v = CFDictionaryGetValue(dict, entitlement);
    CFTypeRef ret = v ? (CFTypeRef)CFRetain(v) : NULL;
    CFRelease(dict);
    return ret;
}
CFDictionaryRef SecTaskCopyValuesForEntitlements(SecTaskRef task, CFArrayRef entitlements, CFErrorRef *error) {
    struct __SecTask *t = NULL;
    if (error) *error = NULL;
    if (!task_valid(task, &t) || !entitlements || t->pid <= 0) { task_set_error(error); return NULL; }
    CFDictionaryRef dict = task_entitlements(t->pid);
    if (!dict) { task_set_error(error); return NULL; }
    CFMutableDictionaryRef out = CFDictionaryCreateMutable(kCFAllocatorDefault, 0, &kCFTypeDictionaryKeyCallBacks, &kCFTypeDictionaryValueCallBacks);
    if (out) {
        CFIndex n = CFArrayGetCount(entitlements);
        for (CFIndex i = 0; i < n; i++) {
            CFTypeRef k = CFArrayGetValueAtIndex(entitlements, i);
            if (k && CFGetTypeID(k) == CFStringGetTypeID()) {
                CFTypeRef v = CFDictionaryGetValue(dict, k);
                if (v) CFDictionarySetValue(out, k, v);
            }
        }
    }
    CFRelease(dict);
    return out;
}
static CFStringRef task_copy_signature_string(SecTaskRef task, CFErrorRef *error, bool team) {
    struct __SecTask *t = NULL;
    if (error) *error = NULL;
    if (!task_valid(task, &t) || t->pid <= 0) { task_set_error(error); return NULL; }
    CFURLRef u = (t->pid == getpid()) ? self_url() : url_for_pid(t->pid);
    if (!u) { task_set_error(error); return NULL; }
    uint8_t *data = NULL;
    size_t len = 0;
    CFStringRef ret = NULL;
    if (load_file(u, &data, &len)) {
        SigInfo si;
        parse_signature(data, len, &si);
        if (si.chosen >= 0) {
            const char *v = team ? si.slices[si.chosen].team : si.slices[si.chosen].identifier;
            if (v && v[0]) ret = CFStringCreateWithCString(kCFAllocatorDefault, v, kCFStringEncodingUTF8);
        }
        sig_free(&si);
        free(data);
    }
    CFRelease(u);
    return ret;
}
CFStringRef SecTaskCopySigningIdentifier(SecTaskRef task, CFErrorRef *error) {
    return task_copy_signature_string(task, error, false);
}
CFStringRef SecTaskCopyTeamIdentifier(SecTaskRef task, CFErrorRef *error) {
    return task_copy_signature_string(task, error, true);
}

#define EDEN_CS_OPS_STATUS 0u
#define EDEN_CS_VALID 0x00000001u
extern int csops(pid_t pid, unsigned int ops, void *useraddr, size_t usersize);

uint32_t SecTaskGetCodeSignStatus(SecTaskRef task) {
    struct __SecTask *t = NULL;
    if (!task_valid(task, &t) || t->pid <= 0) {
        return 0;
    }
    uint32_t flags = 0;
    if (csops(t->pid, EDEN_CS_OPS_STATUS, &flags, sizeof(flags)) == 0) {
        return flags | EDEN_CS_VALID;
    }
    if (errno == ESRCH) {
        return 0;
    }
    if (t->pid == getpid() || kill(t->pid, 0) == 0 || errno == EPERM) {
        return EDEN_CS_VALID;
    }
    return 0;
}

/* ---------------- constants ---------------- */

const SecRandomRef kSecRandomDefault = NULL;

CFStringRef kSecGuestAttributePid, kSecGuestAttributeCanonical, kSecGuestAttributeHash,
    kSecGuestAttributeMachPort, kSecGuestAttributeAudit, kSecGuestAttributeDynamicCode,
    kSecGuestAttributeDynamicCodeInfoPlist, kSecGuestAttributeArchitecture,
    kSecGuestAttributeSubarchitecture;
CFStringRef kSecCodeAttributeArchitecture, kSecCodeAttributeSubarchitecture,
    kSecCodeAttributeUniversalFileOffset, kSecCodeAttributeBundleVersion;
CFStringRef kSecCodeInfoIdentifier, kSecCodeInfoFormat, kSecCodeInfoFlags,
    kSecCodeInfoDigestAlgorithm, kSecCodeInfoDigestAlgorithms, kSecCodeInfoSource,
    kSecCodeInfoTeamIdentifier, kSecCodeInfoCdHashes, kSecCodeInfoCdHashesFull,
    kSecCodeInfoUnique, kSecCodeInfoEntitlements, kSecCodeInfoEntitlementsDict,
    kSecCodeInfoMainExecutable, kSecCodeInfoCertificates, kSecCodeInfoChangedFiles,
    kSecCodeInfoCMS, kSecCodeInfoDesignatedRequirement, kSecCodeInfoImplicitDesignatedRequirement,
    kSecCodeInfoRequirements, kSecCodeInfoRequirementData, kSecCodeInfoPlatformIdentifier,
    kSecCodeInfoRuntimeVersion, kSecCodeInfoStatus, kSecCodeInfoTime, kSecCodeInfoTrust,
    kSecCodeInfoCodeDirectory, kSecCodeInfoCodeOffset, kSecCodeInfoDiskRepInfo,
    kSecCodeInfoSignatureVersion, kSecCodeInfoValidationCategory, kSecCodeInfoEntitlementsDER,
    kSecCodeInfoDefaultDesignatedLightweightCodeRequirement;

static CFStringRef CS(const char *s) { return CFStringCreateWithCString(NULL, s, kCFStringEncodingUTF8); }

__attribute__((constructor)) static void sec_code_init_constants(void) {
    kSecGuestAttributePid = CS("pid");
    kSecGuestAttributeCanonical = CS("canonical");
    kSecGuestAttributeHash = CS("codedirectory-hash");
    kSecGuestAttributeMachPort = CS("mach-port");
    kSecGuestAttributeAudit = CS("audit");
    kSecGuestAttributeDynamicCode = CS("dynamicCode");
    kSecGuestAttributeDynamicCodeInfoPlist = CS("dynamicCodeInfoPlist");
    kSecGuestAttributeArchitecture = CS("architecture");
    kSecGuestAttributeSubarchitecture = CS("subarchitecture");
    kSecCodeAttributeArchitecture = CS("architecture");
    kSecCodeAttributeSubarchitecture = CS("subarchitecture");
    kSecCodeAttributeUniversalFileOffset = CS("UniversalFileOffset");
    kSecCodeAttributeBundleVersion = CS("bundleversion");
    kSecCodeInfoIdentifier = CS("identifier");
    kSecCodeInfoFormat = CS("format");
    kSecCodeInfoFlags = CS("flags");
    kSecCodeInfoDigestAlgorithm = CS("digest-algorithm");
    kSecCodeInfoDigestAlgorithms = CS("digest-algorithms");
    kSecCodeInfoSource = CS("source");
    kSecCodeInfoTeamIdentifier = CS("teamid");
    kSecCodeInfoCdHashes = CS("cdhashes");
    kSecCodeInfoCdHashesFull = CS("cdhashes-full");
    kSecCodeInfoUnique = CS("unique");
    kSecCodeInfoEntitlements = CS("entitlements");
    kSecCodeInfoEntitlementsDict = CS("entitlements-dict");
    kSecCodeInfoMainExecutable = CS("main-executable");
    kSecCodeInfoCertificates = CS("certificates");
    kSecCodeInfoChangedFiles = CS("changed-files");
    kSecCodeInfoCMS = CS("cms");
    kSecCodeInfoDesignatedRequirement = CS("designated-requirement");
    kSecCodeInfoImplicitDesignatedRequirement = CS("implicit-requirement");
    kSecCodeInfoRequirements = CS("requirements");
    kSecCodeInfoRequirementData = CS("requirement-data");
    kSecCodeInfoPlatformIdentifier = CS("platform-identifier");
    kSecCodeInfoRuntimeVersion = CS("runtime-version");
    kSecCodeInfoStatus = CS("status");
    kSecCodeInfoTime = CS("signing-time");
    kSecCodeInfoTrust = CS("trust");
    kSecCodeInfoCodeDirectory = CS("CodeDirectory");
    kSecCodeInfoCodeOffset = CS("CodeOffset");
    kSecCodeInfoDiskRepInfo = CS("DiskRepInfo");
    kSecCodeInfoSignatureVersion = CS("SignatureVersion");
    kSecCodeInfoValidationCategory = CS("ValidationCategory");
    kSecCodeInfoEntitlementsDER = CS("entitlements-DER");
    kSecCodeInfoDefaultDesignatedLightweightCodeRequirement = CS("default-designated-lwcr");
}
