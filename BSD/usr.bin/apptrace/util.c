/*
 * SPDX-License-Identifier: MPL-2.0
 * Contributor name: Siddharth Upadhyay
 * Contributor email: siddharthu333@gmail.com
 * Year: 2026
 */
/*
 * util.c -- Time, JSON, plist, redaction, and filesystem helpers for apptrace.
 */
#include "apptrace.h"

#include <CoreFoundation/CoreFoundation.h>
#include <ctype.h>
#include <errno.h>
#include <fcntl.h>
#include <limits.h>
#include <signal.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>
#include <sys/stat.h>
#include <sys/utsname.h>
#include <time.h>
#include <unistd.h>

#if defined(__has_include)
#if __has_include("eden/buildstamp.h")
#include "eden/buildstamp.h"
#endif
#endif

#ifndef EDEN_BUILD_COMMIT
#define EDEN_BUILD_COMMIT "unknown"
#endif

int64_t apptrace_now_wall_ms(void) {
    struct timespec ts;
    clock_gettime(CLOCK_REALTIME, &ts);
    return (int64_t)ts.tv_sec * 1000LL + (int64_t)(ts.tv_nsec / 1000000L);
}

int64_t apptrace_now_mono_ms(void) {
    struct timespec ts;
    clock_gettime(CLOCK_MONOTONIC, &ts);
    return (int64_t)ts.tv_sec * 1000LL + (int64_t)(ts.tv_nsec / 1000000L);
}

void apptrace_format_iso_utc(int64_t wall_ms, char *buf, size_t cap) {
    if (!buf || cap == 0) return;
    if (wall_ms <= 0) {
        buf[0] = '\0';
        return;
    }
    time_t sec = (time_t)(wall_ms / 1000LL);
    int ms = (int)(wall_ms % 1000LL);
    if (ms < 0) ms = 0;
    struct tm tm_utc;
    gmtime_r(&sec, &tm_utc);
    char base[32];
    strftime(base, sizeof(base), "%Y-%m-%dT%H:%M:%S", &tm_utc);
    snprintf(buf, cap, "%s.%03dZ", base, ms);
}

void apptrace_format_local_log_time(int64_t wall_ms, char *buf, size_t cap) {
    if (!buf || cap == 0) return;
    time_t sec = (time_t)(wall_ms / 1000LL);
    struct tm tm_loc;
    localtime_r(&sec, &tm_loc);
    strftime(buf, cap, "%Y-%m-%d %H:%M:%S", &tm_loc);
}

int64_t apptrace_parse_iso_utc_ms(const char *s) {
    if (!s || !*s) return 0;
    int y = 0, mo = 0, d = 0, h = 0, mi = 0, se = 0, ms = 0;
    int n = sscanf(s, "%d-%d-%dT%d:%d:%d.%d", &y, &mo, &d, &h, &mi, &se, &ms);
    if (n < 6) {
        n = sscanf(s, "%d-%d-%d %d:%d:%d.%d", &y, &mo, &d, &h, &mi, &se, &ms);
        if (n < 6) return 0;
    }
    struct tm tm_val;
    memset(&tm_val, 0, sizeof(tm_val));
    tm_val.tm_year = y - 1900;
    tm_val.tm_mon = mo - 1;
    tm_val.tm_mday = d;
    tm_val.tm_hour = h;
    tm_val.tm_min = mi;
    tm_val.tm_sec = se;
    time_t t = timegm(&tm_val);
    if (t < 0) return 0;
    if (ms > 999) {
        /* Handle microsecond timestamps from log output */
        while (ms > 999) ms /= 10;
    }
    return (int64_t)t * 1000LL + (int64_t)ms;
}

int apptrace_mkdir_p(const char *path, mode_t mode) {
    if (!path || !*path) return -1;
    char tmp[APPTRACE_PATH_MAX];
    size_t len = strlen(path);
    if (len >= sizeof(tmp)) return -1;
    memcpy(tmp, path, len + 1);
    while (len > 1 && tmp[len - 1] == '/') {
        tmp[--len] = '\0';
    }
    for (char *p = tmp + 1; *p; p++) {
        if (*p == '/') {
            *p = '\0';
            if (mkdir(tmp, mode) != 0 && errno != EEXIST) return -1;
            *p = '/';
        }
    }
    if (mkdir(tmp, mode) != 0 && errno != EEXIST) return -1;
    return 0;
}

