/* SPDX-License-Identifier: MPL-2.0 */
/*
 * EdenOS LaunchServices — real .app bundle discovery, Info.plist metadata
 * resolution, persistent cross-process registry, and posix_spawn launching.
 */

#include "../CoreServices.h"
#include "LaunchServices.h"
#include "LaunchServices_private.h"
#include "../AEIPC.h"

#include <CoreFoundation/CFMessagePort.h>
#include <ctype.h>
#include <dirent.h>
#include <errno.h>
#include <fcntl.h>
#include <limits.h>
#include <pthread.h>
#include <spawn.h>
#include <stdbool.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>
#include <signal.h>
#include <sys/proc.h>
#include <sys/stat.h>
#include <sys/sysctl.h>
#include <sys/time.h>
#include <sys/wait.h>
#include <time.h>
#include <unistd.h>

extern char **environ;
extern int proc_pidpath(int pid, void *buffer, uint32_t buffersize);
extern CFMessagePortRef CFMessagePortCreatePerProcessRemote(CFAllocatorRef allocator,
                                                            CFStringRef name, CFIndex pid);

enum {
    kLSParamErr = -50,
    kLSFnfErr = -43,
    kLSRecentAppStartMs = 2000,
    kLSPortWaitMs = 1000,
    kLSPortPollUs = 20 * 1000
};

const CFStringRef kUTTagClassFilenameExtension = CFSTR("public.filename-extension");
const CFStringRef kUTTagClassMIMEType = CFSTR("public.mime-type");
const CFStringRef kUTTagClassNSPboardType = CFSTR("com.apple.nspboard-type");
const CFStringRef kUTTagClassOSType = CFSTR("com.apple.ostype");
const CFStringRef kUTTypeItem = CFSTR("public.item");
const CFStringRef kUTTypeContent = CFSTR("public.content");
const CFStringRef kUTTypeCompositeContent = CFSTR("public.composite-content");
const CFStringRef kUTTypeData = CFSTR("public.data");
const CFStringRef kUTTypeDirectory = CFSTR("public.directory");
const CFStringRef kUTTypeFolder = CFSTR("public.folder");
const CFStringRef kUTTypePackage = CFSTR("com.apple.package");
const CFStringRef kUTTypeBundle = CFSTR("com.apple.bundle");
const CFStringRef kUTTypeApplication = CFSTR("com.apple.application");
const CFStringRef kUTTypeApplicationBundle = CFSTR("com.apple.application-bundle");
const CFStringRef kUTTypeText = CFSTR("public.text");
const CFStringRef kUTTypePlainText = CFSTR("public.plain-text");
const CFStringRef kUTTypeUTF8PlainText = CFSTR("public.utf8-plain-text");
const CFStringRef kUTTypeUTF16PlainText = CFSTR("public.utf16-plain-text");
const CFStringRef kUTTypeUTF16ExternalPlainText = CFSTR("public.utf16-external-plain-text");
const CFStringRef kUTTypeRTF = CFSTR("public.rtf");
const CFStringRef kUTTypeHTML = CFSTR("public.html");
const CFStringRef kUTTypeXML = CFSTR("public.xml");
const CFStringRef kUTTypeJSON = CFSTR("public.json");
const CFStringRef kUTTypeSourceCode = CFSTR("public.source-code");
const CFStringRef kUTTypeScript = CFSTR("public.script");
const CFStringRef kUTTypeShellScript = CFSTR("public.shell-script");
const CFStringRef kUTTypePythonScript = CFSTR("public.python-script");
const CFStringRef kUTTypeCSource = CFSTR("public.c-source");
const CFStringRef kUTTypeCHeader = CFSTR("public.c-header");
const CFStringRef kUTTypeCPlusPlusSource = CFSTR("public.c-plus-plus-source");
const CFStringRef kUTTypeCPlusPlusHeader = CFSTR("public.c-plus-plus-header");
const CFStringRef kUTTypeObjectiveCSource = CFSTR("public.objective-c-source");
const CFStringRef kUTTypeObjectiveCPlusPlusSource = CFSTR("public.objective-c-plus-plus-source");
const CFStringRef kUTTypeJavaScript = CFSTR("com.netscape.javascript-source");
const CFStringRef kUTTypePropertyList = CFSTR("com.apple.property-list");
const CFStringRef kUTTypePDF = CFSTR("com.adobe.pdf");
const CFStringRef kUTTypeImage = CFSTR("public.image");
const CFStringRef kUTTypeJPEG = CFSTR("public.jpeg");
const CFStringRef kUTTypePNG = CFSTR("public.png");
const CFStringRef kUTTypeGIF = CFSTR("com.compuserve.gif");
const CFStringRef kUTTypeTIFF = CFSTR("public.tiff");
const CFStringRef kUTTypeBMP = CFSTR("com.microsoft.bmp");
const CFStringRef kUTTypeICO = CFSTR("com.microsoft.ico");
const CFStringRef kUTTypeScalableVectorGraphics = CFSTR("public.svg-image");
const CFStringRef kUTTypeAudiovisualContent = CFSTR("public.audiovisual-content");
const CFStringRef kUTTypeMovie = CFSTR("public.movie");
const CFStringRef kUTTypeVideo = CFSTR("public.video");
const CFStringRef kUTTypeAudio = CFSTR("public.audio");
const CFStringRef kUTTypeQuickTimeMovie = CFSTR("com.apple.quicktime-movie");
const CFStringRef kUTTypeMPEG = CFSTR("public.mpeg");
const CFStringRef kUTTypeMPEG4 = CFSTR("public.mpeg-4");
const CFStringRef kUTTypeMPEG4Audio = CFSTR("public.mpeg-4-audio");
const CFStringRef kUTTypeMP3 = CFSTR("public.mp3");
const CFStringRef kUTTypeArchive = CFSTR("public.archive");
const CFStringRef kUTTypeZipArchive = CFSTR("public.zip-archive");
const CFStringRef kUTTypeGNUZipArchive = CFSTR("org.gnu.gnu-zip-archive");
const CFStringRef kUTTypeBzip2Archive = CFSTR("public.bzip2-archive");
const CFStringRef kUTTypeURL = CFSTR("public.url");
const CFStringRef kUTTypeFileURL = CFSTR("public.file-url");
const CFStringRef kUTTypeSymLink = CFSTR("public.symlink");
const CFStringRef kUTTypeAliasFile = CFSTR("com.apple.alias-file");
const CFStringRef kUTTypeExecutable = CFSTR("public.unix-executable");

/* Quarantine dictionary keys and type values (macOS LSQuarantine.h ABI;
 * per EdenOS FREEDOM policy, constants are exposed without Gatekeeper enforcement). */
const CFStringRef kLSQuarantineAgentNameKey = CFSTR("LSQuarantineAgentName");
const CFStringRef kLSQuarantineAgentBundleIdentifierKey = CFSTR("LSQuarantineAgentBundleIdentifier");
const CFStringRef kLSQuarantineTimeStampKey = CFSTR("LSQuarantineTimeStamp");
const CFStringRef kLSQuarantineTypeKey = CFSTR("LSQuarantineType");
const CFStringRef kLSQuarantineTypeWebDownload = CFSTR("LSQuarantineTypeWebDownload");
const CFStringRef kLSQuarantineTypeOtherDownload = CFSTR("LSQuarantineTypeOtherDownload");
const CFStringRef kLSQuarantineOriginURLKey = CFSTR("LSQuarantineOriginURL");
const CFStringRef kLSQuarantineDataURLKey = CFSTR("LSQuarantineDataURL");

typedef struct ls_strlist {
    char **items;
    size_t count;
    size_t cap;
} ls_strlist_t;

typedef struct ls_app_entry {
    char path[PATH_MAX];
    char bundle_id[256];
    char executable[256];
    char name[256];
    OSType filetype;
    OSType creator;
    time_t mtime;
    ls_strlist_t extensions;
    ls_strlist_t content_types;
    ls_strlist_t schemes;
    bool data_owner; /* declares public.data as Owner (e.g. Hex Fiend) */
    bool data_alt;   /* declares public.data as Alternate/Editor */
} ls_app_entry_t;

static pthread_mutex_t g_ls_mu = PTHREAD_MUTEX_INITIALIZER;
static ls_app_entry_t *g_entries = NULL;
static size_t g_entry_count = 0;
static size_t g_entry_cap = 0;
static bool g_scanned_defaults = false;
static time_t g_persist_mtime = 0;
static ino_t g_persist_ino = 0;

static void strlist_free(ls_strlist_t *l) {
    for (size_t i = 0; i < l->count; i++) {
        free(l->items[i]);
    }
    free(l->items);
    l->items = NULL;
    l->count = 0;
    l->cap = 0;
}

static void ls_entry_clear_lists(ls_app_entry_t *e) {
    if (!e)
        return;
    strlist_free(&e->extensions);
    strlist_free(&e->content_types);
    strlist_free(&e->schemes);
}

static void strlist_add_lower(ls_strlist_t *l, const char *s) {
    if (!s || !s[0]) return;
    size_t len = strlen(s);
    char *copy = (char *)malloc(len + 1);
    if (!copy) return;
    for (size_t i = 0; i < len; i++) {
        copy[i] = (char)tolower((unsigned char)s[i]);
    }
    copy[len] = '\0';
    for (size_t i = 0; i < l->count; i++) {
        if (strcmp(l->items[i], copy) == 0) {
            free(copy);
            return;
        }
    }
    if (l->count == l->cap) {
        size_t ncap = l->cap ? l->cap * 2 : 8;
        char **ni = (char **)realloc(l->items, ncap * sizeof(*ni));
        if (!ni) {
            free(copy);
            return;
        }
        l->items = ni;
        l->cap = ncap;
    }
    l->items[l->count++] = copy;
}

static bool strlist_contains_ci(const ls_strlist_t *l, const char *needle) {
    if (!needle || !needle[0]) return false;
    for (size_t i = 0; i < l->count; i++) {
        if (strcasecmp(l->items[i], needle) == 0) return true;
    }
    return false;
}

static bool ends_with_ci(const char *s, const char *suffix) {
    size_t slen = strlen(s);
    size_t suflen = strlen(suffix);
    if (slen < suflen) return false;
    return strcasecmp(s + slen - suflen, suffix) == 0;
}

static const char *path_basename(const char *path) {
    const char *slash = strrchr(path, '/');
    return slash ? (slash + 1) : path;
}

static const char *path_extension(const char *path) {
    const char *base = path_basename(path);
    const char *dot = strrchr(base, '.');
    if (!dot || dot == base || dot[1] == '\0') return NULL;
    return dot + 1;
}

static OSType parse_fourcc(const char *s) {
    if (!s) return 0;
    size_t n = strlen(s);
    if (n < 4) return 0;
    return ((OSType)(unsigned char)s[0] << 24) |
           ((OSType)(unsigned char)s[1] << 16) |
           ((OSType)(unsigned char)s[2] << 8) |
           ((OSType)(unsigned char)s[3]);
}

static bool cfstring_to_cstr(CFStringRef s, char *buf, size_t cap) {
    if (!s || !buf || cap == 0) return false;
    if (CFGetTypeID(s) != CFStringGetTypeID()) return false;
    return CFStringGetCString(s, buf, (CFIndex)cap, kCFStringEncodingUTF8);
}

static bool url_to_path(CFURLRef url, char *out, size_t cap) {
    if (!url || !out || cap == 0) return false;
    CFStringRef scheme = CFURLCopyScheme(url);
    if (scheme) {
        Boolean is_file = (CFStringCompare(scheme, CFSTR("file"),
                                           kCFCompareCaseInsensitive) == kCFCompareEqualTo);
        CFRelease(scheme);
        if (!is_file) return false;
    }
    if (!CFURLGetFileSystemRepresentation(url, true, (UInt8 *)out, (CFIndex)cap)) {
        return false;
    }
    /* Strip trailing slashes except root "/" */
    size_t len = strlen(out);
    while (len > 1 && out[len - 1] == '/') {
        out[--len] = '\0';
    }
    return true;
}

static CFDictionaryRef load_plist_dict(const char *plist_path) {
    int fd = open(plist_path, O_RDONLY | O_CLOEXEC);
    if (fd < 0) return NULL;
    struct stat st;
    if (fstat(fd, &st) != 0 || st.st_size <= 0 || st.st_size > (8 * 1024 * 1024)) {
        close(fd);
        return NULL;
    }
    size_t sz = (size_t)st.st_size;
    uint8_t *buf = (uint8_t *)malloc(sz);
    if (!buf) {
        close(fd);
        return NULL;
    }
    size_t got = 0;
    while (got < sz) {
        ssize_t r = read(fd, buf + got, sz - got);
        if (r <= 0) break;
        got += (size_t)r;
    }
    close(fd);
    if (got != sz) {
        free(buf);
        return NULL;
    }
    CFDataRef data = CFDataCreate(kCFAllocatorDefault, buf, (CFIndex)sz);
    free(buf);
    if (!data) return NULL;
    CFPropertyListRef plist = CFPropertyListCreateWithData(
        kCFAllocatorDefault, data, kCFPropertyListImmutable, NULL, NULL);
    CFRelease(data);
    if (!plist) return NULL;
    if (CFGetTypeID(plist) != CFDictionaryGetTypeID()) {
        CFRelease(plist);
        return NULL;
    }
    return (CFDictionaryRef)plist;
}

static CFDictionaryRef load_bundle_info_plist(const char *bundle_path) {
    char p[PATH_MAX];
    snprintf(p, sizeof(p), "%s/Contents/Info.plist", bundle_path);
    CFDictionaryRef d = load_plist_dict(p);
    if (d) return d;
    snprintf(p, sizeof(p), "%s/Info.plist", bundle_path);
    return load_plist_dict(p);
}

static bool resolve_bundle_executable(const char *bundle_path,
                                      const char *exec_name,
                                      char *out_exec, size_t cap) {
    if (!bundle_path || !exec_name || !exec_name[0]) return false;
    snprintf(out_exec, cap, "%s/Contents/MacOS/%s", bundle_path, exec_name);
    if (access(out_exec, X_OK) == 0) return true;
    snprintf(out_exec, cap, "%s/%s", bundle_path, exec_name);
    if (access(out_exec, X_OK) == 0) return true;
    return false;
}

