/* SPDX-License-Identifier: MPL-2.0 */
/* C58 differential probe: libsystem_trace (os_log/os_activity/signpost).
 * Runs identically on the host Mac and in the EdenOS guest; C58-gate
 * compares per-check lines against the committed host golden.  Calls that
 * may trap on the host run in child processes; timestamps/pid/tid in the
 * DT-mode log lines are stripped so output is deterministic. */
#define _GNU_SOURCE 1
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <stdint.h>
#include <unistd.h>
#include <errno.h>
#include <signal.h>
#include <dlfcn.h>
#include <sys/wait.h>
#include <os/log.h>
#include <os/activity.h>
#include <os/signpost.h>
#include <CoreFoundation/CoreFoundation.h>
#include <objc/objc.h>

#define P(...) do { printf(__VA_ARGS__); putchar('\n'); fflush(stdout); } while (0)
#define B(x) ((x) ? 1 : 0)

extern bool os_log_shim_enabled(os_log_t, os_log_type_t);

static const char *tbd_symbols[] = {
    "_RTBinIndexForType", "_RTLogBufferAddResource", "_RTLogBufferAllocateResource", "_RTLogBufferCheckStatus",
    "_RTLogBufferGetHeader", "_RTLogBufferGetResource", "_RTLogBufferGetResourceSize", "_RTLogBufferInitialize",
    "_RTLogBufferIterate", "_RTLogBufferRequiredStorageSize", "_RTLogConnect", "_RTLogConnectMemoryConfigFromString",
    "_RTLogConnectRingBuffer", "_RTLogDisconnect", "_RTLogRingBufferCreateManaged", "_RTLogRingBufferDataSize",
    "_RTLogRingBufferGetSegmentCount", "_RTLogRingBufferGetSegmentSize", "_RTLogRingBufferInit", "_RTLogRingBufferIsDataAvailable",
    "_RTLogRingBufferIterate", "_RTLogRingBufferIterateFrom", "_RTLogRingBufferJoinManaged", "_RTLogRingBufferReadAt",
    "_RTLogRingBufferWriteBuffer", "_RTLogRingBufferWriteMessage", "_RTLogRingBufferWriteWithCallback", "__libtrace_fork_child",
    "__libtrace_init", "__os_activity_create", "__os_activity_current", "__os_activity_initiate",
    "__os_activity_initiate_f", "__os_activity_label_useraction", "__os_activity_none", "__os_activity_set_breadcrumb",
    "__os_activity_start", "__os_activity_stream_entry_encode", "__os_log_create", "__os_log_debug",
    "__os_log_debug_impl", "__os_log_default", "__os_log_disabled", "__os_log_error",
    "__os_log_error_impl", "__os_log_fault", "__os_log_fault_impl", "__os_log_get_nscf_formatter",
    "__os_log_impl", "__os_log_internal", "__os_log_pack_fill", "__os_log_pack_size",
    "__os_log_preferences_compute", "__os_log_preferences_copy_cache", "__os_log_preferences_load", "__os_log_preferences_load_sysprefs",
    "__os_log_preferences_merge", "__os_log_release", "__os_log_send_and_compose_impl", "__os_log_set_nscf_formatter",
    "__os_log_unreliable_impl", "__os_metric_double_create_impl", "__os_metric_double_op_impl", "__os_metric_int64_create_impl",
    "__os_metric_int64_op_impl", "__os_metric_label_create_impl", "__os_metric_label_create_v", "__os_metric_reset_impl",
    "__os_metric_set_scale_impl", "__os_metric_set_unit_impl", "__os_metric_uint64_create_impl", "__os_metric_uint64_op_impl",
    "__os_signpost_emit_impl", "__os_signpost_emit_unreliably_with_name_impl", "__os_signpost_emit_with_name_impl", "__os_signpost_pack_fill",
    "__os_signpost_pack_send", "__os_state_request_for_pidlist", "__os_trace_app_cryptex_sysprefsdir_path", "__os_trace_atm_diagnostic_config",
    "__os_trace_basesystem_storage_available", "__os_trace_calloc_typed", "__os_trace_commpage_compute", "__os_trace_fdscandir_b",
    "__os_trace_get_boot_uuid", "__os_trace_get_image_info", "__os_trace_get_mode_for_pid", "__os_trace_get_times_now",
    "__os_trace_getxattr_at", "__os_trace_intprefsdir_path", "__os_trace_is_development_build", "__os_trace_lazy_init_completed_4libxpc",
    "__os_trace_lazy_init_completed_4swift", "__os_trace_log_simple", "__os_trace_macho_for_each_slice", "__os_trace_malloc_typed",
    "__os_trace_memdup", "__os_trace_mmap", "__os_trace_mmap_at", "__os_trace_mmap_offset",
    "__os_trace_mode_match_4tests", "__os_trace_os_cryptex_sysprefsdir_path", "__os_trace_prefs_latest_version_4tests", "__os_trace_prefsdir_path",
    "__os_trace_read_file_at", "__os_trace_read_plist_at", "__os_trace_realloc_typed", "__os_trace_scandir_free_namelist",
    "__os_trace_sect_names", "__os_trace_set_diagnostic_flags", "__os_trace_set_mode_for_pid", "__os_trace_strdup",
    "__os_trace_sysprefsdir_path", "__os_trace_update_with_datavolume_4launchd", "__os_trace_with_buffer", "__os_trace_write",
    "__os_trace_writev", "__os_trace_zalloc_typed", "_amfi_check_dyld_policy_for_pid", "_amfi_check_dyld_policy_self",
    "_amfi_load_trust_cache", "_amfi_unload_trust_cache", "_os_activity_apply", "_os_activity_apply_f",
    "_os_activity_diagnostic_for_pid", "_os_activity_end", "_os_activity_for_task_thread", "_os_activity_for_thread",
    "_os_activity_get_active", "_os_activity_get_identifier", "_os_activity_iterate_activities", "_os_activity_iterate_breadcrumbs",
    "_os_activity_iterate_messages", "_os_activity_iterate_processes", "_os_activity_messages_for_thread", "_os_activity_scope_enter",
    "_os_activity_scope_leave", "_os_log_backtrace_copy_description", "_os_log_backtrace_copy_serialized_buffer", "_os_log_backtrace_create_from_buffer",
    "_os_log_backtrace_create_from_current", "_os_log_backtrace_create_from_pcs", "_os_log_backtrace_create_from_return_address", "_os_log_backtrace_destroy",
    "_os_log_backtrace_get_frames", "_os_log_backtrace_get_length", "_os_log_backtrace_print_to_blob", "_os_log_backtrace_serialize_to_blob",
    "_os_log_compare_enablement", "_os_log_copy_decorated_message", "_os_log_copy_message_string", "_os_log_create",
    "_os_log_errors_count", "_os_log_fault_default_callback", "_os_log_faults_count", "_os_log_fmt_compose",
    "_os_log_fmt_convert_trace", "_os_log_fmt_extract_pubdata", "_os_log_fmt_get_plugin", "_os_log_get_type",
    "_os_log_is_debug_enabled", "_os_log_is_enabled", "_os_log_pack_compose", "_os_log_pack_send",
    "_os_log_pack_send_and_compose", "_os_log_set_client_type", "_os_log_set_enabled", "_os_log_set_fault_callback",
    "_os_log_set_hook", "_os_log_set_hook_with_params", "_os_log_set_test_callback", "_os_log_shim_enabled",
    "_os_log_shim_legacy_logging_enabled", "_os_log_shim_to_stdout", "_os_log_shim_with_CFString", "_os_log_shim_with_CFString_4NSLog",
    "_os_log_type_enabled", "_os_log_type_get_name", "_os_log_with_args", "_os_log_with_args_4syslog",
    "_os_metric_dimensions_add", "_os_metric_dimensions_create", "_os_metric_group_create", "_os_set_logging_unreliable_for_current_thread",
    "_os_signpost_enabled", "_os_signpost_id_generate", "_os_signpost_id_make_with_pointer", "_os_signpost_set_introspection_hook_4Perf",
    "_os_state_add_handler", "_os_state_remove_handler", "_os_trace_debug_enabled", "_os_trace_get_mode",
    "_os_trace_get_type", "_os_trace_info_enabled", "_os_trace_set_mode",
};

