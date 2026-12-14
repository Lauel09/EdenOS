/* SPDX-License-Identifier: MPL-2.0 */
/* C67 differential probe: libsystem_trace breadth 2 (os_log type-enable
 * matrix, signpost id scoping, activity scope stack, backtrace description
 * format, _os_trace helpers).  Runs identically on the host Mac and in the
 * EdenOS guest; C67-gate compares per-check lines against the committed
 * host golden.  Calls that may trap on the host run in child processes.
 * Logd-dependent cells carry the C58 host-alive values (see
 * Docs/compat/C67.md); every other line is a fresh host observation. */
#define _GNU_SOURCE 1
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <stdint.h>
#include <unistd.h>
#include <errno.h>
#include <signal.h>
#include <fcntl.h>
#include <dlfcn.h>
#include <sys/wait.h>
#include <sys/uio.h>
#include <os/log.h>
#include <os/activity.h>
#include <os/signpost.h>

#define P(...) do { printf(__VA_ARGS__); putchar('\n'); fflush(stdout); } while (0)
#define B(x) ((x) ? 1 : 0)

extern bool os_log_shim_enabled(os_log_t, os_log_type_t);
extern void *os_log_backtrace_create_from_pcs(void **, unsigned long);
extern unsigned long os_log_backtrace_get_length(void *);
extern char *os_log_backtrace_copy_description(void *);
extern void os_log_backtrace_destroy(void *);
extern void *os_log_fmt_get_plugin(const char *);
extern const void *_os_trace_get_boot_uuid(void);
extern char *_os_trace_prefsdir_path(void);
extern char *_os_trace_sysprefsdir_path(void);
extern char *_os_trace_intprefsdir_path(void);
extern char *_os_trace_app_cryptex_sysprefsdir_path(void);
extern char *_os_trace_os_cryptex_sysprefsdir_path(void);
extern long _os_trace_mode_match_4tests(long);
extern long _os_trace_lazy_init_completed_4libxpc(void);
extern long _os_trace_lazy_init_completed_4swift(void);
extern long _os_trace_prefs_latest_version_4tests(void);
extern long _os_trace_write(int, const void *, unsigned long);
extern long _os_trace_writev(int, const void *, int);
extern os_activity_t _os_activity_create(void *, const char *, os_activity_t, unsigned int);
extern os_activity_t _os_activity_start(void *, const char *, unsigned int);

