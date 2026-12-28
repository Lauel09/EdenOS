/* SPDX-License-Identifier: MPL-2.0
 *
 * ReportCrash: macOS-grade .ips JSON v2 crash-report daemon for EdenOS.
 *
 * Registers strictly on HOST_EXC_PORTS (EXC_MASK_CORPSE_NOTIFY) so task-level
 * handlers (e.g. Crashpad/Breakpad) always execute first. Decodes full XNU
 * kcdata crashinfo, dynamically enumerates loaded Mach-O images (LC_UUID,
 * __TEXT vmsize, __DATA/__DATA_DIRTY __crash_info annotations), captures all
 * threads with bounded dual-arch unwinding (arm64 PAC stripping + amd64 RBP),
 * symbolicates via CoreSymbolication.framework, writes atomic two-part .ips
 * JSON v2 reports with per-user routing and 20-report retention, and emits a
 * Fault-level os_log entry for unified log correlation.
 */

#include <CoreSymbolication.h>
#define CRASHREPORTER_ANNOTATIONS_EXTERN 1
#include "../../BSD/include/CrashReporterClient.h"
#include "ReportCrashMach.h"
#include "ReportCrashFile.h"

#include <dirent.h>
#include <errno.h>
#include <fcntl.h>
#include <kern/kcdata.h>
#include <mach-o/dyld_images.h>
#include <mach-o/loader.h>
#include <mach/exc.h>
#include <mach/exception_types.h>
#include <mach/kern_return.h>
#include <mach/mach.h>
#include <mach/mach_time.h>
#include <mach/mach_vm.h>
#include <mach/thread_info.h>
#include <mach/thread_status.h>
#include <pthread.h>
#include <pwd.h>
#include <servers/bootstrap.h>
#include <signal.h>
#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/proc_info.h>
#include <sys/resource.h>
#include <sys/stat.h>
#include <sys/sysctl.h>
#include <time.h>
#include <unistd.h>

extern int proc_pidpath(int pid, void *buffer, uint32_t buffersize);
extern int proc_name(int pid, void *buffer, uint32_t buffersize);
extern int proc_pidinfo(int pid, int flavor, uint64_t arg, void *buffer, int buffersize);
extern kern_return_t task_map_corpse_info_64(task_t task, task_t corpse_task,
                                             mach_vm_address_t *kcd_addr_begin,
                                             mach_vm_size_t *kcd_size);

/* Structured unified logging (libsystem_trace -> /var/run/logd.sock) */
typedef struct os_log_s *eden_os_log_t;
extern eden_os_log_t os_log_create(const char *subsystem, const char *category);
extern void _os_log_internal(void *dso, eden_os_log_t log, uint8_t type, const char *fmt, ...);
#define RC_OS_LOG_DEFAULT 0x00u
#define RC_OS_LOG_INFO 0x01u
#define RC_OS_LOG_ERROR 0x10u
#define RC_OS_LOG_FAULT 0x11u