static int
child_status(void (*fn)(void))
{
    pid_t pid = fork();
    if (pid == 0) {
        alarm(5);
        fn();
        _exit(0);
    }
    int st = 0;
    waitpid(pid, &st, 0);
    if (WIFSIGNALED(st))
        return 128 + WTERMSIG(st);
    return WEXITSTATUS(st);
}

static void
dt_normalize(const char *line, char *out, size_t outsz)
{
    const char *q = strchr(line, ']');
    const char *rest = (q && q[1] == ' ') ? q + 2 : line;
    snprintf(out, outsz, "%s", rest);
}

/* Child: write os_log output (DT mode) to a pipe; the parent prints the
 * message part of every line. */
static void
dt_child(void)
{
    os_log_t log = os_log_create("com.eden.c58", "cat");
    errno = ENOENT;
    P("dts1");
    os_log(log, "fmt pub=%{public}s priv=%{private}s d=%d pubd=%{public}d privd=%{private}d",
        "hello", "secret", -42, 43, 5);
    P("dts2");
    os_log(log, "nilobj=%@", (id)0);
    P("dts3");
    os_log(log, "cfobj=%{public}@", (id)CFSTR("cfobj"));
    P("dts4");
    errno = ENOENT;
    os_log(log, "errno=%m");
    P("dts5");
    os_log(OS_LOG_DEFAULT, "do-default pub=%{public}s", "x");
    P("dts6");
    os_log(log, "types x=%x u=%u lld=%lld", 0xab, 7u, -9LL);
    P("dts7");
    os_log_error(log, "err %d", 7);
    P("dts8");
    os_log_fault(log, "fault %d", 8);
    P("dts9");
    os_log_info(log, "info %d", 10);
    P("dts10");
    os_log_debug(log, "dbg %d", 9);
    P("dts11");
    os_log_with_type(log, OS_LOG_TYPE_INFO, "withtype %{public}s", "wt");
    P("dts12");
}