int apptrace_write_file_atomic(const char *path, const char *data, size_t len) {
    char tmp_path[APPTRACE_PATH_MAX + 32];
    snprintf(tmp_path, sizeof(tmp_path), "%s.tmp.%d", path, (int)getpid());
    int fd = open(tmp_path, O_WRONLY | O_CREAT | O_TRUNC, 0644);
    if (fd < 0) return -1;
    size_t off = 0;
    while (off < len) {
        ssize_t w = write(fd, data + off, len - off);
        if (w < 0) {
            if (errno == EINTR) continue;
            close(fd);
            unlink(tmp_path);
            return -1;
        }
        off += (size_t)w;
    }
    (void)fsync(fd);
    if (close(fd) != 0) {
        unlink(tmp_path);
        return -1;
    }
    if (rename(tmp_path, path) != 0) {
        unlink(tmp_path);
        return -1;
    }
    return 0;
}

char *apptrace_read_file_all(const char *path, size_t max_bytes, size_t *out_len) {
    if (out_len) *out_len = 0;
    int fd = open(path, O_RDONLY);
    if (fd < 0) return NULL;
    struct stat st;
    if (fstat(fd, &st) != 0 || !S_ISREG(st.st_mode)) {
        close(fd);
        return NULL;
    }
    size_t want = (size_t)st.st_size;
    if (max_bytes > 0 && want > max_bytes) want = max_bytes;
    char *buf = (char *)malloc(want + 1);
    if (!buf) {
        close(fd);
        return NULL;
    }
    size_t got = 0;
    while (got < want) {
        ssize_t r = read(fd, buf + got, want - got);
        if (r < 0) {
            if (errno == EINTR) continue;
            free(buf);
            close(fd);
            return NULL;
        }
        if (r == 0) break;
        got += (size_t)r;
    }
    close(fd);
    buf[got] = '\0';
    if (out_len) *out_len = got;
    return buf;
}

void apptrace_json_escape_fp(FILE *fp, const char *s) {
    fputc('"', fp);
    if (s) {
        for (const unsigned char *p = (const unsigned char *)s; *p; p++) {
            switch (*p) {
            case '"':  fputs("\\\"", fp); break;
            case '\\': fputs("\\\\", fp); break;
            case '\b': fputs("\\b", fp); break;
            case '\f': fputs("\\f", fp); break;
            case '\n': fputs("\\n", fp); break;
            case '\r': fputs("\\r", fp); break;
            case '\t': fputs("\\t", fp); break;
            default:
                if (*p < 0x20)
                    fprintf(fp, "\\u%04x", (unsigned)*p);
                else
                    fputc((int)*p, fp);
                break;
            }
        }
    }
    fputc('"', fp);
}

static const char *json_find_key_val(const char *json, const char *key) {
    if (!json || !key || !*key) return NULL;
    size_t klen = strlen(key);
    const char *p = json;
    while ((p = strchr(p, '"')) != NULL) {
        const char *kstart = p + 1;
        if (strncmp(kstart, key, klen) == 0 && kstart[klen] == '"') {
            const char *q = kstart + klen + 1;
            while (*q && isspace((unsigned char)*q)) q++;
            if (*q == ':') {
                q++;
                while (*q && isspace((unsigned char)*q)) q++;
                return q;
            }
        }
        /* Advance past string literal */
        p++;
        while (*p && *p != '"') {
            if (*p == '\\' && p[1]) p += 2;
            else p++;
        }
        if (*p == '"') p++;
    }
    return NULL;
}

