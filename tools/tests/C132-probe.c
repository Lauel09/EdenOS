/* SPDX-License-Identifier: MPL-2.0 */
/*
 * C132 differential probe: os_log message formatting, levels, handles,
 * os_activity lifecycle and signposts.  Same source runs on the macOS host
 * and in the ravynOS guest.  os_log output is captured through stderr in
 * OS_ACTIVITY_DT_MODE (the host's debug output mode), so nothing depends on
 * the host's unified log contents.  Every captured line is normalized to the
 * part after the "<ts> <prog>[<pid>:<tid>] " prefix, and each case carries a
 * unique #tag so an absent line is reported as "(not emitted)".
 *   C132-probe            emit all check lines
 *   C132-probe --check <golden> [variants]
 */
#include <os/activity.h>
#include <os/log.h>
#include <os/signpost.h>
#include <pthread.h>
#include <stdarg.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/types.h>
#include <sys/wait.h>
#include <unistd.h>

extern void os_log_with_args(os_log_t, os_log_type_t, const char *, va_list,
    void *);
extern os_signpost_id_t os_signpost_id_make_with_pointer(os_log_t,
    const void *);

#define MAXKV 512
#define MAXCAP 256
#define CAPLINE 8192
struct kv { char name[256]; char val[768]; };
struct ccase { const char *name; int tag; };
static struct kv emitted[MAXKV];
static struct kv variants[MAXKV];
static int nemitted, nvariants;

static char cap[MAXCAP][CAPLINE];
static int ncap;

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
		    "c132.%s", name);
		snprintf(emitted[nemitted].val, sizeof(emitted[nemitted].val),
		    "%s", tmp);
		nemitted++;
	}
}

static void
load_variants(const char *path)
{
	FILE *f = fopen(path, "r");
	char buf[1024];

	if (!f)
		return;
	while (fgets(buf, sizeof(buf), f)) {
		char *tab, *eq;
		buf[strcspn(buf, "\r\n")] = 0;
		if (buf[0] == '#' || buf[0] == 0)
			continue;
		tab = strchr(buf, '\t');
		if (tab)
			*tab = 0;
		eq = strchr(buf, '=');
		if (!eq || nvariants >= MAXKV)
			continue;
		*eq = 0;
		snprintf(variants[nvariants].name, sizeof(variants[nvariants].name),
		    "%s", buf);
		snprintf(variants[nvariants].val, sizeof(variants[nvariants].val),
		    "%s", eq + 1);
		nvariants++;
	}
	fclose(f);
}

/* ---------------- capture ---------------- */

static const char *
normalize(const char *s)
{
	const char *p = strstr(s, "] ");
	return p ? p + 2 : s;
}

static void
capture(const char *envval, void (*fn)(void))
{
	FILE *f = tmpfile();
	char buf[CAPLINE];
	pid_t pid;
	int st = 0;

	if (!f)
		return;
	fflush(NULL);
	pid = fork();
	if (pid == 0) {
		dup2(fileno(f), 2);
		if (envval)
			setenv("OS_ACTIVITY_DT_MODE", envval, 1);
		else
			unsetenv("OS_ACTIVITY_DT_MODE");
		fn();
		fflush(stderr);
		(void)!write(2, "raw-marker\n", 11);
		_exit(0);
	}
	if (pid > 0) {
		waitpid(pid, &st, 0);
		if (WIFSIGNALED(st))
			printf("C132-CHILD-CRASH signal=%d\n", WTERMSIG(st));
	}
	rewind(f);
	ncap = 0;
	while (ncap < MAXCAP && fgets(buf, sizeof(buf), f)) {
		buf[strcspn(buf, "\n")] = 0;
		snprintf(cap[ncap], sizeof(cap[ncap]), "%s", buf);
		ncap++;
	}
	fclose(f);
}

/* Tag of a normalized line: first '#' followed by decimal digits + space. */
static int
line_tag(const char *msg)
{
	const char *h = strchr(msg, '#');
	char *end;
	long v;

	if (!h)
		return -1;
	v = strtol(h + 1, &end, 10);
	if (end == h + 1 || *end != ' ')
		return -1;
	return (int)v;
}

static void
report_value(const char *name, const char *val)
{
	size_t n = strlen(val);

	if (n > 160) {
		line(name, "len:%zu head:%.24s tail:%.24s", n, val,
		    val + n - 24);
	} else {
		line(name, "%s", val);
	}
}