static void
signpost_child(void)
{
    os_log_t log = os_log_create("com.eden.c58", "sp");
    os_signpost_event_emit(log, os_signpost_id_generate(log), "evt", "evt %{public}s %d", "e", 1);
    os_signpost_interval_begin(log, os_signpost_id_generate(log), "ivl", "begin %d", 2);
    os_signpost_interval_end(log, os_signpost_id_generate(log), "ivl", "end %d", 3);
}


static void apply_f_fn(void *ctx) { *(int *)ctx = 42; }

static void label_child(void)
{
    _os_activity_label_useraction(&__dso_handle, "lbl");
    _os_activity_set_breadcrumb(&__dso_handle, "crumb");
}

static void typename_invalid_child(void)
{
    const char *(*f)(int) = (void *)dlsym(RTLD_DEFAULT, "os_log_type_get_name");
    const char *n = f(3);
    P("badname-child %s", n ? n : "(null)");
}


static void
backtrace_check(void)
{
    void *(*cc)(void) = (void *)dlsym(RTLD_DEFAULT, "os_log_backtrace_create_from_current");
    void *(*cp)(void **, unsigned long) = (void *)dlsym(RTLD_DEFAULT, "os_log_backtrace_create_from_pcs");
    unsigned long (*gl)(void *) = (void *)dlsym(RTLD_DEFAULT, "os_log_backtrace_get_length");
    char *(*cd)(void *) = (void *)dlsym(RTLD_DEFAULT, "os_log_backtrace_copy_description");
    void (*destroy)(void *) = (void *)dlsym(RTLD_DEFAULT, "os_log_backtrace_destroy");
    P("backtrace begin");
    void *bt = cc ? cc() : NULL;
    char *desc = bt ? cd(bt) : NULL;
    void *pcs[3] = { (void *)backtrace_check, (void *)backtrace_check, (void *)backtrace_check };
    void *pb = cp ? cp(pcs, 3) : NULL;
    P("backtrace cur=%d desc=%d pcs=%d pcslen3=%d",
        B(bt != NULL), B(desc != NULL && desc[0]),
        B(pb != NULL), B(pb && gl(pb) == 3));
    free(desc);
    if (bt) destroy(bt);
    if (pb) destroy(pb);
}

static void
create_null_child(void)
{
    os_log_t z = os_log_create(NULL, NULL);
    P("create-null child-nonnull=%d", z != NULL);
}

