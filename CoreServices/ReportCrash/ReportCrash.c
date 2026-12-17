/* SPDX-License-Identifier: MPL-2.0
 *
 * ReportCrash: Lightweight EdenOS crash-report daemon.
 * Registers a host exception port for EXC_MASK_CORPSE_NOTIFY, extracts
 * kcdata crash info, ARM64 register state, faulting address, signal, loaded
 * Mach-O binary images, and frame-pointer backtrace, and atomically writes
 * /Library/Logs/DiagnosticReports/<proc>-<ts>-<pid>.crash.
 */

#include <errno.h>
#include <fcntl.h>
#include <sys/proc_info.h>
#include <mach-o/dyld_images.h>

extern int proc_pidpath(int pid, void *buffer, uint32_t buffersize);
#include <mach/exc.h>
#include <mach/exception_types.h>
#include <mach/kern_return.h>
#include <mach/mach.h>
#include <mach/mach_vm.h>
#include <mach/thread_status.h>
#include <kern/kcdata.h>
#include <pthread.h>
#include <signal.h>
#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <time.h>
#include <unistd.h>

/* Structured unified logging (libsystem_trace -> /var/run/logd.sock) */
typedef struct os_log_s *eden_os_log_t;
extern eden_os_log_t os_log_create(const char *subsystem, const char *category);
extern void _os_log_internal(void *dso, eden_os_log_t log, uint8_t type, const char *fmt, ...);
extern void _os_log_info(void *dso, eden_os_log_t log, const char *fmt, ...);
extern void _os_log_error(void *dso, eden_os_log_t log, const char *fmt, ...);
#define RC_LOG(fmt, ...)       _os_log_internal(NULL, g_oslog, 0x00, (fmt), ##__VA_ARGS__)
#define RC_LOG_INFO(fmt, ...)  _os_log_info(NULL, g_oslog, (fmt), ##__VA_ARGS__)
#define RC_LOG_ERROR(fmt, ...) _os_log_error(NULL, g_oslog, (fmt), ##__VA_ARGS__)

static eden_os_log_t g_oslog = NULL;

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

extern kern_return_t task_map_corpse_info_64(
    task_t task,
    task_t corspe_task,
    mach_vm_address_t *kcd_addr_begin,
    mach_vm_size_t *kcd_size);

#define CRASH_DIR "/Library/Logs/DiagnosticReports"
#define MAX_IMAGES 96
#define MAX_FRAMES 32

/* MIG request layout for mach_exception_raise (msgh_id = 2405) */
#pragma pack(push, 4)
struct mach_exc_raise_req {
    mach_msg_header_t Head;
    mach_msg_body_t msgh_body;
    mach_msg_port_descriptor_t thread;
    mach_msg_port_descriptor_t task;
    NDR_record_t NDR;
    exception_type_t exception;
    mach_msg_type_number_t codeCnt;
    int64_t code[2];
    mach_msg_trailer_t trailer;
};

struct mach_exc_raise_reply {
    mach_msg_header_t Head;
    NDR_record_t NDR;
    kern_return_t RetCode;
};
#pragma pack(pop)

struct loaded_image {
    uint64_t load_addr;
    char path[512];
};

struct crash_meta {
    int32_t pid;
    uint64_t crashed_tid;
    uint64_t exc_code0;
    uint64_t exc_code1;
    bool has_exc_codes;
    char proc_name[128];
    char proc_path[1024];
};

static const char *
exc_type_name(int etype)
{
    switch (etype) {
    case EXC_BAD_ACCESS:       return "EXC_BAD_ACCESS";
    case EXC_BAD_INSTRUCTION:  return "EXC_BAD_INSTRUCTION";
    case EXC_ARITHMETIC:       return "EXC_ARITHMETIC";
    case EXC_EMULATION:        return "EXC_EMULATION";
    case EXC_SOFTWARE:         return "EXC_SOFTWARE";
    case EXC_BREAKPOINT:       return "EXC_BREAKPOINT";
    case EXC_SYSCALL:          return "EXC_SYSCALL";
    case EXC_MACH_SYSCALL:     return "EXC_MACH_SYSCALL";
    case EXC_CRASH:            return "EXC_CRASH";
    case EXC_RESOURCE:         return "EXC_RESOURCE";
    case EXC_GUARD:            return "EXC_GUARD";
    case EXC_CORPSE_NOTIFY:    return "EXC_CORPSE_NOTIFY";
    default:                   return "EXC_UNKNOWN";
    }
}

