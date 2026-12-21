// SPDX-License-Identifier: MPL-2.0
// tools/tests/HB-P8-OBS-4-kdebug-telemetry-probe.c
// Dual-arch (arm64 HVF + amd64 TCG) + host-ref verification probe for P8-OBS-4:
//   1. kdebug_trace(APPSDBG_CODE(DBG_APP_SIGNPOST, 0x42) | DBG_FUNC_NONE, 0x11, 0x22, 0x33, 0x44)
//      capture via ktrace.framework with exact args + tid
//   2. Immediate second ktrace session after KERN_KDREMOVE (0 EBUSY)
//   3. kern.ktrace.allow_wheel default=0, toggle=1, non-root wheel access, restore=0
//   4. /usr/share/misc/trace.codes resolution for DBG_FSYSTEM / DBG_BSD / DBG_MACH
//   5. libedentelemetry live snapshot non-zero counters

#include <edentelemetry/edentelemetry.h>
#include <ktrace/session.h>

#include <errno.h>
#include <inttypes.h>
#include <pthread.h>
#include <stdatomic.h>
#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/kdebug.h>
#include <sys/sysctl.h>
#include <sys/wait.h>
#include <unistd.h>

#ifndef DBG_APP_SIGNPOST
#define DBG_APP_SIGNPOST 10
#endif

extern int kdebug_trace(uint32_t debugid, uint64_t arg1, uint64_t arg2,
                        uint64_t arg3, uint64_t arg4);

static int g_pass = 0;
static int g_fail = 0;

static void
check_ok(const char *name, bool cond, const char *detail)
{
    if (cond) {
        printf("PASS: %s\n", name);
        g_pass++;
    } else {
        printf("FAIL: %s (%s)\n", name, detail ? detail : "failed");
        g_fail++;
    }
    fflush(stdout);
}

static void
run_common_contract(const char *trace_codes_path)
{
    // 1. Macro ABI verification
    uint32_t code42 = APPSDBG_CODE(DBG_APP_SIGNPOST, 0x42) | DBG_FUNC_NONE;
    check_ok("abi.appsdbg_signpost_code",
             KDBG_EXTRACT_CLASS(code42) == DBG_APPS &&
             KDBG_EXTRACT_SUBCLASS(code42) == DBG_APP_SIGNPOST &&
             KDBG_EXTRACT_CODE(code42) == 0x42,
             "APPSDBG_CODE layout mismatch");

    // 2. trace.codes file verification (DBG_FSYSTEM / DBG_BSD / DBG_MACH)
    FILE *fp = fopen(trace_codes_path, "r");
    bool has_fs = false, has_bsd = false, has_mach = false;
    int total_codes = 0;
    if (fp) {
        char line[256];
        while (fgets(line, sizeof(line), fp)) {
            if (line[0] == '#' || line[0] == '\n') continue;
            char *endp = NULL;
            unsigned long id = strtoul(line, &endp, 16);
            if (endp == line) continue;
            total_codes++;
            uint32_t cls = (uint32_t)((id >> 24) & 0xFF);
            if (cls == DBG_FSYSTEM) has_fs = true;
            if (cls == DBG_BSD)     has_bsd = true;
            if (cls == DBG_MACH)    has_mach = true;
        }
        fclose(fp);
    }
    check_ok("trace_codes.fsystem_bsd_mach_present",
             has_fs && has_bsd && has_mach && total_codes >= 100,
             "missing expected classes in trace.codes");

    // 3. libedentelemetry live snapshot
    eden_telemetry_snapshot_t snap;
    int rc = eden_telemetry_sample(&snap, EDEN_TELEMETRY_ALL);
    bool tel_ok = (rc == 0 && snap.cpu_count > 0 && snap.vm.page_size > 0 &&
                   snap.vm.memsize_bytes > 0 && snap.proc_count > 0 && snap.net_count > 0);
    check_ok("libedentelemetry.live_snapshot_nonzero", tel_ok, "telemetry snapshot empty");
    if (rc == 0) {
        eden_telemetry_free(&snap);
    }
}