static void
report_capture(const char *tag, const struct ccase *cases, int ncases)
{
	int i, j, extra = 0;

	for (i = 0; i < ncases; i++) {
		int found = 0;
		for (j = 0; j < ncap; j++) {
			const char *msg = normalize(cap[j]);
			if (line_tag(msg) != cases[i].tag)
				continue;
			report_value(cases[i].name, msg);
			found = 1;
			break;
		}
		if (!found)
			line(cases[i].name, "(not emitted)");
	}
	for (j = 0; j < ncap; j++) {
		const char *msg = normalize(cap[j]);
		int lt = line_tag(msg);
		int known = 0;
		if (strcmp(msg, "raw-marker") == 0)
			continue;
		for (i = 0; i < ncases; i++)
			if (cases[i].tag == lt)
				known = 1;
		if (!known) {
			char nm[64];
			snprintf(nm, sizeof(nm), "%s.extra.%d", tag, extra);
			line(nm, "%s", msg);
			printf("C132-EXTRA %s %s\n", nm, msg);
			extra++;
		}
	}
	{
		char nm[64];
		snprintf(nm, sizeof(nm), "%s.extra_count", tag);
		line(nm, "%d", extra);
	}
}

/* ---------------- logging scenarios ---------------- */

static void
via_args(os_log_t lg, const char *fmt, ...)
{
	va_list ap;

	va_start(ap, fmt);
	os_log_with_args(lg, OS_LOG_TYPE_DEFAULT, fmt, ap,
	    __builtin_return_address(0));
	va_end(ap);
}

static void
log_dt_child(void)
{
	os_log_t lg = os_log_create("com.eden.c132", "fmt");
	os_log_t lg2 = os_log_create("com.eden.c132", "other");
	os_log_t lge = os_log_create("com.eden.c132", "");
	os_log_t lgsub = os_log_create("com.eden.c132.other", "fmt");
	char lx[2001], ly[1501];
	os_signpost_id_t sp;

	memset(lx, 'x', 2000);
	lx[2000] = 0;
	memset(ly, 'y', 1500);
	ly[1500] = 0;
	sp = os_signpost_id_generate(lg);

	os_log(lg, "#1 [%s]", "str");
	os_log(lg, "#2 [%{public}s]", "str");
	os_log(lg, "#3 [%{private}s]", "str");
	os_log(lg, "#4 [%{public}d]", -42);
	os_log(lg, "#5 [%{private}d]", 42);
	os_log(lg, "#6 [%{errno}d]", 2);
	os_log(lg, "#7 [%{errno}d]", 0);
	os_log(lg, "#8 [%{errno}d]", 99999);
	os_log(lg, "#9 [%{errno}d]", -2);
	os_log(lg, "#10 [%{darwin.errno}d]", 61);
	os_log(lg, "#11 [%{public, errno}d]", 13);
	os_log(lg, "#12 [%{mdns}s]", "example.com");
	os_log(lg, "#13 [%{private, mdns}s]", "host.local");
	os_log(lg, "#14 %d|%s|%u|%lld|%x|%o|%c|%hhd", 1, "two", 3u, 4LL,
	    0xab, 8, 'Z', -3);
	os_log(lg, "#15 %d %d %d %d %d %d %d %d %d %d %d %d",
	    1, 2, 3, 4, 5, 6, 7, 8, 9, 10, 11, 12);
	os_log(lg, "#16 %f %e %g", 1.5, 2.5, 3.5);
	os_log(lg, "#17 [%08x] [%-6s] [%5d]", 0x2a, "ab", 7);
	os_log(lg, "#18 [%.3s] [%10.3s]", "abcdef", "abcdef");
	os_log(lg, "#19 [%.0s] [%5.0s]", "xy", "xy");
	os_log(lg, "#20 [%*d] [%.*f]", 6, 42, 2, 3.14159);
	os_log(lg, "#21 [%{BOOL}d] [%{BOOL}d]", 0, 1);
	os_log(lg, "#22 [%s]", (char *)NULL);
	os_log(lg, "#23 [%@]", (void *)NULL);
	os_log(lg, "#24 [%p]", (void *)NULL);
	os_log(lg, "#25 100%% done");
	os_log(lg, "#26 %s", lx);
	os_log(lg, "#27 %s|%s", lx, ly);
	os_log(lge, "#28 in-empty-cat");
	os_log(lg2, "#29 in-other-cat");
	os_log(lgsub, "#30 in-other-subsys");
	os_log(OS_LOG_DEFAULT, "#31 default-log");
	os_log_info(lg, "#32 info");
	os_log_debug(lg, "#33 debug");
	os_log_error(lg, "#34 error");
	os_log_fault(lg, "#35 fault");
	os_log_with_type(lg, OS_LOG_TYPE_INFO, "#36 wt-info");
	os_log_with_type(lg, OS_LOG_TYPE_DEBUG, "#37 wt-debug");
	os_log_with_type(lg, (os_log_type_t)5, "#38 wt-5");
	os_log_with_type(lg, (os_log_type_t)0x12, "#39 wt-0x12");
	os_log(OS_LOG_DISABLED, "#40 disabled");
	via_args(lg, "#41 wa [%d] [%s]", 7, "str");
	via_args(lg, "#42 wa [%{public}s] [%{private}s]", "pub", "priv");
	os_signpost_event_emit(lg, sp, "c132 event", "sp %d", 1);
	os_signpost_interval_begin(lg, sp, "c132 interval");
	os_signpost_interval_end(lg, sp, "c132 interval");
	os_log(lg, "#43 after-signpost");
}