bool apptrace_json_get_string(const char *json, const char *key, char *out, size_t cap) {
    if (!out || cap == 0) return false;
    out[0] = '\0';
    const char *v = json_find_key_val(json, key);
    if (!v || *v != '"') return false;
    v++;
    size_t i = 0;
    while (*v && *v != '"') {
        char c = *v++;
        if (c == '\\' && *v) {
            char esc = *v++;
            switch (esc) {
            case '"':  c = '"'; break;
            case '\\': c = '\\'; break;
            case '/':  c = '/'; break;
            case 'b':  c = '\b'; break;
            case 'f':  c = '\f'; break;
            case 'n':  c = '\n'; break;
            case 'r':  c = '\r'; break;
            case 't':  c = '\t'; break;
            case 'u':
                if (isxdigit((unsigned char)v[0]) && isxdigit((unsigned char)v[1]) &&
                    isxdigit((unsigned char)v[2]) && isxdigit((unsigned char)v[3])) {
                    char hex[5] = { v[0], v[1], v[2], v[3], '\0' };
                    unsigned cp = (unsigned)strtoul(hex, NULL, 16);
                    v += 4;
                    c = (cp >= 0x20 && cp < 0x7f) ? (char)cp : '?';
                }
                break;
            default: c = esc; break;
            }
        }
        if (i + 1 < cap) out[i++] = c;
    }
    out[i] = '\0';
    return true;
}

bool apptrace_json_get_int64(const char *json, const char *key, int64_t *out) {
    const char *v = json_find_key_val(json, key);
    if (!v) return false;
    if (*v != '-' && !isdigit((unsigned char)*v)) return false;
    char *end = NULL;
    long long val = strtoll(v, &end, 10);
    if (end == v) return false;
    if (out) *out = (int64_t)val;
    return true;
}

bool apptrace_json_get_bool(const char *json, const char *key, bool *out) {
    const char *v = json_find_key_val(json, key);
    if (!v) return false;
    if (strncmp(v, "true", 4) == 0) {
        if (out) *out = true;
        return true;
    }
    if (strncmp(v, "false", 5) == 0) {
        if (out) *out = false;
        return true;
    }
    return false;
}

static bool str_contains_ci(const char *hay, const char *needle) {
    if (!hay || !needle || !*needle) return false;
    size_t nlen = strlen(needle);
    for (const char *p = hay; *p; p++) {
        if (strncasecmp(p, needle, nlen) == 0) return true;
    }
    return false;
}

static bool str_ends_with_ci(const char *s, const char *suffix) {
    size_t slen = strlen(s);
    size_t xlen = strlen(suffix);
    if (xlen > slen) return false;
    return strcasecmp(s + slen - xlen, suffix) == 0;
}

bool apptrace_env_is_sensitive(const char *key, const char *val) {
    if (!key) return false;
    static const char *const k_substrings[] = {
        "PASS", "SECRET", "TOKEN", "API_KEY", "APIKEY", "AUTH",
        "CREDENTIAL", "PRIVATE_KEY", "PRIVKEY", "COOKIE", "SESSION_ID",
        "ACCESS_KEY", "CLIENT_SECRET", "BEARER", "SIGNING_KEY",
        "ENCRYPTION_KEY", "DATABASE_URL", "DB_URL", "OPENAI", "ANTHROPIC",
        "STRIPE", "AWS_SESSION", "SSH_AUTH_PASS", NULL
    };
    for (int i = 0; k_substrings[i]; i++) {
        if (str_contains_ci(key, k_substrings[i])) return true;
    }
    if (str_ends_with_ci(key, "_KEY") || str_ends_with_ci(key, "_PWD") ||
        str_ends_with_ci(key, "_PAT") || strcasecmp(key, "KEY") == 0 ||
        strcasecmp(key, "PAT") == 0) {
        return true;
    }
    if (val && *val) {
        if (strncasecmp(val, "Bearer ", 7) == 0 ||
            strncasecmp(val, "Basic ", 6) == 0 ||
            strncmp(val, "ghp_", 4) == 0 ||
            strncmp(val, "gho_", 4) == 0 ||
            strncmp(val, "github_pat_", 11) == 0 ||
            strncmp(val, "sk-", 3) == 0 ||
            strncmp(val, "xoxb-", 5) == 0 ||
            strncmp(val, "xoxp-", 5) == 0 ||
            strncmp(val, "AIza", 4) == 0 ||
            strncmp(val, "-----BEGIN ", 11) == 0) {
            return true;
        }
        /* JWT-like header.payload.sig */
        if (strncmp(val, "eyJ", 3) == 0) {
            const char *d1 = strchr(val + 3, '.');
            if (d1 && strchr(d1 + 1, '.') != NULL) return true;
        }
        /* URL with embedded user:pass@host */
        const char *scheme = strstr(val, "://");
        if (scheme) {
            const char *at = strchr(scheme + 3, '@');
            const char *slash = strchr(scheme + 3, '/');
            if (at && (!slash || at < slash)) {
                const char *colon = strchr(scheme + 3, ':');
                if (colon && colon < at) return true;
            }
        }
    }
    return false;
}