static void
run_guest_kdebug_tests(void)
{
    // A. ktrace_lookup_event_name via /usr/share/misc/trace.codes
    ktrace_session_t s_lookup = ktrace_session_create();
    const char *n_fs = ktrace_lookup_event_name(s_lookup, KDBG_EVENTID(DBG_FSYSTEM, DBG_FSRW, 0));
    const char *n_bsd = ktrace_lookup_event_name(s_lookup, KDBG_EVENTID(DBG_BSD, DBG_BSD_EXCP_SC, 1));
    const char *n_mach = ktrace_lookup_event_name(s_lookup, KDBG_EVENTID(DBG_MACH, DBG_MACH_SCHED, 0));
    check_ok("ktrace.lookup_trace_codes_names",
             s_lookup != NULL && n_fs != NULL && n_fs[0] != '\0' &&
             n_bsd != NULL && n_bsd[0] != '\0' &&
             n_mach != NULL && n_mach[0] != '\0',
             "ktrace_lookup_event_name returned NULL");
    ktrace_session_destroy(s_lookup);

    // B. kdebug_trace signpost capture with exact args + tid
    uint64_t self_tid = 0;
    pthread_threadid_np(NULL, &self_tid);
    uint32_t ev42 = APPSDBG_CODE(DBG_APP_SIGNPOST, 0x42);

    __block _Atomic bool matched_exact = false;
    __block _Atomic uint64_t seen_count = 0;

    ktrace_session_t s1 = ktrace_session_create();
    ktrace_events_single(s1, ev42, ^(ktrace_event_t ev) {
        atomic_fetch_add(&seen_count, 1);
        if (ev->arg1 == 0x11 && ev->arg2 == 0x22 &&
            ev->arg3 == 0x33 && ev->arg4 == 0x44 &&
            ev->threadid == self_tid) {
            atomic_store(&matched_exact, true);
        }
    });

    int rc1 = ktrace_start(s1, NULL);
    check_ok("kdebug.session1_start_ok", rc1 == 0, "ktrace_start #1 failed");
    if (rc1 == 0) {
        for (int i = 0; i < 5 && !atomic_load(&matched_exact); i++) {
            kdebug_trace(ev42 | DBG_FUNC_NONE, 0x11, 0x22, 0x33, 0x44);
            usleep(60000);
        }
        ktrace_end(s1, 0);
    }
    ktrace_session_destroy(s1);
    check_ok("kdebug.signpost_exact_args_and_tid",
             atomic_load(&matched_exact),
             "did not observe signpost 0x42 with exact args and tid");

    // C. Immediate second ktrace session after KERN_KDREMOVE (0 EBUSY)
    uint32_t ev43 = APPSDBG_CODE(DBG_APP_SIGNPOST, 0x43);
    __block _Atomic bool matched_second = false;

    ktrace_session_t s2 = ktrace_session_create();
    ktrace_events_single(s2, ev43, ^(ktrace_event_t ev) {
        if (ev->arg1 == 0xAA && ev->arg2 == 0xBB &&
            ev->arg3 == 0xCC && ev->arg4 == 0xDD &&
            ev->threadid == self_tid) {
            atomic_store(&matched_second, true);
        }
    });

    int rc2 = ktrace_start(s2, NULL);
    check_ok("kdebug.session2_immediate_no_ebusy", rc2 == 0, "ktrace_start #2 returned EBUSY or error");
    if (rc2 == 0) {
        for (int i = 0; i < 5 && !atomic_load(&matched_second); i++) {
            kdebug_trace(ev43 | DBG_FUNC_NONE, 0xAA, 0xBB, 0xCC, 0xDD);
            usleep(60000);
        }
        ktrace_end(s2, 0);
    }
    ktrace_session_destroy(s2);
    check_ok("kdebug.session2_signpost_captured",
             atomic_load(&matched_second),
             "second session did not capture signpost 0x43");

    // D. FREEDOM kern.ktrace.allow_wheel toggle + non-root wheel access
    int val = -1;
    size_t vsz = sizeof(val);
    int grc = sysctlbyname("kern.ktrace.allow_wheel", &val, &vsz, NULL, 0);
    check_ok("kdebug.allow_wheel_default_zero", grc == 0 && val == 0, "default not 0 or missing sysctl");

    int one = 1;
    int src = sysctlbyname("kern.ktrace.allow_wheel", NULL, NULL, &one, sizeof(one));
    val = -1;
    vsz = sizeof(val);
    (void)sysctlbyname("kern.ktrace.allow_wheel", &val, &vsz, NULL, 0);
    check_ok("kdebug.allow_wheel_toggle_one", src == 0 && val == 1, "failed to toggle allow_wheel=1");

    // Fork non-root wheel (gid=0, uid=501) child and verify ktrace_start succeeds
    bool wheel_ok = false;
    pid_t pid = fork();
    if (pid == 0) {
        if (setgid(0) != 0) _exit(10);
        if (setuid(501) != 0) _exit(11);
        if (geteuid() == 0) _exit(12);
        ktrace_session_t sw = ktrace_session_create();
        if (!sw) _exit(13);
        ktrace_events_single(sw, ev42, ^(ktrace_event_t ev) { (void)ev; });
        int rcw = ktrace_start(sw, NULL);
        if (rcw != 0) {
            ktrace_session_destroy(sw);
            _exit(20 + (rcw & 0x3F));
        }
        usleep(30000);
        ktrace_end(sw, 0);
        ktrace_session_destroy(sw);
        _exit(0);
    } else if (pid > 0) {
        int st = 0;
        waitpid(pid, &st, 0);
        wheel_ok = (WIFEXITED(st) && WEXITSTATUS(st) == 0);
    }
    check_ok("kdebug.allow_wheel_nonroot_access", wheel_ok, "wheel non-root ktrace_start failed");

    // Restore privacy-by-default allow_wheel=0
    int zero = 0;
    (void)sysctlbyname("kern.ktrace.allow_wheel", NULL, NULL, &zero, sizeof(zero));
    val = -1;
    vsz = sizeof(val);
    (void)sysctlbyname("kern.ktrace.allow_wheel", &val, &vsz, NULL, 0);
    check_ok("kdebug.allow_wheel_restored_zero", val == 0, "failed to restore allow_wheel=0");
}

int
main(int argc, char **argv)
{
    bool host_ref = false;
    const char *trace_codes_path = "/usr/share/misc/trace.codes";
    for (int i = 1; i < argc; i++) {
        if (strcmp(argv[i], "--host-ref") == 0) {
            host_ref = true;
        } else if (strcmp(argv[i], "--trace-codes") == 0 && i + 1 < argc) {
            trace_codes_path = argv[++i];
        }
    }

    run_common_contract(trace_codes_path);
    if (!host_ref) {
        run_guest_kdebug_tests();
    }

    printf("PROBE_SUMMARY PASS=%d FAIL=%d\n", g_pass, g_fail);
    return g_fail == 0 ? 0 : 1;
}