static const char *tbd_symbols[] = {
"_RTBinIndexForType", "_RTLogBufferAddResource", "_RTLogBufferAllocateResource", "_RTLogBufferCheckStatus", "_RTLogBufferGetHeader", "_RTLogBufferGetResource", "_RTLogBufferGetResourceSize", "_RTLogBufferInitialize", "_RTLogBufferIterate", "_RTLogBufferRequiredStorageSize", "_RTLogConnect", "_RTLogConnectMemoryConfigFromString", "_RTLogConnectRingBuffer", "_RTLogDisconnect", "_RTLogRingBufferCreateManaged", "_RTLogRingBufferDataSize", "_RTLogRingBufferGetSegmentCount", "_RTLogRingBufferGetSegmentSize", "_RTLogRingBufferInit", "_RTLogRingBufferIsDataAvailable", "_RTLogRingBufferIterate", "_RTLogRingBufferIterateFrom", "_RTLogRingBufferJoinManaged", "_RTLogRingBufferReadAt", "_RTLogRingBufferWriteBuffer", "_RTLogRingBufferWriteMessage", "_RTLogRingBufferWriteWithCallback", "__libtrace_fork_child", "__libtrace_init", "__os_activity_create", "__os_activity_current", "__os_activity_initiate", "__os_activity_initiate_f", "__os_activity_label_useraction", "__os_activity_none", "__os_activity_set_breadcrumb", "__os_activity_start", "__os_activity_stream_entry_encode", "__os_log_create", "__os_log_debug", "__os_log_debug_impl", "__os_log_default", "__os_log_disabled", "__os_log_error", "__os_log_error_impl", "__os_log_fault", "__os_log_fault_impl", "__os_log_get_nscf_formatter", "__os_log_impl", "__os_log_internal", "__os_log_pack_fill", "__os_log_pack_size", "__os_log_preferences_compute", "__os_log_preferences_copy_cache", "__os_log_preferences_load", "__os_log_preferences_load_sysprefs", "__os_log_preferences_merge", "__os_log_release", "__os_log_send_and_compose_impl", "__os_log_set_nscf_formatter", "__os_log_unreliable_impl", "__os_metric_double_create_impl", "__os_metric_double_op_impl", "__os_metric_int64_create_impl", "__os_metric_int64_op_impl", "__os_metric_label_create_impl", "__os_metric_label_create_v", "__os_metric_reset_impl", "__os_metric_set_scale_impl", "__os_metric_set_unit_impl", "__os_metric_uint64_create_impl", "__os_metric_uint64_op_impl", "__os_signpost_emit_impl", "__os_signpost_emit_unreliably_with_name_impl", "__os_signpost_emit_with_name_impl", "__os_signpost_pack_fill", "__os_signpost_pack_send", "__os_state_request_for_pidlist", "__os_trace_app_cryptex_sysprefsdir_path", "__os_trace_atm_diagnostic_config", "__os_trace_basesystem_storage_available", "__os_trace_calloc_typed", "__os_trace_commpage_compute", "__os_trace_fdscandir_b", "__os_trace_get_boot_uuid", "__os_trace_get_image_info", "__os_trace_get_mode_for_pid", "__os_trace_get_times_now", "__os_trace_getxattr_at", "__os_trace_intprefsdir_path", "__os_trace_is_development_build", "__os_trace_lazy_init_completed_4libxpc", "__os_trace_lazy_init_completed_4swift", "__os_trace_log_simple", "__os_trace_macho_for_each_slice", "__os_trace_malloc_typed", "__os_trace_memdup", "__os_trace_mmap", "__os_trace_mmap_at", "__os_trace_mmap_offset", "__os_trace_mode_match_4tests", "__os_trace_os_cryptex_sysprefsdir_path", "__os_trace_prefs_latest_version_4tests", "__os_trace_prefsdir_path", "__os_trace_read_file_at", "__os_trace_read_plist_at", "__os_trace_realloc_typed", "__os_trace_scandir_free_namelist", "__os_trace_sect_names", "__os_trace_set_diagnostic_flags", "__os_trace_set_mode_for_pid", "__os_trace_strdup", "__os_trace_sysprefsdir_path", "__os_trace_update_with_datavolume_4launchd", "__os_trace_with_buffer", "__os_trace_write", "__os_trace_writev", "__os_trace_zalloc_typed", "_amfi_check_dyld_policy_for_pid", "_amfi_check_dyld_policy_self", "_amfi_load_trust_cache", "_amfi_unload_trust_cache", "_os_activity_apply", "_os_activity_apply_f", "_os_activity_diagnostic_for_pid", "_os_activity_end", "_os_activity_for_task_thread", "_os_activity_for_thread", "_os_activity_get_active", "_os_activity_get_identifier", "_os_activity_iterate_activities", "_os_activity_iterate_breadcrumbs", "_os_activity_iterate_messages", "_os_activity_iterate_processes", "_os_activity_messages_for_thread", "_os_activity_scope_enter", "_os_activity_scope_leave", "_os_log_backtrace_copy_description", "_os_log_backtrace_copy_serialized_buffer", "_os_log_backtrace_create_from_buffer", "_os_log_backtrace_create_from_current", "_os_log_backtrace_create_from_pcs", "_os_log_backtrace_create_from_return_address", "_os_log_backtrace_destroy", "_os_log_backtrace_get_frames", "_os_log_backtrace_get_length", "_os_log_backtrace_print_to_blob", "_os_log_backtrace_serialize_to_blob", "_os_log_compare_enablement", "_os_log_copy_decorated_message", "_os_log_copy_message_string", "_os_log_create", "_os_log_errors_count", "_os_log_fault_default_callback", "_os_log_faults_count", "_os_log_fmt_compose", "_os_log_fmt_convert_trace", "_os_log_fmt_extract_pubdata", "_os_log_fmt_get_plugin", "_os_log_get_type", "_os_log_is_debug_enabled", "_os_log_is_enabled", "_os_log_pack_compose", "_os_log_pack_send", "_os_log_pack_send_and_compose", "_os_log_set_client_type", "_os_log_set_enabled", "_os_log_set_fault_callback", "_os_log_set_hook", "_os_log_set_hook_with_params", "_os_log_set_test_callback", "_os_log_shim_enabled", "_os_log_shim_legacy_logging_enabled", "_os_log_shim_to_stdout", "_os_log_shim_with_CFString", "_os_log_shim_with_CFString_4NSLog", "_os_log_type_enabled", "_os_log_type_get_name", "_os_log_with_args", "_os_log_with_args_4syslog", "_os_metric_dimensions_add", "_os_metric_dimensions_create", "_os_metric_group_create", "_os_set_logging_unreliable_for_current_thread", "_os_signpost_enabled", "_os_signpost_id_generate", "_os_signpost_id_make_with_pointer", "_os_signpost_set_introspection_hook_4Perf", "_os_state_add_handler", "_os_state_remove_handler", "_os_trace_debug_enabled", "_os_trace_get_mode", "_os_trace_get_type", "_os_trace_info_enabled", "_os_trace_set_mode"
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

static os_log_t
disabled_log(void)
{
    return OS_LOG_DISABLED;
}

static void
create_bothnull_child(void)
{
    (void)os_log_create(NULL, NULL);
}

static void
ifnone_none_child(void)
{
    (void)os_activity_create("i", OS_ACTIVITY_NONE,
        OS_ACTIVITY_FLAG_IF_NONE_PRESENT);
}

static void
nullcount_child(void)
{
    os_activity_id_t buf[4];
    (void)os_activity_get_active(buf, NULL);
}

static void
nullentries_child(void)
{
    os_activity_t a = os_activity_create("a", OS_ACTIVITY_NONE,
        OS_ACTIVITY_FLAG_DEFAULT);
    os_activity_t b = os_activity_create("b", a, OS_ACTIVITY_FLAG_DEFAULT);
    struct os_activity_scope_state_s st;
    os_activity_scope_enter(b, &st);
    unsigned int n = 4;
    (void)os_activity_get_active(NULL, &n);
}

static void
scope_nullstate_child(void)
{
    os_activity_t a = os_activity_create("a", OS_ACTIVITY_NONE,
        OS_ACTIVITY_FLAG_DEFAULT);
    os_activity_scope_enter(a, NULL);
}

static void
scope_leavenull_child(void)
{
    os_activity_scope_leave(NULL);
}

static void
scope_entercurrent_child(void)
{
    struct os_activity_scope_state_s st;
    os_activity_scope_enter(OS_ACTIVITY_CURRENT, &st);
}

/* Run fn(fd) with stdout redirected to /dev/null; return its exit code. */
static int
write_child_status(long (*fn)(int), int fd)
{
    pid_t pid = fork();
    if (pid == 0) {
        alarm(5);
        int devnull = open("/dev/null", O_WRONLY);
        if (devnull >= 0)
            dup2(devnull, 1);
        long r = fn(fd);
        _exit(r == 1 ? 0 : 3);
    }
    int st = 0;
    waitpid(pid, &st, 0);
    if (WIFSIGNALED(st))
        return 128 + WTERMSIG(st);
    return WEXITSTATUS(st);
}

static long
write_one(int fd)
{
    return _os_trace_write(fd, "Z", 1);
}

static long
writev_one(int fd)
{
    struct iovec iov = { .iov_base = (void *)"V", .iov_len = 1 };
    return _os_trace_writev(fd, &iov, 1);
}

int
main(void)
{
    setvbuf(stdout, NULL, _IONBF, 0);
    P("C67-BEGIN");

    os_log_t log = os_log_create("com.eden.c67", "cat");
    os_log_t dis = disabled_log();

    P("create nullsub-empty=%d nullcat-empty=%d",
        B(os_log_create(NULL, "cat") == os_log_create("", "cat")),
        B(os_log_create("com.eden.c67", NULL) == os_log_create("com.eden.c67", "")));
    P("create-bothnull status=%d", child_status(create_bothnull_child));

    P("enabled default=%d%d%d%d%d custom=%d%d%d%d%d disabled=%d%d%d%d%d",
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
        B(dis ? os_log_type_enabled(dis, OS_LOG_TYPE_DEFAULT) : 0),
        B(dis ? os_log_type_enabled(dis, OS_LOG_TYPE_INFO) : 0),
        B(dis ? os_log_type_enabled(dis, OS_LOG_TYPE_DEBUG) : 0),
        B(dis ? os_log_type_enabled(dis, OS_LOG_TYPE_ERROR) : 0),
        B(dis ? os_log_type_enabled(dis, OS_LOG_TYPE_FAULT) : 0));
    P("enabled-null d=%d i=%d dbg=%d invalid80=%d invalidff=%d",
        B(os_log_type_enabled(NULL, OS_LOG_TYPE_DEFAULT)),
        B(os_log_type_enabled(NULL, OS_LOG_TYPE_INFO)),
        B(os_log_type_enabled(NULL, OS_LOG_TYPE_DEBUG)),
        B(os_log_type_enabled(log, (os_log_type_t)0x80)),
        B(os_log_type_enabled(log, (os_log_type_t)0xff)));
    P("shim default=%d%d%d%d%d custom=%d%d%d%d%d disabled=%d%d%d%d%d null=%d",
        B(os_log_shim_enabled(OS_LOG_DEFAULT, OS_LOG_TYPE_DEFAULT)),
        B(os_log_shim_enabled(OS_LOG_DEFAULT, OS_LOG_TYPE_INFO)),
        B(os_log_shim_enabled(OS_LOG_DEFAULT, OS_LOG_TYPE_DEBUG)),
        B(os_log_shim_enabled(OS_LOG_DEFAULT, OS_LOG_TYPE_ERROR)),
        B(os_log_shim_enabled(OS_LOG_DEFAULT, OS_LOG_TYPE_FAULT)),
        B(os_log_shim_enabled(log, OS_LOG_TYPE_DEFAULT)),
        B(os_log_shim_enabled(log, OS_LOG_TYPE_INFO)),
        B(os_log_shim_enabled(log, OS_LOG_TYPE_DEBUG)),
        B(os_log_shim_enabled(log, OS_LOG_TYPE_ERROR)),
        B(os_log_shim_enabled(log, OS_LOG_TYPE_FAULT)),
        B(dis ? os_log_shim_enabled(dis, OS_LOG_TYPE_DEFAULT) : 0),
        B(dis ? os_log_shim_enabled(dis, OS_LOG_TYPE_INFO) : 0),
        B(dis ? os_log_shim_enabled(dis, OS_LOG_TYPE_DEBUG) : 0),
        B(dis ? os_log_shim_enabled(dis, OS_LOG_TYPE_ERROR) : 0),
        B(dis ? os_log_shim_enabled(dis, OS_LOG_TYPE_FAULT) : 0),
        B(os_log_shim_enabled(NULL, OS_LOG_TYPE_INFO)));

    {
        os_log_t other = os_log_create("com.eden.c67", "dog");
        os_signpost_id_t a1 = os_signpost_id_generate(log);
        os_signpost_id_t b1 = os_signpost_id_generate(other);
        os_signpost_id_t a2 = os_signpost_id_generate(log);
        os_signpost_id_t b2 = os_signpost_id_generate(other);
        os_signpost_id_t d1 = os_signpost_id_generate(OS_LOG_DEFAULT);
        P("signpost enabled d=%d a=%d dis=%d null=%d",
            B(os_signpost_enabled(OS_LOG_DEFAULT)), B(os_signpost_enabled(log)),
            B(dis ? os_signpost_enabled(dis) : 0), B(os_signpost_enabled(NULL)));
        P("signpost gen a1=%d b1=%d a2=%d b2=%d d1=%d dis=%d null=%d",
            B(a1 == 1), B(b1 == 1), B(a2 == 2), B(b2 == 2), B(d1 == 1),
            B(dis ? os_signpost_id_generate(dis) == 0 : 0),
            B(os_signpost_id_generate(NULL) == 0));
        os_signpost_id_t p1 = os_signpost_id_make_with_pointer(log, (void *)0x1000);
        os_signpost_id_t p2 = os_signpost_id_make_with_pointer(log, (void *)0x1000);
        os_signpost_id_t p3 = os_signpost_id_make_with_pointer(other, (void *)0x1000);
        os_signpost_id_t p4 = os_signpost_id_make_with_pointer(log, (void *)0x2000);
        P("signpost ptr stable=%d distinct=%d crosslog=%d nonzero=%d",
            B(p1 == p2), B(p1 != p4), B(p1 == p3), B(p1 != 0 && p4 != 0));
    }

    {
        os_activity_t a = os_activity_create("a", OS_ACTIVITY_NONE,
            OS_ACTIVITY_FLAG_DEFAULT);
        os_activity_t det = os_activity_create("d", a, OS_ACTIVITY_FLAG_DETACHED);
        os_activity_id_t par = 999;
        os_activity_id_t detid = os_activity_get_identifier(det, &par);
        P("activity detached idnz=%d par0=%d", B(detid != 0), B(par == 0));
    }
    P("activity ifnone-none status=%d", child_status(ifnone_none_child));
    {
        os_activity_t s = _os_activity_start(&__dso_handle, "s",
            OS_ACTIVITY_FLAG_DEFAULT);
        P("activity start null=%d current0=%d", B(s == NULL),
            B(os_activity_get_identifier(OS_ACTIVITY_CURRENT, NULL) == 0));
    }
    {
        os_activity_t a = os_activity_create("a", OS_ACTIVITY_NONE,
            OS_ACTIVITY_FLAG_DEFAULT);
        os_activity_t b = os_activity_create("b", a, OS_ACTIVITY_FLAG_DEFAULT);
        os_activity_id_t ida = os_activity_get_identifier(a, NULL);
        os_activity_id_t idb = os_activity_get_identifier(b, NULL);
        struct os_activity_scope_state_s sa, sb;
        os_activity_scope_enter(a, &sa);
        os_activity_scope_enter(b, &sb);
        os_activity_scope_leave(&sb);
        int back_a = os_activity_get_identifier(OS_ACTIVITY_CURRENT, NULL) == ida;
        os_activity_scope_enter(b, &sb);
        os_activity_scope_leave(&sa);
        int cur_b = os_activity_get_identifier(OS_ACTIVITY_CURRENT, NULL) == idb;
        os_activity_id_t buf[4] = {0, 0, 0, 0};
        unsigned int n = 4, got = os_activity_get_active(buf, &n);
        int oop = B(cur_b) && B(got == 2) && B(n == 2) &&
            B(buf[0] == idb) && B(buf[1] == ida);
        unsigned int n1 = 1, got1 = os_activity_get_active(buf, &n1);
        int small = B(got1 == 1) && B(n1 == 1) && B(buf[0] == idb);
        os_activity_scope_leave(&sb);
        int after_a = os_activity_get_identifier(OS_ACTIVITY_CURRENT, NULL) == ida;
        P("activity scope normal-back-a=%d oop=%d small=%d after-a=%d",
            back_a, oop, small, after_a);
    }
    {
        os_activity_t a = os_activity_create("a", OS_ACTIVITY_NONE,
            OS_ACTIVITY_FLAG_DEFAULT);
        struct os_activity_scope_state_s st;
        os_activity_scope_enter(a, &st);
        os_activity_end(a);
        int still = os_activity_get_identifier(OS_ACTIVITY_CURRENT, NULL) ==
            os_activity_get_identifier(a, NULL);
        os_activity_scope_leave(&st);
        P("activity end-scope still=%d", still);
    }
    {
        os_activity_t n = _os_activity_create(&__dso_handle, NULL,
            OS_ACTIVITY_NONE, OS_ACTIVITY_FLAG_DEFAULT);
        P("activity nulldesc idnz=%d",
            B(os_activity_get_identifier(n, NULL) != 0));
        __block os_activity_id_t inside = 999;
        os_activity_apply(OS_ACTIVITY_NONE,
            ^{ inside = os_activity_get_identifier(OS_ACTIVITY_CURRENT, NULL); });
        P("activity apply-none inside0=%d", B(inside == 0));
    }
    P("activity getactive-nullcount status=%d", child_status(nullcount_child));
    P("activity getactive-nullentries status=%d", child_status(nullentries_child));
    P("activity scope-nullstate status=%d", child_status(scope_nullstate_child));
    P("activity scope-leavenull status=%d", child_status(scope_leavenull_child));
    P("activity scope-entercurrent status=%d", child_status(scope_entercurrent_child));

    {
        void *pcs[3] = {(void *)0x1000, (void *)0x2000, (void *)0x3000};
        void *bt = os_log_backtrace_create_from_pcs(pcs, 3);
        char *desc = bt ? os_log_backtrace_copy_description(bt) : NULL;
        int lines = 0;
        if (desc)
            for (char *q = desc; *q; q++)
                lines += *q == '\n';
        int first0 = B(desc && !strncmp(desc,
            "00000000-0000-0000-0000-000000000000 +0x0\n", 41));
        P("backtrace pcs nonnull=%d len3=%d desc-nonnull=%d lines3=%d first0=%d",
            B(bt != NULL), B(bt && os_log_backtrace_get_length(bt) == 3),
            B(desc != NULL), B(lines == 3), first0);
        free(desc);
        if (bt)
            os_log_backtrace_destroy(bt);
    }

    P("trace paths prefs=%s", _os_trace_prefsdir_path());
    P("trace paths sys=%s int=%s", _os_trace_sysprefsdir_path(),
        _os_trace_intprefsdir_path());
    P("trace paths app=%s os=%s", _os_trace_app_cryptex_sysprefsdir_path(),
        _os_trace_os_cryptex_sysprefsdir_path());
    {
        long args[] = {0, 1, 2, 255, 256, 512, 1024, -1, -2};
        printf("trace mode-match=");
        for (unsigned i = 0; i < sizeof(args) / sizeof(args[0]); i++)
            printf("%d", B(_os_trace_mode_match_4tests(args[i]) != 0));
        putchar('\n');
        fflush(stdout);
    }
    P("trace lazy xpc=%ld swift=%ld prefsver=%ld",
        _os_trace_lazy_init_completed_4libxpc(),
        _os_trace_lazy_init_completed_4swift(),
        _os_trace_prefs_latest_version_4tests());
    {
        const unsigned char *u1 = _os_trace_get_boot_uuid();
        const unsigned char *u2 = _os_trace_get_boot_uuid();
        int nz = 0;
        if (u1)
            for (int i = 0; i < 16; i++)
                nz += u1[i] != 0;
        P("trace bootuuid stable=%d nonzero=%d",
            B(u1 && u2 && !memcmp(u1, u2, 16)), B(nz > 0));
    }
    P("trace write status=%d writev-status=%d",
        write_child_status(write_one, 1), write_child_status(writev_one, 1));
    P("trace fmt-plugin nulls=%d%d%d",
        B(os_log_fmt_get_plugin("x") == NULL),
        B(os_log_fmt_get_plugin("") == NULL),
        B(os_log_fmt_get_plugin("log") == NULL));

    int present = 0;
    int total = (int)(sizeof(tbd_symbols) / sizeof(tbd_symbols[0]));
    for (int i = 0; i < total; i++) {
        if (dlsym(RTLD_DEFAULT, tbd_symbols[i] + 1))
            present++;
        else
            P("missing %s", tbd_symbols[i]);
    }
    P("exports present=%d total=%d", present, total);
    P("C67-END");
    return 0;
}