const char *apptrace_signal_name(int sig) {
    switch (sig) {
    case SIGHUP:    return "SIGHUP";
    case SIGINT:    return "SIGINT";
    case SIGQUIT:   return "SIGQUIT";
    case SIGILL:    return "SIGILL";
    case SIGTRAP:   return "SIGTRAP";
    case SIGABRT:   return "SIGABRT";
    case SIGEMT:    return "SIGEMT";
    case SIGFPE:    return "SIGFPE";
    case SIGKILL:   return "SIGKILL";
    case SIGBUS:    return "SIGBUS";
    case SIGSEGV:   return "SIGSEGV";
    case SIGSYS:    return "SIGSYS";
    case SIGPIPE:   return "SIGPIPE";
    case SIGALRM:   return "SIGALRM";
    case SIGTERM:   return "SIGTERM";
    case SIGXCPU:   return "SIGXCPU";
    case SIGXFSZ:   return "SIGXFSZ";
    default:        return "SIGNAL";
    }
}

static bool read_plist_dict(const char *plist_path, CFDictionaryRef *out_dict) {
    *out_dict = NULL;
    size_t len = 0;
    char *raw = apptrace_read_file_all(plist_path, 4 * 1024 * 1024, &len);
    if (!raw) return false;
    CFDataRef data = CFDataCreateWithBytesNoCopy(kCFAllocatorDefault,
                                                 (const UInt8 *)raw,
                                                 (CFIndex)len,
                                                 kCFAllocatorNull);
    if (!data) {
        free(raw);
        return false;
    }
    CFPropertyListRef pl = CFPropertyListCreateWithData(kCFAllocatorDefault,
                                                        data,
                                                        kCFPropertyListImmutable,
                                                        NULL, NULL);
    CFRelease(data);
    free(raw);
    if (!pl) return false;
    if (CFGetTypeID(pl) != CFDictionaryGetTypeID()) {
        CFRelease(pl);
        return false;
    }
    *out_dict = (CFDictionaryRef)pl;
    return true;
}

static bool cfdict_copy_cstring(CFDictionaryRef dict, const char *key_cstr,
                                char *out, size_t cap) {
    if (!dict || !key_cstr || !out || cap == 0) return false;
    out[0] = '\0';
    CFStringRef key = CFStringCreateWithCString(kCFAllocatorDefault, key_cstr,
                                                kCFStringEncodingUTF8);
    if (!key) return false;
    CFTypeRef val = CFDictionaryGetValue(dict, key);
    CFRelease(key);
    if (!val || CFGetTypeID(val) != CFStringGetTypeID()) return false;
    return CFStringGetCString((CFStringRef)val, out, (CFIndex)cap,
                              kCFStringEncodingUTF8) != false;
}