static bool parse_app_entry(const char *raw_path, ls_app_entry_t *out) {
    memset(out, 0, sizeof(*out));
    char canon[PATH_MAX];
    if (!realpath(raw_path, canon)) return false;

    struct stat st;
    if (stat(canon, &st) != 0 || !S_ISDIR(st.st_mode)) return false;

    CFDictionaryRef info = load_bundle_info_plist(canon);
    if (!info) return false;

    snprintf(out->path, sizeof(out->path), "%s", canon);
    out->mtime = st.st_mtime;

    CFStringRef bid = (CFStringRef)CFDictionaryGetValue(info, CFSTR("CFBundleIdentifier"));
    cfstring_to_cstr(bid, out->bundle_id, sizeof(out->bundle_id));

    CFStringRef exec = (CFStringRef)CFDictionaryGetValue(info, CFSTR("CFBundleExecutable"));
    cfstring_to_cstr(exec, out->executable, sizeof(out->executable));

    CFStringRef name = (CFStringRef)CFDictionaryGetValue(info, CFSTR("CFBundleName"));
    if (!cfstring_to_cstr(name, out->name, sizeof(out->name))) {
        CFStringRef dname = (CFStringRef)CFDictionaryGetValue(info, CFSTR("CFBundleDisplayName"));
        if (!cfstring_to_cstr(dname, out->name, sizeof(out->name))) {
            snprintf(out->name, sizeof(out->name), "%s", path_basename(canon));
        }
    }

    char fcc[16];
    CFStringRef pkg = (CFStringRef)CFDictionaryGetValue(info, CFSTR("CFBundlePackageType"));
    if (cfstring_to_cstr(pkg, fcc, sizeof(fcc))) {
        out->filetype = parse_fourcc(fcc);
    } else if (ends_with_ci(canon, ".app")) {
        out->filetype = parse_fourcc("APPL");
    }

    CFStringRef sig = (CFStringRef)CFDictionaryGetValue(info, CFSTR("CFBundleSignature"));
    if (cfstring_to_cstr(sig, fcc, sizeof(fcc))) {
        out->creator = parse_fourcc(fcc);
    }

    /* Document type extensions and UTI declarations */
    CFArrayRef docTypes = (CFArrayRef)CFDictionaryGetValue(info, CFSTR("CFBundleDocumentTypes"));
    if (docTypes && CFGetTypeID(docTypes) == CFArrayGetTypeID()) {
        CFIndex n = CFArrayGetCount(docTypes);
        for (CFIndex i = 0; i < n; i++) {
            CFDictionaryRef dt = (CFDictionaryRef)CFArrayGetValueAtIndex(docTypes, i);
            if (!dt || CFGetTypeID(dt) != CFDictionaryGetTypeID()) continue;
            char rank[32] = "";
            CFStringRef rs = (CFStringRef)CFDictionaryGetValue(dt, CFSTR("LSHandlerRank"));
            cfstring_to_cstr(rs, rank, sizeof(rank));
            bool is_alt = strcasecmp(rank, "Alternate") == 0;
            CFArrayRef exts = (CFArrayRef)CFDictionaryGetValue(dt, CFSTR("CFBundleTypeExtensions"));
            if (exts && CFGetTypeID(exts) == CFArrayGetTypeID()) {
                CFIndex m = CFArrayGetCount(exts);
                for (CFIndex j = 0; j < m; j++) {
                    CFStringRef es = (CFStringRef)CFArrayGetValueAtIndex(exts, j);
                    char ebuf[64];
                    if (cfstring_to_cstr(es, ebuf, sizeof(ebuf))) {
                        strlist_add_lower(&out->extensions, ebuf);
                    }
                }
            }
            CFArrayRef ctypes = (CFArrayRef)CFDictionaryGetValue(dt, CFSTR("LSItemContentTypes"));
            bool declares_data = false;
            if (ctypes && CFGetTypeID(ctypes) == CFArrayGetTypeID()) {
                CFIndex m = CFArrayGetCount(ctypes);
                for (CFIndex j = 0; j < m; j++) {
                    CFStringRef ts = (CFStringRef)CFArrayGetValueAtIndex(ctypes, j);
                    char tbuf[128];
                    if (!cfstring_to_cstr(ts, tbuf, sizeof(tbuf)))
                        continue;
                    if (strcasecmp(tbuf, "public.data") == 0) {
                        declares_data = true;
                    }
                    if (!is_alt) {
                        strlist_add_lower(&out->content_types, tbuf);
                        CFStringRef tag =
                            UTTypeCopyPreferredTagWithClass(ts, kUTTagClassFilenameExtension);
                        if (tag) {
                            char ebuf[64];
                            if (cfstring_to_cstr(tag, ebuf, sizeof(ebuf))) {
                                strlist_add_lower(&out->extensions, ebuf);
                            }
                            CFRelease(tag);
                        }
                    }
                }
            }
            if (declares_data) {
                if (!is_alt && strcasecmp(rank, "Owner") == 0)
                    out->data_owner = true;
                else out->data_alt = true;
            }
        }
    }

    /* URL schemes */
    CFArrayRef urlTypes = (CFArrayRef)CFDictionaryGetValue(info, CFSTR("CFBundleURLTypes"));
    if (urlTypes && CFGetTypeID(urlTypes) == CFArrayGetTypeID()) {
        CFIndex n = CFArrayGetCount(urlTypes);
        for (CFIndex i = 0; i < n; i++) {
            CFDictionaryRef ut = (CFDictionaryRef)CFArrayGetValueAtIndex(urlTypes, i);
            if (!ut || CFGetTypeID(ut) != CFDictionaryGetTypeID()) continue;
            CFArrayRef schemes = (CFArrayRef)CFDictionaryGetValue(ut, CFSTR("CFBundleURLSchemes"));
            if (schemes && CFGetTypeID(schemes) == CFArrayGetTypeID()) {
                CFIndex m = CFArrayGetCount(schemes);
                for (CFIndex j = 0; j < m; j++) {
                    CFStringRef ss = (CFStringRef)CFArrayGetValueAtIndex(schemes, j);
                    char sbuf[64];
                    if (cfstring_to_cstr(ss, sbuf, sizeof(sbuf))) {
                        strlist_add_lower(&out->schemes, sbuf);
                    }
                }
            }
        }
    }

    CFRelease(info);
    return true;
}

static void ls_upsert_entry_locked(ls_app_entry_t *src, bool update) {
    for (size_t i = 0; i < g_entry_count; i++) {
        if (strcmp(g_entries[i].path, src->path) == 0) {
            if (!update && g_entries[i].mtime == src->mtime) {
                ls_entry_clear_lists(src);
                return;
            }
            ls_entry_clear_lists(&g_entries[i]);
            g_entries[i] = *src;
            return;
        }
    }
    if (g_entry_count == g_entry_cap) {
        size_t ncap = g_entry_cap ? g_entry_cap * 2 : 16;
        ls_app_entry_t *ne = (ls_app_entry_t *)realloc(g_entries, ncap * sizeof(*ne));
        if (!ne) {
            ls_entry_clear_lists(src);
            return;
        }
        g_entries = ne;
        g_entry_cap = ncap;
    }
    g_entries[g_entry_count++] = *src;
}

static const char *ls_persist_path(void) {
    if (access("/var/db", W_OK) == 0) {
        return "/var/db/eden-ls-registry.txt";
    }
    return "/tmp/eden-ls-registry.txt";
}

static void ls_save_persist_locked(void) {
    const char *dst = ls_persist_path();
    char tmp[PATH_MAX];
    snprintf(tmp, sizeof(tmp), "%s.tmp.%d", dst, (int)getpid());
    FILE *fp = fopen(tmp, "w");
    if (!fp) return;
    for (size_t i = 0; i < g_entry_count; i++) {
        fprintf(fp, "%s\n", g_entries[i].path);
    }
    fclose(fp);
    if (rename(tmp, dst) == 0) {
        struct stat st;
        if (stat(dst, &st) == 0) {
            g_persist_mtime = st.st_mtime;
            g_persist_ino = st.st_ino;
        }
    } else {
        unlink(tmp);
    }
}

static void ls_load_persist_locked(void) {
    const char *paths[2] = { "/var/db/eden-ls-registry.txt", "/tmp/eden-ls-registry.txt" };
    for (int k = 0; k < 2; k++) {
        struct stat st;
        if (stat(paths[k], &st) != 0) continue;
        if (st.st_mtime == g_persist_mtime && st.st_ino == g_persist_ino) continue;
        FILE *fp = fopen(paths[k], "r");
        if (!fp) continue;
        char line[PATH_MAX];
        while (fgets(line, sizeof(line), fp)) {
            size_t n = strlen(line);
            while (n > 0 && (line[n - 1] == '\n' || line[n - 1] == '\r')) {
                line[--n] = '\0';
            }
            if (n == 0) continue;
            ls_app_entry_t e;
            if (parse_app_entry(line, &e)) {
                ls_upsert_entry_locked(&e, false);
            }
        }
        fclose(fp);
        g_persist_mtime = st.st_mtime;
        g_persist_ino = st.st_ino;
    }
}

static void ls_scan_dir_locked(const char *dir) {
    DIR *dp = opendir(dir);
    if (!dp) return;
    struct dirent *de;
    while ((de = readdir(dp)) != NULL) {
        if (de->d_name[0] == '.') continue;
        if (!ends_with_ci(de->d_name, ".app")) continue;
        char full[PATH_MAX];
        snprintf(full, sizeof(full), "%s/%s", dir, de->d_name);
        ls_app_entry_t e;
        if (parse_app_entry(full, &e)) {
            ls_upsert_entry_locked(&e, false);
        }
    }
    closedir(dp);
}

static void ls_ensure_initialized_locked(void) {
    if (!g_scanned_defaults) {
        g_scanned_defaults = true;
        ls_scan_dir_locked("/Applications");
        ls_scan_dir_locked("/System/Applications");
        ls_scan_dir_locked("/System/Library/CoreServices");
        const char *home = getenv("HOME");
        if (home && home[0]) {
            char user_apps[PATH_MAX];
            snprintf(user_apps, sizeof(user_apps), "%s/Applications", home);
            ls_scan_dir_locked(user_apps);
        }
    }
    ls_load_persist_locked();
}

static void set_osstatus_error(CFErrorRef *outError, OSStatus code) {
    if (!outError) return;
    *outError = CFErrorCreate(kCFAllocatorDefault, kCFErrorDomainOSStatus,
                              (CFIndex)code, NULL);
}

static bool is_package_path(const char *path) {
    if (ends_with_ci(path, ".app") || ends_with_ci(path, ".bundle") ||
        ends_with_ci(path, ".framework") || ends_with_ci(path, ".kext") ||
        ends_with_ci(path, ".plugin") || ends_with_ci(path, ".pkg")) {
        return true;
    }
    char plist[PATH_MAX];
    snprintf(plist, sizeof(plist), "%s/Contents/Info.plist", path);
    return access(plist, F_OK) == 0;
}

Boolean LSIsNSBundle(CFURLRef url) {
    char path[PATH_MAX];
    if (!url_to_path(url, path, sizeof(path))) return false;
    struct stat st;
    if (stat(path, &st) != 0 || !S_ISDIR(st.st_mode)) return false;
    char plist[PATH_MAX];
    snprintf(plist, sizeof(plist), "%s/Contents/Info.plist", path);
    return access(plist, R_OK) == 0;
}

Boolean LSIsAppDir(CFURLRef url) {
    char path[PATH_MAX];
    if (!url_to_path(url, path, sizeof(path))) return false;
    struct stat st;
    if (stat(path, &st) != 0 || !S_ISDIR(st.st_mode)) return false;
    char apprun[PATH_MAX];
    snprintf(apprun, sizeof(apprun), "%s/AppRun", path);
    return access(apprun, X_OK) == 0;
}

OSStatus LSRegisterURL(CFURLRef inURL, Boolean inUpdate) {
    if (!inURL) return kLSParamErr;
    char path[PATH_MAX];
    if (!url_to_path(inURL, path, sizeof(path))) {
        return kLSParamErr;
    }
    struct stat st;
    if (stat(path, &st) != 0) {
        return kLSFnfErr;
    }
    if (!S_ISDIR(st.st_mode)) {
        return kLSNotAnApplicationErr;
    }
    ls_app_entry_t entry;
    if (!parse_app_entry(path, &entry)) {
        return kLSNotAnApplicationErr;
    }
    pthread_mutex_lock(&g_ls_mu);
    ls_ensure_initialized_locked();
    ls_upsert_entry_locked(&entry, inUpdate != 0);
    ls_save_persist_locked();
    pthread_mutex_unlock(&g_ls_mu);
    return 0;
}

CFArrayRef LSCopyApplicationURLsForBundleIdentifier(
    CFStringRef inBundleIdentifier, CFErrorRef *outError) {
    if (outError) *outError = NULL;
    if (!inBundleIdentifier || CFGetTypeID(inBundleIdentifier) != CFStringGetTypeID()) {
        set_osstatus_error(outError, kLSParamErr);
        return NULL;
    }
    char target_id[256];
    if (!cfstring_to_cstr(inBundleIdentifier, target_id, sizeof(target_id)) ||
        target_id[0] == '\0') {
        set_osstatus_error(outError, kLSParamErr);
        return NULL;
    }

    CFMutableArrayRef results = CFArrayCreateMutable(
        kCFAllocatorDefault, 0, &kCFTypeArrayCallBacks);
    if (!results) {
        set_osstatus_error(outError, kLSUnknownErr);
        return NULL;
    }

    pthread_mutex_lock(&g_ls_mu);
    ls_ensure_initialized_locked();
    for (size_t i = 0; i < g_entry_count; i++) {
        if (g_entries[i].bundle_id[0] == '\0') continue;
        if (strcasecmp(g_entries[i].bundle_id, target_id) != 0) continue;
        struct stat st;
        if (stat(g_entries[i].path, &st) != 0 || !S_ISDIR(st.st_mode)) continue;
        CFURLRef u = CFURLCreateFromFileSystemRepresentation(
            kCFAllocatorDefault, (const UInt8 *)g_entries[i].path,
            (CFIndex)strlen(g_entries[i].path), true);
        if (u) {
            CFArrayAppendValue(results, u);
            CFRelease(u);
        }
    }
    pthread_mutex_unlock(&g_ls_mu);

    if (CFArrayGetCount(results) == 0) {
        CFRelease(results);
        set_osstatus_error(outError, kLSApplicationNotFoundErr);
        return NULL;
    }
    return results;
}

OSStatus LSCopyItemInfoForURL(CFURLRef inURL, LSRequestedInfo inWhichInfo,
                              LSItemInfoRecord *outItemInfo) {
    if (!inURL || !outItemInfo) return kLSParamErr;
    memset(outItemInfo, 0, sizeof(*outItemInfo));

    char path[PATH_MAX];
    if (!url_to_path(inURL, path, sizeof(path))) {
        return kLSParamErr;
    }

    struct stat lst;
    if (lstat(path, &lst) != 0) {
        return kLSFnfErr;
    }

    struct stat st = lst;
    bool is_symlink = S_ISLNK(lst.st_mode);
    if (is_symlink) {
        if (stat(path, &st) != 0) {
            /* Dangling symlink still reports symlink/alias flags */
            st = lst;
        }
    }

    LSItemInfoFlags flags = 0;
    if (is_symlink) {
        flags |= kLSItemInfoIsSymlink | kLSItemInfoIsAliasFile;
    }
    const char *base = path_basename(path);
    if (base[0] == '.') {
        flags |= kLSItemInfoIsInvisible;
    }

    OSType filetype = kLSUnknownType;
    OSType creator = kLSUnknownCreator;

    if (S_ISDIR(st.st_mode)) {
        flags |= kLSItemInfoIsContainer;
        if (is_package_path(path)) {
            flags |= kLSItemInfoIsPackage;
            CFDictionaryRef info = load_bundle_info_plist(path);
            bool is_app = ends_with_ci(path, ".app");
            if (info) {
                char fcc[16];
                CFStringRef pkg = (CFStringRef)CFDictionaryGetValue(info, CFSTR("CFBundlePackageType"));
                if (cfstring_to_cstr(pkg, fcc, sizeof(fcc))) {
                    filetype = parse_fourcc(fcc);
                    if (strcmp(fcc, "APPL") == 0) is_app = true;
                }
                CFStringRef sig = (CFStringRef)CFDictionaryGetValue(info, CFSTR("CFBundleSignature"));
                if (cfstring_to_cstr(sig, fcc, sizeof(fcc))) {
                    creator = parse_fourcc(fcc);
                }
                CFRelease(info);
            }
            if (is_app) {
                flags |= kLSItemInfoIsApplication | kLSItemInfoIsNativeApp;
                if (filetype == kLSUnknownType) filetype = parse_fourcc("APPL");
            }
        }
    } else if (S_ISREG(st.st_mode) && !is_symlink) {
        flags |= kLSItemInfoIsPlainFile;
    }

    if (inWhichInfo & (kLSRequestBasicFlagsOnly | kLSRequestAppTypeFlags |
                       kLSRequestAllFlags | kLSRequestExtensionFlagsOnly)) {
        outItemInfo->flags = flags;
    }
    if (inWhichInfo & kLSRequestTypeCreator) {
        outItemInfo->filetype = filetype;
        outItemInfo->creator = creator;
    }
    if (inWhichInfo & kLSRequestExtension) {
        const char *ext = path_extension(path);
        if (ext) {
            outItemInfo->extension = CFStringCreateWithCString(
                kCFAllocatorDefault, ext, kCFStringEncodingUTF8);
        }
    }
    return 0;
}