int
main(void)
{
    setvbuf(stdout, NULL, _IONBF, 0);
    setenv("OS_ACTIVITY_DT_MODE", "YES", 1);

    P("C58-BEGIN");
    os_log_t log = os_log_create("com.eden.c58", "cat");
    os_log_t log2 = os_log_create("com.eden.c58", "cat");
    os_log_t log3 = os_log_create("com.eden.c58", "other");
    P("create same=%d diff=%d empty=%d default=%d",
        log == log2, log != log3, os_log_create("", "") != NULL,
        OS_LOG_DEFAULT != NULL);
    P("create-null status=%d", child_status(create_null_child));

    P("enabled default=%d%d%d%d%d custom=%d%d%d%d%d invalid=%d%d%d",
        B(os_log_type_enabled(OS_LOG_DEFAULT, OS_LOG_TYPE_DEFAULT)),
        B(os_log_type_enabled(OS_LOG_DEFAULT, OS_LOG_TYPE_INFO)),
        B(os_log_type_enabled(OS_LOG_DEFAULT, OS_LOG_TYPE_DEBUG)),
        B(os_log_type_enabled(OS_LOG_DEFAULT, OS_LOG_TYPE_ERROR)),
        B(os_log_type_enabled(OS_LOG_DEFAULT, OS_LOG_TYPE_FAULT)),
        B(os_log_type_enabled(log, OS_LOG_TYPE_DEFAULT)),
        B(os_log_type_enabled(log, OS_LOG_TYPE_INFO)),
        B(os_log_type_enabled(log, OS_LOG_TYPE_DEBUG)),
        B(os_log_type_enabled(log, OS_LOG_TYPE_ERROR)),
        B(os_log_type_enabled(log, OS_LOG_TYPE_FAULT)),
        B(os_log_type_enabled(log, (os_log_type_t)0)),
        B(os_log_type_enabled(log, (os_log_type_t)0x80)),
        B(os_log_type_enabled(log, (os_log_type_t)0xff)));

    P("shim default=%d%d%d%d%d custom=%d%d%d%d%d",
        B(os_log_shim_enabled(OS_LOG_DEFAULT, OS_LOG_TYPE_DEFAULT)),
        B(os_log_shim_enabled(OS_LOG_DEFAULT, OS_LOG_TYPE_INFO)),
        B(os_log_shim_enabled(OS_LOG_DEFAULT, OS_LOG_TYPE_DEBUG)),
        B(os_log_shim_enabled(OS_LOG_DEFAULT, OS_LOG_TYPE_ERROR)),
        B(os_log_shim_enabled(OS_LOG_DEFAULT, OS_LOG_TYPE_FAULT)),
        B(os_log_shim_enabled(log, OS_LOG_TYPE_DEFAULT)),
        B(os_log_shim_enabled(log, OS_LOG_TYPE_INFO)),
        B(os_log_shim_enabled(log, OS_LOG_TYPE_DEBUG)),
        B(os_log_shim_enabled(log, OS_LOG_TYPE_ERROR)),
        B(os_log_shim_enabled(log, OS_LOG_TYPE_FAULT)));

    os_signpost_id_t s1 = os_signpost_id_generate(log);
    os_signpost_id_t s2 = os_signpost_id_generate(log);
    os_signpost_id_t p1 = os_signpost_id_make_with_pointer(log, (void *)0x1000);
    os_signpost_id_t p2 = os_signpost_id_make_with_pointer(log, (void *)0x1000);
    os_signpost_id_t p3 = os_signpost_id_make_with_pointer(log, (void *)0x2000);
    P("signpost enabled=%d%d ids=%d,%d ptr stable=%d distinct=%d nonzero=%d",
        B(os_signpost_enabled(OS_LOG_DEFAULT)), B(os_signpost_enabled(log)),
        B(s1 == 1), B(s2 == 2), B(p1 == p2), B(p1 != p3),
        B(p1 != 0 && p3 != 0));

    {
        const char *(*tn)(int) = (void *)dlsym(RTLD_DEFAULT, "os_log_type_get_name");
        P("typename %s/%s/%s/%s/%s", tn(0), tn(1), tn(2), tn(16), tn(17));
    }
    P("typename-invalid status=%d", child_status(typename_invalid_child));
    {
        extern long os_trace_get_mode(void);
        extern void os_trace_set_mode(long);
        extern bool os_trace_info_enabled(void);
        extern bool os_trace_debug_enabled(void);
        long m = os_trace_get_mode();
        int rt = 0;
        os_trace_set_mode(m);
        rt = os_trace_get_mode() == m;
        os_trace_set_mode(0);
        P("trace mode=%ld info=%d debug=%d roundtrip=%d after0=%ld", m,
            B(os_trace_info_enabled()), B(os_trace_debug_enabled()), rt,
            os_trace_get_mode());
        os_trace_set_mode(m);
    }
    P("legacy is_enabled=%d is_debug=%d", B(os_log_is_enabled(log)),
        B(os_log_is_debug_enabled(log)));
    {
        os_activity_id_t par = 777;
        os_activity_id_t nid = os_activity_get_identifier(OS_ACTIVITY_NONE, &par);
        os_activity_id_t cid = os_activity_get_identifier(OS_ACTIVITY_CURRENT, NULL);
        P("activity none-current none0=%d nonepar0=%d cur0=%d",
            B(nid == 0), B(par == 0), B(cid == 0));
    }
    {
        int ctx = 0;
        os_activity_apply_f(OS_ACTIVITY_NONE, &ctx, apply_f_fn);
        P("activity apply_f ctx=%d", ctx);
    }
    {
        __block int rani = 0;
        _os_activity_initiate(&__dso_handle, "init", OS_ACTIVITY_FLAG_DEFAULT, ^{ rani = 1; });
        P("activity initiate ran=%d", rani);
    }
    P("activity label status=%d", child_status(label_child));
    backtrace_check();
    P("objc OS_os_log=%d", B(dlsym(RTLD_DEFAULT, "OBJC_CLASS_$_OS_os_log") != NULL));

    os_activity_t a = os_activity_create("act-a", OS_ACTIVITY_NONE, OS_ACTIVITY_FLAG_DEFAULT);
    os_activity_t b = os_activity_create("act-b", a, OS_ACTIVITY_FLAG_DEFAULT);
    os_activity_id_t pa = 0;
    os_activity_id_t ia = os_activity_get_identifier(a, NULL);
    os_activity_id_t ib = os_activity_get_identifier(b, &pa);
    P("activity create=%d%d parent=%d distinct=%d",
        B(ia != 0), B(ib != 0), B(pa == ia), B(ia != ib));

    os_activity_id_t act[4];
    unsigned int n = 4, got = os_activity_get_active(act, &n);
    P("activity active-none got=%u n=%u", got, n);

    struct os_activity_scope_state_s state;
    os_activity_scope_enter(b, &state);
    os_activity_id_t in = os_activity_get_identifier(OS_ACTIVITY_CURRENT, NULL);
    n = 4;
    got = os_activity_get_active(act, &n);
    os_activity_t inone = os_activity_create("act-c", OS_ACTIVITY_CURRENT,
        OS_ACTIVITY_FLAG_IF_NONE_PRESENT);
    os_activity_scope_leave(&state);
    os_activity_id_t out = os_activity_get_identifier(OS_ACTIVITY_CURRENT, NULL);
    P("activity scope in=%d out=%d active-in got=%u n=%u first=%d if-none=%d",
        B(in == ib), B(out != ib), got, n, B(n > 0 && act[0] == ib),
        B(os_activity_get_identifier(inone, NULL) == ib));

    __block int ran = 0;
    os_activity_apply(a, ^{ ran = 1; });
    P("activity apply ran=%d", ran);

    /* DT-mode os_log text: stderr goes to a temp file while logging. */
    fflush(stderr);
    int saved = dup(2);
    FILE *cap = tmpfile();
    if (saved < 0 || !cap)
        return 2;
    dup2(fileno(cap), 2);
    dt_child();
    fflush(stderr);
    dup2(saved, 2);
    close(saved);
    rewind(cap);
    char line[8192];
    int dt_lines = 0;
    while (fgets(line, sizeof(line), cap)) {
        size_t len = strlen(line);
        while (len && (line[len - 1] == '\n' || line[len - 1] == '\r'))
            line[--len] = '\0';
        char norm[8192];
        dt_normalize(line, norm, sizeof(norm));
        P("dt: %s", norm);
        dt_lines++;
    }
    fclose(cap);
    P("dt-log lines=%d", dt_lines);

    /* DT-mode signposts: the host prints nothing for them. */
    fflush(stderr);
    saved = dup(2);
    cap = tmpfile();
    if (saved < 0 || !cap)
        return 2;
    dup2(fileno(cap), 2);
    signpost_child();
    fflush(stderr);
    dup2(saved, 2);
    close(saved);
    rewind(cap);
    int sp_lines = 0;
    while (fgets(line, sizeof(line), cap))
        sp_lines++;
    fclose(cap);
    P("dt-signpost lines=%d", sp_lines);

    int present = 0;
    int total = (int)(sizeof(tbd_symbols) / sizeof(tbd_symbols[0]));
    for (int i = 0; i < total; i++) {
        if (dlsym(RTLD_DEFAULT, tbd_symbols[i] + 1))
            present++;
        else
            P("missing %s", tbd_symbols[i]);
    }
    P("exports present=%d total=%d", present, total);
    P("C58-END");
    return 0;
}