static void
log_env_child(void)
{
	os_log_t lg = os_log_create("com.eden.c132", "fmt");

	os_log(lg, "#1 env-case");
}

static const struct ccase dt_cases[] = {
	{ "f.s", 1 }, { "f.pub_s", 2 }, { "f.priv_s", 3 },
	{ "f.pub_d", 4 }, { "f.priv_d", 5 },
	{ "f.errno2", 6 }, { "f.errno0", 7 }, { "f.errno_unknown", 8 },
	{ "f.errno_neg", 9 }, { "f.darwin_errno", 10 }, { "f.errno_combo", 11 },
	{ "f.mdns", 12 }, { "f.mdns_private", 13 },
	{ "f.multi", 14 }, { "f.many", 15 }, { "f.float", 16 },
	{ "f.width", 17 }, { "f.prec_s", 18 }, { "f.prec0_s", 19 },
	{ "f.star", 20 }, { "f.bool", 21 },
	{ "f.null_s", 22 }, { "f.null_obj", 23 }, { "f.null_p", 24 },
	{ "f.pct", 25 }, { "f.long_s", 26 }, { "f.long_two", 27 },
	{ "f.empty_cat", 28 }, { "f.other_cat", 29 }, { "f.other_subsys", 30 },
	{ "f.default", 31 },
	{ "f.info", 32 }, { "f.debug", 33 }, { "f.error", 34 },
	{ "f.fault", 35 }, { "f.wt_info", 36 }, { "f.wt_debug", 37 },
	{ "f.wt_5", 38 }, { "f.wt_0x12", 39 }, { "f.disabled", 40 },
	{ "f.wa_d_s", 41 }, { "f.wa_pub_priv", 42 },
	{ "f.after_signpost", 43 },
};

static const struct ccase dt0_cases[] = { { "f.env_zero", 1 } };
static const struct ccase dtempty_cases[] = { { "f.env_empty", 1 } };
static const struct ccase dtoff_cases[] = { { "f.env_unset", 1 } };

/* ---------------- direct checks ---------------- */

static void
handle_section(void)
{
	os_log_t a = os_log_create("com.eden.c132", "fmt");
	os_log_t b = os_log_create("com.eden.c132", "fmt");
	os_log_t c = os_log_create("com.eden.c132", "Fmt");
	os_log_t d = os_log_create("com.eden.C132", "fmt");
	os_log_t e = os_log_create("", "");
	os_log_t f = os_log_create("com.eden.c132", "");
	os_log_t g = os_log_create("default", "default");
	os_log_type_t types[] = { OS_LOG_TYPE_DEFAULT, OS_LOG_TYPE_INFO,
	    OS_LOG_TYPE_DEBUG, OS_LOG_TYPE_ERROR, OS_LOG_TYPE_FAULT,
	    (os_log_type_t)5, (os_log_type_t)0x12, (os_log_type_t)0x20,
	    (os_log_type_t)0xff };
	const char *names[] = { "default", "info", "debug", "error", "fault",
	    "5", "0x12", "0x20", "0xff" };
	int i;

	line("h.same", "%d", a == b);
	line("h.case_cat", "%d", a == c);
	line("h.case_sub", "%d", a == d);
	line("h.empty_ne_default", "%d", e != OS_LOG_DEFAULT);
	line("h.emptycat_ne_default", "%d", f != OS_LOG_DEFAULT);
	line("h.default_ne_g", "%d", g != OS_LOG_DEFAULT);
	line("h.empty_ne_emptycat", "%d", e != f);
	line("h.default_nonnull", "%d", OS_LOG_DEFAULT != NULL);
	line("h.retain_same", "%d", os_retain(a) == a);
	for (i = 0; i < 9; i++) {
		char nm[64];
		snprintf(nm, sizeof(nm), "h.en.%s", names[i]);
		line(nm, "%d%d%d",
		    os_log_type_enabled(a, types[i]),
		    os_log_type_enabled(OS_LOG_DEFAULT, types[i]),
		    os_log_type_enabled(OS_LOG_DISABLED, types[i]));
	}
}