static void ls_record_recent_app(const char *app_path) {
    if (!app_path || !app_path[0])
        return;
    CFStringRef s = CFStringCreateWithFileSystemRepresentation(kCFAllocatorDefault, app_path);
    if (s) {
        LSRecentItemsAddApplication(s);
        CFRelease(s);
    }
}

static void ls_record_recent_doc(const char *doc_path) {
    if (!doc_path || !doc_path[0])
        return;
    CFStringRef s = CFStringCreateWithFileSystemRepresentation(kCFAllocatorDefault, doc_path);
    if (s) {
        LSRecentItemsAddDocument(s);
        CFRelease(s);
    }
}

static char *ls_cfstring_copy_utf8(CFStringRef str) {
    if (!str || CFGetTypeID(str) != CFStringGetTypeID()) return NULL;
    CFIndex len = CFStringGetLength(str);
    CFIndex max = CFStringGetMaximumSizeForEncoding(len, kCFStringEncodingUTF8) + 1;
    if (max <= 0) return NULL;
    char *buf = (char *)malloc((size_t)max);
    if (!buf) return NULL;
    if (!CFStringGetCString(str, buf, max, kCFStringEncodingUTF8)) {
        free(buf);
        return NULL;
    }
    return buf;
}

static void ls_free_strv(char **v, size_t count) {
    if (!v) return;
    for (size_t i = 0; i < count; i++) free(v[i]);
    free(v);
}

static char **ls_build_argv(const char *exec_path, const char *arg1,
                            CFArrayRef taskArgs, size_t *out_count) {
    size_t extra = 0;
    if (taskArgs && CFGetTypeID(taskArgs) == CFArrayGetTypeID()) {
        extra = (size_t)CFArrayGetCount(taskArgs);
    }
    size_t cap = 2 + extra + 1;
    char **argv = (char **)calloc(cap, sizeof(*argv));
    if (!argv) return NULL;
    size_t n = 0;
    argv[n] = strdup(exec_path);
    if (!argv[n]) {
        free(argv);
        return NULL;
    }
    n++;
    if (arg1 && arg1[0]) {
        argv[n] = strdup(arg1);
        if (!argv[n]) {
            ls_free_strv(argv, n);
            return NULL;
        }
        n++;
    }
    for (size_t i = 0; i < extra; i++) {
        CFStringRef s = (CFStringRef)CFArrayGetValueAtIndex(taskArgs, (CFIndex)i);
        char *copy = ls_cfstring_copy_utf8(s);
        if (copy) argv[n++] = copy;
    }
    argv[n] = NULL;
    if (out_count) *out_count = n;
    return argv;
}

static bool ls_env_is_queue_var(const char *entry) {
    if (!entry) return false;
    size_t n = strlen(EDEN_AE_QUEUE_ENV);
    return strncmp(entry, EDEN_AE_QUEUE_ENV, n) == 0 && entry[n] == '=';
}

static bool ls_env_add(char ***envp, size_t *count, size_t *cap, const char *entry) {
    char *copy = strdup(entry);
    if (!copy) return false;
    if (*count + 2 > *cap) {
        size_t ncap = *cap ? *cap * 2 : 16;
        while (ncap < *count + 2) ncap *= 2;
        char **grown = (char **)realloc(*envp, ncap * sizeof(*grown));
        if (!grown) {
            free(copy);
            return false;
        }
        *envp = grown;
        *cap = ncap;
    }
    (*envp)[(*count)++] = copy;
    (*envp)[*count] = NULL;
    return true;
}

static char **ls_build_envp(CFDictionaryRef taskEnv, int queue_fd, size_t *out_count) {
    if (out_count) *out_count = 0;
    bool have_task_env = taskEnv && CFGetTypeID(taskEnv) == CFDictionaryGetTypeID();
    if (!have_task_env && queue_fd < 0 && getenv(EDEN_AE_QUEUE_ENV) == NULL) return NULL;

    char **envp = NULL;
    size_t out = 0;
    size_t cap = 0;
    if (have_task_env) {
        CFIndex n = CFDictionaryGetCount(taskEnv);
        if (n > 0) {
            const void **keys = (const void **)calloc((size_t)n, sizeof(*keys));
            const void **vals = (const void **)calloc((size_t)n, sizeof(*vals));
            if (!keys || !vals) {
                free(keys);
                free(vals);
                return NULL;
            }
            CFDictionaryGetKeysAndValues(taskEnv, keys, vals);
            for (CFIndex i = 0; i < n; i++) {
                char *k = ls_cfstring_copy_utf8((CFStringRef)keys[i]);
                char *v = ls_cfstring_copy_utf8((CFStringRef)vals[i]);
                if (!k || !v) {
                    free(k);
                    free(v);
                    continue;
                }
                size_t need = strlen(k) + 1 + strlen(v) + 1;
                char *entry = (char *)malloc(need);
                if (entry) {
                    snprintf(entry, need, "%s=%s", k, v);
                    if (!ls_env_is_queue_var(entry) && !ls_env_add(&envp, &out, &cap, entry)) {
                        free(entry);
                        free(k);
                        free(v);
                        ls_free_strv(envp, out);
                        free(keys);
                        free(vals);
                        return NULL;
                    }
                    free(entry);
                }
                free(k);
                free(v);
            }
            free(keys);
            free(vals);
        }
    } else {
        for (char **e = environ; e && *e; e++) {
            if (ls_env_is_queue_var(*e)) continue;
            if (!ls_env_add(&envp, &out, &cap, *e)) {
                ls_free_strv(envp, out);
                return NULL;
            }
        }
    }
    if (queue_fd >= 0) {
        char entry[64];
        snprintf(entry, sizeof(entry), "%s=%d", EDEN_AE_QUEUE_ENV, queue_fd);
        if (!ls_env_add(&envp, &out, &cap, entry)) {
            ls_free_strv(envp, out);
            return NULL;
        }
    }
    if (!envp) {
        envp = (char **)calloc(1, sizeof(*envp));
        if (!envp) return NULL;
    }
    envp[out] = NULL;
    if (out_count) *out_count = out;
    return envp;
}

static OSStatus ls_spawn_app(const char *app_path, const char *exec_name,
                             const char *arg1, LSLaunchFlags flags,
                             CFArrayRef taskArgs, CFDictionaryRef taskEnv,
                             pid_t *out_pid, int queue_fd) {
    char exec_path[PATH_MAX];
    if (!resolve_bundle_executable(app_path, exec_name, exec_path, sizeof(exec_path))) {
        return kLSNoExecutableErr;
    }
    size_t argc = 0;
    char **argv = ls_build_argv(exec_path, arg1, taskArgs, &argc);
    if (!argv) return kLSUnknownErr;

    size_t envc = 0;
    char **envp = ls_build_envp(taskEnv, queue_fd, &envc);
    if (queue_fd >= 0 && envp == NULL) {
        ls_free_strv(argv, argc);
        return kLSUnknownErr;
    }
    char *const *spawn_env = envp ? (char *const *)envp : environ;

    posix_spawn_file_actions_t actions;
    posix_spawn_file_actions_t *actionsp = NULL;
    if (queue_fd >= 0) {
        if (posix_spawn_file_actions_init(&actions) != 0) {
            ls_free_strv(argv, argc);
            if (envp) ls_free_strv(envp, envc);
            return kLSUnknownErr;
        }
        if (posix_spawn_file_actions_addinherit_np(&actions, queue_fd) != 0) {
            posix_spawn_file_actions_destroy(&actions);
            ls_free_strv(argv, argc);
            if (envp) ls_free_strv(envp, envc);
            return kLSUnknownErr;
        }
        actionsp = &actions;
    }

    pid_t pid = -1;
    int rc = posix_spawn(&pid, exec_path, actionsp, NULL, argv, spawn_env);
    if (actionsp) posix_spawn_file_actions_destroy(&actions);
    ls_free_strv(argv, argc);
    if (envp) ls_free_strv(envp, envc);
    if (rc != 0) {
        return kLSUnknownErr;
    }
    if (out_pid) *out_pid = pid;
    if (flags & kLSLaunchAndWaitForExit) {
        int status = 0;
        while (waitpid(pid, &status, 0) < 0 && errno == EINTR) {
        }
    }
    return 0;
}

/* =========================================================================
 * Document opening: group items by application and deliver one odoc event
 * ========================================================================= */
typedef struct ls_url_list {
    char **items;
    size_t count;
    size_t cap;
} ls_url_list_t;

typedef struct ls_app_group {
    char app_path[PATH_MAX];
    char exec_name[256];
    char exec_path[PATH_MAX];
    ls_url_list_t urls;
    ls_url_list_t doc_paths;
} ls_app_group_t;

static bool ls_url_list_add(ls_url_list_t *l, const char *s) {
    if (!l || !s || !s[0])
        return false;
    if (l->count == l->cap) {
        size_t ncap = l->cap ? l->cap * 2 : 8;
        char **ni = (char **)realloc(l->items, ncap * sizeof(*ni));
        if (!ni)
            return false;
        l->items = ni;
        l->cap = ncap;
    }
    char *copy = strdup(s);
    if (!copy)
        return false;
    l->items[l->count++] = copy;
    return true;
}

static void ls_url_list_free(ls_url_list_t *l) {
    if (!l)
        return;
    for (size_t i = 0; i < l->count; i++)
        free(l->items[i]);
    free(l->items);
    l->items = NULL;
    l->count = 0;
    l->cap = 0;
}

static void ls_groups_free(ls_app_group_t *groups, size_t count) {
    if (!groups)
        return;
    for (size_t i = 0; i < count; i++) {
        ls_url_list_free(&groups[i].urls);
        ls_url_list_free(&groups[i].doc_paths);
    }
    free(groups);
}

static char *ls_copy_url_string(CFURLRef url) {
    if (!url)
        return NULL;
    CFStringRef str = CFURLGetString(url);
    if (!str)
        return NULL;
    return ls_cfstring_copy_utf8(str);
}

static bool ls_serialize_open_documents(const ls_url_list_t *urls, uint8_t **out_buf,
                                        size_t *out_len) {
    if (!urls || urls->count == 0 || urls->count > UINT32_MAX)
        return false;
    uint64_t total_bytes = 0;
    uint64_t payload_len = sizeof(eden_ae_ipc_header_t);
    for (size_t i = 0; i < urls->count; i++) {
        const char *url = urls->items[i];
        if (!url || !url[0])
            return false;
        size_t len = strlen(url);
        if (len > UINT32_MAX || total_bytes > UINT32_MAX - len)
            return false;
        total_bytes += len;
        if (payload_len > UINT64_MAX - sizeof(uint32_t) - len)
            return false;
        payload_len += sizeof(uint32_t) + len;
        if (payload_len > EDEN_AE_MAX_PAYLOAD)
            return false;
    }
    uint8_t *buf = (uint8_t *)malloc((size_t)payload_len);
    if (!buf)
        return false;
    eden_ae_ipc_header_t hdr;
    hdr.magic = EDEN_AE_MSG_MAGIC;
    hdr.version = EDEN_AE_MSG_VERSION;
    hdr.eventClass = (uint32_t)kCoreEventClass;
    hdr.eventID = (uint32_t)kAEOpenDocuments;
    hdr.itemCount = (uint32_t)urls->count;
    hdr.totalBytes = (uint32_t)total_bytes;
    memcpy(buf, &hdr, sizeof(hdr));
    uint8_t *p = buf + sizeof(hdr);
    for (size_t i = 0; i < urls->count; i++) {
        uint32_t len = (uint32_t)strlen(urls->items[i]);
        memcpy(p, &len, sizeof(len));
        p += sizeof(len);
        memcpy(p, urls->items[i], len);
        p += len;
    }
    *out_buf = buf;
    *out_len = (size_t)payload_len;
    return true;
}

static int ls_send_open_documents_data(pid_t pid, CFDataRef data) {
    if (pid <= 1 || !data)
        return -1;
    CFStringRef name = CFStringCreateWithCString(kCFAllocatorDefault, EDEN_AE_SERVICE_NAME,
                                                 kCFStringEncodingUTF8);
    if (!name)
        return -1;
    CFMessagePortRef remote =
        CFMessagePortCreatePerProcessRemote(kCFAllocatorDefault, name, (CFIndex)pid);
    CFRelease(name);
    if (!remote)
        return -1;
    SInt32 rc = CFMessagePortSendRequest(remote, EDEN_AE_MSG_OPEN_DOCS, data, 0.5, 0.0, NULL, NULL);
    CFMessagePortInvalidate(remote);
    CFRelease(remote);
    return rc == kCFMessagePortSuccess ? 0 : -1;
}

static bool ls_queue_open_documents(const ls_url_list_t *urls, int *out_fd) {
    if (!out_fd || !urls || urls->count == 0)
        return false;
    uint8_t *payload = NULL;
    size_t payload_len = 0;
    if (!ls_serialize_open_documents(urls, &payload, &payload_len))
        return false;
    char path[] = "/tmp/eden-ae-queue.XXXXXX";
    int fd = mkstemp(path);
    if (fd < 0) {
        free(payload);
        return false;
    }
    (void)unlink(path);
    int fd_flags = fcntl(fd, F_GETFD, 0);
    if (fd_flags < 0 || fcntl(fd, F_SETFD, fd_flags | FD_CLOEXEC) != 0) {
        close(fd);
        free(payload);
        return false;
    }
    size_t written = 0;
    while (written < payload_len) {
        ssize_t n = write(fd, payload + written, payload_len - written);
        if (n < 0 && errno == EINTR)
            continue;
        if (n <= 0) {
            close(fd);
            free(payload);
            return false;
        }
        written += (size_t)n;
    }
    free(payload);
    if (lseek(fd, 0, SEEK_SET) != 0) {
        close(fd);
        return false;
    }
    *out_fd = fd;
    return true;
}

static bool ls_process_alive(pid_t pid) {
    if (pid <= 1)
        return false;
    if (kill(pid, 0) == 0)
        return true;
    return errno == EPERM;
}

static int64_t ls_monotonic_ms(void) {
    struct timespec ts;
    if (clock_gettime(CLOCK_MONOTONIC, &ts) != 0)
        return -1;
    return (int64_t)ts.tv_sec * 1000 + (int64_t)(ts.tv_nsec / 1000000);
}

static int64_t ls_process_age_ms(pid_t pid) {
    if (pid <= 1)
        return -1;
    int mib[4] = {CTL_KERN, KERN_PROC, KERN_PROC_PID, (int)pid};
    struct kinfo_proc kp;
    memset(&kp, 0, sizeof(kp));
    size_t len = sizeof(kp);
    if (sysctl(mib, 4, &kp, &len, NULL, 0) != 0 || len < sizeof(kp) ||
        kp.kp_proc.p_pid != pid)
        return -1;
    struct timeval start = kp.kp_proc.p_starttime;
    if (start.tv_sec <= 0 && start.tv_usec <= 0)
        return -1;
    struct timeval now;
    if (gettimeofday(&now, NULL) != 0)
        return -1;
    int64_t age = (int64_t)(now.tv_sec - start.tv_sec) * 1000 +
                  (int64_t)(now.tv_usec - start.tv_usec) / 1000;
    if (age < 0)
        return -1;
    return age;
}

static bool ls_deliver_open_documents(pid_t pid, const ls_url_list_t *urls) {
    if (pid <= 1 || !urls || urls->count == 0)
        return false;
    uint8_t *payload = NULL;
    size_t payload_len = 0;
    if (!ls_serialize_open_documents(urls, &payload, &payload_len))
        return false;
    CFDataRef data = CFDataCreate(kCFAllocatorDefault, payload, (CFIndex)payload_len);
    free(payload);
    if (!data)
        return false;

    bool delivered = ls_send_open_documents_data(pid, data) == 0;
    if (!delivered) {
        int64_t age = ls_process_age_ms(pid);
        int64_t start = ls_monotonic_ms();
        if (age >= 0 && age <= kLSRecentAppStartMs && start >= 0) {
            int64_t wait_ms = kLSPortWaitMs;
            int64_t grace_left = kLSRecentAppStartMs - age;
            if (grace_left < wait_ms)
                wait_ms = grace_left;
            int64_t deadline = start + wait_ms;
            while (ls_process_alive(pid) && ls_monotonic_ms() < deadline) {
                usleep(kLSPortPollUs);
                if (ls_send_open_documents_data(pid, data) == 0) {
                    delivered = true;
                    break;
                }
            }
        }
    }
    CFRelease(data);
    return delivered;
}

