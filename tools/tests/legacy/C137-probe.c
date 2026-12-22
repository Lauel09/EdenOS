/* SPDX-License-Identifier: MPL-2.0 */
/*
 * C137 differential probe: OS_ACTIVITY_MODE / trace mode effects on os_log
 * level enablement, signpost enablement and pointer ids, DT emission and
 * os_activity relations.  Same source runs on the macOS host and in the
 * ravynOS guest; every value is relational or env-controlled, never an id,
 * address or timestamp.  Each case runs in a freshly exec'd copy of the
 * forked child so environment-derived state cannot leak between cases.
 *   C137-probe            emit all check lines
 *   C137-probe --check <golden>
 */
#include <os/activity.h>
#include <os/log.h>
#include <os/signpost.h>
#include <stdarg.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/types.h>
#include <sys/wait.h>
#include <unistd.h>

extern bool os_log_is_enabled(os_log_t);
extern bool os_log_is_debug_enabled(os_log_t);
extern long os_trace_get_mode(void);
extern void os_trace_set_mode(long);
extern bool os_trace_info_enabled(void);
extern bool os_trace_debug_enabled(void);

#define MAXKV 512
struct kv { char name[128]; char val[768]; };
static struct kv emitted[MAXKV];
static int nemitted;
static const char *g_case;

static void
line(const char *name, const char *fmt, ...)
{
    char tmp[768];
    va_list ap;

    va_start(ap, fmt);
    vsnprintf(tmp, sizeof(tmp), fmt, ap);
    va_end(ap);
    if (nemitted < MAXKV) {
        snprintf(emitted[nemitted].name, sizeof(emitted[nemitted].name),
            "c137.%s", name);
        snprintf(emitted[nemitted].val, sizeof(emitted[nemitted].val), "%s",
            tmp);
        nemitted++;
    }
}

static void
print_lines(void)
{
    for (int i = 0; i < nemitted; i++)
        printf("%s=%s\n", emitted[i].name, emitted[i].val);
}

/* ---------------- OS_ACTIVITY_MODE matrix ---------------- */

static void
eline(const char *name, const char *fmt, ...)
{
    char full[128], tmp[768];
    va_list ap;

    snprintf(full, sizeof(full), "%s.%s", g_case + 4, name);
    va_start(ap, fmt);
    vsnprintf(tmp, sizeof(tmp), fmt, ap);
    va_end(ap);
    line(full, "%s", tmp);
}

static void
env_child(void)
{
    os_log_t lg = os_log_create("com.eden.c137", "env");
    int local = 0;

    eline("mode", "%ld", os_trace_get_mode());
    eline("trace_info", "%d", os_trace_info_enabled());
    eline("trace_debug", "%d", os_trace_debug_enabled());
    eline("is_enabled_default", "%d", os_log_is_enabled(OS_LOG_DEFAULT));
    eline("is_enabled_null", "%d", os_log_is_enabled(NULL));
    eline("is_debug_default", "%d", os_log_is_debug_enabled(OS_LOG_DEFAULT));
    eline("type_default", "%d%d%d%d%d",
        os_log_type_enabled(OS_LOG_DEFAULT, OS_LOG_TYPE_DEFAULT),
        os_log_type_enabled(OS_LOG_DEFAULT, OS_LOG_TYPE_INFO),
        os_log_type_enabled(OS_LOG_DEFAULT, OS_LOG_TYPE_DEBUG),
        os_log_type_enabled(OS_LOG_DEFAULT, OS_LOG_TYPE_ERROR),
        os_log_type_enabled(OS_LOG_DEFAULT, OS_LOG_TYPE_FAULT));
    eline("type_created", "%d%d%d%d%d",
        os_log_type_enabled(lg, OS_LOG_TYPE_DEFAULT),
        os_log_type_enabled(lg, OS_LOG_TYPE_INFO),
        os_log_type_enabled(lg, OS_LOG_TYPE_DEBUG),
        os_log_type_enabled(lg, OS_LOG_TYPE_ERROR),
        os_log_type_enabled(lg, OS_LOG_TYPE_FAULT));
    eline("type_disabled", "%d",
        os_log_type_enabled(OS_LOG_DISABLED, OS_LOG_TYPE_DEFAULT));
    eline("info_enabled", "%d", os_log_info_enabled(OS_LOG_DEFAULT));
    eline("debug_enabled", "%d", os_log_debug_enabled(OS_LOG_DEFAULT));
    eline("sp_enabled", "%d", os_signpost_enabled(OS_LOG_DEFAULT));
    eline("sp_gen", "%d", os_signpost_id_generate(OS_LOG_DEFAULT) != 0);
    eline("sp_ptr", "%d",
        os_signpost_id_make_with_pointer(OS_LOG_DEFAULT, &local) != 0);
    eline("sp_ptr_null", "%d",
        os_signpost_id_make_with_pointer(OS_LOG_DEFAULT, NULL) != 0);
}