#define RC_LOG(fmt, ...) _os_log_internal(NULL, g_oslog, RC_OS_LOG_DEFAULT, (fmt), ##__VA_ARGS__)
#define RC_LOG_ERROR(fmt, ...)                                                                     \
    _os_log_internal(NULL, g_oslog, RC_OS_LOG_ERROR, (fmt), ##__VA_ARGS__)
#define RC_LOG_FAULT(fmt, ...)                                                                     \
    _os_log_internal(NULL, g_oslog, RC_OS_LOG_FAULT, (fmt), ##__VA_ARGS__)

static eden_os_log_t g_oslog = NULL;

#define SYSTEM_CRASH_DIR "/Library/Logs/DiagnosticReports"
#define MAX_IMAGES_CLAMP 4096u
#define MAX_THREADS_CLAMP 512u
#define MAX_FRAMES 128u
#define MAX_ASI_STRING 4096u
#define MAX_LOAD_CMDS_BYTES (256u * 1024u)
#define RETENTION_CAP 20

#define RC_BOOTSTRAP_SERVICE_NAME "com.apple.ReportCrash"

struct loaded_image {
    uint64_t load_addr;
    uint64_t text_vmsize;
    uint8_t uuid_bytes[16];
    bool has_uuid;
    char uuid_str[40];
    cpu_type_t cputype;
    cpu_subtype_t cpusubtype;
    char path[1024];
    char name[256];
};

struct asi_entry {
    char image_name[256];
    char *message;
};

struct crash_meta {
    int32_t pid;
    int32_t ppid;
    uid_t uid;
    gid_t gid;
    bool has_uid;
    bool has_gid;
    int32_t argc;
    bool has_argc;
    uint32_t csflags;
    bool has_csflags;
    uint64_t userstack;
    bool has_userstack;
    uint64_t crashed_tid;
    uint64_t coalition_id;
    cpu_type_t cputype;
    uint64_t exc_code0;
    uint64_t exc_code1;
    bool has_exc_codes;
    int64_t start_sec;
    int64_t start_usec;
    bool has_starttime;
    bool has_rusage;
    uint64_t ru_user_time;
    uint64_t ru_system_time;
    uint64_t ru_phys_footprint;
    uint64_t ru_proc_start_abstime;
    bool has_exit_reason;
    uint32_t exit_namespace;
    uint64_t exit_code;
    uint64_t exit_flags;
    char exit_desc[1024];
    char proc_name[128];
    char proc_path[1024];
    char parent_proc[128];
};

struct captured_frame {
    uint64_t pc;
    int32_t image_index;
    uint64_t image_offset;
    char symbol[512];
    uint64_t symbol_location;
    char source_file[256];
    uint32_t source_line;
};

struct captured_thread {
    uint64_t tid;
    char name[128];
    bool triggered;
    bool have_ts;
    bool have_es;
#if defined(__aarch64__) || defined(__arm64__)
    arm_thread_state64_t ts;
    arm_exception_state64_t es;
#elif defined(__x86_64__)
    x86_thread_state64_t ts;
    x86_exception_state64_t es;
#endif
    uint32_t nframes;
    struct captured_frame frames[MAX_FRAMES];
};

static void *rc_ready_oslog_thread(void *arg) {
    char *msg = (char *)arg;
    for (int i = 0; i < 200; i++) {
        if (access("/var/run/logd.sock", F_OK) == 0) {
            usleep(20000);
            RC_LOG("%s", msg);
            free(msg);
            return NULL;
        }
        usleep(50000);
    }
    RC_LOG("%s", msg);
    free(msg);
    return NULL;
}

static void rc_emit_ready_oslog(const char *msg) {
    if (access("/var/run/logd.sock", F_OK) == 0) {
        RC_LOG("%s", msg);
        return;
    }
    char *copy = strdup(msg);
    if (!copy) {
        RC_LOG("%s", msg);
        return;
    }
    pthread_t th;
    if (pthread_create(&th, NULL, rc_ready_oslog_thread, copy) == 0) {
        pthread_detach(th);
    } else {
        RC_LOG("%s", copy);
        free(copy);
    }
}

#if defined(__aarch64__) || defined(__arm64__)
static inline uint64_t arm64_strip_pac(uint64_t ptr) {
    if (ptr == 0)
        return 0;
    return (ptr & (1ULL << 55)) ? (ptr | 0xFFFF000000000000ULL) : (ptr & 0x0000FFFFFFFFFFFFULL);
}

static inline uint64_t arm64_exc_far(const arm_exception_state64_t *es) {
    /* __far is the first 64-bit field of arm_exception_state64_t; read via
     * memcpy so static analyzers do not misparse __far as a legacy qualifier. */
    uint64_t far_val = 0;
    memcpy(&far_val, es, sizeof(far_val));
    return far_val;
}
#endif

static const char *exc_type_name(int etype) {
    switch (etype) {
    case EXC_BAD_ACCESS:
        return "EXC_BAD_ACCESS";
    case EXC_BAD_INSTRUCTION:
        return "EXC_BAD_INSTRUCTION";
    case EXC_ARITHMETIC:
        return "EXC_ARITHMETIC";
    case EXC_EMULATION:
        return "EXC_EMULATION";
    case EXC_SOFTWARE:
        return "EXC_SOFTWARE";
    case EXC_BREAKPOINT:
        return "EXC_BREAKPOINT";
    case EXC_SYSCALL:
        return "EXC_SYSCALL";
    case EXC_MACH_SYSCALL:
        return "EXC_MACH_SYSCALL";
    case EXC_CRASH:
        return "EXC_CRASH";
    case EXC_RESOURCE:
        return "EXC_RESOURCE";
    case EXC_GUARD:
        return "EXC_GUARD";
    case EXC_CORPSE_NOTIFY:
        return "EXC_CORPSE_NOTIFY";
    default:
        return "EXC_UNKNOWN";
    }
}

static const char *sig_name(int sig) {
    switch (sig) {
    case SIGILL:
        return "SIGILL";
    case SIGTRAP:
        return "SIGTRAP";
    case SIGABRT:
        return "SIGABRT";
    case SIGEMT:
        return "SIGEMT";
    case SIGFPE:
        return "SIGFPE";
    case SIGBUS:
        return "SIGBUS";
    case SIGSEGV:
        return "SIGSEGV";
    case SIGSYS:
        return "SIGSYS";
    case SIGKILL:
        return "SIGKILL";
    default:
        return "UNKNOWN";
    }
}

static const char *exit_namespace_name(uint32_t ns) {
    switch (ns) {
    case 1:
        return "JETSAM";
    case 2:
        return "SIGNAL";
    case 3:
        return "CODESIGNING";
    case 4:
        return "HANGTRACER";
    case 5:
        return "TEST";
    case 6:
        return "DYLD";
    case 7:
        return "LIBXPC";
    case 8:
        return "OSALLOCATOR";
    case 9:
        return "ANS";
    case 10:
        return "EXEC";
    case 11:
        return "FRONTBOARD";
    case 12:
        return "CARPLAY";
    case 13:
        return "BACKGROUNDASSETS";
    case 15:
        return "RUNNINGBOARD";
    case 18:
        return "LIBSYSTEM";
    case 23:
        return "GUARD";
    default:
        return "UNKNOWN";
    }
}

static void format_uuid_lower(const uint8_t u[16], char out[40]) {
    snprintf(out, 40, "%02x%02x%02x%02x-%02x%02x-%02x%02x-%02x%02x-%02x%02x%02x%02x%02x%02x", u[0],
             u[1], u[2], u[3], u[4], u[5], u[6], u[7], u[8], u[9], u[10], u[11], u[12], u[13],
             u[14], u[15]);
}

static void generate_incident_uuid(char out[40]) {
    uint8_t b[16];
    arc4random_buf(b, sizeof(b));
    b[6] = (uint8_t)((b[6] & 0x0Fu) | 0x40u);
    b[8] = (uint8_t)((b[8] & 0x3Fu) | 0x80u);
    snprintf(out, 40, "%02X%02X%02X%02X-%02X%02X-%02X%02X-%02X%02X-%02X%02X%02X%02X%02X%02X", b[0],
             b[1], b[2], b[3], b[4], b[5], b[6], b[7], b[8], b[9], b[10], b[11], b[12], b[13],
             b[14], b[15]);
}

static void json_write_escaped(FILE *fp, const char *s) {
    fputc('"', fp);
    if (s) {
        for (const unsigned char *p = (const unsigned char *)s; *p; p++) {
            unsigned char c = *p;
            switch (c) {
            case '"':
                fputs("\\\"", fp);
                break;
            case '\\':
                fputs("\\\\", fp);
                break;
            case '\b':
                fputs("\\b", fp);
                break;
            case '\f':
                fputs("\\f", fp);
                break;
            case '\n':
                fputs("\\n", fp);
                break;
            case '\r':
                fputs("\\r", fp);
                break;
            case '\t':
                fputs("\\t", fp);
                break;
            default:
                if (c < 0x20) {
                    fprintf(fp, "\\u%04x", (unsigned)c);
                } else {
                    fputc((int)c, fp);
                }
                break;
            }
        }
    }
    fputc('"', fp);
}

static bool rc_path_is_within(const char *path, const char *root) {
    if (!path || !root || root[0] == '\0')
        return false;
    size_t rlen = strlen(root);
    while (rlen > 1 && root[rlen - 1] == '/')
        rlen--;
    if (strncmp(path, root, rlen) != 0)
        return false;
    return path[rlen] == '\0' || path[rlen] == '/';
}

static int ensure_user_dir_owned(const char *home_dir, const char *path, uid_t uid, gid_t gid,
                                 mode_t mode) {
    char tmp[1024];
    size_t len = strlen(path);
    if (len == 0 || len >= sizeof(tmp))
        return -1;
    memcpy(tmp, path, len + 1);
    bool is_root_proc = (geteuid() == 0);
    size_t hlen = home_dir ? strlen(home_dir) : 0;
    while (hlen > 1 && home_dir[hlen - 1] == '/')
        hlen--;

    for (size_t i = 1; i <= len; i++) {
        if (i < len && tmp[i] != '/')
            continue;
        char saved = tmp[i];
        tmp[i] = '\0';
        bool under_home = rc_path_is_within(tmp, home_dir);
        bool is_home = under_home && (strlen(tmp) == hlen);
        mode_t m = under_home ? (is_home ? 0750 : mode) : 0755;
        if (mkdir(tmp, m) == 0) {
            (void)chmod(tmp, m);
            if (under_home && is_root_proc) {
                (void)chown(tmp, uid, gid);
            }
        } else if (errno != EEXIST) {
            return -1;
        }
        tmp[i] = saved;
    }
    return 0;
}

static int ensure_dir_mode(const char *path, mode_t mode) {
    char tmp[1024];
    size_t len = strlen(path);
    if (len == 0 || len >= sizeof(tmp))
        return -1;
    memcpy(tmp, path, len + 1);
    for (size_t i = 1; i < len; i++) {
        if (tmp[i] == '/') {
            tmp[i] = '\0';
            (void)mkdir(tmp, mode);
            tmp[i] = '/';
        }
    }
    if (mkdir(tmp, mode) != 0 && errno != EEXIST) {
        return -1;
    }
    return 0;
}

static void sanitize_name(char *dst, size_t dstsz, const char *src) {
    size_t j = 0;
    if (!src || !src[0]) {
        snprintf(dst, dstsz, "unknown");
        return;
    }
    const char *base = strrchr(src, '/');
    if (base && base[1])
        src = base + 1;
    for (size_t i = 0; src[i] != '\0' && j + 1 < dstsz; i++) {
        unsigned char c = (unsigned char)src[i];
        if ((c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') || (c >= '0' && c <= '9') ||
            c == '-' || c == '_' || c == '.') {
            dst[j++] = (char)c;
        } else {
            dst[j++] = '_';
        }
    }
    dst[j] = '\0';
    if (j == 0)
        snprintf(dst, dstsz, "unknown");
}

/* Safe page-aware remote C-string reader bounded to max_len bytes. */
static bool read_remote_cstring(task_t task_port, uint64_t remote_addr, char *out, size_t max_len) {
    if (remote_addr == 0 || !out || max_len < 2)
        return false;
    size_t pos = 0;
    size_t limit = max_len - 1;

    while (pos < limit) {
        uint64_t cur_addr = remote_addr + pos;
        size_t page_rem = 4096u - (size_t)(cur_addr & 4095u);
        size_t want = limit - pos;
        if (want > page_rem)
            want = page_rem;
        if (want > 256u)
            want = 256u;

        mach_vm_size_t got = 0;
        kern_return_t kr = mach_vm_read_overwrite(task_port, cur_addr, want,
                                                  (mach_vm_address_t)(uintptr_t)(out + pos), &got);
        if (kr != KERN_SUCCESS || got == 0) {
            /* Retry smaller chunk if page-boundary or partial mapping failed */
            if (want > 16u) {
                want = 16u;
                kr = mach_vm_read_overwrite(task_port, cur_addr, want,
                                            (mach_vm_address_t)(uintptr_t)(out + pos), &got);
            }
            if (kr != KERN_SUCCESS || got == 0) {
                break;
            }
        }
        void *nul = memchr(out + pos, '\0', (size_t)got);
        if (nul) {
            return (out[0] != '\0');
        }
        pos += (size_t)got;
    }
    out[pos] = '\0';
    return (pos > 0 && out[0] != '\0');
}

/* -------------------------------------------------------------------------
 * 1. Full kcdata decoding (recursive for nested kcdata containers)
 * ------------------------------------------------------------------------- */
static void parse_kcdata_buf(const uint8_t *cur, size_t len, struct crash_meta *meta, int depth) {
    if (!cur || len < sizeof(struct kcdata_item) || depth > 4)
        return;
    const uint8_t *end = cur + len;

    while (cur + sizeof(struct kcdata_item) <= end) {
        const struct kcdata_item *item = (const struct kcdata_item *)cur;
        const uint8_t *data = cur + sizeof(struct kcdata_item);
        if (item->size > (size_t)(end - data))
            break;

        if (item->type == KCDATA_TYPE_BUFFER_END) {
            break;
        }

        switch (item->type) {
        case TASK_CRASHINFO_PID:
            if (item->size >= sizeof(int32_t)) {
                memcpy(&meta->pid, data, sizeof(int32_t));
            }
            break;
        case TASK_CRASHINFO_PPID:
            if (item->size >= sizeof(int32_t)) {
                memcpy(&meta->ppid, data, sizeof(int32_t));
            }
            break;
        case TASK_CRASHINFO_UID:
            if (item->size >= sizeof(uid_t)) {
                memcpy(&meta->uid, data, sizeof(uid_t));
                meta->has_uid = true;
            }
            break;
        case TASK_CRASHINFO_GID:
            if (item->size >= sizeof(gid_t)) {
                memcpy(&meta->gid, data, sizeof(gid_t));
                meta->has_gid = true;
            }
            break;
        case TASK_CRASHINFO_PROC_NAME:
            if (item->size > 0) {
                size_t n = item->size < sizeof(meta->proc_name) - 1 ? item->size
                                                                    : sizeof(meta->proc_name) - 1;
                memcpy(meta->proc_name, data, n);
                meta->proc_name[n] = '\0';
            }
            break;
        case TASK_CRASHINFO_PROC_PATH:
            if (item->size > 0) {
                size_t n = item->size < sizeof(meta->proc_path) - 1 ? item->size
                                                                    : sizeof(meta->proc_path) - 1;
                memcpy(meta->proc_path, data, n);
                meta->proc_path[n] = '\0';
            }
            break;
        case TASK_CRASHINFO_CRASHED_THREADID:
            if (item->size >= sizeof(uint64_t)) {
                memcpy(&meta->crashed_tid, data, sizeof(uint64_t));
            }
            break;
        case TASK_CRASHINFO_EXCEPTION_CODES:
            if (item->size >= 2 * sizeof(uint64_t)) {
                uint64_t codes[2] = {0, 0};
                memcpy(codes, data, sizeof(codes));
                meta->exc_code0 = codes[0];
                meta->exc_code1 = codes[1];
                meta->has_exc_codes = true;
            }
            break;
        case TASK_CRASHINFO_PROC_STARTTIME:
            if (item->size >= 2 * sizeof(int64_t)) {
                int64_t tv[2] = {0, 0};
                memcpy(tv, data, sizeof(tv));
                meta->start_sec = tv[0];
                meta->start_usec = tv[1];
                meta->has_starttime = true;
            }
            break;
        case TASK_CRASHINFO_PROC_CSFLAGS:
            if (item->size >= sizeof(uint32_t)) {
                memcpy(&meta->csflags, data, sizeof(uint32_t));
                meta->has_csflags = true;
            }
            break;
        case TASK_CRASHINFO_USERSTACK:
            if (item->size >= sizeof(uint64_t)) {
                memcpy(&meta->userstack, data, sizeof(uint64_t));
                meta->has_userstack = true;
            }
            break;
        case TASK_CRASHINFO_PROC_ARGC:
            if (item->size >= sizeof(int32_t)) {
                memcpy(&meta->argc, data, sizeof(int32_t));
                meta->has_argc = true;
            }
            break;
        case TASK_CRASHINFO_CPUTYPE:
            if (item->size >= sizeof(cpu_type_t)) {
                memcpy(&meta->cputype, data, sizeof(cpu_type_t));
            }
            break;
        case TASK_CRASHINFO_COALITION_ID:
            if (item->size >= sizeof(uint64_t)) {
                memcpy(&meta->coalition_id, data, sizeof(uint64_t));
            }
            break;
        case TASK_CRASHINFO_RUSAGE_INFO:
            if (item->size >= sizeof(struct rusage_info_v0)) {
                struct rusage_info_v3 ri;
                memset(&ri, 0, sizeof(ri));
                size_t copy_sz = item->size < sizeof(ri) ? item->size : sizeof(ri);
                memcpy(&ri, data, copy_sz);
                meta->ru_user_time = ri.ri_user_time;
                meta->ru_system_time = ri.ri_system_time;
                meta->ru_phys_footprint = ri.ri_phys_footprint;
                meta->ru_proc_start_abstime = ri.ri_proc_start_abstime;
                meta->has_rusage = true;
            }
            break;
        case EXIT_REASON_SNAPSHOT:
            if (item->size >= 12) {
                uint32_t ns = 0;
                uint64_t code = 0;
                uint64_t flags = 0;
                memcpy(&ns, data, sizeof(uint32_t));
                memcpy(&code, data + 4, sizeof(uint64_t));
                if (item->size >= 20) {
                    memcpy(&flags, data + 12, sizeof(uint64_t));
                }
                meta->exit_namespace = ns;
                meta->exit_code = code;
                meta->exit_flags = flags;
                meta->has_exit_reason = true;
            }
            break;
        case EXIT_REASON_USER_DESC:
            if (item->size > 0) {
                size_t n = item->size < sizeof(meta->exit_desc) - 1 ? item->size
                                                                    : sizeof(meta->exit_desc) - 1;
                memcpy(meta->exit_desc, data, n);
                meta->exit_desc[n] = '\0';
                meta->has_exit_reason = true;
            }
            break;
        case KCDATA_TYPE_NESTED_KCDATA:
            if (item->size >= sizeof(struct kcdata_item)) {
                parse_kcdata_buf(data, item->size, meta, depth + 1);
            }
            break;
        default:
            break;
        }

        cur = data + item->size;
    }
}

static void parse_kcdata(task_t task_port, struct crash_meta *meta) {
    mach_vm_address_t kcd_addr = 0;
    mach_vm_size_t kcd_size = 0;

    kern_return_t kr = task_map_corpse_info_64(mach_task_self(), task_port, &kcd_addr, &kcd_size);
    if (kr != KERN_SUCCESS || kcd_addr == 0 || kcd_size < sizeof(struct kcdata_item)) {
        return;
    }

    parse_kcdata_buf((const uint8_t *)(uintptr_t)kcd_addr, (size_t)kcd_size, meta, 0);
    (void)mach_vm_deallocate(mach_task_self(), kcd_addr, kcd_size);
}

/* -------------------------------------------------------------------------
 * 2. Dynamic image enumeration + LC_UUID + __TEXT vmsize + __crash_info
 * ------------------------------------------------------------------------- */
struct asi_collection {
    struct asi_entry *entries;
    size_t count;
    size_t cap;
    char **backtraces;
    size_t bt_count;
    size_t bt_cap;
};

static void asi_add_message(struct asi_collection *asi, const char *img_name, const char *msg) {
    if (!asi || !msg || !msg[0])
        return;
    if (asi->count >= asi->cap) {
        size_t ncap = asi->cap ? asi->cap * 2 : 16;
        struct asi_entry *ne = realloc(asi->entries, ncap * sizeof(*ne));
        if (!ne)
            return;
        asi->entries = ne;
        asi->cap = ncap;
    }
    char *dup = strdup(msg);
    if (!dup)
        return;
    snprintf(asi->entries[asi->count].image_name, sizeof(asi->entries[asi->count].image_name), "%s",
             (img_name && img_name[0]) ? img_name : "unknown");
    asi->entries[asi->count].message = dup;
    asi->count++;
}

static void asi_add_backtrace(struct asi_collection *asi, const char *bt) {
    if (!asi || !bt || !bt[0])
        return;
    if (asi->bt_count >= asi->bt_cap) {
        size_t ncap = asi->bt_cap ? asi->bt_cap * 2 : 8;
        char **nb = realloc(asi->backtraces, ncap * sizeof(*nb));
        if (!nb)
            return;
        asi->backtraces = nb;
        asi->bt_cap = ncap;
    }
    char *dup = strdup(bt);
    if (!dup)
        return;
    asi->backtraces[asi->bt_count++] = dup;
}

static void asi_free(struct asi_collection *asi) {
    if (!asi)
        return;
    for (size_t i = 0; i < asi->count; i++)
        free(asi->entries[i].message);
    free(asi->entries);
    for (size_t i = 0; i < asi->bt_count; i++)
        free(asi->backtraces[i]);
    free(asi->backtraces);
    memset(asi, 0, sizeof(*asi));
}

static void inspect_image_macho(task_t task_port, struct loaded_image *img,
                                struct asi_collection *asi) {
    struct mach_header_64 hdr;
    memset(&hdr, 0, sizeof(hdr));
    mach_vm_size_t got = 0;
    if (mach_vm_read_overwrite(task_port, img->load_addr, sizeof(hdr),
                               (mach_vm_address_t)(uintptr_t)&hdr, &got) != KERN_SUCCESS ||
        got != sizeof(hdr) || hdr.magic != MH_MAGIC_64) {
        return;
    }

    img->cputype = hdr.cputype;
    img->cpusubtype = hdr.cpusubtype;

    if (hdr.sizeofcmds == 0 || hdr.sizeofcmds > MAX_LOAD_CMDS_BYTES) {
        return;
    }

    uint8_t *cmds = malloc(hdr.sizeofcmds);
    if (!cmds)
        return;

    got = 0;
    if (mach_vm_read_overwrite(task_port, img->load_addr + sizeof(hdr), hdr.sizeofcmds,
                               (mach_vm_address_t)(uintptr_t)cmds, &got) != KERN_SUCCESS ||
        got != hdr.sizeofcmds) {
        free(cmds);
        return;
    }

    int64_t slide = 0;
    bool have_slide = false;
    uint64_t crash_info_addr = 0;
    uint64_t crash_info_size = 0;

    size_t off = 0;
    for (uint32_t i = 0; i < hdr.ncmds && off + sizeof(struct load_command) <= hdr.sizeofcmds;
         i++) {
        const struct load_command *lc = (const struct load_command *)(cmds + off);
        if (lc->cmdsize < sizeof(struct load_command) || off + lc->cmdsize > hdr.sizeofcmds) {
            break;
        }

        if (lc->cmd == LC_UUID && lc->cmdsize >= sizeof(struct uuid_command)) {
            const struct uuid_command *uc = (const struct uuid_command *)lc;
            memcpy(img->uuid_bytes, uc->uuid, 16);
            img->has_uuid = true;
            format_uuid_lower(img->uuid_bytes, img->uuid_str);
        } else if (lc->cmd == LC_SEGMENT_64 && lc->cmdsize >= sizeof(struct segment_command_64)) {
            const struct segment_command_64 *seg = (const struct segment_command_64 *)lc;
            if (strncmp(seg->segname, "__TEXT", 16) == 0) {
                img->text_vmsize = seg->vmsize;
                slide = (int64_t)(img->load_addr - seg->vmaddr);
                have_slide = true;
            } else if (strncmp(seg->segname, "__DATA", 16) == 0 ||
                       strncmp(seg->segname, "__DATA_DIRTY", 16) == 0) {
                size_t sect_off = sizeof(struct segment_command_64);
                for (uint32_t s = 0;
                     s < seg->nsects && sect_off + sizeof(struct section_64) <= lc->cmdsize; s++) {
                    const struct section_64 *sec =
                        (const struct section_64 *)((const uint8_t *)lc + sect_off);
                    if (strncmp(sec->sectname, "__crash_info", 16) == 0 && sec->size >= 56) {
                        crash_info_addr = sec->addr;
                        crash_info_size = sec->size;
                    }
                    sect_off += sizeof(struct section_64);
                }
            }
        }
        off += lc->cmdsize;
    }

    if (have_slide && crash_info_addr != 0 && crash_info_size >= 56 && asi) {
        uint64_t va = (uint64_t)((int64_t)crash_info_addr + slide);
        struct crashreporter_annotations_t ann;
        memset(&ann, 0, sizeof(ann));
        size_t to_read = crash_info_size < sizeof(ann) ? (size_t)crash_info_size : sizeof(ann);
        got = 0;
        if (mach_vm_read_overwrite(task_port, va, to_read, (mach_vm_address_t)(uintptr_t)&ann,
                                   &got) == KERN_SUCCESS &&
            got >= 56 && (ann.version == 4 || ann.version == 5)) {
            char *buf = malloc(MAX_ASI_STRING);
            if (buf) {
                if (ann.message != 0 &&
                    read_remote_cstring(task_port, ann.message, buf, MAX_ASI_STRING)) {
                    asi_add_message(asi, img->name, buf);
                }
                if (ann.message2 != 0 &&
                    read_remote_cstring(task_port, ann.message2, buf, MAX_ASI_STRING)) {
                    asi_add_message(asi, img->name, buf);
                }
                if (ann.backtrace != 0 &&
                    read_remote_cstring(task_port, ann.backtrace, buf, MAX_ASI_STRING)) {
                    asi_add_backtrace(asi, buf);
                }
                free(buf);
            }
        }
    }

    free(cmds);
}

static struct loaded_image *read_loaded_images(task_t task_port, size_t *out_count,
                                               struct asi_collection *asi) {
    *out_count = 0;
    struct task_dyld_info dyld_info;
    memset(&dyld_info, 0, sizeof(dyld_info));
    mach_msg_type_number_t cnt = TASK_DYLD_INFO_COUNT;
    if (task_info(task_port, TASK_DYLD_INFO, (task_info_t)&dyld_info, &cnt) != KERN_SUCCESS ||
        dyld_info.all_image_info_addr == 0) {
        return NULL;
    }

    struct dyld_all_image_infos aii;
    memset(&aii, 0, sizeof(aii));
    mach_vm_size_t out_sz = 0;
    if (mach_vm_read_overwrite(task_port, dyld_info.all_image_info_addr, sizeof(aii),
                               (mach_vm_address_t)(uintptr_t)&aii, &out_sz) != KERN_SUCCESS) {
        return NULL;
    }

    uint32_t n = aii.infoArrayCount;
    if (n == 0 || aii.infoArray == NULL)
        return NULL;
    if (n > MAX_IMAGES_CLAMP)
        n = MAX_IMAGES_CLAMP;

    struct dyld_image_info *arr = calloc(n, sizeof(*arr));
    struct loaded_image *imgs = calloc(n, sizeof(*imgs));
    if (!arr || !imgs) {
        free(arr);
        free(imgs);
        return NULL;
    }

    size_t got = 0;
    if (mach_vm_read_overwrite(task_port, (mach_vm_address_t)(uintptr_t)aii.infoArray,
                               (mach_vm_size_t)n * sizeof(*arr), (mach_vm_address_t)(uintptr_t)arr,
                               &out_sz) == KERN_SUCCESS) {
        for (uint32_t i = 0; i < n; i++) {
            uint64_t laddr = (uint64_t)(uintptr_t)arr[i].imageLoadAddress;
            if (laddr == 0)
                continue;
            struct loaded_image *img = &imgs[got];
            img->load_addr = laddr;
            if (arr[i].imageFilePath != NULL) {
                (void)read_remote_cstring(task_port, (uint64_t)(uintptr_t)arr[i].imageFilePath,
                                          img->path, sizeof(img->path));
            }
            const char *base = strrchr(img->path, '/');
            snprintf(img->name, sizeof(img->name), "%s",
                     (base && base[1]) ? (base + 1) : (img->path[0] ? img->path : "unknown"));
            inspect_image_macho(task_port, img, asi);
            got++;
        }
    }
    free(arr);
    *out_count = got;
    return imgs;
}

static int32_t find_image_for_addr(uint64_t addr, const struct loaded_image *imgs, size_t nimgs,
                                   uint64_t *out_offset) {
    for (size_t i = 0; i < nimgs; i++) {
        if (imgs[i].text_vmsize > 0 && addr >= imgs[i].load_addr &&
            addr < imgs[i].load_addr + imgs[i].text_vmsize) {
            if (out_offset)
                *out_offset = addr - imgs[i].load_addr;
            return (int32_t)i;
        }
    }
    /* Fallback for images where Mach-O header wasn't readable */
    int32_t best = -1;
    uint64_t best_off = UINT64_MAX;
    for (size_t i = 0; i < nimgs; i++) {
        if (imgs[i].text_vmsize == 0 && addr >= imgs[i].load_addr) {
            uint64_t off = addr - imgs[i].load_addr;
            if (off < best_off && off < (16ULL << 20)) {
                best_off = off;
                best = (int32_t)i;
            }
        }
    }
    if (best >= 0 && out_offset)
        *out_offset = best_off;
    return best;
}

/* -------------------------------------------------------------------------
 * 3. All-thread capture, bounded unwinding + PAC strip, CoreSymbolication
 * ------------------------------------------------------------------------- */
static void symbolicate_frame(CSSymbolicatorRef sym, const struct loaded_image *imgs, size_t nimgs,
                              struct captured_frame *fr, bool is_return_addr) {
    uint64_t lookup = (is_return_addr && fr->pc > 0) ? (fr->pc - 1) : fr->pc;
    fr->image_index = find_image_for_addr(lookup, imgs, nimgs, &fr->image_offset);
    if (fr->image_index >= 0) {
        fr->image_offset = fr->pc - imgs[fr->image_index].load_addr;
    }

    if (CSIsNull(sym))
        return;

    CSSymbolRef sref = CSSymbolicatorGetSymbolWithAddressAtTime(sym, lookup, kCSNow);
    if (!CSIsNull(sref)) {
        const char *sname = CSSymbolGetName(sref);
        if (sname && sname[0]) {
            snprintf(fr->symbol, sizeof(fr->symbol), "%s", sname);
            CSRange rng = CSSymbolGetRange(sref);
            if (fr->pc >= rng.location) {
                fr->symbol_location = fr->pc - rng.location;
            }
        }
    }

    CSSourceInfoRef si = CSSymbolicatorGetSourceInfoWithAddressAtTime(sym, lookup, kCSNow);
    if (!CSIsNull(si)) {
        const char *fn = CSSourceInfoGetFilename(si);
        if (fn && fn[0]) {
            snprintf(fr->source_file, sizeof(fr->source_file), "%s", fn);
            fr->source_line = CSSourceInfoGetLineNumber(si);
        }
    }
}

static void unwind_thread(task_t task_port, struct captured_thread *ct, CSSymbolicatorRef sym,
                          const struct loaded_image *imgs, size_t nimgs) {
    if (!ct->have_ts)
        return;
    uint64_t pcs[MAX_FRAMES] = {0};
    uint32_t npcs = 0;

#if defined(__aarch64__) || defined(__arm64__)
    uint64_t pc = arm64_strip_pac(ct->ts.__pc);
    uint64_t lr = arm64_strip_pac(ct->ts.__lr);
    uint64_t fp_addr = arm64_strip_pac(ct->ts.__fp);

    if (pc != 0)
        pcs[npcs++] = pc;

    /* Check if leaf function skipped pushing a stack frame (lr != [fp+8]) */
    bool leaf_lr_added = false;
    if (lr != 0 && lr != pc && npcs < MAX_FRAMES) {
        uint64_t first_pair[2] = {0, 0};
        mach_vm_size_t got = 0;
        bool fp_ok = (fp_addr != 0 && (fp_addr & 7ULL) == 0 &&
                      mach_vm_read_overwrite(task_port, fp_addr, sizeof(first_pair),
                                             (mach_vm_address_t)(uintptr_t)first_pair,
                                             &got) == KERN_SUCCESS &&
                      got == sizeof(first_pair));
        if (!fp_ok || arm64_strip_pac(first_pair[1]) != lr) {
            pcs[npcs++] = lr;
            leaf_lr_added = true;
        }
    }
    (void)leaf_lr_added;

    for (uint32_t i = 0;
         i < MAX_FRAMES && npcs < MAX_FRAMES && fp_addr != 0 && (fp_addr & 7ULL) == 0; i++) {
        uint64_t pair[2] = {0, 0};
        mach_vm_size_t got = 0;
        if (mach_vm_read_overwrite(task_port, fp_addr, sizeof(pair),
                                   (mach_vm_address_t)(uintptr_t)pair, &got) != KERN_SUCCESS ||
            got != sizeof(pair)) {
            break;
        }
        uint64_t saved_lr = arm64_strip_pac(pair[1]);
        uint64_t next_fp = arm64_strip_pac(pair[0]);
        if (saved_lr != 0) {
            pcs[npcs++] = saved_lr;
        }
        if (next_fp <= fp_addr || (next_fp - fp_addr) > (16ULL << 20)) {
            break;
        }
        fp_addr = next_fp;
    }
#elif defined(__x86_64__)
    uint64_t pc = ct->ts.__rip;
    uint64_t fp_addr = ct->ts.__rbp;

    if (pc != 0)
        pcs[npcs++] = pc;

    for (uint32_t i = 0;
         i < MAX_FRAMES && npcs < MAX_FRAMES && fp_addr != 0 && (fp_addr & 7ULL) == 0; i++) {
        uint64_t pair[2] = {0, 0};
        mach_vm_size_t got = 0;
        if (mach_vm_read_overwrite(task_port, fp_addr, sizeof(pair),
                                   (mach_vm_address_t)(uintptr_t)pair, &got) != KERN_SUCCESS ||
            got != sizeof(pair)) {
            break;
        }
        uint64_t saved_rip = pair[1];
        uint64_t next_fp = pair[0];
        if (saved_rip != 0) {
            pcs[npcs++] = saved_rip;
        }
        if (next_fp <= fp_addr || (next_fp - fp_addr) > (16ULL << 20)) {
            break;
        }
        fp_addr = next_fp;
    }
#endif

    ct->nframes = npcs;
    for (uint32_t i = 0; i < npcs; i++) {
        memset(&ct->frames[i], 0, sizeof(ct->frames[i]));
        ct->frames[i].pc = pcs[i];
        ct->frames[i].image_index = -1;
        symbolicate_frame(sym, imgs, nimgs, &ct->frames[i], i > 0);
    }
}

/* -------------------------------------------------------------------------
 * 4. Retention cap (keep latest 20 .ips files per process)
 * ------------------------------------------------------------------------- */
struct ips_file_entry {
    char path[1024];
    time_t mtime;
};

static int cmp_ips_newest_first(const void *a, const void *b) {
    const struct ips_file_entry *fa = (const struct ips_file_entry *)a;
    const struct ips_file_entry *fb = (const struct ips_file_entry *)b;
    if (fb->mtime > fa->mtime)
        return 1;
    if (fb->mtime < fa->mtime)
        return -1;
    return strcmp(fb->path, fa->path);
}

static void enforce_retention_cap(const char *dir_path, const char *safe_proc) {
    DIR *d = opendir(dir_path);
    if (!d)
        return;

    char prefix[80];
    snprintf(prefix, sizeof(prefix), "%s-", safe_proc);
    size_t plen = strlen(prefix);

    struct ips_file_entry *list = NULL;
    size_t count = 0, cap = 0;

    struct dirent *de;
    while ((de = readdir(d)) != NULL) {
        const char *name = de->d_name;
        size_t nlen = strlen(name);
        if (nlen <= plen + 4)
            continue;
        if (strncmp(name, prefix, plen) != 0)
            continue;
        if (strcmp(name + nlen - 4, ".ips") != 0)
            continue;

        char full[1024];
        snprintf(full, sizeof(full), "%s/%s", dir_path, name);
        struct stat st;
        if (stat(full, &st) != 0)
            continue;

        if (count >= cap) {
            size_t ncap = cap ? cap * 2 : 32;
            struct ips_file_entry *nl = realloc(list, ncap * sizeof(*nl));
            if (!nl)
                break;
            list = nl;
            cap = ncap;
        }
        snprintf(list[count].path, sizeof(list[count].path), "%s", full);
        list[count].mtime = st.st_mtime;
        count++;
    }
    closedir(d);

    if (count > RETENTION_CAP) {
        qsort(list, count, sizeof(*list), cmp_ips_newest_first);
        for (size_t i = RETENTION_CAP; i < count; i++) {
            (void)unlink(list[i].path);
        }
    }
    free(list);
}

/* -------------------------------------------------------------------------
 * 5. Emit macOS .ips JSON v2 report
 * ------------------------------------------------------------------------- */
static void write_thread_state_json(FILE *fp, const struct captured_thread *ct) {
#if defined(__aarch64__) || defined(__arm64__)
    fputs(",\n      \"threadState\": {\n", fp);
    fputs("        \"flavor\": \"ARM_THREAD_STATE64\",\n", fp);
    fputs("        \"x\": [", fp);
    for (int r = 0; r < 29; r++) {
        fprintf(fp, "%s{\"value\": %llu}", (r > 0 ? ", " : ""), (unsigned long long)ct->ts.__x[r]);
    }
    fputs("],\n", fp);
    fprintf(fp, "        \"fp\": {\"value\": %llu},\n", (unsigned long long)ct->ts.__fp);
    fprintf(fp, "        \"lr\": {\"value\": %llu},\n", (unsigned long long)ct->ts.__lr);
    fprintf(fp, "        \"sp\": {\"value\": %llu},\n", (unsigned long long)ct->ts.__sp);
    fprintf(fp, "        \"pc\": {\"value\": %llu},\n", (unsigned long long)ct->ts.__pc);
    fprintf(fp, "        \"cpsr\": {\"value\": %u}", (unsigned)ct->ts.__cpsr);
    if (ct->have_es) {
        fprintf(fp, ",\n        \"esr\": {\"value\": %u},\n", (unsigned)ct->es.__esr);
        fprintf(fp, "        \"far\": {\"value\": %llu}\n",
                (unsigned long long)arm64_exc_far(&ct->es));
    } else {
        fputc('\n', fp);
    }
    fputs("      }", fp);
#elif defined(__x86_64__)
    fputs(",\n      \"threadState\": {\n", fp);
    fputs("        \"flavor\": \"x86_THREAD_STATE64\",\n", fp);
    fprintf(fp, "        \"rax\": {\"value\": %llu},\n", (unsigned long long)ct->ts.__rax);
    fprintf(fp, "        \"rbx\": {\"value\": %llu},\n", (unsigned long long)ct->ts.__rbx);
    fprintf(fp, "        \"rcx\": {\"value\": %llu},\n", (unsigned long long)ct->ts.__rcx);
    fprintf(fp, "        \"rdx\": {\"value\": %llu},\n", (unsigned long long)ct->ts.__rdx);
    fprintf(fp, "        \"rdi\": {\"value\": %llu},\n", (unsigned long long)ct->ts.__rdi);
    fprintf(fp, "        \"rsi\": {\"value\": %llu},\n", (unsigned long long)ct->ts.__rsi);
    fprintf(fp, "        \"rbp\": {\"value\": %llu},\n", (unsigned long long)ct->ts.__rbp);
    fprintf(fp, "        \"rsp\": {\"value\": %llu},\n", (unsigned long long)ct->ts.__rsp);
    fprintf(fp, "        \"r8\": {\"value\": %llu},\n", (unsigned long long)ct->ts.__r8);
    fprintf(fp, "        \"r9\": {\"value\": %llu},\n", (unsigned long long)ct->ts.__r9);
    fprintf(fp, "        \"r10\": {\"value\": %llu},\n", (unsigned long long)ct->ts.__r10);
    fprintf(fp, "        \"r11\": {\"value\": %llu},\n", (unsigned long long)ct->ts.__r11);
    fprintf(fp, "        \"r12\": {\"value\": %llu},\n", (unsigned long long)ct->ts.__r12);
    fprintf(fp, "        \"r13\": {\"value\": %llu},\n", (unsigned long long)ct->ts.__r13);
    fprintf(fp, "        \"r14\": {\"value\": %llu},\n", (unsigned long long)ct->ts.__r14);
    fprintf(fp, "        \"r15\": {\"value\": %llu},\n", (unsigned long long)ct->ts.__r15);
    fprintf(fp, "        \"rip\": {\"value\": %llu},\n", (unsigned long long)ct->ts.__rip);
    fprintf(fp, "        \"rflags\": {\"value\": %llu}", (unsigned long long)ct->ts.__rflags);
    if (ct->have_es) {
        fprintf(fp, ",\n        \"trapno\": {\"value\": %u},\n", (unsigned)ct->es.__trapno);
        fprintf(fp, "        \"err\": {\"value\": %u},\n", (unsigned)ct->es.__err);
        fprintf(fp, "        \"faultvaddr\": {\"value\": %llu}\n",
                (unsigned long long)ct->es.__faultvaddr);
    } else {
        fputc('\n', fp);
    }
    fputs("      }", fp);
#else
    (void)fp;
    (void)ct;
#endif
}

static void write_crash_report(task_t task_port, thread_t thread_port, exception_type_t exception,
                               int64_t code0, int64_t code1) {
    struct crash_meta meta;
    memset(&meta, 0, sizeof(meta));
    meta.pid = -1;
    meta.ppid = -1;

    parse_kcdata(task_port, &meta);

    if (meta.pid <= 0) {
        int pid_tmp = -1;
        if (pid_for_task(task_port, &pid_tmp) == KERN_SUCCESS && pid_tmp > 0) {
            meta.pid = pid_tmp;
        }
    }
    if (meta.proc_path[0] == '\0' && meta.pid > 0) {
        (void)proc_pidpath(meta.pid, meta.proc_path, sizeof(meta.proc_path));
    }
    if (meta.proc_path[0] != '\0') {
        const char *b = strrchr(meta.proc_path, '/');
        const char *full_base = (b && b[1]) ? (b + 1) : meta.proc_path;
        if (meta.proc_name[0] == '\0' || strlen(full_base) > strlen(meta.proc_name)) {
            snprintf(meta.proc_name, sizeof(meta.proc_name), "%s", full_base);
        }
    }
    if (meta.proc_name[0] == '\0') {
        snprintf(meta.proc_name, sizeof(meta.proc_name), "pid_%d", meta.pid);
    }
    if (meta.ppid > 0) {
        (void)proc_name(meta.ppid, meta.parent_proc, sizeof(meta.parent_proc));
    }

    uint64_t c0 = meta.has_exc_codes ? meta.exc_code0 : (uint64_t)code0;
    uint64_t c1 = meta.has_exc_codes ? meta.exc_code1 : (uint64_t)code1;
    int orig_exc = (int)((c0 >> 20) & 0x0f);
    int bsd_sig = (int)((c0 >> 24) & 0xff);
    if (bsd_sig == 0 && orig_exc == EXC_BAD_ACCESS)
        bsd_sig = SIGSEGV;
    if (bsd_sig == 0 && orig_exc == EXC_BAD_INSTRUCTION)
        bsd_sig = SIGILL;
    if (bsd_sig == 0 && orig_exc == EXC_ARITHMETIC)
        bsd_sig = SIGFPE;
    if (bsd_sig == 0 && orig_exc == EXC_BREAKPOINT)
        bsd_sig = SIGTRAP;

    /* Dynamic image enumeration + LC_UUID + __TEXT vmsize + __crash_info */
    struct asi_collection asi;
    memset(&asi, 0, sizeof(asi));
    size_t nimgs = 0;
    struct loaded_image *imgs = read_loaded_images(task_port, &nimgs, &asi);

    /* Create CoreSymbolication symbolicator (task-backed, binary-list fallback) */
    CSSymbolicatorRef sym = CSSymbolicatorCreateWithTask(task_port);
    if (CSIsNull(sym) && nimgs > 0) {
        CSBinaryImageInformation *bi = calloc(nimgs, sizeof(*bi));
        if (bi) {
            for (size_t i = 0; i < nimgs; i++) {
                bi[i].base = imgs[i].load_addr;
                bi[i].extent = imgs[i].text_vmsize ? imgs[i].text_vmsize : (1ULL << 20);
                if (imgs[i].has_uuid) {
                    memcpy(&bi[i].uuid, imgs[i].uuid_bytes, 16);
                }
                bi[i].arch.cpu_type = imgs[i].cputype;
                bi[i].arch.cpu_subtype = imgs[i].cpusubtype;
                bi[i].path = imgs[i].path[0] ? imgs[i].path : NULL;
            }
            sym = CSSymbolicatorCreateWithBinaryImageListCountPathAndFlags(
                bi, (uint32_t)nimgs, meta.proc_path[0] ? meta.proc_path : NULL, 0);
            free(bi);
        }
    }

    /* Capture ALL threads via task_threads() */
    thread_act_array_t raw_threads = NULL;
    mach_msg_type_number_t raw_tcnt = 0;
    kern_return_t tkr = task_threads(task_port, &raw_threads, &raw_tcnt);
    uint32_t nthreads = 0;
    struct captured_thread *threads = NULL;
    int32_t faulting_idx = -1;

    if (tkr == KERN_SUCCESS && raw_threads && raw_tcnt > 0) {
        nthreads = raw_tcnt > MAX_THREADS_CLAMP ? MAX_THREADS_CLAMP : raw_tcnt;
        threads = calloc(nthreads, sizeof(*threads));
        uint64_t *thread_tids = threads ? calloc(nthreads, sizeof(*thread_tids)) : NULL;
        if (threads) {
            for (uint32_t t = 0; t < nthreads; t++) {
                thread_t th = raw_threads[t];
                struct captured_thread *ct = &threads[t];

                thread_identifier_info_data_t idinfo;
                memset(&idinfo, 0, sizeof(idinfo));
                mach_msg_type_number_t idcnt = THREAD_IDENTIFIER_INFO_COUNT;
                if (thread_info(th, THREAD_IDENTIFIER_INFO, (thread_info_t)&idinfo, &idcnt) ==
                    KERN_SUCCESS) {
                    ct->tid = idinfo.thread_id;
                    if (thread_tids) {
                        thread_tids[t] = ct->tid;
                    }
                }

                if (meta.pid > 0 && ct->tid != 0) {
                    struct proc_threadinfo pth;
                    memset(&pth, 0, sizeof(pth));
                    if (proc_pidinfo(meta.pid, PROC_PIDTHREADINFO, ct->tid, &pth,
                                     (int)sizeof(pth)) > 0 &&
                        pth.pth_name[0]) {
                        snprintf(ct->name, sizeof(ct->name), "%s", pth.pth_name);
                    }
                }

#if defined(__aarch64__) || defined(__arm64__)
                mach_msg_type_number_t ts_cnt = ARM_THREAD_STATE64_COUNT;
                ct->have_ts = (thread_get_state(th, ARM_THREAD_STATE64, (thread_state_t)&ct->ts,
                                                &ts_cnt) == KERN_SUCCESS);
#elif defined(__x86_64__)
                mach_msg_type_number_t ts_cnt = x86_THREAD_STATE64_COUNT;
                ct->have_ts = (thread_get_state(th, x86_THREAD_STATE64, (thread_state_t)&ct->ts,
                                                &ts_cnt) == KERN_SUCCESS);
#endif
                unwind_thread(task_port, ct, sym, imgs, nimgs);
            }

            faulting_idx = rc_select_faulting_thread(thread_tids, raw_threads, nthreads,
                                                     meta.crashed_tid, thread_port);
            if (faulting_idx >= 0) {
                struct captured_thread *fct = &threads[faulting_idx];
                thread_t fth = raw_threads[faulting_idx];
                fct->triggered = true;
#if defined(__aarch64__) || defined(__arm64__)
                mach_msg_type_number_t es_cnt = ARM_EXCEPTION_STATE64_COUNT;
                fct->have_es =
                    (thread_get_state(fth, ARM_EXCEPTION_STATE64, (thread_state_t)&fct->es,
                                      &es_cnt) == KERN_SUCCESS);
#elif defined(__x86_64__)
                mach_msg_type_number_t es_cnt = x86_EXCEPTION_STATE64_COUNT;
                fct->have_es =
                    (thread_get_state(fth, x86_EXCEPTION_STATE64, (thread_state_t)&fct->es,
                                      &es_cnt) == KERN_SUCCESS);
#endif
            }
        }
        free(thread_tids);
        for (mach_msg_type_number_t t = 0; t < raw_tcnt; t++) {
            (void)mach_port_deallocate(mach_task_self(), raw_threads[t]);
        }
        (void)vm_deallocate(mach_task_self(), (vm_address_t)raw_threads,
                            raw_tcnt * sizeof(thread_t));
    }

    /* Fallback if task_threads failed: capture thread_port alone */
    if ((!threads || nthreads == 0) && MACH_PORT_VALID(thread_port)) {
        threads = calloc(1, sizeof(*threads));
        if (threads) {
            nthreads = 1;
            faulting_idx = 0;
            threads[0].tid = meta.crashed_tid;
            threads[0].triggered = true;
#if defined(__aarch64__) || defined(__arm64__)
            mach_msg_type_number_t ts_cnt = ARM_THREAD_STATE64_COUNT;
            threads[0].have_ts =
                (thread_get_state(thread_port, ARM_THREAD_STATE64, (thread_state_t)&threads[0].ts,
                                  &ts_cnt) == KERN_SUCCESS);
            mach_msg_type_number_t es_cnt = ARM_EXCEPTION_STATE64_COUNT;
            threads[0].have_es =
                (thread_get_state(thread_port, ARM_EXCEPTION_STATE64,
                                  (thread_state_t)&threads[0].es, &es_cnt) == KERN_SUCCESS);
#elif defined(__x86_64__)
            mach_msg_type_number_t ts_cnt = x86_THREAD_STATE64_COUNT;
            threads[0].have_ts =
                (thread_get_state(thread_port, x86_THREAD_STATE64, (thread_state_t)&threads[0].ts,
                                  &ts_cnt) == KERN_SUCCESS);
            mach_msg_type_number_t es_cnt = x86_EXCEPTION_STATE64_COUNT;
            threads[0].have_es =
                (thread_get_state(thread_port, x86_EXCEPTION_STATE64,
                                  (thread_state_t)&threads[0].es, &es_cnt) == KERN_SUCCESS);
#endif
            unwind_thread(task_port, &threads[0], sym, imgs, nimgs);
        }
    }

    if (faulting_idx < 0 && nthreads > 0) {
        faulting_idx = 0;
        threads[0].triggered = true;
    }

    uint64_t fault_addr = c1;
    if (fault_addr == 0 && faulting_idx >= 0 && threads[faulting_idx].have_es) {
#if defined(__aarch64__) || defined(__arm64__)
        fault_addr = arm64_exc_far(&threads[faulting_idx].es);
#elif defined(__x86_64__)
        fault_addr = threads[faulting_idx].es.__faultvaddr;
#endif
    }

    /* Destination routing: uid == 0 -> /Library/Logs/DiagnosticReports,
     * uid != 0 -> ~<user>/Library/Logs/DiagnosticReports (fallback system dir). */
    char dest_dir[768];
    bool chown_user = false;
    gid_t target_gid = meta.has_gid ? meta.gid : 0;
    snprintf(dest_dir, sizeof(dest_dir), "%s", SYSTEM_CRASH_DIR);
    if (meta.has_uid && meta.uid != 0) {
        struct passwd *pw = getpwuid(meta.uid);
        if (pw && pw->pw_dir && pw->pw_dir[0] == '/') {
            if (!meta.has_gid)
                target_gid = pw->pw_gid;
            char user_dir[768];
            snprintf(user_dir, sizeof(user_dir), "%s/Library/Logs/DiagnosticReports", pw->pw_dir);
            if (ensure_user_dir_owned(pw->pw_dir, user_dir, meta.uid, target_gid, 0700) == 0) {
                snprintf(dest_dir, sizeof(dest_dir), "%s", user_dir);
                chown_user = true;
            }
        }
    }
    if (!chown_user) {
        (void)ensure_dir_mode(dest_dir, 0755);
    }

    time_t now = time(NULL);
    struct tm tm_now;
    gmtime_r(&now, &tm_now);
    char file_ts[32];
    char hdr_ts[64];
    char cap_ts[64];
    strftime(file_ts, sizeof(file_ts), "%Y-%m-%d-%H%M%S", &tm_now);
    strftime(hdr_ts, sizeof(hdr_ts), "%Y-%m-%d %H:%M:%S.00 +0000", &tm_now);
    strftime(cap_ts, sizeof(cap_ts), "%Y-%m-%d %H:%M:%S.0000 +0000", &tm_now);

    char safe_proc[64];
    sanitize_name(safe_proc, sizeof(safe_proc), meta.proc_name);

    char final_name[256];
    char final_path[1024];
    snprintf(final_name, sizeof(final_name), "%s-%s.ips", safe_proc, file_ts);
    snprintf(final_path, sizeof(final_path), "%s/%s", dest_dir, final_name);
    int dirfd = rc_open_dir_nofollow(dest_dir);
    if (dirfd < 0) {
        if (!CSIsNull(sym))
            CSRelease(sym);
        free(threads);
        free(imgs);
        asi_free(&asi);
        return;
    }
    struct stat final_st;
    if (fstatat(dirfd, final_name, &final_st, AT_SYMLINK_NOFOLLOW) == 0) {
        snprintf(final_name, sizeof(final_name), "%s-%s-%d.ips", safe_proc, file_ts, meta.pid);
        snprintf(final_path, sizeof(final_path), "%s/%s", dest_dir, final_name);
    }
    char tmp_name[256];
    int fd = rc_open_temp_nofollow(dirfd, safe_proc, tmp_name, sizeof(tmp_name));
    if (fd < 0) {
        close(dirfd);
        if (!CSIsNull(sym))
            CSRelease(sym);
        free(threads);
        free(imgs);
        asi_free(&asi);
        return;
    }
    FILE *fp = fdopen(fd, "w");
    if (!fp) {
        close(fd);
        unlinkat(dirfd, tmp_name, 0);
        close(dirfd);
        if (!CSIsNull(sym))
            CSRelease(sym);
        free(threads);
        free(imgs);
        asi_free(&asi);
        return;
    }

    char incident_id[40];
    generate_incident_uuid(incident_id);

    const char *slice_uuid =
        (nimgs > 0 && imgs[0].has_uuid) ? imgs[0].uuid_str : "00000000-0000-0000-0000-000000000000";
#if defined(__aarch64__) || defined(__arm64__)
    const char *cpu_type_str = "ARM-64";
    const char *arch_str = "arm64";
#elif defined(__x86_64__)
    const char *cpu_type_str = "X86-64";
    const char *arch_str = "x86_64";
#else
    const char *cpu_type_str = "UNKNOWN";
    const char *arch_str = "unknown";
#endif

    long long uptime_sec = 0;
    struct timeval boottime;
    size_t bt_len = sizeof(boottime);
    int bt_mib[2] = {CTL_KERN, KERN_BOOTTIME};
    if (sysctl(bt_mib, 2, &boottime, &bt_len, NULL, 0) == 0 && now >= boottime.tv_sec) {
        uptime_sec = (long long)(now - boottime.tv_sec);
    }

    /* ---- LINE 1: Single-line .ips v2 Header JSON ---- */
    fputs("{\"app_name\":", fp);
    json_write_escaped(fp, meta.proc_name);
    fputs(",\"timestamp\":", fp);
    json_write_escaped(fp, hdr_ts);
    fputs(",\"app_version\":\"1.0\",\"slice_uuid\":", fp);
    json_write_escaped(fp, slice_uuid);
    fputs(",\"build_version\":\"1\",\"platform\":1,\"share_with_app_devs\":0,"
          "\"is_first_party\":0,\"bug_type\":\"309\","
          "\"os_version\":\"EdenOS 1.0 (Darwin 19.6.0)\",\"incident_id\":",
          fp);
    json_write_escaped(fp, incident_id);
    fputs(",\"name\":", fp);
    json_write_escaped(fp, meta.proc_name);
    fputs(",\"is_corpse\":1}\n", fp);

    /* ---- LINE 2+: .ips v2 Body JSON ---- */
    fputs("{\n", fp);
    fprintf(fp, "  \"uptime\": %lld,\n", uptime_sec);
    fputs("  \"procRole\": \"Unspecified\",\n", fp);
    fputs("  \"version\": 2,\n", fp);
    fprintf(fp, "  \"userID\": %u,\n", meta.has_uid ? (unsigned)meta.uid : 0u);
    fputs("  \"deployVersion\": 210,\n", fp);
    fputs("  \"modelCode\": \"EdenVM\",\n", fp);
    fprintf(fp, "  \"procStartAbsTime\": %llu,\n", (unsigned long long)meta.ru_proc_start_abstime);
    fprintf(fp, "  \"coalitionID\": %llu,\n", (unsigned long long)meta.coalition_id);
    fputs("  \"osVersion\": {\"train\": \"EdenOS 1.0\", \"build\": \"19G2021\", "
          "\"releaseType\": \"User\"},\n",
          fp);
    fputs("  \"captureTime\": ", fp);
    json_write_escaped(fp, cap_ts);
    fputs(",\n  \"incident\": ", fp);
    json_write_escaped(fp, incident_id);
    fprintf(fp, ",\n  \"pid\": %d,\n", meta.pid);
    fprintf(fp, "  \"parentPid\": %d,\n", meta.ppid);
    fputs("  \"parentProc\": ", fp);
    json_write_escaped(fp, meta.parent_proc[0] ? meta.parent_proc : "unknown");
    fputs(",\n  \"cpuType\": ", fp);
    json_write_escaped(fp, cpu_type_str);
    fputs(",\n  \"procName\": ", fp);
    json_write_escaped(fp, meta.proc_name);
    fputs(",\n  \"procPath\": ", fp);
    json_write_escaped(fp, meta.proc_path[0] ? meta.proc_path : "(unknown)");
    if (meta.has_csflags) {
        fprintf(fp, ",\n  \"procCSFlags\": %u", meta.csflags);
    }
    if (meta.has_argc) {
        fprintf(fp, ",\n  \"procArgc\": %d", meta.argc);
    }
    if (meta.has_userstack) {
        fprintf(fp, ",\n  \"userStack\": %llu", (unsigned long long)meta.userstack);
    }
    if (meta.has_starttime) {
        fprintf(fp, ",\n  \"procStartTime\": {\"sec\": %lld, \"usec\": %lld}",
                (long long)meta.start_sec, (long long)meta.start_usec);
    }
    if (meta.has_rusage) {
        fprintf(
            fp,
            ",\n  \"rusage\": {\"userTime\": %llu, \"systemTime\": %llu, \"physFootprint\": %llu}",
            (unsigned long long)meta.ru_user_time, (unsigned long long)meta.ru_system_time,
            (unsigned long long)meta.ru_phys_footprint);
    }

    /* Exception object */
    const char *etype_s = orig_exc ? exc_type_name(orig_exc) : exc_type_name(exception);
    const char *sig_s = sig_name(bsd_sig);
    char codes_str[96];
    char subtype_str[96];
    snprintf(codes_str, sizeof(codes_str), "0x%016llx, 0x%016llx", (unsigned long long)c0,
             (unsigned long long)c1);
    snprintf(subtype_str, sizeof(subtype_str), "at 0x%016llx", (unsigned long long)fault_addr);

    fputs(",\n  \"exception\": {\n", fp);
    fputs("    \"codes\": ", fp);
    json_write_escaped(fp, codes_str);
    fprintf(fp, ",\n    \"rawCodes\": [%llu, %llu],\n", (unsigned long long)c0,
            (unsigned long long)c1);
    fputs("    \"type\": ", fp);
    json_write_escaped(fp, etype_s);
    fputs(",\n    \"signal\": ", fp);
    json_write_escaped(fp, sig_s);
    fputs(",\n    \"subtype\": ", fp);
    json_write_escaped(fp, subtype_str);
    fputs("\n  }", fp);

    /* Termination object (when exit reason present) */
    if (meta.has_exit_reason) {
        fputs(",\n  \"termination\": {\n", fp);
        fprintf(fp, "    \"flags\": %llu,\n", (unsigned long long)meta.exit_flags);
        fprintf(fp, "    \"code\": %llu,\n", (unsigned long long)meta.exit_code);
        fputs("    \"namespace\": ", fp);
        json_write_escaped(fp, exit_namespace_name(meta.exit_namespace));
        fputs(",\n    \"indicator\": ", fp);
        json_write_escaped(fp, meta.exit_desc[0] ? meta.exit_desc : sig_s);
        fputs("\n  }", fp);
    }

    /* asi (Application Specific Information) */
    fputs(",\n  \"asi\": {", fp);
    if (asi.count > 0) {
        fputc('\n', fp);
        bool first_key = true;
        bool *emitted = calloc(asi.count, sizeof(bool));
        for (size_t i = 0; i < asi.count; i++) {
            if (emitted && emitted[i])
                continue;
            if (!first_key)
                fputs(",\n", fp);
            first_key = false;
            fputs("    ", fp);
            json_write_escaped(fp, asi.entries[i].image_name);
            fputs(": [", fp);
            bool first_val = true;
            for (size_t j = i; j < asi.count; j++) {
                if (strcmp(asi.entries[j].image_name, asi.entries[i].image_name) == 0) {
                    if (emitted)
                        emitted[j] = true;
                    if (!first_val)
                        fputs(", ", fp);
                    first_val = false;
                    json_write_escaped(fp, asi.entries[j].message);
                }
            }
            fputc(']', fp);
        }
        free(emitted);
        fputs("\n  }", fp);
    } else {
        fputc('}', fp);
    }

    /* asiBacktraces */
    fputs(",\n  \"asiBacktraces\": [", fp);
    for (size_t i = 0; i < asi.bt_count; i++) {
        if (i > 0)
            fputs(", ", fp);
        json_write_escaped(fp, asi.backtraces[i]);
    }
    fputc(']', fp);

    /* faultingThread & threads[] */
    fprintf(fp, ",\n  \"faultingThread\": %d,\n", faulting_idx >= 0 ? faulting_idx : 0);
    fputs("  \"threads\": [\n", fp);
    for (uint32_t t = 0; t < nthreads; t++) {
        const struct captured_thread *ct = &threads[t];
        fprintf(fp, "    {\n      \"id\": %llu,\n", (unsigned long long)ct->tid);
        if (ct->name[0]) {
            fputs("      \"name\": ", fp);
            json_write_escaped(fp, ct->name);
            fputs(",\n", fp);
        }
        fprintf(fp, "      \"triggered\": %s,\n", ct->triggered ? "true" : "false");
        fputs("      \"frames\": [\n", fp);
        for (uint32_t f = 0; f < ct->nframes; f++) {
            const struct captured_frame *fr = &ct->frames[f];
            fputs("        {", fp);
            fprintf(fp, "\"imageOffset\": %llu, \"imageIndex\": %d",
                    (unsigned long long)fr->image_offset, (int)fr->image_index);
            if (fr->symbol[0]) {
                fputs(", \"symbol\": ", fp);
                json_write_escaped(fp, fr->symbol);
                fprintf(fp, ", \"symbolLocation\": %llu", (unsigned long long)fr->symbol_location);
            }
            if (fr->source_file[0]) {
                fputs(", \"sourceFile\": ", fp);
                json_write_escaped(fp, fr->source_file);
                fprintf(fp, ", \"sourceLine\": %u", fr->source_line);
            }
            fprintf(fp, "}%s\n", (f + 1 < ct->nframes) ? "," : "");
        }
        fputs("      ]", fp);
        if (ct->triggered && ct->have_ts) {
            write_thread_state_json(fp, ct);
        }
        fprintf(fp, "\n    }%s\n", (t + 1 < nthreads) ? "," : "");
    }
    fputs("  ],\n", fp);

    /* usedImages[] */
    fputs("  \"usedImages\": [\n", fp);
    for (size_t i = 0; i < nimgs; i++) {
        const struct loaded_image *img = &imgs[i];
        fputs("    {\n", fp);
        fputs("      \"source\": \"P\",\n", fp);
        fputs("      \"arch\": ", fp);
        json_write_escaped(fp, arch_str);
        fprintf(fp, ",\n      \"base\": %llu,\n", (unsigned long long)img->load_addr);
        fprintf(fp, "      \"size\": %llu,\n", (unsigned long long)img->text_vmsize);
        fputs("      \"uuid\": ", fp);
        json_write_escaped(fp,
                           img->has_uuid ? img->uuid_str : "00000000-0000-0000-0000-000000000000");
        fputs(",\n      \"path\": ", fp);
        json_write_escaped(fp, img->path[0] ? img->path : "(unknown)");
        fputs(",\n      \"name\": ", fp);
        json_write_escaped(fp, img->name);
        fprintf(fp, "\n    }%s\n", (i + 1 < nimgs) ? "," : "");
    }
    fputs("  ]\n", fp);
    fputs("}\n", fp);

    fflush(fp);
    fsync(fileno(fp));
    if (rc_finalize_report_fd(fileno(fp), chown_user, meta.uid, target_gid) != 0) {
        fclose(fp);
        (void)unlinkat(dirfd, tmp_name, 0);
        close(dirfd);
        if (!CSIsNull(sym))
            CSRelease(sym);
        free(threads);
        free(imgs);
        asi_free(&asi);
        return;
    }
    fclose(fp);

    if (rc_commit_report_at(dirfd, tmp_name, final_name) != 0) {
        (void)unlinkat(dirfd, tmp_name, 0);
    } else {
        enforce_retention_cap(dest_dir, safe_proc);
        fprintf(stderr, "ReportCrash: wrote %s (pid=%d sig=%s threads=%u images=%zu)\n", final_path,
                meta.pid, sig_s, nthreads, nimgs);
        fflush(stderr);
        RC_LOG_FAULT("Saved crash report for %s[%d] (%s) to %s", meta.proc_name, meta.pid, sig_s,
                     final_path);
    }
    close(dirfd);

    if (!CSIsNull(sym))
        CSRelease(sym);
    free(threads);
    free(imgs);
    asi_free(&asi);
}

int main(void) {
    g_oslog = os_log_create("com.apple.ReportCrash", "crash");
    signal(SIGPIPE, SIG_IGN);
    (void)ensure_dir_mode(SYSTEM_CRASH_DIR, 0755);

    mach_port_t exc_port = MACH_PORT_NULL;
    kern_return_t kr = mach_port_allocate(mach_task_self(), MACH_PORT_RIGHT_RECEIVE, &exc_port);
    if (kr != KERN_SUCCESS) {
        fprintf(stderr, "ReportCrash: mach_port_allocate failed: %d\n", kr);
        RC_LOG_ERROR("mach_port_allocate failed kr=%d", (int)kr);
        return 1;
    }

    kr = mach_port_insert_right(mach_task_self(), exc_port, exc_port, MACH_MSG_TYPE_MAKE_SEND);
    if (kr != KERN_SUCCESS) {
        fprintf(stderr, "ReportCrash: mach_port_insert_right failed: %d\n", kr);
        RC_LOG_ERROR("mach_port_insert_right failed kr=%d", (int)kr);
        return 1;
    }

    /* Strictly register on HOST_EXC_PORTS (EXC_MASK_CORPSE_NOTIFY) so task-level
     * handlers like Crashpad/Breakpad always run first. */
    host_priv_t host = mach_host_self();
    kr = host_set_exception_ports(host, EXC_MASK_CORPSE_NOTIFY, exc_port,
                                  (exception_behavior_t)(EXCEPTION_DEFAULT | MACH_EXCEPTION_CODES),
                                  THREAD_STATE_NONE);
    if (kr != KERN_SUCCESS) {
        fprintf(stderr,
                "ReportCrash: host_set_exception_ports(EXC_MASK_CORPSE_NOTIFY) failed: %d\n", kr);
        RC_LOG_ERROR("host_set_exception_ports(EXC_MASK_CORPSE_NOTIFY) failed kr=%d", (int)kr);
        return 1;
    }

    mach_port_t svc_port = MACH_PORT_NULL;
    kern_return_t bkr = bootstrap_check_in(bootstrap_port, RC_BOOTSTRAP_SERVICE_NAME, &svc_port);
    bool have_svc_port = (bkr == KERN_SUCCESS && MACH_PORT_VALID(svc_port));
    if (have_svc_port) {
        fprintf(stderr, "ReportCrash: checked in Mach service %s (pid=%d)\n",
                RC_BOOTSTRAP_SERVICE_NAME, getpid());
    } else {
        svc_port = MACH_PORT_NULL;
        fprintf(stderr,
                "ReportCrash: bootstrap_check_in(%s) unavailable (kr=%d); "
                "continuing in host-only mode\n",
                RC_BOOTSTRAP_SERVICE_NAME, (int)bkr);
        RC_LOG("bootstrap_check_in(%s) unavailable kr=%d; host-only mode",
               RC_BOOTSTRAP_SERVICE_NAME, (int)bkr);
    }

    mach_port_t port_set = MACH_PORT_NULL;
    kr = mach_port_allocate(mach_task_self(), MACH_PORT_RIGHT_PORT_SET, &port_set);
    if (kr != KERN_SUCCESS) {
        fprintf(stderr, "ReportCrash: mach_port_allocate(PORT_SET) failed: %d\n", kr);
        RC_LOG_ERROR("mach_port_allocate(PORT_SET) failed kr=%d", (int)kr);
        return 1;
    }

    kr = mach_port_move_member(mach_task_self(), exc_port, port_set);
    if (kr != KERN_SUCCESS) {
        fprintf(stderr, "ReportCrash: mach_port_move_member(exc_port) failed: %d\n", kr);
        RC_LOG_ERROR("mach_port_move_member(exc_port) failed kr=%d", (int)kr);
        return 1;
    }

    if (have_svc_port) {
        kr = mach_port_move_member(mach_task_self(), svc_port, port_set);
        if (kr != KERN_SUCCESS) {
            fprintf(stderr, "ReportCrash: mach_port_move_member(svc_port) failed: %d\n", kr);
            RC_LOG_ERROR("mach_port_move_member(svc_port) failed kr=%d", (int)kr);
            have_svc_port = false;
        }
    }

    fprintf(stderr, "ReportCrash: registered host EXC_MASK_CORPSE_NOTIFY handler%s (pid=%d)\n",
            have_svc_port ? " + Mach service com.apple.ReportCrash" : "", getpid());
    fflush(stderr);
    {
        char ready_msg[256];
        snprintf(ready_msg, sizeof(ready_msg),
                 "ReportCrash ready host EXC_MASK_CORPSE_NOTIFY%s pid=%d",
                 have_svc_port ? " + Mach service com.apple.ReportCrash" : "", (int)getpid());
        rc_emit_ready_oslog(ready_msg);
    }

    for (;;) {
        union {
            mach_msg_header_t hdr;
            uint8_t raw[RC_MACH_EXC_RCV_BUF_SIZE];
        } rcv_buf;
        rc_mach_rcv_result_t rcv;
        kr = rc_mach_rcv_port_set_msg(port_set, &rcv_buf.hdr, sizeof(rcv_buf), NULL, &rcv);
        if (kr != KERN_SUCCESS) {
            if (rcv.large_rcv_failed) {
                fprintf(stderr, "ReportCrash: large mach_msg receive failed (size=%zu kr=%d)\n",
                        rcv.large_rcv_size, (int)kr);
                RC_LOG_ERROR("large mach_msg receive failed size=%zu kr=%d", rcv.large_rcv_size,
                             (int)kr);
            } else if (rcv.drained_oversized) {
                fprintf(stderr,
                        "ReportCrash: drained oversized mach_msg (reported=%u drain_kr=%d)\n",
                        (unsigned)rcv.reported_size, (int)rcv.drain_kr);
                RC_LOG_ERROR("drained oversized mach_msg reported=%u drain_kr=%d",
                             (unsigned)rcv.reported_size, (int)rcv.drain_kr);
            } else {
                fprintf(stderr, "ReportCrash: mach_msg receive error: %d\n", kr);
                RC_LOG_ERROR("mach_msg receive error kr=%d", (int)kr);
            }
            continue;
        }

        mach_msg_header_t *msg_hdr = rcv.msg_hdr;
        rc_mach_exc_parsed_t parsed;
        bool ok = rc_mach_parse_exc_msg(rcv.msg_buf, rcv.msg_buf_cap, &parsed);
        kern_return_t rep_code = ok ? KERN_SUCCESS : MIG_BAD_ID;

        if (ok && parsed.has_ports && MACH_PORT_VALID(parsed.task_port)) {
            int64_t c0 = (parsed.code_count >= 1u) ? parsed.code[0] : 0;
            int64_t c1 = (parsed.code_count >= 2u) ? parsed.code[1] : 0;
            write_crash_report(parsed.task_port, parsed.thread_port, parsed.exception, c0, c1);
        }

        /* Send MIG reply (id + 100) so kernel or Crashpad completes exception handoff */
        bool reply_sent = false;
        if (parsed.remote_port != MACH_PORT_NULL) {
            union {
                mach_msg_header_t hdr;
                uint8_t raw[RC_MACH_EXC_RCV_BUF_SIZE];
            } rep_buf;
            mach_msg_size_t rep_size = 0;
            if (rc_mach_build_exc_reply(&parsed, rep_code, rep_buf.raw, sizeof(rep_buf),
                                        &rep_size)) {
                kern_return_t skr = mach_msg(&rep_buf.hdr, MACH_SEND_MSG, rep_size, 0,
                                             MACH_PORT_NULL, MACH_MSG_TIMEOUT_NONE, MACH_PORT_NULL);
                if (skr == KERN_SUCCESS) {
                    reply_sent = true;
                }
            }
        }

        if (!ok) {
            /* Destroy any descriptors (ports/OOL) and unsent reply right on malformed
             * or unhandled messages so 0 rights are leaked. */
            if (reply_sent) {
                msg_hdr->msgh_remote_port = MACH_PORT_NULL;
            }
            mach_msg_destroy(msg_hdr);
        } else {
            /* Release received task/thread send rights so kernel reaps corpses cleanly */
            if (parsed.has_ports && MACH_PORT_VALID(parsed.thread_port)) {
                (void)mach_port_deallocate(mach_task_self(), parsed.thread_port);
            }
            if (parsed.has_ports && MACH_PORT_VALID(parsed.task_port)) {
                (void)mach_port_deallocate(mach_task_self(), parsed.task_port);
            }
            if (!reply_sent && MACH_PORT_VALID(msg_hdr->msgh_remote_port)) {
                (void)mach_port_deallocate(mach_task_self(), msg_hdr->msgh_remote_port);
            }
        }

        rc_mach_rcv_result_cleanup(&rcv);
    }
}