static pid_t ls_find_running_pid_for_exec_path(const char *exec_path) {
    if (!exec_path || !exec_path[0])
        return 0;
    char canon[PATH_MAX];
    const char *target = realpath(exec_path, canon) ? canon : exec_path;

    int mib[4] = {CTL_KERN, KERN_PROC, KERN_PROC_ALL, 0};
    size_t len = 0;
    if (sysctl(mib, 4, NULL, &len, NULL, 0) != 0 || len == 0)
        return 0;
    len += len / 8 + sizeof(struct kinfo_proc) * 4;
    struct kinfo_proc *procs = (struct kinfo_proc *)malloc(len);
    if (!procs)
        return 0;
    if (sysctl(mib, 4, procs, &len, NULL, 0) != 0) {
        free(procs);
        return 0;
    }
    size_t count = len / sizeof(struct kinfo_proc);
    pid_t found = 0;
    uid_t my_uid = getuid();
    for (size_t i = 0; i < count; i++) {
        pid_t pid = procs[i].kp_proc.p_pid;
        if (pid <= 1 || procs[i].kp_proc.p_stat == SZOMB)
            continue;
        if (procs[i].kp_eproc.e_pcred.p_ruid != my_uid)
            continue;
        char ppath[PATH_MAX];
        if (proc_pidpath((int)pid, ppath, (uint32_t)sizeof(ppath)) <= 0)
            continue;
        char pcanon[PATH_MAX];
        const char *cmp = realpath(ppath, pcanon) ? pcanon : ppath;
        if (strcmp(cmp, target) == 0 && (found == 0 || pid < found)) {
            found = pid;
        }
    }
    free(procs);
    return found;
}

static OSStatus ls_groups_add_url(ls_app_group_t **groups, size_t *count, size_t *cap,
                                  const char *bundle_path, const char *url, const char *doc_path) {
    char canon_bundle[PATH_MAX];
    const char *key = bundle_path;
    if (realpath(bundle_path, canon_bundle))
        key = canon_bundle;

    for (size_t i = 0; i < *count; i++) {
        if (strcmp((*groups)[i].app_path, key) == 0) {
            if (!ls_url_list_add(&(*groups)[i].urls, url))
                return kLSUnknownErr;
            if (doc_path && !ls_url_list_add(&(*groups)[i].doc_paths, doc_path))
                return kLSUnknownErr;
            return 0;
        }
    }

    ls_app_entry_t entry;
    if (!parse_app_entry(key, &entry))
        return kLSNotAnApplicationErr;
    char exec_path[PATH_MAX];
    if (!resolve_bundle_executable(entry.path, entry.executable, exec_path, sizeof(exec_path))) {
        ls_entry_clear_lists(&entry);
        return kLSNoExecutableErr;
    }

    if (*count == *cap) {
        size_t ncap = *cap ? *cap * 2 : 4;
        ls_app_group_t *grown = (ls_app_group_t *)realloc(*groups, ncap * sizeof(*grown));
        if (!grown) {
            ls_entry_clear_lists(&entry);
            return kLSUnknownErr;
        }
        *groups = grown;
        *cap = ncap;
    }

    ls_app_group_t *g = &(*groups)[*count];
    memset(g, 0, sizeof(*g));
    snprintf(g->app_path, sizeof(g->app_path), "%s", entry.path);
    snprintf(g->exec_name, sizeof(g->exec_name), "%s", entry.executable);
    snprintf(g->exec_path, sizeof(g->exec_path), "%s", exec_path);
    ls_entry_clear_lists(&entry);
    if (!ls_url_list_add(&g->urls, url)) {
        ls_url_list_free(&g->urls);
        return kLSUnknownErr;
    }
    if (doc_path && !ls_url_list_add(&g->doc_paths, doc_path)) {
        ls_url_list_free(&g->urls);
        ls_url_list_free(&g->doc_paths);
        return kLSUnknownErr;
    }
    (*count)++;
    return 0;
}

static OSStatus ls_dispatch_group(ls_app_group_t *g, const LSLaunchURLSpec *spec,
                                  CFArrayRef taskArgs, CFDictionaryRef taskEnv) {
    if (!g || g->urls.count == 0)
        return 0;
    pid_t running = 0;
    if (!(spec->launchFlags & kLSLaunchNewInstance)) {
        running = ls_find_running_pid_for_exec_path(g->exec_path);
    }
    if (running > 1) {
        if (!ls_deliver_open_documents(running, &g->urls))
            return kLSServerCommunicationErr;
        ls_record_recent_app(g->app_path);
        for (size_t i = 0; i < g->doc_paths.count; i++)
            ls_record_recent_doc(g->doc_paths.items[i]);
        return 0;
    }

    int queue_fd = -1;
    if (!ls_queue_open_documents(&g->urls, &queue_fd))
        return kLSUnknownErr;
    pid_t child = 0;
    OSStatus rc = ls_spawn_app(g->app_path, g->exec_name, NULL, spec->launchFlags, taskArgs,
                               taskEnv, &child, queue_fd);
    close(queue_fd);
    if (rc != 0)
        return rc;
    ls_record_recent_app(g->app_path);
    for (size_t i = 0; i < g->doc_paths.count; i++)
        ls_record_recent_doc(g->doc_paths.items[i]);
    return 0;
}

static OSStatus ls_open_with_explicit_app(const LSLaunchURLSpec *inLaunchSpec, CFArrayRef taskArgs,
                                          CFDictionaryRef taskEnv, CFURLRef *outLaunchedURL) {
    if (outLaunchedURL)
        *outLaunchedURL = NULL;
    char app_path[PATH_MAX];
    if (!url_to_path(inLaunchSpec->appURL, app_path, sizeof(app_path))) {
        return kLSParamErr;
    }
    struct stat st;
    if (stat(app_path, &st) != 0)
        return kLSFnfErr;

    ls_app_entry_t entry;
    if (!parse_app_entry(app_path, &entry))
        return kLSNotAnApplicationErr;
    char exec_path[PATH_MAX];
    if (!resolve_bundle_executable(entry.path, entry.executable, exec_path, sizeof(exec_path))) {
        ls_entry_clear_lists(&entry);
        return kLSNoExecutableErr;
    }

    CFArrayRef items = inLaunchSpec->itemURLs;
    CFIndex item_count = 0;
    if (items && CFGetTypeID(items) == CFArrayGetTypeID()) {
        item_count = CFArrayGetCount(items);
    }
    if (item_count <= 0) {
        OSStatus rc = ls_spawn_app(entry.path, entry.executable, NULL, inLaunchSpec->launchFlags,
                                   taskArgs, taskEnv, NULL, -1);
        if (rc == 0)
            ls_record_recent_app(entry.path);
        ls_entry_clear_lists(&entry);
        if (rc == 0 && outLaunchedURL) {
            *outLaunchedURL = (CFURLRef)CFRetain(inLaunchSpec->appURL);
        }
        return rc;
    }

    ls_url_list_t urls = {0};
    ls_url_list_t doc_paths = {0};
    OSStatus result = 0;
    for (CFIndex i = 0; i < item_count; i++) {
        CFURLRef item = (CFURLRef)CFArrayGetValueAtIndex(items, i);
        if (!item || CFGetTypeID(item) != CFURLGetTypeID()) {
            result = kLSParamErr;
            break;
        }
        char item_path[PATH_MAX];
        bool is_file = url_to_path(item, item_path, sizeof(item_path));
        if (is_file) {
            struct stat ist;
            if (stat(item_path, &ist) != 0) {
                result = kLSFnfErr;
                break;
            }
        }
        char *url_str = ls_copy_url_string(item);
        if (!url_str) {
            result = kLSUnknownErr;
            break;
        }
        bool added = ls_url_list_add(&urls, url_str);
        free(url_str);
        if (!added) {
            result = kLSUnknownErr;
            break;
        }
        if (is_file && !ls_url_list_add(&doc_paths, item_path)) {
            result = kLSUnknownErr;
            break;
        }
    }

    if (result == 0) {
        pid_t running = 0;
        if (!(inLaunchSpec->launchFlags & kLSLaunchNewInstance)) {
            running = ls_find_running_pid_for_exec_path(exec_path);
        }
        if (running > 1) {
            if (!ls_deliver_open_documents(running, &urls))
                result = kLSServerCommunicationErr;
        } else {
            int queue_fd = -1;
            if (!ls_queue_open_documents(&urls, &queue_fd)) {
                result = kLSUnknownErr;
            } else {
                pid_t child = 0;
                OSStatus rc = ls_spawn_app(entry.path, entry.executable, NULL,
                                           inLaunchSpec->launchFlags, taskArgs, taskEnv, &child,
                                           queue_fd);
                close(queue_fd);
                if (rc != 0)
                    result = rc;
            }
        }
        if (result == 0) {
            ls_record_recent_app(entry.path);
            for (size_t i = 0; i < doc_paths.count; i++) {
                ls_record_recent_doc(doc_paths.items[i]);
            }
            if (outLaunchedURL) {
                *outLaunchedURL = (CFURLRef)CFRetain(inLaunchSpec->appURL);
            }
        }
    }

    ls_url_list_free(&urls);
    ls_url_list_free(&doc_paths);
    ls_entry_clear_lists(&entry);
    return result;
}

static OSStatus ls_open_nonfile_item(CFURLRef item, LSLaunchFlags flags, CFArrayRef taskArgs,
                                     CFDictionaryRef taskEnv, char *out_app_path, size_t out_cap) {
    CFStringRef schemeRef = CFURLCopyScheme(item);
    if (!schemeRef) return kLSDataErr;
    char scheme[64];
    bool ok = cfstring_to_cstr(schemeRef, scheme, sizeof(scheme));
    CFRelease(schemeRef);
    if (!ok || !scheme[0]) return kLSDataErr;

    char matched_path[PATH_MAX] = {0};
    char matched_exec[256] = {0};
    pthread_mutex_lock(&g_ls_mu);
    ls_ensure_initialized_locked();
    for (size_t i = 0; i < g_entry_count; i++) {
        if (strlist_contains_ci(&g_entries[i].schemes, scheme)) {
            snprintf(matched_path, sizeof(matched_path), "%s", g_entries[i].path);
            snprintf(matched_exec, sizeof(matched_exec), "%s", g_entries[i].executable);
            break;
        }
    }
    pthread_mutex_unlock(&g_ls_mu);

    if (!matched_path[0]) return kLSApplicationNotFoundErr;
    char *url_str = ls_copy_url_string(item);
    if (!url_str) return kLSDataErr;
    OSStatus rc = ls_spawn_app(matched_path, matched_exec, url_str[0] ? url_str : NULL, flags,
                               taskArgs, taskEnv, NULL, -1);
    free(url_str);
    if (rc == 0) {
        ls_record_recent_app(matched_path);
        if (out_app_path && out_cap > 0) {
            snprintf(out_app_path, out_cap, "%s", matched_path);
        }
    }
    return rc;
}

static OSStatus ls_open_from_url_spec(const LSLaunchURLSpec *inLaunchSpec, CFArrayRef taskArgs,
                                      CFDictionaryRef taskEnv, CFURLRef *outLaunchedURL) {
    if (outLaunchedURL)
        *outLaunchedURL = NULL;
    if (!inLaunchSpec)
        return kLSParamErr;
    if (inLaunchSpec->appURL) {
        return ls_open_with_explicit_app(inLaunchSpec, taskArgs, taskEnv, outLaunchedURL);
    }
    if (!inLaunchSpec->itemURLs || CFGetTypeID(inLaunchSpec->itemURLs) != CFArrayGetTypeID() ||
        CFArrayGetCount(inLaunchSpec->itemURLs) <= 0) {
        return kLSParamErr;
    }

    CFArrayRef items = inLaunchSpec->itemURLs;
    CFIndex item_count = CFArrayGetCount(items);
    ls_app_group_t *groups = NULL;
    size_t group_count = 0;
    size_t group_cap = 0;
    char first_app[PATH_MAX] = {0};
    OSStatus result = 0;

    for (CFIndex i = 0; i < item_count; i++) {
        CFURLRef item = (CFURLRef)CFArrayGetValueAtIndex(items, i);
        if (!item || CFGetTypeID(item) != CFURLGetTypeID()) {
            result = kLSParamErr;
            break;
        }
        char item_path[PATH_MAX];
        if (!url_to_path(item, item_path, sizeof(item_path))) {
            char app_path[PATH_MAX] = {0};
            OSStatus rc = ls_open_nonfile_item(item, inLaunchSpec->launchFlags, taskArgs, taskEnv,
                                               app_path, sizeof(app_path));
            if (rc != 0) {
                result = rc;
                break;
            }
            if (!first_app[0] && app_path[0]) {
                snprintf(first_app, sizeof(first_app), "%s", app_path);
            }
            continue;
        }

        struct stat st;
        if (stat(item_path, &st) != 0) {
            result = kLSFnfErr;
            break;
        }
        if (S_ISDIR(st.st_mode) && is_package_path(item_path)) {
            ls_app_entry_t entry;
            if (!parse_app_entry(item_path, &entry)) {
                result = kLSNotAnApplicationErr;
                break;
            }
            OSStatus rc = ls_spawn_app(entry.path, entry.executable, NULL,
                                       inLaunchSpec->launchFlags, taskArgs, taskEnv, NULL, -1);
            if (rc != 0) {
                ls_entry_clear_lists(&entry);
                result = rc;
                break;
            }
            ls_record_recent_app(entry.path);
            if (!first_app[0])
                snprintf(first_app, sizeof(first_app), "%s", entry.path);
            ls_entry_clear_lists(&entry);
            continue;
        }

        CFURLRef appURL = LSCopyDefaultApplicationURLForURL(item, kLSRolesAll, NULL);
        if (!appURL) {
            result = kLSApplicationNotFoundErr;
            break;
        }
        char app_path[PATH_MAX];
        bool got_path = url_to_path(appURL, app_path, sizeof(app_path));
        CFRelease(appURL);
        if (!got_path) {
            result = kLSApplicationNotFoundErr;
            break;
        }
        char *url_str = ls_copy_url_string(item);
        if (!url_str) {
            result = kLSUnknownErr;
            break;
        }
        OSStatus grc =
            ls_groups_add_url(&groups, &group_count, &group_cap, app_path, url_str, item_path);
        free(url_str);
        if (grc != 0) {
            result = grc;
            break;
        }
    }

    if (result == 0) {
        for (size_t i = 0; i < group_count; i++) {
            OSStatus rc = ls_dispatch_group(&groups[i], inLaunchSpec, taskArgs, taskEnv);
            if (rc != 0) {
                result = rc;
                break;
            }
            if (!first_app[0]) {
                snprintf(first_app, sizeof(first_app), "%s", groups[i].app_path);
            }
        }
    }

    if (result == 0 && outLaunchedURL && first_app[0]) {
        *outLaunchedURL = CFURLCreateFromFileSystemRepresentation(
            kCFAllocatorDefault, (const UInt8 *)first_app, (CFIndex)strlen(first_app), true);
    }
    ls_groups_free(groups, group_count);
    return result;
}

OSStatus LSOpenFromURLSpec(const LSLaunchURLSpec *inLaunchSpec,
                           CFURLRef *outLaunchedURL) {
    return ls_open_from_url_spec(inLaunchSpec, NULL, NULL, outLaunchedURL);
}