static const char *
sig_name(int sig)
{
    switch (sig) {
    case SIGILL:  return "SIGILL";
    case SIGTRAP: return "SIGTRAP";
    case SIGABRT: return "SIGABRT";
    case SIGEMT:  return "SIGEMT";
    case SIGFPE:  return "SIGFPE";
    case SIGBUS:  return "SIGBUS";
    case SIGSEGV: return "SIGSEGV";
    case SIGSYS:  return "SIGSYS";
    case SIGKILL: return "SIGKILL";
    default:      return "UNKNOWN";
    }
}

static void
ensure_dir(const char *path)
{
    char tmp[512];
    size_t len = strlen(path);
    if (len == 0 || len >= sizeof(tmp)) return;
    memcpy(tmp, path, len + 1);
    for (size_t i = 1; i < len; i++) {
        if (tmp[i] == '/') {
            tmp[i] = '\0';
            (void)mkdir(tmp, 0755);
            tmp[i] = '/';
        }
    }
    (void)mkdir(tmp, 0755);
}

static void
sanitize_name(char *dst, size_t dstsz, const char *src)
{
    size_t j = 0;
    if (!src || !src[0]) {
        snprintf(dst, dstsz, "unknown");
        return;
    }
    const char *base = strrchr(src, '/');
    if (base && base[1]) src = base + 1;
    for (size_t i = 0; src[i] != '\0' && j + 1 < dstsz; i++) {
        unsigned char c = (unsigned char)src[i];
        if ((c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') ||
            (c >= '0' && c <= '9') || c == '-' || c == '_' || c == '.') {
            dst[j++] = (char)c;
        } else {
            dst[j++] = '_';
        }
    }
    dst[j] = '\0';
    if (j == 0) snprintf(dst, dstsz, "unknown");
}

static void
parse_kcdata(task_t task_port, struct crash_meta *meta)
{
    mach_vm_address_t kcd_addr = 0;
    mach_vm_size_t kcd_size = 0;

    kern_return_t kr = task_map_corpse_info_64(mach_task_self(), task_port, &kcd_addr, &kcd_size);
    if (kr != KERN_SUCCESS || kcd_addr == 0 || kcd_size < sizeof(struct kcdata_item)) {
        return;
    }

    const uint8_t *cur = (const uint8_t *)(uintptr_t)kcd_addr;
    const uint8_t *end = cur + (size_t)kcd_size;

    while (cur + sizeof(struct kcdata_item) <= end) {
        const struct kcdata_item *item = (const struct kcdata_item *)cur;
        const uint8_t *data = cur + sizeof(struct kcdata_item);
        if (data + item->size > end) break;

        if (item->type == KCDATA_TYPE_BUFFER_END) {
            break;
        }
        if (item->type == TASK_CRASHINFO_PID && item->size >= sizeof(int32_t)) {
            memcpy(&meta->pid, data, sizeof(int32_t));
        } else if (item->type == TASK_CRASHINFO_PROC_NAME && item->size > 0) {
            size_t n = item->size < sizeof(meta->proc_name) - 1 ? item->size : sizeof(meta->proc_name) - 1;
            memcpy(meta->proc_name, data, n);
            meta->proc_name[n] = '\0';
        } else if (item->type == TASK_CRASHINFO_PROC_PATH && item->size > 0) {
            size_t n = item->size < sizeof(meta->proc_path) - 1 ? item->size : sizeof(meta->proc_path) - 1;
            memcpy(meta->proc_path, data, n);
            meta->proc_path[n] = '\0';
        } else if (item->type == TASK_CRASHINFO_CRASHED_THREADID && item->size >= sizeof(uint64_t)) {
            memcpy(&meta->crashed_tid, data, sizeof(uint64_t));
        } else if (item->type == TASK_CRASHINFO_EXCEPTION_CODES && item->size >= 2 * sizeof(uint64_t)) {
            uint64_t codes[2] = {0, 0};
            memcpy(codes, data, sizeof(codes));
            meta->exc_code0 = codes[0];
            meta->exc_code1 = codes[1];
            meta->has_exc_codes = true;
        }

        cur = data + item->size;
    }

    (void)mach_vm_deallocate(mach_task_self(), kcd_addr, kcd_size);
}

static size_t
read_loaded_images(task_t task_port, struct loaded_image *imgs, size_t max_imgs)
{
    struct task_dyld_info dyld_info;
    mach_msg_type_number_t cnt = TASK_DYLD_INFO_COUNT;
    if (task_info(task_port, TASK_DYLD_INFO, (task_info_t)&dyld_info, &cnt) != KERN_SUCCESS ||
        dyld_info.all_image_info_addr == 0) {
        return 0;
    }

    struct dyld_all_image_infos aii;
    memset(&aii, 0, sizeof(aii));
    mach_vm_size_t out_sz = 0;
    if (mach_vm_read_overwrite(task_port, dyld_info.all_image_info_addr,
            sizeof(aii), (mach_vm_address_t)(uintptr_t)&aii, &out_sz) != KERN_SUCCESS) {
        return 0;
    }

    uint32_t n = aii.infoArrayCount;
    if (n == 0 || aii.infoArray == NULL) return 0;
    if (n > max_imgs) n = (uint32_t)max_imgs;

    struct dyld_image_info *arr = calloc(n, sizeof(*arr));
    if (!arr) return 0;

    size_t got = 0;
    if (mach_vm_read_overwrite(task_port, (mach_vm_address_t)(uintptr_t)aii.infoArray,
            n * sizeof(*arr), (mach_vm_address_t)(uintptr_t)arr, &out_sz) == KERN_SUCCESS) {
        for (uint32_t i = 0; i < n; i++) {
            imgs[got].load_addr = (uint64_t)(uintptr_t)arr[i].imageLoadAddress;
            imgs[got].path[0] = '\0';
            if (arr[i].imageFilePath != NULL) {
                mach_vm_size_t psz = 0;
                if (mach_vm_read_overwrite(task_port,
                        (mach_vm_address_t)(uintptr_t)arr[i].imageFilePath,
                        sizeof(imgs[got].path) - 1,
                        (mach_vm_address_t)(uintptr_t)imgs[got].path, &psz) == KERN_SUCCESS) {
                    imgs[got].path[sizeof(imgs[got].path) - 1] = '\0';
                }
            }
            if (imgs[got].load_addr != 0) {
                got++;
            }
        }
    }
    free(arr);
    return got;
}

static void
format_addr_with_image(uint64_t addr, const struct loaded_image *imgs, size_t nimgs,
                       char *out, size_t outsz)
{
    const struct loaded_image *best = NULL;
    uint64_t best_off = UINT64_MAX;
    for (size_t i = 0; i < nimgs; i++) {
        if (addr >= imgs[i].load_addr) {
            uint64_t off = addr - imgs[i].load_addr;
            if (off < best_off && off < (64ULL << 20)) {
                best_off = off;
                best = &imgs[i];
            }
        }
    }
    if (best) {
        const char *base = strrchr(best->path, '/');
        base = (base && base[1]) ? (base + 1) : (best->path[0] ? best->path : "unknown");
        snprintf(out, outsz, "%s + 0x%llx", base, (unsigned long long)best_off);
    } else {
        snprintf(out, outsz, "0x%016llx", (unsigned long long)addr);
    }
}

static void
write_crash_report(task_t task_port, thread_t thread_port,
                   exception_type_t exception, int64_t code0, int64_t code1)
{
    struct crash_meta meta;
    memset(&meta, 0, sizeof(meta));
    meta.pid = -1;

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
    if (meta.proc_name[0] == '\0' && meta.proc_path[0] != '\0') {
        const char *b = strrchr(meta.proc_path, '/');
        snprintf(meta.proc_name, sizeof(meta.proc_name), "%s", (b && b[1]) ? (b + 1) : meta.proc_path);
    }
    if (meta.proc_name[0] == '\0') {
        snprintf(meta.proc_name, sizeof(meta.proc_name), "pid_%d", meta.pid);
    }

    uint64_t c0 = meta.has_exc_codes ? meta.exc_code0 : (uint64_t)code0;
    uint64_t c1 = meta.has_exc_codes ? meta.exc_code1 : (uint64_t)code1;
    int orig_exc = (int)((c0 >> 20) & 0x0f);
    int bsd_sig = (int)((c0 >> 24) & 0xff);

#if defined(__aarch64__) || defined(__arm64__)
    arm_thread_state64_t ts;
    memset(&ts, 0, sizeof(ts));
    mach_msg_type_number_t ts_cnt = ARM_THREAD_STATE64_COUNT;
    bool have_ts = (thread_get_state(thread_port, ARM_THREAD_STATE64,
        (thread_state_t)&ts, &ts_cnt) == KERN_SUCCESS);

    arm_exception_state64_t es;
    memset(&es, 0, sizeof(es));
    mach_msg_type_number_t es_cnt = ARM_EXCEPTION_STATE64_COUNT;
    bool have_es = (thread_get_state(thread_port, ARM_EXCEPTION_STATE64,
        (thread_state_t)&es, &es_cnt) == KERN_SUCCESS);
    uint64_t fault_addr = (c1 != 0) ? c1 : (have_es ? es.__far : 0);
#elif defined(__x86_64__)
    x86_thread_state64_t ts;
    memset(&ts, 0, sizeof(ts));
    mach_msg_type_number_t ts_cnt = x86_THREAD_STATE64_COUNT;
    bool have_ts = (thread_get_state(thread_port, x86_THREAD_STATE64,
        (thread_state_t)&ts, &ts_cnt) == KERN_SUCCESS);

    x86_exception_state64_t es;
    memset(&es, 0, sizeof(es));
    mach_msg_type_number_t es_cnt = x86_EXCEPTION_STATE64_COUNT;
    bool have_es = (thread_get_state(thread_port, x86_EXCEPTION_STATE64,
        (thread_state_t)&es, &es_cnt) == KERN_SUCCESS);
    uint64_t fault_addr = (c1 != 0) ? c1 : (have_es ? es.__faultvaddr : 0);
#else
    bool have_ts = false;
    bool have_es = false;
    uint64_t fault_addr = c1;
#endif

    struct loaded_image *imgs = calloc(MAX_IMAGES, sizeof(*imgs));
    size_t nimgs = imgs ? read_loaded_images(task_port, imgs, MAX_IMAGES) : 0;

    if (bsd_sig == 0 && orig_exc == EXC_BAD_ACCESS) bsd_sig = SIGSEGV;
    if (bsd_sig == 0 && orig_exc == EXC_BAD_INSTRUCTION) bsd_sig = SIGILL;
    if (bsd_sig == 0 && orig_exc == EXC_ARITHMETIC) bsd_sig = SIGFPE;
    if (bsd_sig == 0 && orig_exc == EXC_BREAKPOINT) bsd_sig = SIGTRAP;

    ensure_dir(CRASH_DIR);

    time_t now = time(NULL);
    struct tm tm_now;
    localtime_r(&now, &tm_now);
    char ts_str[32];
    strftime(ts_str, sizeof(ts_str), "%Y-%m-%d-%H%M%S", &tm_now);

    char safe_proc[64];
    sanitize_name(safe_proc, sizeof(safe_proc), meta.proc_name);

    char final_path[512];
    char tmp_path[528];
    snprintf(final_path, sizeof(final_path), "%s/%s-%s-%d.crash",
             CRASH_DIR, safe_proc, ts_str, meta.pid);
    snprintf(tmp_path, sizeof(tmp_path), "%s.tmp", final_path);

    int fd = open(tmp_path, O_WRONLY | O_CREAT | O_TRUNC, 0644);
    if (fd < 0) {
        free(imgs);
        return;
    }
    FILE *fp = fdopen(fd, "w");
    if (!fp) {
        close(fd);
        unlink(tmp_path);
        free(imgs);
        return;
    }

    fprintf(fp, "Process:               %s [%d]\n", meta.proc_name, meta.pid);
    fprintf(fp, "Path:                  %s\n", meta.proc_path[0] ? meta.proc_path : "(unknown)");
    fprintf(fp, "Date/Time:             %s\n", ts_str);
#if defined(__aarch64__) || defined(__arm64__)
    fprintf(fp, "OS Version:            EdenOS (ARM64)\n\n");
#elif defined(__x86_64__)
    fprintf(fp, "OS Version:            EdenOS (x86_64)\n\n");
#else
    fprintf(fp, "OS Version:            EdenOS\n\n");
#endif

    fprintf(fp, "Exception Type:        %s (%s)\n",
            orig_exc ? exc_type_name(orig_exc) : exc_type_name(exception),
            sig_name(bsd_sig));
    fprintf(fp, "Exception Codes:       0x%016llx, 0x%016llx\n",
            (unsigned long long)c0, (unsigned long long)c1);
    fprintf(fp, "Termination Signal:    %s (%d)\n", sig_name(bsd_sig), bsd_sig);
    fprintf(fp, "Faulting Address:      0x%016llx\n", (unsigned long long)fault_addr);
#if defined(__aarch64__) || defined(__arm64__)
    if (have_es) {
        fprintf(fp, "ARM64 Exception State: ESR=0x%08x FAR=0x%016llx EXC=0x%08x\n",
                es.__esr, (unsigned long long)es.__far, es.__exception);
    }
#elif defined(__x86_64__)
    if (have_es) {
        fprintf(fp, "x86_64 Exception State: trapno=0x%04x err=0x%08x faultvaddr=0x%016llx\n",
                (unsigned)es.__trapno, (unsigned)es.__err, (unsigned long long)es.__faultvaddr);
    }
#endif
    fprintf(fp, "\n");

#if defined(__aarch64__) || defined(__arm64__)
    if (have_ts) {
        fprintf(fp, "Thread 0 Crashed (tid=0x%llx):\n", (unsigned long long)meta.crashed_tid);
        uint64_t frames[MAX_FRAMES];
        size_t nframes = 0;
        if (ts.__pc != 0) frames[nframes++] = ts.__pc;
        if (ts.__lr != 0 && ts.__lr != ts.__pc && nframes < MAX_FRAMES) {
            frames[nframes++] = ts.__lr;
        }
        uint64_t fp_addr = ts.__fp;
        for (size_t i = 0; i < MAX_FRAMES && nframes < MAX_FRAMES && fp_addr != 0 && (fp_addr & 7ULL) == 0; i++) {
            uint64_t pair[2] = {0, 0};
            mach_vm_size_t got = 0;
            if (mach_vm_read_overwrite(task_port, fp_addr, sizeof(pair),
                    (mach_vm_address_t)(uintptr_t)pair, &got) != KERN_SUCCESS ||
                got != sizeof(pair)) {
                break;
            }
            if (pair[1] != 0) {
                frames[nframes++] = pair[1];
            }
            if (pair[0] <= fp_addr) break;
            fp_addr = pair[0];
        }
        for (size_t i = 0; i < nframes; i++) {
            char sym[256];
            format_addr_with_image(frames[i], imgs, nimgs, sym, sizeof(sym));
            fprintf(fp, "%-3zu 0x%016llx  %s\n", i, (unsigned long long)frames[i], sym);
        }
        fprintf(fp, "\nThread 0 crashed with ARM Thread State (64-bit):\n");
        for (int r = 0; r < 28; r += 4) {
            fprintf(fp, "   x%-2d: 0x%016llx   x%-2d: 0x%016llx   x%-2d: 0x%016llx   x%-2d: 0x%016llx\n",
                    r, (unsigned long long)ts.__x[r],
                    r + 1, (unsigned long long)ts.__x[r + 1],
                    r + 2, (unsigned long long)ts.__x[r + 2],
                    r + 3, (unsigned long long)ts.__x[r + 3]);
        }
        fprintf(fp, "   x28: 0x%016llx    fp: 0x%016llx    lr: 0x%016llx    sp: 0x%016llx\n",
                (unsigned long long)ts.__x[28], (unsigned long long)ts.__fp,
                (unsigned long long)ts.__lr, (unsigned long long)ts.__sp);
        fprintf(fp, "    pc: 0x%016llx  cpsr: 0x%08x\n\n",
                (unsigned long long)ts.__pc, ts.__cpsr);
    }
#elif defined(__x86_64__)
    if (have_ts) {
        fprintf(fp, "Thread 0 Crashed (tid=0x%llx):\n", (unsigned long long)meta.crashed_tid);
        uint64_t frames[MAX_FRAMES];
        size_t nframes = 0;
        if (ts.__rip != 0) frames[nframes++] = ts.__rip;
        uint64_t fp_addr = ts.__rbp;
        for (size_t i = 0; i < MAX_FRAMES && nframes < MAX_FRAMES && fp_addr != 0 && (fp_addr & 7ULL) == 0; i++) {
            uint64_t pair[2] = {0, 0};
            mach_vm_size_t got = 0;
            if (mach_vm_read_overwrite(task_port, fp_addr, sizeof(pair),
                    (mach_vm_address_t)(uintptr_t)pair, &got) != KERN_SUCCESS ||
                got != sizeof(pair)) {
                break;
            }
            if (pair[1] != 0) {
                frames[nframes++] = pair[1];
            }
            if (pair[0] <= fp_addr) break;
            fp_addr = pair[0];
        }
        for (size_t i = 0; i < nframes; i++) {
            char sym[256];
            format_addr_with_image(frames[i], imgs, nimgs, sym, sizeof(sym));
            fprintf(fp, "%-3zu 0x%016llx  %s\n", i, (unsigned long long)frames[i], sym);
        }
        fprintf(fp, "\nThread 0 crashed with X86 Thread State (64-bit):\n");
        fprintf(fp, "   rax: 0x%016llx   rbx: 0x%016llx   rcx: 0x%016llx   rdx: 0x%016llx\n",
                (unsigned long long)ts.__rax, (unsigned long long)ts.__rbx,
                (unsigned long long)ts.__rcx, (unsigned long long)ts.__rdx);
        fprintf(fp, "   rdi: 0x%016llx   rsi: 0x%016llx   rbp: 0x%016llx   rsp: 0x%016llx\n",
                (unsigned long long)ts.__rdi, (unsigned long long)ts.__rsi,
                (unsigned long long)ts.__rbp, (unsigned long long)ts.__rsp);
        fprintf(fp, "    r8: 0x%016llx    r9: 0x%016llx   r10: 0x%016llx   r11: 0x%016llx\n",
                (unsigned long long)ts.__r8, (unsigned long long)ts.__r9,
                (unsigned long long)ts.__r10, (unsigned long long)ts.__r11);
        fprintf(fp, "   r12: 0x%016llx   r13: 0x%016llx   r14: 0x%016llx   r15: 0x%016llx\n",
                (unsigned long long)ts.__r12, (unsigned long long)ts.__r13,
                (unsigned long long)ts.__r14, (unsigned long long)ts.__r15);
        fprintf(fp, "   rip: 0x%016llx   rfl: 0x%016llx    cs: 0x%016llx    fs: 0x%016llx\n",
                (unsigned long long)ts.__rip, (unsigned long long)ts.__rflags,
                (unsigned long long)ts.__cs, (unsigned long long)ts.__fs);
        fprintf(fp, "    gs: 0x%016llx\n\n", (unsigned long long)ts.__gs);
    }
#endif

    if (nimgs > 0) {
        fprintf(fp, "Binary Images:\n");
        for (size_t i = 0; i < nimgs; i++) {
            fprintf(fp, "    0x%016llx  %s\n",
                    (unsigned long long)imgs[i].load_addr,
                    imgs[i].path[0] ? imgs[i].path : "(unknown)");
        }
    }

    fflush(fp);
    fsync(fileno(fp));
    fclose(fp);
    (void)chmod(tmp_path, 0644);
    (void)rename(tmp_path, final_path);

    fprintf(stderr, "ReportCrash: wrote %s (pid=%d sig=%s far=0x%llx)\n",
            final_path, meta.pid, sig_name(bsd_sig), (unsigned long long)fault_addr);
    fflush(stderr);
    RC_LOG_ERROR("crash report written path=%s proc=%s pid=%d sig=%s far=0x%llx",
                 final_path, meta.proc_name, meta.pid, sig_name(bsd_sig),
                 (unsigned long long)fault_addr);

    free(imgs);
}

int
main(void)
{
    g_oslog = os_log_create("com.apple.ReportCrash", "crash");
    signal(SIGPIPE, SIG_IGN);
    ensure_dir(CRASH_DIR);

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

    host_priv_t host = mach_host_self();
    kr = host_set_exception_ports(host, EXC_MASK_CORPSE_NOTIFY, exc_port,
        (exception_behavior_t)(EXCEPTION_DEFAULT | MACH_EXCEPTION_CODES),
        THREAD_STATE_NONE);
    if (kr != KERN_SUCCESS) {
        fprintf(stderr, "ReportCrash: host_set_exception_ports(EXC_MASK_CORPSE_NOTIFY) failed: %d\n", kr);
        RC_LOG_ERROR("host_set_exception_ports(EXC_MASK_CORPSE_NOTIFY) failed kr=%d", (int)kr);
        return 1;
    }

    fprintf(stderr, "ReportCrash: registered host EXC_MASK_CORPSE_NOTIFY handler (pid=%d)\n", getpid());
    fflush(stderr);
    {
        char ready_msg[192];
        snprintf(ready_msg, sizeof(ready_msg),
                 "ReportCrash ready host EXC_MASK_CORPSE_NOTIFY handler pid=%d",
                 (int)getpid());
        rc_emit_ready_oslog(ready_msg);
    }

    for (;;) {
        struct mach_exc_raise_req req;
        memset(&req, 0, sizeof(req));
        req.Head.msgh_size = sizeof(req);
        req.Head.msgh_local_port = exc_port;

        kr = mach_msg(&req.Head, MACH_RCV_MSG | MACH_RCV_LARGE,
                      0, sizeof(req), exc_port,
                      MACH_MSG_TIMEOUT_NONE, MACH_PORT_NULL);
        if (kr != KERN_SUCCESS) {
            fprintf(stderr, "ReportCrash: mach_msg receive error: %d\n", kr);
            RC_LOG_ERROR("mach_msg receive error kr=%d", (int)kr);
            continue;
        }

        mach_port_t thread_port = req.thread.name;
        mach_port_t task_port = req.task.name;

        if (req.Head.msgh_id == 2405) {
            int64_t c0 = (req.codeCnt >= 1) ? req.code[0] : 0;
            int64_t c1 = (req.codeCnt >= 2) ? req.code[1] : 0;
            write_crash_report(task_port, thread_port, req.exception, c0, c1);
        }

        /* Send MIG reply (id + 100) so kernel completes exception_triage_thread */
        if (req.Head.msgh_remote_port != MACH_PORT_NULL) {
            struct mach_exc_raise_reply rep;
            memset(&rep, 0, sizeof(rep));
            rep.Head.msgh_bits = MACH_MSGH_BITS(MACH_MSGH_BITS_REMOTE(req.Head.msgh_bits), 0);
            rep.Head.msgh_size = sizeof(rep);
            rep.Head.msgh_remote_port = req.Head.msgh_remote_port;
            rep.Head.msgh_local_port = MACH_PORT_NULL;
            rep.Head.msgh_id = req.Head.msgh_id + 100;
            rep.NDR = NDR_record;
            rep.RetCode = KERN_SUCCESS;
            (void)mach_msg(&rep.Head, MACH_SEND_MSG, sizeof(rep), 0,
                           MACH_PORT_NULL, MACH_MSG_TIMEOUT_NONE, MACH_PORT_NULL);
        }

        /* Release corpse task/thread send rights so kernel reaps the corpse */
        if (MACH_PORT_VALID(thread_port)) {
            (void)mach_port_deallocate(mach_task_self(), thread_port);
        }
        if (MACH_PORT_VALID(task_port)) {
            (void)mach_port_deallocate(mach_task_self(), task_port);
        }
    }
}
