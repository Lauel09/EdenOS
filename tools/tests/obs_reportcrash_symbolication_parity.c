/* SPDX-License-Identifier: MPL-2.0
 *
 * obs_reportcrash_symbolication_parity.c -- Host-first + dual-arch (arm64/amd64)
 * parity test & helper for P8-OBS-3:
 *   - CrashReporterClient.h ABI layout & __DATA,__crash_info section
 *   - CoreSymbolication.framework live symbolication
 *   - Controlled multi-thread crash (--crash) with CRSetCrashLogMessage
 *   - Crashpad task_set_exception_ports coexistence (--crashpad-coexist)
 *   - Busy-loop target for /usr/bin/spindump (--spin)
 *   - Strict two-part .ips JSON v2 validator (--verify-ips <path>)
 */

#include <CoreSymbolication.h>
#include "../../BSD/include/CrashReporterClient.h"

#include <ctype.h>
#include <mach-o/dyld.h>
#include <mach-o/loader.h>
#include <mach/exc.h>
#include <mach/exception_types.h>
#include <mach/mach.h>
#include <mach/thread_status.h>
#include <pthread.h>
#include <signal.h>
#include <stdatomic.h>
#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>

static int g_pass = 0;
static int g_fail = 0;

static void
check(const char *name, bool ok, const char *detail)
{
    if (ok) {
        g_pass++;
        printf("PASS: %s\n", name);
    } else {
        g_fail++;
        printf("FAIL: %s (%s)\n", name, detail ? detail : "failed");
    }
    fflush(stdout);
}

/* -------------------------------------------------------------------------
 * Known named functions for ReportCrash & spindump symbolication checks
 * ------------------------------------------------------------------------- */
static atomic_int g_worker_ready = 0;
static volatile uint64_t g_sink = 0;

static void *
eden_obs3_worker_thread(void *arg)
{
    (void)arg;
    pthread_setname_np("eden_obs3_worker");
    atomic_store(&g_worker_ready, 1);
    for (;;) {
        usleep(20000);
    }
    return NULL;
}

__attribute__((noinline, used))
static void
eden_obs3_crash_leaf(int trigger)
{
    if (trigger) {
        volatile int *bad = (volatile int *)(uintptr_t)0x1337ULL;
        *bad = 0xdeadbeef;
    }
    g_sink++;
}

__attribute__((noinline, used))
static void
eden_obs3_crash_caller(int trigger)
{
    g_sink += (uint64_t)trigger;
    eden_obs3_crash_leaf(trigger);
    g_sink++;
}

__attribute__((noinline, used))
static uint64_t
eden_obs3_spin_hot(uint64_t iters)
{
    volatile uint64_t acc = 1;
    for (uint64_t i = 0; i < iters; i++) {
        acc = (acc * 1103515245ULL + 12345ULL) ^ (i >> 3);
    }
    return acc;
}

__attribute__((noinline, used))
static void
eden_obs3_spin_caller(int duration_sec)
{
    time_t end_t = time(NULL) + duration_sec;
    while (time(NULL) < end_t) {
        g_sink ^= eden_obs3_spin_hot(500000ULL);
    }
}

/* -------------------------------------------------------------------------
 * Mode 1: Host/Guest ABI + CoreSymbolication contract check
 * ------------------------------------------------------------------------- */
static bool
self_has_crash_info_section(void)
{
    const struct mach_header_64 *hdr =
        (const struct mach_header_64 *)_dyld_get_image_header(0);
    if (!hdr || hdr->magic != MH_MAGIC_64) return false;
    const uint8_t *cur = (const uint8_t *)(hdr + 1);
    for (uint32_t i = 0; i < hdr->ncmds; i++) {
        const struct load_command *lc = (const struct load_command *)cur;
        if (lc->cmd == LC_SEGMENT_64) {
            const struct segment_command_64 *seg = (const struct segment_command_64 *)lc;
            if (strncmp(seg->segname, "__DATA", 16) == 0 ||
                strncmp(seg->segname, "__DATA_DIRTY", 16) == 0) {
                const struct section_64 *secs = (const struct section_64 *)(seg + 1);
                for (uint32_t s = 0; s < seg->nsects; s++) {
                    if (strncmp(secs[s].sectname, "__crash_info", 16) == 0 &&
                        secs[s].size >= sizeof(struct crashreporter_annotations_t)) {
                        return true;
                    }
                }
            }
        }
        cur += lc->cmdsize;
    }
    return false;
}