OSStatus _LSOpenFromURLSpecWithTaskOptions(const LSLaunchURLSpec *inLaunchSpec,
                                           CFArrayRef taskArgs,
                                           CFDictionaryRef taskEnv,
                                           CFURLRef *outLaunchedURL) {
    return ls_open_from_url_spec(inLaunchSpec, taskArgs, taskEnv, outLaunchedURL);
}

OSStatus LSOpenCFURLRef(CFURLRef inURL, CFURLRef *outLaunchedURL) {
    if (!inURL) return kLSParamErr;
    const void *vals[1] = { inURL };
    CFArrayRef items = CFArrayCreate(kCFAllocatorDefault, vals, 1, &kCFTypeArrayCallBacks);
    if (!items) return kLSUnknownErr;
    LSLaunchURLSpec spec;
    memset(&spec, 0, sizeof(spec));
    spec.itemURLs = items;
    spec.launchFlags = kLSLaunchDefaults;
    OSStatus rc = LSOpenFromURLSpec(&spec, outLaunchedURL);
    CFRelease(items);
    return rc;
}

OSStatus LSCanURLAcceptURL(CFURLRef inItemURL, CFURLRef inTargetURL,
                           LSRolesMask inRoleMask, LSAcceptanceFlags inFlags,
                           Boolean *outAcceptsItem) {
    (void)inRoleMask;
    (void)inFlags;
    if (!inItemURL || !inTargetURL || !outAcceptsItem) return kLSParamErr;
    *outAcceptsItem = false;

    char target_path[PATH_MAX];
    if (!url_to_path(inTargetURL, target_path, sizeof(target_path))) return kLSParamErr;
    ls_app_entry_t entry;
    if (!parse_app_entry(target_path, &entry)) return kLSNotAnApplicationErr;

    char item_path[PATH_MAX];
    if (url_to_path(inItemURL, item_path, sizeof(item_path))) {
        const char *ext = path_extension(item_path);
        if (ext && strlist_contains_ci(&entry.extensions, ext)) {
            *outAcceptsItem = true;
        } else if (!ext && (entry.data_owner || entry.data_alt)) {
            *outAcceptsItem = true;
        } else if (entry.data_alt) {
            *outAcceptsItem = true;
        }
    } else {
        CFStringRef sref = CFURLCopyScheme(inItemURL);
        if (sref) {
            char scheme[64];
            if (cfstring_to_cstr(sref, scheme, sizeof(scheme)) &&
                strlist_contains_ci(&entry.schemes, scheme)) {
                *outAcceptsItem = true;
            }
            CFRelease(sref);
        }
    }
    ls_entry_clear_lists(&entry);
    return 0;
}

CFArrayRef LSCopyApplicationURLsForURL(CFURLRef inURL, LSRolesMask inRoleMask) {
    (void)inRoleMask;
    if (!inURL) return NULL;
    char path[PATH_MAX];
    const char *ext = NULL;
    char scheme[64] = {0};
    bool is_file = url_to_path(inURL, path, sizeof(path));
    if (is_file) {
        ext = path_extension(path);
    } else {
        CFStringRef sref = CFURLCopyScheme(inURL);
        if (!sref) return NULL;
        cfstring_to_cstr(sref, scheme, sizeof(scheme));
        CFRelease(sref);
        if (!scheme[0]) return NULL;
    }

    CFMutableArrayRef arr = CFArrayCreateMutable(
        kCFAllocatorDefault, 0, &kCFTypeArrayCallBacks);
    if (!arr) return NULL;

    pthread_mutex_lock(&g_ls_mu);
    ls_ensure_initialized_locked();
    for (size_t i = 0; i < g_entry_count; i++) {
        bool match = false;
        if (is_file) {
            if (ext) match = strlist_contains_ci(&g_entries[i].extensions, ext);
            if (!match && !ext) match = g_entries[i].data_owner || g_entries[i].data_alt;
        } else {
            match = strlist_contains_ci(&g_entries[i].schemes, scheme);
        }
        if (!match) continue;
        CFURLRef u = CFURLCreateFromFileSystemRepresentation(
            kCFAllocatorDefault, (const UInt8 *)g_entries[i].path,
            (CFIndex)strlen(g_entries[i].path), true);
        if (u) {
            CFArrayAppendValue(arr, u);
            CFRelease(u);
        }
    }
    pthread_mutex_unlock(&g_ls_mu);

    if (CFArrayGetCount(arr) == 0) {
        CFRelease(arr);
        return NULL;
    }
    return arr;
}

CFURLRef LSCopyDefaultApplicationURLForURL(CFURLRef inURL,
                                           LSRolesMask inRoleMask,
                                           CFErrorRef *outError) {
    if (outError) *outError = NULL;
    if (!inURL) {
        set_osstatus_error(outError, kLSParamErr);
        return NULL;
    }
    char path[PATH_MAX];
    bool is_file = url_to_path(inURL, path, sizeof(path));
    if (!is_file) {
        CFStringRef schemeRef = CFURLCopyScheme(inURL);
        if (schemeRef) {
            CFStringRef defBid = LSCopyDefaultHandlerForURLScheme(schemeRef);
            CFRelease(schemeRef);
            if (defBid) {
                CFArrayRef bidApps = LSCopyApplicationURLsForBundleIdentifier(defBid, NULL);
                CFRelease(defBid);
                if (bidApps && CFArrayGetCount(bidApps) > 0) {
                    CFURLRef best = (CFURLRef)CFRetain(CFArrayGetValueAtIndex(bidApps, 0));
                    CFRelease(bidApps);
                    return best;
                }
                if (bidApps) CFRelease(bidApps);
            }
        }
    } else {
        const char *ext = path_extension(path);
        if (ext && inRoleMask != 0) {
            CFStringRef extRef = CFStringCreateWithCString(
                kCFAllocatorDefault, ext, kCFStringEncodingUTF8);
            if (extRef) {
                CFStringRef uti = UTTypeCreatePreferredIdentifierForTag(
                    kUTTagClassFilenameExtension, extRef, NULL);
                CFRelease(extRef);
                if (uti) {
                    CFStringRef defBid = LSCopyDefaultRoleHandlerForContentType(uti, inRoleMask);
                    CFRelease(uti);
                    if (defBid) {
                        CFArrayRef bidApps =
                            LSCopyApplicationURLsForBundleIdentifier(defBid, NULL);
                        CFRelease(defBid);
                        if (bidApps && CFArrayGetCount(bidApps) > 0) {
                            CFURLRef best = (CFURLRef)CFRetain(CFArrayGetValueAtIndex(bidApps, 0));
                            CFRelease(bidApps);
                            return best;
                        }
                        if (bidApps) CFRelease(bidApps);
                    }
                }
            }
        }
    }
    CFArrayRef arr = LSCopyApplicationURLsForURL(inURL, inRoleMask);
    if (!arr || CFArrayGetCount(arr) == 0) {
        if (arr) CFRelease(arr);
        set_osstatus_error(outError, kLSApplicationNotFoundErr);
        return NULL;
    }
    CFURLRef first = (CFURLRef)CFRetain(CFArrayGetValueAtIndex(arr, 0));
    CFRelease(arr);
    return first;
}

OSStatus LSFindApplicationForInfo(OSType inCreator, CFStringRef inBundleID,
                                  CFStringRef inName, void *outAppRef,
                                  CFURLRef *outAppURL) {
    (void)outAppRef;
    if (outAppURL) *outAppURL = NULL;
    if (inBundleID) {
        CFArrayRef arr = LSCopyApplicationURLsForBundleIdentifier(inBundleID, NULL);
        if (arr && CFArrayGetCount(arr) > 0) {
            if (outAppURL) *outAppURL = (CFURLRef)CFRetain(CFArrayGetValueAtIndex(arr, 0));
            CFRelease(arr);
            return 0;
        }
        if (arr) CFRelease(arr);
    }
    char want_name[256] = {0};
    if (inName) cfstring_to_cstr(inName, want_name, sizeof(want_name));

    pthread_mutex_lock(&g_ls_mu);
    ls_ensure_initialized_locked();
    for (size_t i = 0; i < g_entry_count; i++) {
        bool match = false;
        if (inCreator != kLSUnknownCreator && g_entries[i].creator == inCreator) match = true;
        if (want_name[0] && (strcasecmp(g_entries[i].name, want_name) == 0 ||
                             strcasecmp(path_basename(g_entries[i].path), want_name) == 0)) {
            match = true;
        }
        if (match) {
            if (outAppURL) {
                *outAppURL = CFURLCreateFromFileSystemRepresentation(
                    kCFAllocatorDefault, (const UInt8 *)g_entries[i].path,
                    (CFIndex)strlen(g_entries[i].path), true);
            }
            pthread_mutex_unlock(&g_ls_mu);
            return 0;
        }
    }
    pthread_mutex_unlock(&g_ls_mu);
    return kLSApplicationNotFoundErr;
}

/* =========================================================================
 * Uniform Type Identifier (UTType*) registry, transitive conformance DAG,
 * and stateless reversible dyn.* dynamic UTI codec
 * ========================================================================= */
typedef struct uti_decl {
    const char *uti;
    const char *desc;
    const char *parents[4];
    const char *exts[5];
    const char *mimes[4];
    const char *ostypes[3];
    const char *pboards[3];
} uti_decl_t;

static const uti_decl_t kUTIDecls[] = {
    /* Core abstract hierarchy */
    { "public.item", "Item", { NULL }, { NULL }, { NULL }, { NULL }, { NULL } },
    { "public.content", "Content", { NULL }, { NULL }, { NULL }, { NULL }, { NULL } },
    { "public.composite-content", "Composite Content", { "public.content", NULL }, { NULL }, { NULL }, { NULL }, { NULL } },
    { "public.data", "Data", { "public.item", NULL }, { NULL }, { "application/octet-stream", NULL }, { NULL }, { NULL } },
    { "public.directory", "Folder", { "public.item", NULL }, { NULL }, { NULL }, { NULL }, { NULL } },
    { "public.folder", "Folder", { "public.directory", NULL }, { NULL }, { NULL }, { "fold", "fldr", NULL }, { NULL } },
    { "com.apple.package", "Package", { "public.directory", NULL }, { NULL }, { NULL }, { NULL }, { NULL } },
    { "com.apple.bundle", "Bundle", { "public.directory", NULL }, { NULL }, { NULL }, { NULL }, { NULL } },
    { "public.executable", "Executable", { "public.item", NULL }, { NULL }, { NULL }, { NULL }, { NULL } },
    { "public.unix-executable", "Unix Executable", { "public.data", "public.executable", NULL }, { NULL }, { NULL }, { NULL }, { NULL } },
    { "com.apple.application", "Application", { "public.executable", NULL }, { NULL }, { NULL }, { NULL }, { NULL } },
    { "com.apple.application-bundle", "Application", { "com.apple.application", "com.apple.bundle", "com.apple.package", NULL }, { "app", NULL }, { NULL }, { "APPL", NULL }, { NULL } },
    { "public.symlink", "Symbolic Link", { "public.item", NULL }, { NULL }, { NULL }, { NULL }, { NULL } },
    { "com.apple.alias-file", "Alias", { "public.data", NULL }, { NULL }, { NULL }, { NULL }, { NULL } },

    /* Text, markup, and source code */
    { "public.text", "Text", { "public.data", "public.content", NULL }, { NULL }, { NULL }, { NULL }, { NULL } },
    { "public.plain-text", "Plain Text Document", { "public.text", NULL }, { "txt", "text", NULL }, { "text/plain", NULL }, { "TEXT", NULL }, { NULL } },
    { "public.utf8-plain-text", "UTF-8 Plain Text Document", { "public.plain-text", NULL }, { NULL }, { "text/plain;charset=utf-8", NULL }, { "utf8", NULL }, { "NSStringPboardType", NULL } },
    { "public.utf16-plain-text", "UTF-16 Plain Text Document", { "public.plain-text", NULL }, { NULL }, { NULL }, { "utxt", NULL }, { NULL } },
    { "public.utf16-external-plain-text", "UTF-16 External Plain Text Document", { "public.plain-text", NULL }, { NULL }, { NULL }, { "ut16", NULL }, { NULL } },
    { "public.rtf", "Rich Text Document", { "public.text", NULL }, { "rtf", NULL }, { "text/rtf", "application/rtf", NULL }, { "RTF ", NULL }, { "NeXT Rich Text Format v1.0 pasteboard type", "NSRTFPboardType", NULL } },
    { "public.html", "HTML document", { "public.text", NULL }, { "html", "htm", "shtml", "shtm", NULL }, { "text/html", NULL }, { "HTML", NULL }, { "Apple HTML pasteboard type", NULL } },
    { "public.xml", "XML text", { "public.text", NULL }, { "xml", NULL }, { "application/xml", "text/xml", NULL }, { NULL }, { NULL } },
    { "public.json", "JSON", { "public.text", NULL }, { "json", NULL }, { "application/json", NULL }, { NULL }, { NULL } },
    { "public.yaml", "YAML document", { "public.text", NULL }, { "yaml", "yml", NULL }, { "application/x-yaml", "text/yaml", NULL }, { NULL }, { NULL } },
    { "public.css", "CSS stylesheet", { "public.plain-text", NULL }, { "css", NULL }, { "text/css", NULL }, { NULL }, { NULL } },
    { "net.daringfireball.markdown", "Markdown document", { "public.plain-text", NULL }, { "md", "markdown", "mdown", "mkdn", NULL }, { "text/markdown", "text/x-markdown", NULL }, { NULL }, { NULL } },
    { "public.source-code", "Source Code", { "public.plain-text", NULL }, { NULL }, { NULL }, { NULL }, { NULL } },
    { "public.script", "Script", { "public.source-code", NULL }, { NULL }, { NULL }, { NULL }, { NULL } },
    { "public.shell-script", "Shell Script", { "public.script", NULL }, { "sh", "bash", "zsh", NULL }, { "application/x-sh", "text/x-shellscript", NULL }, { NULL }, { NULL } },
    { "public.python-script", "Python Script", { "public.shell-script", NULL }, { "py", NULL }, { "text/x-python-script", "text/x-python", NULL }, { NULL }, { NULL } },
    { "public.c-source", "C Source Code", { "public.source-code", NULL }, { "c", NULL }, { "text/x-c", NULL }, { NULL }, { NULL } },
    { "public.c-header", "C Header", { "public.source-code", NULL }, { "h", NULL }, { "text/x-c-header", NULL }, { NULL }, { NULL } },
    { "public.c-plus-plus-source", "C++ Source Code", { "public.source-code", NULL }, { "cpp", "cc", "cxx", "c++", NULL }, { NULL }, { NULL }, { NULL } },
    { "public.c-plus-plus-header", "C++ Header", { "public.source-code", NULL }, { "hpp", "hh", "hxx", NULL }, { NULL }, { NULL }, { NULL } },
    { "public.objective-c-source", "Objective-C Source Code", { "public.source-code", NULL }, { "m", NULL }, { NULL }, { NULL }, { NULL } },
    { "public.objective-c-plus-plus-source", "Objective-C++ Source Code", { "public.source-code", NULL }, { "mm", NULL }, { NULL }, { NULL }, { NULL } },
    { "com.netscape.javascript-source", "JavaScript Source", { "public.source-code", "public.executable", NULL }, { "js", "mjs", "cjs", NULL }, { "text/javascript", "application/javascript", NULL }, { NULL }, { NULL } },
    { "public.swift-source", "Swift Source Code", { "public.source-code", NULL }, { "swift", NULL }, { NULL }, { NULL }, { NULL } },
    { "com.apple.property-list", "Property List", { "public.data", NULL }, { "plist", NULL }, { "application/x-plist", NULL }, { NULL }, { NULL } },

    /* Documents and images */
    { "com.adobe.pdf", "PDF Document", { "public.data", "public.composite-content", NULL }, { "pdf", NULL }, { "application/pdf", NULL }, { "PDF ", NULL }, { "Apple PDF pasteboard type", NULL } },
    { "public.image", "Image", { "public.data", "public.content", NULL }, { NULL }, { NULL }, { NULL }, { NULL } },
    { "public.png", "PNG Image", { "public.image", NULL }, { "png", NULL }, { "image/png", NULL }, { "PNGf", NULL }, { "Apple PNG pasteboard type", NULL } },
    { "public.jpeg", "JPEG Image", { "public.image", NULL }, { "jpeg", "jpg", "jpe", NULL }, { "image/jpeg", "image/jpg", NULL }, { "JPEG", NULL }, { NULL } },
    { "com.compuserve.gif", "GIF Image", { "public.image", NULL }, { "gif", NULL }, { "image/gif", NULL }, { "GIFf", NULL }, { NULL } },
    { "public.tiff", "TIFF Image", { "public.image", NULL }, { "tiff", "tif", NULL }, { "image/tiff", NULL }, { "TIFF", NULL }, { "NeXT TIFF v4.0 pasteboard type", "NSTIFFPboardType", NULL } },
    { "com.microsoft.bmp", "Windows BMP Image", { "public.image", NULL }, { "bmp", NULL }, { "image/bmp", NULL }, { "BMPf", NULL }, { NULL } },
    { "com.microsoft.ico", "Windows Icon Image", { "public.image", NULL }, { "ico", NULL }, { "image/x-icon", "image/vnd.microsoft.icon", NULL }, { NULL }, { NULL } },
    { "org.webmproject.webp", "WebP Image", { "public.image", NULL }, { "webp", NULL }, { "image/webp", NULL }, { NULL }, { NULL } },
    { "public.svg-image", "SVG Image", { "public.image", "public.xml", NULL }, { "svg", "svgz", NULL }, { "image/svg+xml", NULL }, { "svg ", NULL }, { NULL } },

    /* Audio and video */
    { "public.audiovisual-content", "Audiovisual Content", { "public.data", "public.content", NULL }, { NULL }, { NULL }, { NULL }, { NULL } },
    { "public.movie", "Movie", { "public.audiovisual-content", NULL }, { NULL }, { NULL }, { NULL }, { NULL } },
    { "public.video", "Video", { "public.audiovisual-content", NULL }, { NULL }, { NULL }, { NULL }, { NULL } },
    { "public.audio", "Audio", { "public.audiovisual-content", NULL }, { NULL }, { NULL }, { NULL }, { NULL } },
    { "public.mpeg-4", "MPEG-4 Movie", { "public.movie", NULL }, { "mp4", "mpg4", NULL }, { "video/mp4", "video/mp4v-es", NULL }, { "mpg4", "MP4 ", NULL }, { NULL } },
    { "public.mpeg", "MPEG Movie", { "public.movie", NULL }, { "mpg", "mpeg", "mpe", NULL }, { "video/mpeg", NULL }, { NULL }, { NULL } },
    { "com.apple.quicktime-movie", "QuickTime Movie", { "public.movie", NULL }, { "mov", "qt", NULL }, { "video/quicktime", NULL }, { "MooV", NULL }, { NULL } },
    { "org.matroska.mkv", "Matroska Video", { "public.movie", NULL }, { "mkv", NULL }, { "video/x-matroska", NULL }, { NULL }, { NULL } },
    { "org.webmproject.webm", "WebM Video", { "public.movie", NULL }, { "webm", NULL }, { "video/webm", NULL }, { NULL }, { NULL } },
    { "public.avi", "AVI Movie", { "public.movie", NULL }, { "avi", NULL }, { "video/x-msvideo", "video/avi", NULL }, { NULL }, { NULL } },
    { "public.mp3", "MP3 Audio", { "public.audio", NULL }, { "mp3", "mpga", NULL }, { "audio/mpeg", "audio/mp3", "audio/x-mpeg", NULL }, { "MPG3", "MP3 ", NULL }, { NULL } },
    { "public.mpeg-4-audio", "MPEG-4 Audio", { "public.audio", NULL }, { "m4a", NULL }, { "audio/mp4", "audio/x-m4a", NULL }, { NULL }, { NULL } },
    { "com.microsoft.waveform-audio", "Waveform Audio", { "public.audio", NULL }, { "wav", "wave", NULL }, { "audio/wav", "audio/x-wav", NULL }, { NULL }, { NULL } },
    { "org.xiph.flac", "FLAC Audio", { "public.audio", NULL }, { "flac", NULL }, { "audio/flac", NULL }, { NULL }, { NULL } },
    { "org.xiph.ogg", "Ogg Audio", { "public.audio", NULL }, { "ogg", "oga", NULL }, { "audio/ogg", NULL }, { NULL }, { NULL } },

    /* Archives, URLs, and packages */
    { "public.archive", "Archive", { "public.data", NULL }, { NULL }, { NULL }, { NULL }, { NULL } },
    { "com.pkware.zip-archive", "Zip Archive", { "public.archive", NULL }, { NULL }, { NULL }, { NULL }, { NULL } },
    { "public.zip-archive", "ZIP Archive", { "com.pkware.zip-archive", NULL }, { "zip", NULL }, { "application/zip", "application/x-zip-compressed", NULL }, { NULL }, { NULL } },
    { "org.gnu.gnu-zip-archive", "GZIP Archive", { "public.archive", NULL }, { "gz", "gzip", NULL }, { "application/gzip", "application/x-gzip", NULL }, { NULL }, { NULL } },
    { "public.bzip2-archive", "BZIP2 Archive", { "public.archive", NULL }, { "bz2", NULL }, { "application/x-bzip2", NULL }, { NULL }, { NULL } },
    { "public.tar-archive", "TAR Archive", { "public.archive", NULL }, { "tar", NULL }, { "application/x-tar", NULL }, { NULL }, { NULL } },
    { "public.url", "URL", { "public.data", NULL }, { NULL }, { NULL }, { "url ", "gurl", NULL }, { "Apple URL pasteboard type", NULL } },
    { "public.file-url", "File URL", { "public.url", NULL }, { NULL }, { NULL }, { "furl", NULL }, { "NSFilenamesPboardType", NULL } },
    { "com.apple.installer-package", "Installer Package", { "public.archive", NULL }, { NULL }, { NULL }, { NULL }, { NULL } },
    { "com.apple.installer-package-archive", "Installer Package", { "com.apple.installer-package", "public.archive", NULL }, { "pkg", NULL }, { "application/x-newton-compatible-pkg", NULL }, { NULL }, { NULL } },
    { "com.apple.installer-meta-package", "Installer Meta-Package", { "com.apple.installer-package-archive", "com.apple.package", NULL }, { "mpkg", NULL }, { NULL }, { NULL }, { NULL } },
    { NULL, NULL, { NULL }, { NULL }, { NULL }, { NULL }, { NULL } }
};