static void
activity_section(void)
{
	os_activity_id_t id, par = 123, par2 = 123;
	struct os_activity_scope_state_s s1, s2, s3;
	os_activity_t a1, a2, a3, a4, a5, st;
	os_activity_id_t ents[4];
	unsigned int cnt = 4, n;

	id = os_activity_get_identifier(OS_ACTIVITY_NONE, &par);
	line("a.none_id0", "%d", id == 0);
	line("a.none_par0", "%d", par == 0);
	id = os_activity_get_identifier(OS_ACTIVITY_CURRENT, &par);
	line("a.cur_outside0", "%d", id == 0);
	a1 = os_activity_create("a1", OS_ACTIVITY_CURRENT,
	    OS_ACTIVITY_FLAG_DEFAULT);
	line("a.create_nonzero", "%d", os_activity_get_identifier(a1, NULL) != 0);
	memset(&s1, 0, sizeof(s1));
	os_activity_scope_enter(a1, &s1);
	line("a.cur_in_scope", "%d",
	    os_activity_get_identifier(OS_ACTIVITY_CURRENT, NULL) ==
	    os_activity_get_identifier(a1, NULL));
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
	id = os_activity_get_identifier(OS_ACTIVITY_CURRENT, &par2);
	line("a.nested_cur", "%d", id == os_activity_get_identifier(a2, NULL));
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

static void
signpost_section(void)
{
	os_log_t a = os_log_create("com.eden.c132", "fmt");
	os_log_t b = os_log_create("com.eden.c132", "other");
	os_signpost_id_t x1 = os_signpost_id_generate(a);
	os_signpost_id_t x2 = os_signpost_id_generate(a);
	os_signpost_id_t y1 = os_signpost_id_generate(b);
	int local = 5;
	os_signpost_id_t p1 = os_signpost_id_make_with_pointer(a, &local);
	os_signpost_id_t p2 = os_signpost_id_make_with_pointer(a, &local);
	os_signpost_id_t p3 = os_signpost_id_make_with_pointer(b, &local);

	line("s.gen_nonzero", "%d", x1 != 0);
	line("s.gen_next_gt", "%d", x2 > x1);
	line("s.gen_cross_ne", "%d", y1 != x1);
	line("s.gen_disabled0", "%d", os_signpost_id_generate(OS_LOG_DISABLED) == 0);
	line("s.gen_null0", "%d", os_signpost_id_generate(NULL) == 0);
	line("s.enabled", "%d", os_signpost_enabled(a));
	line("s.disabled_enabled", "%d", os_signpost_enabled(OS_LOG_DISABLED));
	line("s.ptr_stable", "%d", p1 == p2);
	line("s.ptr_cross_log", "%d", p1 == p3);
	line("s.ptr_nonzero", "%d", p1 != 0);
}

int
main(int argc, char **argv)
{
	int check = argc >= 3 && strcmp(argv[1], "--check") == 0;
	int n = 0, matched = 0, nvar = 0, diffs = 0, i;

	if (check)
		load_variants(argc >= 4 ? argv[3] : NULL);
	capture("YES", log_dt_child);
	report_capture("dt", dt_cases, (int)(sizeof(dt_cases) / sizeof(dt_cases[0])));
	capture("0", log_env_child);
	report_capture("env0", dt0_cases, 1);
	capture("", log_env_child);
	report_capture("envempty", dtempty_cases, 1);
	capture(NULL, log_env_child);
	report_capture("envunset", dtoff_cases, 1);
	handle_section();
	activity_section();
	signpost_section();

	if (!check) {
		for (i = 0; i < nemitted; i++)
			printf("%s=%s\n", emitted[i].name, emitted[i].val);
		return 0;
	}
	{
		FILE *f = fopen(argv[2], "r");
		char buf[1024];

		if (!f) {
			fprintf(stderr, "C132: cannot open golden %s\n", argv[2]);
			return 2;
		}
		while (fgets(buf, sizeof(buf), f)) {
			char *eq;
			int j, found = 0;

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
					for (j = 0; j < nvariants; j++) {
						if (strcmp(variants[j].name, buf) == 0 &&
						    strcmp(variants[j].val, emitted[i].val) == 0) {
							nvar++;
							break;
						}
					}
					if (j == nvariants) {
						diffs++;
						printf("C132-DIFF %s host=%s guest=%s\n",
						    buf, eq + 1, emitted[i].val);
					}
				}
				break;
			}
			if (!found) {
				diffs++;
				printf("C132-DIFF %s host=%s guest=(missing)\n",
				    buf, eq + 1);
			}
		}
		fclose(f);
	}
	printf("C132-CHECK %s n=%d matched=%d variants=%d diffs=%d\n",
	    diffs == 0 ? "PASS" : "FAIL", n, matched, nvar, diffs);
	return diffs == 0 ? 0 : 1;
}