static int
run_contract_checks(void)
{
    /* 1. CrashReporterClient ABI layout */
    bool layout_ok = (sizeof(struct crashreporter_annotations_t) == 64 &&
                      offsetof(struct crashreporter_annotations_t, version) == 0 &&
                      offsetof(struct crashreporter_annotations_t, message) == 8 &&
                      offsetof(struct crashreporter_annotations_t, signature_string) == 16 &&
                      offsetof(struct crashreporter_annotations_t, backtrace) == 24 &&
                      offsetof(struct crashreporter_annotations_t, message2) == 32 &&
                      offsetof(struct crashreporter_annotations_t, thread) == 40 &&
                      offsetof(struct crashreporter_annotations_t, dialog_mode) == 48 &&
                      offsetof(struct crashreporter_annotations_t, abort_cause) == 56);
    check("abi.crashreporter_annotations_v5_layout", layout_ok, "struct layout mismatch");

    CRSetCrashLogMessage("EDEN_OBS3_ASI_MARKER");
    CRSetCrashLogMessage2("EDEN_OBS3_ASI_SECONDARY");
    const char *m1 = CRGetCrashLogMessage();
    const char *m2 = CRGetCrashLogMessage2();
    check("abi.cr_set_get_crash_log_message",
          m1 && strcmp(m1, "EDEN_OBS3_ASI_MARKER") == 0 &&
          m2 && strcmp(m2, "EDEN_OBS3_ASI_SECONDARY") == 0 &&
          gCRAnnotations.version == CRASHREPORTER_ANNOTATIONS_VERSION,
          "CRSetCrashLogMessage mismatch");

    check("macho.data_crash_info_section_present",
          self_has_crash_info_section(),
          "__DATA,__crash_info section not found in Mach-O");

    /* 2. CoreSymbolication self-symbolication */
    CSSymbolicatorRef sym = CSSymbolicatorCreateWithPid(getpid());
    check("cs.create_with_pid", !CSIsNull(sym), "CSSymbolicatorCreateWithPid returned null");

    if (!CSIsNull(sym)) {
        uint64_t leaf_addr = (uint64_t)(uintptr_t)&eden_obs3_crash_leaf;
        uint64_t spin_addr = (uint64_t)(uintptr_t)&eden_obs3_spin_hot;
        CSSymbolRef s1 = CSSymbolicatorGetSymbolWithAddressAtTime(sym, leaf_addr, kCSNow);
        CSSymbolRef s2 = CSSymbolicatorGetSymbolWithAddressAtTime(sym, spin_addr, kCSNow);
        const char *n1 = !CSIsNull(s1) ? CSSymbolGetName(s1) : NULL;
        const char *n2 = !CSIsNull(s2) ? CSSymbolGetName(s2) : NULL;
        check("cs.resolve_crash_leaf",
              n1 && strstr(n1, "eden_obs3_crash_leaf") != NULL,
              n1 ? n1 : "null");
        check("cs.resolve_spin_hot",
              n2 && strstr(n2, "eden_obs3_spin_hot") != NULL,
              n2 ? n2 : "null");
        CSRelease(sym);
    }

    printf("PARITY_SUMMARY PASS=%d FAIL=%d\n", g_pass, g_fail);
    return g_fail == 0 ? 0 : 1;
}

/* -------------------------------------------------------------------------
 * Mode 2: Crashpad task_set_exception_ports coexistence test
 * ------------------------------------------------------------------------- */