static const uti_decl_t *uti_find_decl(const char *uti) {
    if (!uti || !uti[0]) return NULL;
    for (size_t i = 0; kUTIDecls[i].uti; i++) {
        if (strcasecmp(kUTIDecls[i].uti, uti) == 0) {
            return &kUTIDecls[i];
        }
    }
    return NULL;
}

static const char *const *uti_tags_for_class(const uti_decl_t *d, const char *cls, bool *out_ci) {
    if (!d || !cls) return NULL;
    if (strcasecmp(cls, "public.filename-extension") == 0) {
        if (out_ci) *out_ci = true;
        return d->exts;
    }
    if (strcasecmp(cls, "public.mime-type") == 0) {
        if (out_ci) *out_ci = true;
        return d->mimes;
    }
    if (strcasecmp(cls, "com.apple.ostype") == 0) {
        if (out_ci) *out_ci = false;
        return d->ostypes;
    }
    if (strcasecmp(cls, "com.apple.nspboard-type") == 0) {
        if (out_ci) *out_ci = false;
        return d->pboards;
    }
    return NULL;
}

static bool uti_decl_has_tag(const uti_decl_t *d, const char *cls, const char *tag) {
    bool ci = true;
    const char *const *list = uti_tags_for_class(d, cls, &ci);
    if (!list) return false;
    for (size_t i = 0; list[i]; i++) {
        if (ci ? (strcasecmp(list[i], tag) == 0) : (strcmp(list[i], tag) == 0)) {
            return true;
        }
    }
    return false;
}

static int hex_nibble(char c) {
    if (c >= '0' && c <= '9') return c - '0';
    if (c >= 'a' && c <= 'f') return c - 'a' + 10;
    if (c >= 'A' && c <= 'F') return c - 'A' + 10;
    return -1;
}

static CFStringRef uti_create_dynamic(const char *cls, const char *tag, const char *conforms) {
    char payload[512];
    int n = (conforms && conforms[0])
        ? snprintf(payload, sizeof(payload), "%s\x1f%s\x1f%s", cls, tag, conforms)
        : snprintf(payload, sizeof(payload), "%s\x1f%s", cls, tag);
    if (n < 0 || (size_t)n >= sizeof(payload)) return NULL;

    char out[5 + sizeof(payload) * 2 + 1];
    memcpy(out, "dyn.a", 5);
    static const char kHex[] = "0123456789abcdef";
    for (int i = 0; i < n; i++) {
        unsigned char b = (unsigned char)payload[i];
        out[5 + i * 2] = kHex[b >> 4];
        out[5 + i * 2 + 1] = kHex[b & 0x0f];
    }
    out[5 + n * 2] = '\0';
    return CFStringCreateWithCString(kCFAllocatorDefault, out, kCFStringEncodingUTF8);
}

static bool uti_decode_dynamic(const char *uti, char *out_cls, size_t cls_cap,
                               char *out_tag, size_t tag_cap,
                               char *out_conf, size_t conf_cap) {
    if (!uti || strncasecmp(uti, "dyn.a", 5) != 0) return false;
    const char *hex = uti + 5;
    size_t hlen = strlen(hex);
    if (hlen == 0 || (hlen & 1u) != 0 || hlen / 2 >= 512) return false;

    char payload[512];
    size_t plen = hlen / 2;
    for (size_t i = 0; i < plen; i++) {
        int hi = hex_nibble(hex[i * 2]);
        int lo = hex_nibble(hex[i * 2 + 1]);
        if (hi < 0 || lo < 0) return false;
        payload[i] = (char)((hi << 4) | lo);
    }
    payload[plen] = '\0';

    char *sep1 = strchr(payload, '\x1f');
    if (!sep1) return false;
    *sep1 = '\0';
    char *tag_part = sep1 + 1;
    char *sep2 = strchr(tag_part, '\x1f');
    const char *conf_part = "";
    if (sep2) {
        *sep2 = '\0';
        conf_part = sep2 + 1;
    }
    if (out_cls && cls_cap) snprintf(out_cls, cls_cap, "%s", payload);
    if (out_tag && tag_cap) snprintf(out_tag, tag_cap, "%s", tag_part);
    if (out_conf && conf_cap) snprintf(out_conf, conf_cap, "%s", conf_part);
    return true;
}

static bool uti_conforms_cstr(const char *u1, const char *u2, int depth);

static bool uti_dynamic_matches_declared(const char *dyn_uti, const char *decl_uti, int depth) {
    if (!dyn_uti || !decl_uti || depth > 16) return false;
    char dcls[128], dtag[256], dconf[256];
    if (!uti_decode_dynamic(dyn_uti, dcls, sizeof(dcls), dtag, sizeof(dtag), dconf, sizeof(dconf))) {
        return false;
    }
    if (!dcls[0] || !dtag[0]) return false;
    const uti_decl_t *decl = uti_find_decl(decl_uti);
    if (!decl) return false;
    if (dconf[0] && !uti_conforms_cstr(decl->uti, dconf, depth + 1)) {
        return false;
    }
    return uti_decl_has_tag(decl, dcls, dtag);
}

static bool uti_conforms_cstr(const char *u1, const char *u2, int depth) {
    if (!u1 || !u2 || !u1[0] || !u2[0] || depth > 16) return false;
    if (strcasecmp(u1, u2) == 0) return true;

    if (strncasecmp(u1, "dyn.", 4) == 0) {
        char conf[256];
        if (uti_decode_dynamic(u1, NULL, 0, NULL, 0, conf, sizeof(conf)) && conf[0]) {
            if (uti_conforms_cstr(conf, u2, depth + 1)) return true;
        }
        if (strncasecmp(u2, "dyn.", 4) != 0) {
            if (uti_dynamic_matches_declared(u1, u2, depth + 1)) return true;
            for (size_t i = 0; kUTIDecls[i].uti; i++) {
                if (uti_dynamic_matches_declared(u1, kUTIDecls[i].uti, depth + 1) &&
                    uti_conforms_cstr(kUTIDecls[i].uti, u2, depth + 1)) {
                    return true;
                }
            }
        }
        return false;
    }

    const uti_decl_t *d = uti_find_decl(u1);
    if (!d) return false;
    for (size_t i = 0; d->parents[i]; i++) {
        if (uti_conforms_cstr(d->parents[i], u2, depth + 1)) return true;
    }
    return false;
}

Boolean UTTypeIsDynamic(CFStringRef inUTI) {
    if (!inUTI) return false;
    char buf[16];
    if (CFGetTypeID(inUTI) != CFStringGetTypeID()) return false;
    CFIndex len = CFStringGetLength(inUTI);
    if (len <= 4) return false;
    CFIndex used = 0;
    CFStringGetBytes(inUTI, CFRangeMake(0, 5), kCFStringEncodingUTF8, 0, false,
                     (UInt8 *)buf, 5, &used);
    return used >= 5 && strncasecmp(buf, "dyn.", 4) == 0;
}

Boolean UTTypeIsDeclared(CFStringRef inUTI) {
    if (!inUTI || UTTypeIsDynamic(inUTI)) return false;
    char buf[256];
    if (!cfstring_to_cstr(inUTI, buf, sizeof(buf))) return false;
    return uti_find_decl(buf) != NULL;
}

CFStringRef UTTypeCreatePreferredIdentifierForTag(CFStringRef inTagClass,
                                                  CFStringRef inTag,
                                                  CFStringRef inConformingToUTI) {
    if (!inTagClass || !inTag) return NULL;
    char cls[128], tag[256], conf[256];
    if (!cfstring_to_cstr(inTagClass, cls, sizeof(cls)) ||
        !cfstring_to_cstr(inTag, tag, sizeof(tag))) {
        return NULL;
    }
    conf[0] = '\0';
    if (inConformingToUTI) {
        cfstring_to_cstr(inConformingToUTI, conf, sizeof(conf));
    }
    if (tag[0] != '\0') {
        for (size_t i = 0; kUTIDecls[i].uti; i++) {
            if (!uti_decl_has_tag(&kUTIDecls[i], cls, tag)) continue;
            if (conf[0] && !uti_conforms_cstr(kUTIDecls[i].uti, conf, 0)) continue;
            return CFStringCreateWithCString(kCFAllocatorDefault, kUTIDecls[i].uti,
                                             kCFStringEncodingUTF8);
        }
    }
    return uti_create_dynamic(cls, tag, conf[0] ? conf : NULL);
}

CFArrayRef UTTypeCreateAllIdentifiersForTag(CFStringRef inTagClass,
                                            CFStringRef inTag,
                                            CFStringRef inConformingToUTI) {
    if (!inTagClass || !inTag) return NULL;
    char cls[128], tag[256], conf[256];
    if (!cfstring_to_cstr(inTagClass, cls, sizeof(cls)) ||
        !cfstring_to_cstr(inTag, tag, sizeof(tag))) {
        return NULL;
    }
    conf[0] = '\0';
    if (inConformingToUTI) {
        cfstring_to_cstr(inConformingToUTI, conf, sizeof(conf));
    }
    CFMutableArrayRef arr = CFArrayCreateMutable(
        kCFAllocatorDefault, 0, &kCFTypeArrayCallBacks);
    if (!arr) return NULL;
    if (tag[0] != '\0') {
        for (size_t i = 0; kUTIDecls[i].uti; i++) {
            if (!uti_decl_has_tag(&kUTIDecls[i], cls, tag)) continue;
            if (conf[0] && !uti_conforms_cstr(kUTIDecls[i].uti, conf, 0)) continue;
            CFStringRef s = CFStringCreateWithCString(
                kCFAllocatorDefault, kUTIDecls[i].uti, kCFStringEncodingUTF8);
            if (s) {
                CFArrayAppendValue(arr, s);
                CFRelease(s);
            }
        }
    }
    if (CFArrayGetCount(arr) == 0) {
        CFStringRef dyn = uti_create_dynamic(cls, tag, conf[0] ? conf : NULL);
        if (dyn) {
            CFArrayAppendValue(arr, dyn);
            CFRelease(dyn);
        }
    }
    return arr;
}