/* ---------------- DT emission ---------------- */

static void
dt_child(void)
{
    os_log_t lg = os_log_create("com.eden.c137", "dt");
    FILE *f = tmpfile();
    char buf[1024], nm[64];
    int has_default = 0, has_category = 0;

    if (!f) {
        line("dt.tmpfile", "0");
        return;
    }
    fflush(NULL);
    dup2(fileno(f), 2);
    os_log(OS_LOG_DEFAULT, "#900 default-marker");
    os_log(lg, "#901 category-marker");
    fflush(stderr);
    rewind(f);
    while (fgets(buf, sizeof(buf), f)) {
        if (strstr(buf, "#900 default-marker"))
            has_default++;
        if (strstr(buf, "#901 category-marker"))
            has_category++;
    }
    fclose(f);
    snprintf(nm, sizeof(nm), "dt.%s", g_case + 3);
    line(nm, "default=%d category=%d", has_default, has_category);
}

/* ---------------- os_trace_set_mode ---------------- */

static void
mode_seq_child(void)
{
    static const long vals[] = { 0, 1, 2, 3, 255, 256, 257, 511, 1024, -1 };

    for (int i = 0; i < (int)(sizeof(vals)/sizeof(vals[0])); i++) {
        char nm[32];
        os_trace_set_mode(vals[i]);
        snprintf(nm, sizeof(nm), "mode.seq%d", i);
        line(nm, "%ld->%ld", vals[i], os_trace_get_mode());
    }
}

static void
mode_at2_child(void)
{
    os_trace_set_mode(2);
    line("mode.at2", "trace_debug=%d is_debug=%d type_debug=%d type_info=%d",
        os_trace_debug_enabled(), os_log_is_debug_enabled(OS_LOG_DEFAULT),
        os_log_type_enabled(OS_LOG_DEFAULT, OS_LOG_TYPE_DEBUG),
        os_log_type_enabled(OS_LOG_DEFAULT, OS_LOG_TYPE_INFO));
}

static void
mode_at256_child(void)
{
    os_trace_set_mode(256);
    line("mode.at256", "type_default=%d sp_enabled=%d sp_gen=%d sp_ptr=%d",
        os_log_type_enabled(OS_LOG_DEFAULT, OS_LOG_TYPE_DEFAULT),
        os_signpost_enabled(OS_LOG_DEFAULT),
        os_signpost_id_generate(OS_LOG_DEFAULT) != 0,
        os_signpost_id_make_with_pointer(OS_LOG_DEFAULT, &(int){ 1 }) != 0);
}

static void
mode_at0_child(void)
{
    os_trace_set_mode(0);
    line("mode.at0", "trace_debug=%d type_debug=%d type_info=%d",
        os_trace_debug_enabled(),
        os_log_type_enabled(OS_LOG_DEFAULT, OS_LOG_TYPE_DEBUG),
        os_log_type_enabled(OS_LOG_DEFAULT, OS_LOG_TYPE_INFO));
}

static void
mode_fresh257_child(void)
{
    os_trace_set_mode(257);
    line("mode.fresh257", "%ld", os_trace_get_mode());
}

static void
mode_mask_child(void)
{
    os_trace_set_mode(-1);
    line("mode.mask_neg1", "%ld", os_trace_get_mode());
    os_trace_set_mode(1);
    line("mode.mask_after", "%ld", os_trace_get_mode());
}

/* ---------------- signpost / activity ---------------- */

static void
signpost_section(void)
{
    os_log_t a = os_log_create("com.eden.c137", "sp");
    os_log_t b = os_log_create("com.eden.c137", "sp2");
    os_signpost_id_t x1 = os_signpost_id_generate(a);
    os_signpost_id_t x2 = os_signpost_id_generate(a);
    os_signpost_id_t y1 = os_signpost_id_generate(b);
    int local = 5, local2 = 6;
    os_signpost_id_t p1 = os_signpost_id_make_with_pointer(a, &local);
    os_signpost_id_t p2 = os_signpost_id_make_with_pointer(a, &local);
    os_signpost_id_t p3 = os_signpost_id_make_with_pointer(b, &local);

    line("s.gen_nonzero", "%d", x1 != 0);
    line("s.gen_next_gt", "%d", x2 > x1);
    line("s.gen_cross_gt", "%d", y1 > x2);
    line("s.gen_disabled0", "%d", os_signpost_id_generate(OS_LOG_DISABLED) == 0);
    line("s.gen_null0", "%d", os_signpost_id_generate(NULL) == 0);
    line("s.enabled", "%d", os_signpost_enabled(a));
    line("s.disabled_enabled", "%d", os_signpost_enabled(OS_LOG_DISABLED));
    line("s.null_enabled", "%d", os_signpost_enabled(NULL));
    line("s.ptr_stable", "%d", p1 == p2);
    line("s.ptr_cross_log", "%d", p1 == p3);
    line("s.ptr_nonzero", "%d", p1 != 0);
    line("s.ptr_distinct", "%d",
        os_signpost_id_make_with_pointer(a, &local)
            != os_signpost_id_make_with_pointer(a, &local2));
    line("s.ptr_null_ptr_nonzero", "%d",
        os_signpost_id_make_with_pointer(a, NULL) != 0);
    line("s.ptr_null_log0", "%d",
        os_signpost_id_make_with_pointer(NULL, &local) == 0);
    line("s.ptr_disabled0", "%d",
        os_signpost_id_make_with_pointer(OS_LOG_DISABLED, &local) == 0);
}