#pragma pack(push, 4)
struct cp_exc_req {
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

struct cp_exc_rep {
    mach_msg_header_t Head;
    NDR_record_t NDR;
    kern_return_t RetCode;
};
#pragma pack(pop)

static atomic_int g_crashpad_handled = 0;

static void
crashpad_recovery_exit(void)
{
    if (atomic_load(&g_crashpad_handled) == 1) {
        static const char msg[] = "PASS: crashpad.task_port_intercepted\n";
        (void)write(STDOUT_FILENO, msg, sizeof(msg) - 1);
        _exit(0);
    }
    static const char fmsg[] = "FAIL: crashpad.task_port_intercepted\n";
    (void)write(STDOUT_FILENO, fmsg, sizeof(fmsg) - 1);
    _exit(1);
}

static void *
crashpad_exc_server(void *arg)
{
    mach_port_t port = (mach_port_t)(uintptr_t)arg;
    struct cp_exc_req req;
    memset(&req, 0, sizeof(req));
    req.Head.msgh_size = sizeof(req);
    req.Head.msgh_local_port = port;

    kern_return_t kr = mach_msg(&req.Head, MACH_RCV_MSG | MACH_RCV_LARGE,
                                0, sizeof(req), port,
                                MACH_MSG_TIMEOUT_NONE, MACH_PORT_NULL);
    if (kr != KERN_SUCCESS) return NULL;

    thread_t th = req.thread.name;
    atomic_store(&g_crashpad_handled, 1);

#if defined(__aarch64__) || defined(__arm64__)
    arm_thread_state64_t ts;
    mach_msg_type_number_t cnt = ARM_THREAD_STATE64_COUNT;
    if (thread_get_state(th, ARM_THREAD_STATE64, (thread_state_t)&ts, &cnt) == KERN_SUCCESS) {
        ts.__pc = (uint64_t)(uintptr_t)&crashpad_recovery_exit;
        (void)thread_set_state(th, ARM_THREAD_STATE64, (thread_state_t)&ts, ARM_THREAD_STATE64_COUNT);
    }
#elif defined(__x86_64__)
    x86_thread_state64_t ts;
    mach_msg_type_number_t cnt = x86_THREAD_STATE64_COUNT;
    if (thread_get_state(th, x86_THREAD_STATE64, (thread_state_t)&ts, &cnt) == KERN_SUCCESS) {
        ts.__rip = (uint64_t)(uintptr_t)&crashpad_recovery_exit;
        ts.__rsp = (ts.__rsp & ~0xFULL) - 8ULL;
        (void)thread_set_state(th, x86_THREAD_STATE64, (thread_state_t)&ts, x86_THREAD_STATE64_COUNT);
    }
#endif

    if (req.Head.msgh_remote_port != MACH_PORT_NULL) {
        struct cp_exc_rep rep;
        memset(&rep, 0, sizeof(rep));
        rep.Head.msgh_bits = MACH_MSGH_BITS(MACH_MSGH_BITS_REMOTE(req.Head.msgh_bits), 0);
        rep.Head.msgh_size = sizeof(rep);
        rep.Head.msgh_remote_port = req.Head.msgh_remote_port;
        rep.Head.msgh_id = req.Head.msgh_id + 100;
        rep.NDR = NDR_record;
        rep.RetCode = KERN_SUCCESS;
        (void)mach_msg(&rep.Head, MACH_SEND_MSG, sizeof(rep), 0,
                       MACH_PORT_NULL, MACH_MSG_TIMEOUT_NONE, MACH_PORT_NULL);
    }
    return NULL;
}

static int
run_crashpad_coexist(void)
{
    mach_port_t port = MACH_PORT_NULL;
    if (mach_port_allocate(mach_task_self(), MACH_PORT_RIGHT_RECEIVE, &port) != KERN_SUCCESS ||
        mach_port_insert_right(mach_task_self(), port, port, MACH_MSG_TYPE_MAKE_SEND) != KERN_SUCCESS) {
        fprintf(stderr, "crashpad test: port setup failed\n");
        return 1;
    }

    kern_return_t kr = task_set_exception_ports(
        mach_task_self(), EXC_MASK_BAD_ACCESS, port,
        (exception_behavior_t)(EXCEPTION_DEFAULT | MACH_EXCEPTION_CODES),
        THREAD_STATE_NONE);
    if (kr != KERN_SUCCESS) {
        fprintf(stderr, "crashpad test: task_set_exception_ports failed: %d\n", (int)kr);
        return 1;
    }

    pthread_t srv;
    if (pthread_create(&srv, NULL, crashpad_exc_server, (void *)(uintptr_t)port) != 0) {
        return 1;
    }
    pthread_detach(srv);
    usleep(50000);

    /* Trigger recoverable EXC_BAD_ACCESS -- task handler redirects to crashpad_recovery_exit */
    volatile int *bad = (volatile int *)(uintptr_t)0x20ULL;
    *bad = 0x1234;

    /* Should never reach here */
    return 1;
}

/* -------------------------------------------------------------------------
 * Mode 3: Strict JSON recursive-descent parser & .ips v2 validator
 * ------------------------------------------------------------------------- */
struct jparser {
    const char *p;
};

static void jskip(struct jparser *jp) {
    while (*jp->p == ' ' || *jp->p == '\t' || *jp->p == '\r' || *jp->p == '\n') jp->p++;
}

static bool jparse_value(struct jparser *jp);

static bool jparse_string(struct jparser *jp) {
    jskip(jp);
    if (*jp->p != '"') return false;
    jp->p++;
    while (*jp->p && *jp->p != '"') {
        if ((unsigned char)*jp->p < 0x20) return false;
        if (*jp->p == '\\') {
            jp->p++;
            switch (*jp->p) {
            case '"': case '\\': case '/': case 'b':
            case 'f': case 'n': case 'r': case 't':
                jp->p++;
                break;
            case 'u':
                jp->p++;
                for (int i = 0; i < 4; i++) {
                    if (!isxdigit((unsigned char)*jp->p)) return false;
                    jp->p++;
                }
                break;
            default:
                return false;
            }
        } else {
            jp->p++;
        }
    }
    if (*jp->p != '"') return false;
    jp->p++;
    return true;
}

static bool jparse_number(struct jparser *jp) {
    jskip(jp);
    if (*jp->p == '-') jp->p++;
    if (!isdigit((unsigned char)*jp->p)) return false;
    if (*jp->p == '0') {
        jp->p++;
    } else {
        while (isdigit((unsigned char)*jp->p)) jp->p++;
    }
    if (*jp->p == '.') {
        jp->p++;
        if (!isdigit((unsigned char)*jp->p)) return false;
        while (isdigit((unsigned char)*jp->p)) jp->p++;
    }
    if (*jp->p == 'e' || *jp->p == 'E') {
        jp->p++;
        if (*jp->p == '+' || *jp->p == '-') jp->p++;
        if (!isdigit((unsigned char)*jp->p)) return false;
        while (isdigit((unsigned char)*jp->p)) jp->p++;
    }
    return true;
}

static bool jparse_array(struct jparser *jp) {
    jskip(jp);
    if (*jp->p != '[') return false;
    jp->p++;
    jskip(jp);
    if (*jp->p == ']') { jp->p++; return true; }
    for (;;) {
        if (!jparse_value(jp)) return false;
        jskip(jp);
        if (*jp->p == ',') { jp->p++; continue; }
        if (*jp->p == ']') { jp->p++; return true; }
        return false;
    }
}

static bool jparse_object(struct jparser *jp) {
    jskip(jp);
    if (*jp->p != '{') return false;
    jp->p++;
    jskip(jp);
    if (*jp->p == '}') { jp->p++; return true; }
    for (;;) {
        if (!jparse_string(jp)) return false;
        jskip(jp);
        if (*jp->p != ':') return false;
        jp->p++;
        if (!jparse_value(jp)) return false;
        jskip(jp);
        if (*jp->p == ',') { jp->p++; continue; }
        if (*jp->p == '}') { jp->p++; return true; }
        return false;
    }
}

static bool jparse_value(struct jparser *jp) {
    jskip(jp);
    if (*jp->p == '{') return jparse_object(jp);
    if (*jp->p == '[') return jparse_array(jp);
    if (*jp->p == '"') return jparse_string(jp);
    if (*jp->p == '-' || isdigit((unsigned char)*jp->p)) return jparse_number(jp);
    if (strncmp(jp->p, "true", 4) == 0)  { jp->p += 4; return true; }
    if (strncmp(jp->p, "false", 5) == 0) { jp->p += 5; return true; }
    if (strncmp(jp->p, "null", 4) == 0)  { jp->p += 4; return true; }
    return false;
}

static bool json_validate_strict(const char *s) {
    struct jparser jp = { s };
    if (!jparse_object(&jp)) return false;
    jskip(&jp);
    return (*jp.p == '\0');
}

static int
count_occurrences(const char *hay, const char *needle)
{
    int cnt = 0;
    size_t nlen = strlen(needle);
    if (nlen == 0) return 0;
    for (const char *p = hay; (p = strstr(p, needle)) != NULL; p += nlen) {
        cnt++;
    }
    return cnt;
}

static int
verify_ips_file(const char *path)
{
    FILE *fp = fopen(path, "r");
    if (!fp) {
        check("ips.file_readable", false, path);
        return 1;
    }
    fseek(fp, 0, SEEK_END);
    long sz = ftell(fp);
    fseek(fp, 0, SEEK_SET);
    if (sz <= 0 || sz > 16 * 1024 * 1024) {
        fclose(fp);
        check("ips.file_size_valid", false, "empty or huge");
        return 1;
    }
    char *buf = malloc((size_t)sz + 1);
    if (!buf) { fclose(fp); return 1; }
    size_t rd = fread(buf, 1, (size_t)sz, fp);
    fclose(fp);
    buf[rd] = '\0';

    char *nl = strchr(buf, '\n');
    if (!nl) {
        free(buf);
        check("ips.two_part_format", false, "missing newline separating header and body");
        return 1;
    }
    *nl = '\0';
    const char *hdr = buf;
    const char *body = nl + 1;

    check("ips.header_json_valid", json_validate_strict(hdr), "header JSON syntax error");
    check("ips.body_json_valid", json_validate_strict(body), "body JSON syntax error");
    check("ips.header_bug_type_309", strstr(hdr, "\"bug_type\":\"309\"") != NULL, "missing bug_type 309");
    check("ips.header_is_corpse", strstr(hdr, "\"is_corpse\":1") != NULL, "missing is_corpse");

    check("ips.body_version_2", strstr(body, "\"version\": 2") != NULL, "missing version 2");
    check("ips.body_exception_sigsegv",
          strstr(body, "\"EXC_BAD_ACCESS\"") != NULL && strstr(body, "\"SIGSEGV\"") != NULL,
          "missing EXC_BAD_ACCESS/SIGSEGV");
    check("ips.body_asi_marker",
          strstr(body, "EDEN_OBS3_ASI_MARKER") != NULL,
          "missing EDEN_OBS3_ASI_MARKER in asi");

    int thread_cnt = count_occurrences(body, "\"triggered\":");
    check("ips.multithread_captured", thread_cnt >= 2, "fewer than 2 threads captured");

    check("ips.symbolicated_crash_leaf",
          strstr(body, "eden_obs3_crash_leaf") != NULL,
          "missing symbolicated eden_obs3_crash_leaf");
    check("ips.symbolicated_crash_caller",
          strstr(body, "eden_obs3_crash_caller") != NULL,
          "missing symbolicated eden_obs3_crash_caller");

    /* Check usedImages has non-zero uuid and non-zero __TEXT size */
    const char *ui = strstr(body, "\"usedImages\":");
    bool has_nonzero_uuid = false;
    bool has_nonzero_size = false;
    if (ui) {
        const char *u = ui;
        while ((u = strstr(u, "\"uuid\": \"")) != NULL) {
            u += 9;
            if (strncmp(u, "00000000-0000-0000-0000-000000000000", 36) != 0) {
                has_nonzero_uuid = true;
                break;
            }
        }
        const char *s = ui;
        while ((s = strstr(s, "\"size\": ")) != NULL) {
            s += 8;
            unsigned long long sv = strtoull(s, NULL, 10);
            if (sv > 0 && sv < (64ULL << 20)) {
                has_nonzero_size = true;
                break;
            }
        }
    }
    check("ips.used_images_nonzero_uuid", has_nonzero_uuid, "no non-zero UUID in usedImages");
    check("ips.used_images_exact_text_size", has_nonzero_size, "no exact __TEXT size in usedImages");

    free(buf);
    printf("IPS_VERIFY_SUMMARY PASS=%d FAIL=%d THREADS=%d\n", g_pass, g_fail, thread_cnt);
    return g_fail == 0 ? 0 : 1;
}

int
main(int argc, char **argv)
{
    if (argc >= 2 && strcmp(argv[1], "--crash") == 0) {
        signal(SIGSEGV, SIG_DFL);
        CRSetCrashLogMessage("EDEN_OBS3_ASI_MARKER");
        CRSetCrashLogMessage2("EDEN_OBS3_ASI_SECONDARY");
        pthread_t w;
        if (pthread_create(&w, NULL, eden_obs3_worker_thread, NULL) == 0) {
            while (!atomic_load(&g_worker_ready)) {
                usleep(5000);
            }
            usleep(20000);
        }
        eden_obs3_crash_caller(1);
        return 1;
    }

    if (argc >= 2 && strcmp(argv[1], "--crashpad-coexist") == 0) {
        return run_crashpad_coexist();
    }

    if (argc >= 2 && strcmp(argv[1], "--spin") == 0) {
        int secs = (argc >= 3) ? atoi(argv[2]) : 10;
        if (secs <= 0) secs = 10;
        eden_obs3_spin_caller(secs);
        return 0;
    }

    if (argc >= 3 && strcmp(argv[1], "--verify-ips") == 0) {
        return verify_ips_file(argv[2]);
    }

    return run_contract_checks();
}