CFStringRef UTTypeCopyPreferredTagWithClass(CFStringRef inUTI,
                                            CFStringRef inTagClass) {
    if (!inUTI || !inTagClass) return NULL;
    char uti[1040], cls[128];
    if (!cfstring_to_cstr(inUTI, uti, sizeof(uti)) ||
        !cfstring_to_cstr(inTagClass, cls, sizeof(cls))) {
        return NULL;
    }
    if (strncasecmp(uti, "dyn.", 4) == 0) {
        char dcls[128], dtag[256];
        if (uti_decode_dynamic(uti, dcls, sizeof(dcls), dtag, sizeof(dtag), NULL, 0) &&
            strcasecmp(dcls, cls) == 0) {
            return CFStringCreateWithCString(kCFAllocatorDefault, dtag,
                                             kCFStringEncodingUTF8);
        }
        return NULL;
    }
    const uti_decl_t *d = uti_find_decl(uti);
    const char *const *list = uti_tags_for_class(d, cls, NULL);
    if (list && list[0]) {
        return CFStringCreateWithCString(kCFAllocatorDefault, list[0],
                                         kCFStringEncodingUTF8);
    }
    return NULL;
}

CFArrayRef UTTypeCopyAllTagsWithClass(CFStringRef inUTI,
                                      CFStringRef inTagClass) {
    if (!inUTI || !inTagClass) return NULL;
    char uti[1040], cls[128];
    if (!cfstring_to_cstr(inUTI, uti, sizeof(uti)) ||
        !cfstring_to_cstr(inTagClass, cls, sizeof(cls))) {
        return NULL;
    }
    if (strncasecmp(uti, "dyn.", 4) == 0) {
        char dcls[128], dtag[256];
        if (uti_decode_dynamic(uti, dcls, sizeof(dcls), dtag, sizeof(dtag), NULL, 0) &&
            strcasecmp(dcls, cls) == 0) {
            CFStringRef s = CFStringCreateWithCString(
                kCFAllocatorDefault, dtag, kCFStringEncodingUTF8);
            if (!s) return NULL;
            const void *vals[1] = { s };
            CFArrayRef arr = CFArrayCreate(kCFAllocatorDefault, vals, 1,
                                           &kCFTypeArrayCallBacks);
            CFRelease(s);
            return arr;
        }
        return NULL;
    }
    const uti_decl_t *d = uti_find_decl(uti);
    const char *const *list = uti_tags_for_class(d, cls, NULL);
    if (!list || !list[0]) return NULL;
    CFMutableArrayRef arr = CFArrayCreateMutable(
        kCFAllocatorDefault, 0, &kCFTypeArrayCallBacks);
    if (!arr) return NULL;
    for (size_t i = 0; list[i]; i++) {
        CFStringRef s = CFStringCreateWithCString(
            kCFAllocatorDefault, list[i], kCFStringEncodingUTF8);
        if (s) {
            CFArrayAppendValue(arr, s);
            CFRelease(s);
        }
    }
    if (CFArrayGetCount(arr) == 0) {
        CFRelease(arr);
        return NULL;
    }
    return arr;
}

Boolean UTTypeEqual(CFStringRef inUTI1, CFStringRef inUTI2) {
    if (!inUTI1 || !inUTI2) return false;
    if (CFStringCompare(inUTI1, inUTI2, kCFCompareCaseInsensitive) == kCFCompareEqualTo) {
        return true;
    }
    bool dyn1 = UTTypeIsDynamic(inUTI1);
    bool dyn2 = UTTypeIsDynamic(inUTI2);
    if (dyn1 == dyn2) return false;
    char u1[1040], u2[1040];
    if (!cfstring_to_cstr(inUTI1, u1, sizeof(u1)) ||
        !cfstring_to_cstr(inUTI2, u2, sizeof(u2))) {
        return false;
    }
    return dyn1 ? uti_dynamic_matches_declared(u1, u2, 0)
                : uti_dynamic_matches_declared(u2, u1, 0);
}

Boolean UTTypeConformsTo(CFStringRef inUTI, CFStringRef inConformsToUTI) {
    if (!inUTI || !inConformsToUTI) return false;
    if (UTTypeEqual(inUTI, inConformsToUTI)) return true;
    char u1[1040], u2[256];
    if (!cfstring_to_cstr(inUTI, u1, sizeof(u1)) ||
        !cfstring_to_cstr(inConformsToUTI, u2, sizeof(u2))) {
        return false;
    }
    return uti_conforms_cstr(u1, u2, 0);
}

CFStringRef UTTypeCopyDescription(CFStringRef inUTI) {
    if (!inUTI || UTTypeIsDynamic(inUTI)) return NULL;
    char buf[256];
    if (!cfstring_to_cstr(inUTI, buf, sizeof(buf))) return NULL;
    const uti_decl_t *d = uti_find_decl(buf);
    if (!d || !d->desc) return NULL;
    return CFStringCreateWithCString(kCFAllocatorDefault, d->desc,
                                     kCFStringEncodingUTF8);
}

CFStringRef UTCreateStringForOSType(OSType inOSType) {
    UInt8 bytes[4];
    bytes[0] = (UInt8)((inOSType >> 24) & 0xFFu);
    bytes[1] = (UInt8)((inOSType >> 16) & 0xFFu);
    bytes[2] = (UInt8)((inOSType >> 8) & 0xFFu);
    bytes[3] = (UInt8)(inOSType & 0xFFu);
    return CFStringCreateWithBytes(kCFAllocatorDefault, bytes, 4,
                                   kCFStringEncodingMacRoman, false);
}

OSType UTGetOSTypeFromString(CFStringRef inString) {
    if (!inString || CFGetTypeID(inString) != CFStringGetTypeID()) return 0;
    CFIndex len = CFStringGetLength(inString);
    if (len <= 0) return 0;
    UInt8 bytes[4] = { 0, 0, 0, 0 };
    CFIndex used = 0;
    CFStringGetBytes(inString, CFRangeMake(0, len > 4 ? 4 : len),
                     kCFStringEncodingMacRoman, 0, false, bytes, 4, &used);
    if (used <= 0) return 0;
    return ((OSType)bytes[0] << 24) | ((OSType)bytes[1] << 16) |
           ((OSType)bytes[2] << 8) | (OSType)bytes[3];
}

/* =========================================================================
 * Default URL-scheme & content-type role handlers
 * ========================================================================= */
typedef struct ls_scheme_handler {
    char scheme[128];
    char bundle_id[256];
} ls_scheme_handler_t;

typedef struct ls_uti_handler {
    char uti[256];
    LSRolesMask role;
    char bundle_id[256];
} ls_uti_handler_t;

static ls_scheme_handler_t *g_scheme_handlers = NULL;
static size_t g_scheme_handler_count = 0;
static size_t g_scheme_handler_cap = 0;

static ls_uti_handler_t *g_uti_handlers = NULL;
static size_t g_uti_handler_count = 0;
static size_t g_uti_handler_cap = 0;

static time_t g_handlers_mtime = 0;
static ino_t g_handlers_ino = 0;

static void str_to_lower(char *dst, size_t cap, const char *src) {
    if (!dst || cap == 0) return;
    size_t i = 0;
    if (src) {
        for (; src[i] != '\0' && i + 1 < cap; i++) {
            dst[i] = (char)tolower((unsigned char)src[i]);
        }
    }
    dst[i] = '\0';
}

static void ls_handlers_persist_path(char *out, size_t cap) {
    const char *home = getenv("HOME");
    if (home && home[0]) {
        char dir[PATH_MAX];
        snprintf(dir, sizeof(dir), "%s/Library/Preferences", home);
        if (access(dir, W_OK) == 0) {
            snprintf(out, cap, "%s/org.edenos.LaunchServices.handlers.txt", dir);
            return;
        }
    }
    snprintf(out, cap, "/tmp/eden-ls-handlers-%u.txt", (unsigned)getuid());
}

static void ls_set_scheme_override_locked(const char *scheme_lower, const char *bundle_id) {
    for (size_t i = 0; i < g_scheme_handler_count; i++) {
        if (strcmp(g_scheme_handlers[i].scheme, scheme_lower) == 0) {
            if (!bundle_id || !bundle_id[0]) {
                memmove(&g_scheme_handlers[i], &g_scheme_handlers[i + 1],
                        (g_scheme_handler_count - i - 1) * sizeof(*g_scheme_handlers));
                g_scheme_handler_count--;
            } else {
                snprintf(g_scheme_handlers[i].bundle_id, sizeof(g_scheme_handlers[i].bundle_id),
                         "%s", bundle_id);
            }
            return;
        }
    }
    if (!bundle_id || !bundle_id[0]) return;
    if (g_scheme_handler_count == g_scheme_handler_cap) {
        size_t ncap = g_scheme_handler_cap ? g_scheme_handler_cap * 2 : 16;
        ls_scheme_handler_t *grown = (ls_scheme_handler_t *)realloc(
            g_scheme_handlers, ncap * sizeof(*grown));
        if (!grown) return;
        g_scheme_handlers = grown;
        g_scheme_handler_cap = ncap;
    }
    snprintf(g_scheme_handlers[g_scheme_handler_count].scheme,
             sizeof(g_scheme_handlers[g_scheme_handler_count].scheme), "%s", scheme_lower);
    snprintf(g_scheme_handlers[g_scheme_handler_count].bundle_id,
             sizeof(g_scheme_handlers[g_scheme_handler_count].bundle_id), "%s", bundle_id);
    g_scheme_handler_count++;
}

static void ls_set_uti_override_locked(const char *uti_lower, LSRolesMask role,
                                       const char *bundle_id) {
    size_t i = 0;
    while (i < g_uti_handler_count) {
        bool match = (strcmp(g_uti_handlers[i].uti, uti_lower) == 0) &&
                     ((g_uti_handlers[i].role == role) ||
                      ((g_uti_handlers[i].role & ~role) == 0));
        if (match) {
            memmove(&g_uti_handlers[i], &g_uti_handlers[i + 1],
                    (g_uti_handler_count - i - 1) * sizeof(*g_uti_handlers));
            g_uti_handler_count--;
        } else {
            i++;
        }
    }
    if (!bundle_id || !bundle_id[0]) return;
    if (g_uti_handler_count == g_uti_handler_cap) {
        size_t ncap = g_uti_handler_cap ? g_uti_handler_cap * 2 : 16;
        ls_uti_handler_t *grown = (ls_uti_handler_t *)realloc(
            g_uti_handlers, ncap * sizeof(*grown));
        if (!grown) return;
        g_uti_handlers = grown;
        g_uti_handler_cap = ncap;
    }
    snprintf(g_uti_handlers[g_uti_handler_count].uti,
             sizeof(g_uti_handlers[g_uti_handler_count].uti), "%s", uti_lower);
    g_uti_handlers[g_uti_handler_count].role = role;
    snprintf(g_uti_handlers[g_uti_handler_count].bundle_id,
             sizeof(g_uti_handlers[g_uti_handler_count].bundle_id), "%s", bundle_id);
    g_uti_handler_count++;
}

static void ls_load_handlers_locked(void) {
    char path[PATH_MAX];
    ls_handlers_persist_path(path, sizeof(path));
    struct stat st;
    if (stat(path, &st) != 0) return;
    if (st.st_mtime == g_handlers_mtime && st.st_ino == g_handlers_ino) return;
    FILE *fp = fopen(path, "r");
    if (!fp) return;
    char line[1024];
    while (fgets(line, sizeof(line), fp)) {
        size_t n = strlen(line);
        while (n > 0 && (line[n - 1] == '\n' || line[n - 1] == '\r')) line[--n] = '\0';
        if (strncmp(line, "S\t", 2) == 0) {
            char *tab = strchr(line + 2, '\t');
            if (tab) {
                *tab = '\0';
                char low[128];
                str_to_lower(low, sizeof(low), line + 2);
                if (low[0] && tab[1]) ls_set_scheme_override_locked(low, tab + 1);
            }
        } else if (strncmp(line, "U\t", 2) == 0) {
            char *t1 = strchr(line + 2, '\t');
            char *t2 = t1 ? strchr(t1 + 1, '\t') : NULL;
            if (t1 && t2) {
                *t1 = '\0';
                *t2 = '\0';
                char low[256];
                str_to_lower(low, sizeof(low), line + 2);
                unsigned long role = strtoul(t1 + 1, NULL, 16);
                if (low[0] && role != 0 && t2[1]) {
                    ls_set_uti_override_locked(low, (LSRolesMask)role, t2 + 1);
                }
            }
        }
    }
    fclose(fp);
    g_handlers_mtime = st.st_mtime;
    g_handlers_ino = st.st_ino;
}

static void ls_save_handlers_locked(void) {
    char dst[PATH_MAX];
    char tmp[PATH_MAX];
    ls_handlers_persist_path(dst, sizeof(dst));
    snprintf(tmp, sizeof(tmp), "%s.tmp.%d", dst, (int)getpid());
    FILE *fp = fopen(tmp, "w");
    if (!fp) return;
    for (size_t i = 0; i < g_scheme_handler_count; i++) {
        fprintf(fp, "S\t%s\t%s\n", g_scheme_handlers[i].scheme, g_scheme_handlers[i].bundle_id);
    }
    for (size_t i = 0; i < g_uti_handler_count; i++) {
        fprintf(fp, "U\t%s\t%x\t%s\n", g_uti_handlers[i].uti,
                (unsigned)g_uti_handlers[i].role, g_uti_handlers[i].bundle_id);
    }
    fclose(fp);
    if (rename(tmp, dst) == 0) {
        struct stat st;
        if (stat(dst, &st) == 0) {
            g_handlers_mtime = st.st_mtime;
            g_handlers_ino = st.st_ino;
        }
    } else {
        unlink(tmp);
    }
}

OSStatus LSSetDefaultHandlerForURLScheme(CFStringRef inURLScheme,
                                         CFStringRef inHandlerBundleID) {
    if (!inURLScheme || !inHandlerBundleID) return kLSParamErr;
    char raw_scheme[128];
    char bundle_id[256];
    if (!cfstring_to_cstr(inURLScheme, raw_scheme, sizeof(raw_scheme)) || !raw_scheme[0]) {
        return kLSParamErr;
    }
    if (!cfstring_to_cstr(inHandlerBundleID, bundle_id, sizeof(bundle_id))) {
        return kLSParamErr;
    }
    char scheme[128];
    str_to_lower(scheme, sizeof(scheme), raw_scheme);

    pthread_mutex_lock(&g_ls_mu);
    ls_load_handlers_locked();
    ls_set_scheme_override_locked(scheme, bundle_id);
    ls_save_handlers_locked();
    pthread_mutex_unlock(&g_ls_mu);
    return 0;
}