static void
activity_section(void)
{
    os_activity_id_t par = 123, par2 = 123;
    struct os_activity_scope_state_s s1, s2, s3;
    os_activity_t a1, a2, a3, a4, a5, st;
    os_activity_id_t ents[4];
    unsigned int cnt = 4, n;

    a1 = os_activity_create("a1", OS_ACTIVITY_NONE, OS_ACTIVITY_FLAG_DEFAULT);
    memset(&s1, 0, sizeof(s1));
    os_activity_scope_enter(a1, &s1);
    a2 = os_activity_create("a2", OS_ACTIVITY_CURRENT,
        OS_ACTIVITY_FLAG_DEFAULT);
    par = 999;
    os_activity_get_identifier(a2, &par);
    line("a.parent_is_current", "%d",
        par == os_activity_get_identifier(a1, NULL));
    a3 = os_activity_create("a3", OS_ACTIVITY_CURRENT,
        OS_ACTIVITY_FLAG_DETACHED);
    par = 999;
    os_activity_get_identifier(a3, &par);
    line("a.detached_parent0", "%d", par == 0);
    a4 = os_activity_create("a4", OS_ACTIVITY_CURRENT,
        OS_ACTIVITY_FLAG_IF_NONE_PRESENT);
    line("a.ifnone_eq_current", "%d",
        os_activity_get_identifier(a4, NULL) ==
        os_activity_get_identifier(OS_ACTIVITY_CURRENT, NULL));
    memset(&s2, 0, sizeof(s2));
    os_activity_scope_enter(a2, &s2);
    os_activity_get_identifier(OS_ACTIVITY_CURRENT, &par2);
    line("a.nested_cur", "%d",
        os_activity_get_identifier(OS_ACTIVITY_CURRENT, NULL) ==
        os_activity_get_identifier(a2, NULL));
    line("a.nested_parent", "%d",
        par2 == os_activity_get_identifier(a1, NULL));
    os_activity_scope_leave(&s2);
    line("a.leave_restore", "%d",
        os_activity_get_identifier(OS_ACTIVITY_CURRENT, NULL) ==
        os_activity_get_identifier(a1, NULL));
    os_activity_scope_leave(&s1);
    line("a.leave_outside0", "%d",
        os_activity_get_identifier(OS_ACTIVITY_CURRENT, NULL) == 0);
    memset(&s3, 0, sizeof(s3));
    os_activity_scope_enter(a1, &s3);
    os_activity_scope_leave(&s1);
    line("a.ooo_noop", "%d",
        os_activity_get_identifier(OS_ACTIVITY_CURRENT, NULL) ==
        os_activity_get_identifier(a1, NULL));
    os_activity_scope_leave(&s3);
    st = _os_activity_start(NULL, "start", OS_ACTIVITY_FLAG_DEFAULT);
    line("a.start_null", "%d", st == NULL);
    os_activity_end(st);
    memset(&s1, 0, sizeof(s1));
    os_activity_scope_enter(a1, &s1);
    a5 = os_activity_create("a5", OS_ACTIVITY_CURRENT,
        OS_ACTIVITY_FLAG_DEFAULT);
    memset(&s2, 0, sizeof(s2));
    os_activity_scope_enter(a5, &s2);
    n = os_activity_get_active(ents, &cnt);
    line("a.active", "%u/%u/%d", n, cnt,
        n ? ents[0] == os_activity_get_identifier(a5, NULL) : 0);
    os_activity_scope_leave(&s2);
    os_activity_scope_leave(&s1);
}

/* ---------------- case driver ---------------- */

static const char *cases[] = {
    "env.unset", "env.disable", "env.debug", "env.info",
    "env.zero", "env.one", "env.empty",
    "dt.unset", "dt.disable", "dt.debug", "dt.info",
    "mode.seq", "mode.at2", "mode.at256", "mode.at0", "mode.fresh257",
    "mode.mask", "signpost", "activity",
};