void apptrace_collect_system_info(apptrace_session_t *sess) {
    struct utsname u;
    memset(&u, 0, sizeof(u));
    if (uname(&u) == 0) {
        snprintf(sess->arch, sizeof(sess->arch), "%s", u.machine);
        snprintf(sess->os_uname, sizeof(sess->os_uname), "%s %s (%s)",
                 u.sysname, u.release, u.version);
    } else {
#if defined(__aarch64__) || defined(__arm64__)
        snprintf(sess->arch, sizeof(sess->arch), "arm64");
#elif defined(__x86_64__)
        snprintf(sess->arch, sizeof(sess->arch), "x86_64");
#else
        snprintf(sess->arch, sizeof(sess->arch), "unknown");
#endif
        snprintf(sess->os_uname, sizeof(sess->os_uname), "unknown");
    }

    snprintf(sess->eden_commit, sizeof(sess->eden_commit), "%s", EDEN_BUILD_COMMIT);
    snprintf(sess->eden_product, sizeof(sess->eden_product), "unknown");
    snprintf(sess->eden_version, sizeof(sess->eden_version), "unknown");
    snprintf(sess->eden_build, sizeof(sess->eden_build), "unknown");

    CFDictionaryRef sv = NULL;
    if (read_plist_dict("/System/Library/CoreServices/SystemVersion.plist", &sv)) {
        cfdict_copy_cstring(sv, "ProductName", sess->eden_product, sizeof(sess->eden_product));
        cfdict_copy_cstring(sv, "ProductVersion", sess->eden_version, sizeof(sess->eden_version));
        cfdict_copy_cstring(sv, "ProductBuildVersion", sess->eden_build, sizeof(sess->eden_build));
        CFRelease(sv);
    }
}

static void populate_bundle_metadata(const char *bundle_dir, apptrace_app_info_t *info,
                                     char ***out_default_args, size_t *out_default_argc) {
    char plist_path[APPTRACE_PATH_MAX];
    snprintf(plist_path, sizeof(plist_path), "%s/Contents/Info.plist", bundle_dir);
    CFDictionaryRef dict = NULL;
    if (!read_plist_dict(plist_path, &dict)) return;

    char cf_exe[256] = {0};
    cfdict_copy_cstring(dict, "CFBundleExecutable", cf_exe, sizeof(cf_exe));
    cfdict_copy_cstring(dict, "CFBundleIdentifier", info->bundle_id, sizeof(info->bundle_id));
    cfdict_copy_cstring(dict, "CFBundleShortVersionString", info->short_version,
                        sizeof(info->short_version));
    cfdict_copy_cstring(dict, "CFBundleVersion", info->bundle_version,
                        sizeof(info->bundle_version));
    if (!cfdict_copy_cstring(dict, "CFBundleName", info->name, sizeof(info->name)) ||
        !info->name[0]) {
        cfdict_copy_cstring(dict, "CFBundleDisplayName", info->name, sizeof(info->name));
    }

    if (cf_exe[0] && !info->executable[0]) {
        snprintf(info->executable, sizeof(info->executable), "%s/Contents/MacOS/%s",
                 bundle_dir, cf_exe);
    }

    if (out_default_args && out_default_argc) {
        CFStringRef pa_key = CFSTR("ProgramArguments");
        CFTypeRef pa = CFDictionaryGetValue(dict, pa_key);
        if (pa && CFGetTypeID(pa) == CFArrayGetTypeID()) {
            CFArrayRef arr = (CFArrayRef)pa;
            CFIndex cnt = CFArrayGetCount(arr);
            if (cnt > 0) {
                char **args = (char **)calloc((size_t)cnt, sizeof(char *));
                size_t got = 0;
                for (CFIndex i = 0; i < cnt && args; i++) {
                    CFTypeRef item = CFArrayGetValueAtIndex(arr, i);
                    if (item && CFGetTypeID(item) == CFStringGetTypeID()) {
                        char buf[1024];
                        if (CFStringGetCString((CFStringRef)item, buf, sizeof(buf),
                                               kCFStringEncodingUTF8)) {
                            args[got++] = strdup(buf);
                        }
                    }
                }
                *out_default_args = args;
                *out_default_argc = got;
            }
        }
    }

    CFRelease(dict);
}