CFStringRef LSCopyDefaultHandlerForURLScheme(CFStringRef inURLScheme) {
    if (!inURLScheme) return NULL;
    char raw_scheme[128];
    if (!cfstring_to_cstr(inURLScheme, raw_scheme, sizeof(raw_scheme)) || !raw_scheme[0]) {
        return NULL;
    }
    char scheme[128];
    str_to_lower(scheme, sizeof(scheme), raw_scheme);

    char found[256] = {0};
    pthread_mutex_lock(&g_ls_mu);
    ls_load_handlers_locked();
    for (size_t i = 0; i < g_scheme_handler_count; i++) {
        if (strcmp(g_scheme_handlers[i].scheme, scheme) == 0) {
            snprintf(found, sizeof(found), "%s", g_scheme_handlers[i].bundle_id);
            break;
        }
    }
    if (!found[0]) {
        ls_ensure_initialized_locked();
        for (size_t i = 0; i < g_entry_count; i++) {
            if (g_entries[i].bundle_id[0] && strlist_contains_ci(&g_entries[i].schemes, scheme)) {
                snprintf(found, sizeof(found), "%s", g_entries[i].bundle_id);
                break;
            }
        }
    }
    pthread_mutex_unlock(&g_ls_mu);

    if (!found[0]) return NULL;
    return CFStringCreateWithCString(kCFAllocatorDefault, found, kCFStringEncodingUTF8);
}

static void cfarray_append_unique_ci(CFMutableArrayRef arr, const char *cstr) {
    if (!arr || !cstr || !cstr[0]) return;
    CFStringRef s = CFStringCreateWithCString(kCFAllocatorDefault, cstr, kCFStringEncodingUTF8);
    if (!s) return;
    CFIndex n = CFArrayGetCount(arr);
    for (CFIndex i = 0; i < n; i++) {
        CFStringRef existing = (CFStringRef)CFArrayGetValueAtIndex(arr, i);
        if (existing && CFStringCompare(existing, s, kCFCompareCaseInsensitive) == kCFCompareEqualTo) {
            CFRelease(s);
            return;
        }
    }
    CFArrayAppendValue(arr, s);
    CFRelease(s);
}

CFArrayRef LSCopyAllHandlersForURLScheme(CFStringRef inURLScheme) {
    if (!inURLScheme) return NULL;
    char raw_scheme[128];
    if (!cfstring_to_cstr(inURLScheme, raw_scheme, sizeof(raw_scheme)) || !raw_scheme[0]) {
        return NULL;
    }
    char scheme[128];
    str_to_lower(scheme, sizeof(scheme), raw_scheme);

    CFMutableArrayRef arr = CFArrayCreateMutable(kCFAllocatorDefault, 0, &kCFTypeArrayCallBacks);
    if (!arr) return NULL;

    pthread_mutex_lock(&g_ls_mu);
    ls_load_handlers_locked();
    for (size_t i = 0; i < g_scheme_handler_count; i++) {
        if (strcmp(g_scheme_handlers[i].scheme, scheme) == 0) {
            cfarray_append_unique_ci(arr, g_scheme_handlers[i].bundle_id);
        }
    }
    ls_ensure_initialized_locked();
    for (size_t i = 0; i < g_entry_count; i++) {
        if (g_entries[i].bundle_id[0] && strlist_contains_ci(&g_entries[i].schemes, scheme)) {
            cfarray_append_unique_ci(arr, g_entries[i].bundle_id);
        }
    }
    pthread_mutex_unlock(&g_ls_mu);

    if (CFArrayGetCount(arr) == 0) {
        CFRelease(arr);
        return NULL;
    }
    return arr;
}

OSStatus LSSetDefaultRoleHandlerForContentType(CFStringRef inContentType,
                                               LSRolesMask inRole,
                                               CFStringRef inHandlerBundleID) {
    if (!inContentType || !inHandlerBundleID || inRole == 0) return kLSParamErr;
    char raw_uti[256];
    char bundle_id[256];
    if (!cfstring_to_cstr(inContentType, raw_uti, sizeof(raw_uti)) || !raw_uti[0]) {
        return kLSParamErr;
    }
    if (!cfstring_to_cstr(inHandlerBundleID, bundle_id, sizeof(bundle_id))) {
        return kLSParamErr;
    }
    char uti[256];
    str_to_lower(uti, sizeof(uti), raw_uti);

    pthread_mutex_lock(&g_ls_mu);
    ls_load_handlers_locked();
    ls_set_uti_override_locked(uti, inRole, bundle_id);
    ls_save_handlers_locked();
    pthread_mutex_unlock(&g_ls_mu);
    return 0;
}

CFStringRef LSCopyDefaultRoleHandlerForContentType(CFStringRef inContentType,
                                                   LSRolesMask inRole) {
    if (!inContentType || inRole == 0) return NULL;
    char raw_uti[256];
    if (!cfstring_to_cstr(inContentType, raw_uti, sizeof(raw_uti)) || !raw_uti[0]) {
        return NULL;
    }
    char uti[256];
    str_to_lower(uti, sizeof(uti), raw_uti);

    char found[256] = {0};
    pthread_mutex_lock(&g_ls_mu);
    ls_load_handlers_locked();
    for (size_t i = g_uti_handler_count; i > 0; i--) {
        ls_uti_handler_t *h = &g_uti_handlers[i - 1];
        if (strcmp(h->uti, uti) == 0 && (h->role & inRole) != 0) {
            snprintf(found, sizeof(found), "%s", h->bundle_id);
            break;
        }
    }
    if (!found[0]) {
        ls_ensure_initialized_locked();
        const uti_decl_t *d = uti_find_decl(uti);
        if (d) {
            for (size_t m = 0; d->exts[m] && !found[0]; m++) {
                for (size_t i = 0; i < g_entry_count; i++) {
                    if (g_entries[i].bundle_id[0] &&
                        strlist_contains_ci(&g_entries[i].extensions, d->exts[m])) {
                        snprintf(found, sizeof(found), "%s", g_entries[i].bundle_id);
                        break;
                    }
                }
            }
        }
        for (size_t i = 0; i < g_entry_count && !found[0]; i++) {
            if (!g_entries[i].bundle_id[0])
                continue;
            for (size_t j = 0; j < g_entries[i].content_types.count; j++) {
                const char *app_type = g_entries[i].content_types.items[j];
                if (strcasecmp(uti, app_type) == 0 || uti_conforms_cstr(uti, app_type, 0)) {
                    snprintf(found, sizeof(found), "%s", g_entries[i].bundle_id);
                    break;
                }
            }
        }
    }
    pthread_mutex_unlock(&g_ls_mu);

    if (!found[0]) return NULL;
    return CFStringCreateWithCString(kCFAllocatorDefault, found, kCFStringEncodingUTF8);
}

CFArrayRef LSCopyAllRoleHandlersForContentType(CFStringRef inContentType,
                                               LSRolesMask inRole) {
    if (!inContentType || inRole == 0) return NULL;
    char raw_uti[256];
    if (!cfstring_to_cstr(inContentType, raw_uti, sizeof(raw_uti)) || !raw_uti[0]) {
        return NULL;
    }
    char uti[256];
    str_to_lower(uti, sizeof(uti), raw_uti);

    CFMutableArrayRef results = CFArrayCreateMutable(kCFAllocatorDefault, 0,
                                                     &kCFTypeArrayCallBacks);
    if (!results) return NULL;

    pthread_mutex_lock(&g_ls_mu);
    ls_load_handlers_locked();
    for (size_t i = 0; i < g_uti_handler_count; i++) {
        ls_uti_handler_t *h = &g_uti_handlers[i];
        if (strcasecmp(h->uti, uti) == 0 && (h->role & inRole) != 0) {
            cfarray_append_unique_ci(results, h->bundle_id);
        }
    }
    ls_ensure_initialized_locked();
    const uti_decl_t *d = uti_find_decl(uti);
    for (size_t i = 0; i < g_entry_count; i++) {
        if (!g_entries[i].bundle_id[0]) continue;
        bool match = false;
        if (d) {
            for (size_t m = 0; d->exts[m] && !match; m++) {
                if (strlist_contains_ci(&g_entries[i].extensions, d->exts[m])) {
                    match = true;
                }
            }
        }
        if (!match && g_entries[i].data_owner &&
            (strcasecmp(uti, "public.data") == 0 || strcasecmp(uti, "public.item") == 0)) {
            match = true;
        }
        if (match) {
            cfarray_append_unique_ci(results, g_entries[i].bundle_id);
        }
    }
    pthread_mutex_unlock(&g_ls_mu);

    if (CFArrayGetCount(results) == 0) {
        CFRelease(results);
        return NULL;
    }
    return results;
}

OSStatus LSGetApplicationForURL(CFURLRef inURL, LSRolesMask inRoleMask,
                                struct FSRef *outAppRef, CFURLRef *outAppURL) {
    if (outAppURL) *outAppURL = NULL;
    if (!inURL) return kLSParamErr;
    CFURLRef appURL = LSCopyDefaultApplicationURLForURL(inURL, inRoleMask, NULL);
    if (!appURL) {
        CFArrayRef apps = LSCopyApplicationURLsForURL(inURL, inRoleMask);
        if (apps && CFArrayGetCount(apps) > 0) {
            appURL = (CFURLRef)CFRetain(CFArrayGetValueAtIndex(apps, 0));
        }
        if (apps) CFRelease(apps);
    }
    if (!appURL) return kLSApplicationNotFoundErr;
    if (outAppRef) {
        (void)CFURLGetFSRef(appURL, outAppRef);
    }
    if (outAppURL) {
        *outAppURL = appURL;
    } else {
        CFRelease(appURL);
    }
    return 0;
}

OSStatus LSCopyKindStringForURL(CFURLRef inURL, CFStringRef *outKindString) {
    if (!inURL || !outKindString) return kLSParamErr;
    *outKindString = NULL;
    char path[PATH_MAX];
    if (!url_to_path(inURL, path, sizeof(path))) {
        return kLSDataErr;
    }
    struct stat st;
    if (stat(path, &st) != 0) {
        return kLSFnfErr;
    }
    CFStringRef kind = NULL;
    if (S_ISDIR(st.st_mode)) {
        if (ends_with_ci(path, ".app")) {
            kind = UTTypeCopyDescription(CFSTR("com.apple.application-bundle"));
        }
        if (!kind) {
            kind = UTTypeCopyDescription(CFSTR("public.folder"));
        }
        if (!kind) {
            kind = CFStringCreateCopy(kCFAllocatorDefault, CFSTR("Folder"));
        }
    } else {
        const char *ext = path_extension(path);
        if (ext) {
            CFStringRef extRef = CFStringCreateWithCString(
                kCFAllocatorDefault, ext, kCFStringEncodingUTF8);
            if (extRef) {
                CFStringRef uti = UTTypeCreatePreferredIdentifierForTag(
                    kUTTagClassFilenameExtension, extRef, NULL);
                CFRelease(extRef);
                if (uti) {
                    kind = UTTypeCopyDescription(uti);
                    CFRelease(uti);
                }
            }
        }
        if (!kind && S_ISREG(st.st_mode) && access(path, X_OK) == 0) {
            kind = UTTypeCopyDescription(CFSTR("public.unix-executable"));
        }
        if (!kind) {
            kind = CFStringCreateCopy(kCFAllocatorDefault, CFSTR("Document"));
        }
    }
    if (!kind) return kLSUnknownErr;
    *outKindString = kind;
    return 0;
}

static void ls_free_cstring_array(char **arr, size_t count) {
    if (!arr) return;
    for (size_t i = 0; i < count; i++) free(arr[i]);
    free(arr);
}

OSStatus LSOpenApplication(const LSApplicationParameters *appParams,
                           ProcessSerialNumber *outPSN) {
    if (!appParams || !appParams->application) return kLSParamErr;
    CFURLRef appURL = CFURLCreateFromFSRef(kCFAllocatorDefault,
                                           (const struct FSRef *)appParams->application);
    if (!appURL) return kLSParamErr;
    char appPath[PATH_MAX];
    Boolean ok = CFURLGetFileSystemRepresentation(appURL, true,
                                                  (UInt8 *)appPath, (CFIndex)sizeof(appPath));
    CFRelease(appURL);
    if (!ok || !appPath[0]) return kLSParamErr;

    struct stat st;
    if (stat(appPath, &st) != 0) return kLSFnfErr;

    ls_app_entry_t entry;
    if (!parse_app_entry(appPath, &entry)) {
        return kLSNotAnApplicationErr;
    }
    char execPath[PATH_MAX];
    if (!resolve_bundle_executable(entry.path, entry.executable,
                                   execPath, sizeof(execPath))) {
        ls_entry_clear_lists(&entry);
        return kLSNoExecutableErr;
    }

    size_t extraArgc = 0;
    if (appParams->argv && CFGetTypeID(appParams->argv) == CFArrayGetTypeID()) {
        extraArgc = (size_t)CFArrayGetCount(appParams->argv);
    }
    char **argv = (char **)calloc(extraArgc + 2, sizeof(char *));
    if (!argv) {
        ls_entry_clear_lists(&entry);
        return kLSUnknownErr;
    }
    size_t argc = 0;
    argv[argc++] = strdup(execPath);
    for (size_t i = 0; i < extraArgc; i++) {
        CFStringRef arg = (CFStringRef)CFArrayGetValueAtIndex(appParams->argv, (CFIndex)i);
        char abuf[4096] = "";
        if (arg && CFGetTypeID(arg) == CFStringGetTypeID()) {
            cfstring_to_cstr(arg, abuf, sizeof(abuf));
        }
        argv[argc++] = strdup(abuf);
    }
    argv[argc] = NULL;

    char **envp = NULL;
    size_t envCount = 0;
    size_t envCap = 0;
    if (appParams->environment &&
        CFGetTypeID(appParams->environment) == CFDictionaryGetTypeID()) {
        size_t baseCount = 0;
        while (environ && environ[baseCount]) baseCount++;
        size_t dictCount = (size_t)CFDictionaryGetCount(appParams->environment);
        envCap = baseCount + dictCount + 1;
        envp = (char **)calloc(envCap + 1, sizeof(char *));
        if (envp) {
            const void **keys = (const void **)calloc(dictCount ? dictCount : 1, sizeof(void *));
            const void **vals = (const void **)calloc(dictCount ? dictCount : 1, sizeof(void *));
            if (!keys || !vals) {
                free(keys);
                free(vals);
                free(envp);
                envp = NULL;
            } else {
                if (dictCount > 0) {
                    CFDictionaryGetKeysAndValues(appParams->environment, keys, vals);
                }
                for (size_t i = 0; i < baseCount; i++) {
                    const char *e = environ[i];
                    const char *eq = strchr(e, '=');
                    size_t klen = eq ? (size_t)(eq - e) : strlen(e);
                    bool overridden = false;
                    for (size_t j = 0; j < dictCount; j++) {
                        char kbuf[512] = "";
                        cfstring_to_cstr((CFStringRef)keys[j], kbuf, sizeof(kbuf));
                        if (strlen(kbuf) == klen && strncmp(kbuf, e, klen) == 0) {
                            overridden = true;
                            break;
                        }
                    }
                    if (!overridden) {
                        envp[envCount++] = strdup(e);
                    }
                }
                for (size_t j = 0; j < dictCount; j++) {
                    char kbuf[512] = "";
                    char vbuf[4096] = "";
                    cfstring_to_cstr((CFStringRef)keys[j], kbuf, sizeof(kbuf));
                    cfstring_to_cstr((CFStringRef)vals[j], vbuf, sizeof(vbuf));
                    if (!kbuf[0]) continue;
                    char pair[4608];
                    snprintf(pair, sizeof(pair), "%s=%s", kbuf, vbuf);
                    envp[envCount++] = strdup(pair);
                }
                envp[envCount] = NULL;
                free(keys);
                free(vals);
            }
        }
    }

    pid_t pid = -1;
    int rc = posix_spawn(&pid, execPath, NULL, NULL, argv,
                         envp ? envp : environ);
    ls_free_cstring_array(argv, argc);
    if (envp) {
        ls_free_cstring_array(envp, envCount);
    }
    ls_entry_clear_lists(&entry);
    if (rc != 0) {
        return kLSUnknownErr;
    }
    if (appParams->flags & kLSLaunchAndWaitForExit) {
        int status = 0;
        while (waitpid(pid, &status, 0) < 0 && errno == EINTR) {
        }
    }
    if (outPSN) {
        outPSN->highLongOfPSN = 0;
        outPSN->lowLongOfPSN = (UInt32)pid;
    }
    return 0;
}