static const char *
case_env(const char *name)
{
    if (strcmp(name, "env.disable") == 0 || strcmp(name, "dt.disable") == 0)
        return "disable";
    if (strcmp(name, "env.debug") == 0 || strcmp(name, "dt.debug") == 0)
        return "debug";
    if (strcmp(name, "env.info") == 0 || strcmp(name, "dt.info") == 0)
        return "info";
    if (strcmp(name, "env.zero") == 0)
        return "0";
    if (strcmp(name, "env.one") == 0)
        return "1";
    if (strcmp(name, "env.empty") == 0)
        return "";
    return NULL;
}

static void
run_case(const char *name)
{
    g_case = name;
    if (strncmp(name, "env.", 4) == 0)
        env_child();
    else if (strncmp(name, "dt.", 3) == 0)
        dt_child();
    else if (strcmp(name, "mode.seq") == 0)
        mode_seq_child();
    else if (strcmp(name, "mode.at2") == 0)
        mode_at2_child();
    else if (strcmp(name, "mode.at256") == 0)
        mode_at256_child();
    else if (strcmp(name, "mode.at0") == 0)
        mode_at0_child();
    else if (strcmp(name, "mode.fresh257") == 0)
        mode_fresh257_child();
    else if (strcmp(name, "mode.mask") == 0)
        mode_mask_child();
    else if (strcmp(name, "signpost") == 0)
        signpost_section();
    else if (strcmp(name, "activity") == 0)
        activity_section();
}

static int
run_child(const char *name)
{
    FILE *f = tmpfile();
    char buf[1024];
    const char *mode = case_env(name);
    pid_t pid;
    int st = 0;

    if (!f)
        return -1;
    fflush(NULL);
    pid = fork();
    if (pid == 0) {
        int start = nemitted;
        if (mode)
            setenv("OS_ACTIVITY_MODE", mode, 1);
        else
            unsetenv("OS_ACTIVITY_MODE");
        if (strncmp(name, "dt.", 3) == 0)
            setenv("OS_ACTIVITY_DT_MODE", "1", 1);
        else
            unsetenv("OS_ACTIVITY_DT_MODE");
        dup2(fileno(f), 1);
        run_case(name);
        for (int i = start; i < nemitted; i++)
            printf("%s=%s\n", emitted[i].name, emitted[i].val);
        fflush(stdout);
        _exit(0);
    }
    if (pid > 0)
        waitpid(pid, &st, 0);
    rewind(f);
    while (fgets(buf, sizeof(buf), f)) {
        char *eq;
        buf[strcspn(buf, "\r\n")] = 0;
        eq = strchr(buf, '=');
        if (!eq || nemitted >= MAXKV)
            continue;
        *eq = 0;
        snprintf(emitted[nemitted].name, sizeof(emitted[nemitted].name),
            "%s", buf);
        snprintf(emitted[nemitted].val, sizeof(emitted[nemitted].val),
            "%s", eq + 1);
        nemitted++;
    }
    fclose(f);
    return st;
}

int
main(int argc, char **argv)
{
    int check = argc >= 3 && strcmp(argv[1], "--check") == 0;
    int n = 0, matched = 0, diffs = 0, i;

    for (i = 0; i < (int)(sizeof(cases)/sizeof(cases[0])); i++)
        run_child(cases[i]);

    if (!check) {
        print_lines();
        return 0;
    }
    {
        FILE *f = fopen(argv[2], "r");
        char buf[1024];

        if (!f) {
            fprintf(stderr, "C137: cannot open golden %s\n", argv[2]);
            return 2;
        }
        while (fgets(buf, sizeof(buf), f)) {
            char *eq;
            int found = 0;

            buf[strcspn(buf, "\r\n")] = 0;
            if (buf[0] == 0 || buf[0] == '#')
                continue;
            eq = strchr(buf, '=');
            if (!eq)
                continue;
            *eq = 0;
            n++;
            for (i = 0; i < nemitted; i++) {
                if (strcmp(emitted[i].name, buf) != 0)
                    continue;
                found = 1;
                if (strcmp(emitted[i].val, eq + 1) == 0)
                    matched++;
                else {
                    diffs++;
                    printf("C137-DIFF %s host=%s guest=%s\n", buf, eq + 1,
                        emitted[i].val);
                }
                break;
            }
            if (!found) {
                diffs++;
                printf("C137-DIFF %s host=%s guest=(missing)\n", buf, eq + 1);
            }
        }
        fclose(f);
    }
    printf("C137-CHECK %s n=%d matched=%d diffs=%d\n",
        diffs == 0 ? "PASS" : "FAIL", n, matched, diffs);
    return diffs == 0 ? 0 : 1;
}