static bool resolve_in_path(const char *cmd, char *out, size_t cap) {
    if (strchr(cmd, '/') != NULL) return false;
    const char *path_env = getenv("PATH");
    if (!path_env || !*path_env) path_env = "/usr/bin:/bin:/usr/sbin:/sbin";
    char *copy = strdup(path_env);
    if (!copy) return false;
    bool found = false;
    char *saveptr = NULL;
    for (char *dir = strtok_r(copy, ":", &saveptr); dir; dir = strtok_r(NULL, ":", &saveptr)) {
        char cand[APPTRACE_PATH_MAX];
        snprintf(cand, sizeof(cand), "%s/%s", dir, cmd);
        struct stat st;
        if (stat(cand, &st) == 0 && S_ISREG(st.st_mode) && access(cand, X_OK) == 0) {
            snprintf(out, cap, "%s", cand);
            found = true;
            break;
        }
    }
    free(copy);
    return found;
}

bool apptrace_resolve_target(const char *target, apptrace_app_info_t *info,
                             char ***out_default_args, size_t *out_default_argc) {
    memset(info, 0, sizeof(*info));
    if (out_default_args) *out_default_args = NULL;
    if (out_default_argc) *out_default_argc = 0;
    if (!target || !*target) return false;

    char resolved[APPTRACE_PATH_MAX];
    if (realpath(target, resolved) == NULL) {
        if (!resolve_in_path(target, resolved, sizeof(resolved))) {
            snprintf(resolved, sizeof(resolved), "%s", target);
        }
    }
    snprintf(info->path, sizeof(info->path), "%s", resolved);

    struct stat st;
    if (stat(resolved, &st) == 0 && S_ISDIR(st.st_mode)) {
        /* Application bundle directory (e.g. Foo.app) */
        info->is_bundle = true;
        snprintf(info->bundle_path, sizeof(info->bundle_path), "%s", resolved);
        populate_bundle_metadata(resolved, info, out_default_args, out_default_argc);
        if (!info->executable[0]) {
            /* Fallback: look for Contents/MacOS/<bundle_basename> */
            const char *base = strrchr(resolved, '/');
            base = base ? base + 1 : resolved;
            char stem[256];
            snprintf(stem, sizeof(stem), "%s", base);
            char *dot = strrchr(stem, '.');
            if (dot && strcasecmp(dot, ".app") == 0) *dot = '\0';
            snprintf(info->executable, sizeof(info->executable), "%s/Contents/MacOS/%s",
                     resolved, stem);
        }
        if (!info->name[0]) {
            const char *base = strrchr(resolved, '/');
            snprintf(info->name, sizeof(info->name), "%s", base ? base + 1 : resolved);
        }
        return access(info->executable, X_OK) == 0;
    }

    /* Regular executable; check if it lives inside <App.app>/Contents/MacOS/<exe> */
    snprintf(info->executable, sizeof(info->executable), "%s", resolved);
    const char *marker = strstr(resolved, ".app/Contents/MacOS/");
    if (marker) {
        size_t blen = (size_t)(marker - resolved) + 4;
        if (blen < sizeof(info->bundle_path)) {
            memcpy(info->bundle_path, resolved, blen);
            info->bundle_path[blen] = '\0';
            info->is_bundle = true;
            populate_bundle_metadata(info->bundle_path, info, NULL, NULL);
        }
    }
    if (!info->name[0]) {
        const char *base = strrchr(resolved, '/');
        snprintf(info->name, sizeof(info->name), "%s", base ? base + 1 : resolved);
    }
    return true;
}

void apptrace_free_session(apptrace_session_t *sess) {
    if (!sess) return;
    if (sess->command) {
        for (size_t i = 0; i < sess->command_count; i++) free(sess->command[i]);
        free(sess->command);
    }
    free(sess->env_changes);
    if (sess->redacted_env_keys) {
        for (size_t i = 0; i < sess->redacted_env_count; i++) free(sess->redacted_env_keys[i]);
        free(sess->redacted_env_keys);
    }
    free(sess->procs);
    if (sess->crashes) {
        for (size_t i = 0; i < sess->crash_count; i++) {
            apptrace_free_crash(&sess->crashes[i]);
        }
        free(sess->crashes);
    }
    free(sess->spindumps);
    memset(sess, 0, sizeof(*sess));
}
