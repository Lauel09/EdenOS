// SPDX-License-Identifier: MPL-2.0
// C145 differential probe: libdispatch breadth 14 (data region/retention,
// queue label/finalizer/target serialization, source registration and
// function-pointer handlers, io path/barrier, block notify, group notify_f,
// async_and_wait_f, time edges). Each check runs in a forked child with a
// 5 s alarm; output is deterministic:
// C145 <id> PASS|FAIL|CRASH|TIMEOUT <detail>; --check <golden> compares all.

#include <dispatch/dispatch.h>
#include <errno.h>
#include <fcntl.h>
#include <signal.h>
#include <stdarg.h>
#include <stdatomic.h>
#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/wait.h>
#include <time.h>
#include <unistd.h>

static dispatch_time_t ms_from_now(uint64_t ms)
{
	return dispatch_time(DISPATCH_TIME_NOW, (int64_t)ms * NSEC_PER_MSEC);
}

static void detail_add(char *detail, size_t cap, const char *fmt, ...)
{
	size_t used = strlen(detail);
	if (used >= cap - 1) return;
	va_list ap;
	va_start(ap, fmt);
	vsnprintf(detail + used, cap - used, fmt, ap);
	va_end(ap);
}

typedef void (*check_fn)(char *detail, size_t cap, int *fail);

static void run_check(const char *name, check_fn fn)
{
	int fds[2];
	if (pipe(fds) != 0) { printf("C145 %s CRASH pipe\n", name); return; }
	pid_t pid = fork();
	if (pid == 0) {
		close(fds[0]);
		int devnull = open("/dev/null", O_WRONLY);
		if (devnull >= 0) dup2(devnull, STDERR_FILENO);
		alarm(5);
		char detail[1024] = "";
		int fail = 0;
		fn(detail, sizeof(detail), &fail);
		char line[1100];
		int n = snprintf(line, sizeof(line), "%s %s", fail ? "FAIL" : "PASS", detail);
		if (n > 0) (void)!write(fds[1], line, (size_t)n);
		_exit(0);
	}
	close(fds[1]);
	char buf[1100] = "";
	size_t used = 0;
	for (;;) {
		ssize_t r = read(fds[0], buf + used, sizeof(buf) - 1 - used);
		if (r <= 0) break;
		used += (size_t)r;
		if (used >= sizeof(buf) - 1) break;
	}
	close(fds[0]);
	int status = 0;
	waitpid(pid, &status, 0);
	buf[used] = 0;
	if (WIFSIGNALED(status) && WTERMSIG(status) == SIGALRM) {
		printf("C145 %s TIMEOUT\n", name);
	} else if (WIFSIGNALED(status)) {
		printf("C145 %s CRASH sig=%d\n", name, WTERMSIG(status));
	} else {
		char *nl = strchr(buf, '\n');
		if (nl) *nl = 0;
		printf("C145 %s %s\n", name, buf);
	}
}

static int make_tmpfile(char *path, size_t cap)
{
	snprintf(path, cap, "/tmp/c145.XXXXXX");
	return mkstemp(path);
}

/* ---------------- dispatch_data ---------------- */

static void check_data_copy_region(char *detail, size_t cap, int *fail)
{
	dispatch_queue_t q = dispatch_get_global_queue(0, 0);
	void *b = malloc(10);
	memcpy(b, "0123456789", 10);
	dispatch_data_t d = dispatch_data_create(b, 10, q, NULL);
	size_t off = 999;
	dispatch_data_t r = dispatch_data_copy_region(d, 3, &off);
	const void *buf = NULL;
	dispatch_data_t m = dispatch_data_create_map(r, &buf, NULL);
	char tmp[16] = "";
	if (buf) memcpy(tmp, buf, dispatch_data_get_size(m));
	size_t off2 = 999;
	dispatch_data_t r2 = dispatch_data_copy_region(d, 10, &off2);
	size_t off3 = 999;
	dispatch_data_t r3 = dispatch_data_copy_region(dispatch_data_empty, 0, &off3);
	detail_add(detail, cap, "r=%s off=%zu r2=%zu r3off=%zu r3size=%zu",
			tmp, off, off2, off3, dispatch_data_get_size(r3));
	if (strcmp(tmp, "0123456789") != 0 || off != 0 || off2 != 10 ||
	    off3 != 0 || dispatch_data_get_size(r3) != 0) *fail = 1;
	dispatch_release(r); dispatch_release(m); dispatch_release(r2);
	dispatch_release(r3); dispatch_release(d);
}

static void check_data_concat_subrange_dtor(char *detail, size_t cap, int *fail)
{
	dispatch_queue_t q = dispatch_queue_create("c145.dt", NULL);
	__block atomic_int dtors = 0;
	void *b = malloc(10);
	memcpy(b, "0123456789", 10);
	dispatch_data_t d = dispatch_data_create(b, 10, q, ^{ atomic_fetch_add(&dtors, 1); });
	dispatch_data_t s1 = dispatch_data_create_subrange(d, 2, 3);
	dispatch_data_t s2 = dispatch_data_create_subrange(d, 5, 3);
	dispatch_data_t c = dispatch_data_create_concat(s1, s2);
	dispatch_release(s1); dispatch_release(s2); dispatch_release(d);
	int after_parent = atomic_load(&dtors);
	const void *buf = NULL;
	dispatch_data_t m = dispatch_data_create_map(c, &buf, NULL);
	char tmp[10] = "";
	if (buf) memcpy(tmp, buf, 6);
	__block size_t pieces = 0;
	dispatch_data_apply(c, ^bool(dispatch_data_t r, size_t o, const void *p, size_t s) {
		(void)r; (void)o; (void)p; (void)s; pieces++; return true;
	});
	dispatch_release(c); dispatch_release(m);
	dispatch_semaphore_t sem = dispatch_semaphore_create(0);
	dispatch_data_t drain = dispatch_data_create("", 0, q, ^{ dispatch_semaphore_signal(sem); });
	dispatch_release(drain);
	dispatch_semaphore_wait(sem, ms_from_now(2000));
	detail_add(detail, cap, "bytes=%s pieces=%zu after_parent=%d dtors=%d",
			tmp, pieces, after_parent, atomic_load(&dtors));
	if (strcmp(tmp, "234567") != 0 || pieces != 2 || after_parent != 0 ||
	    atomic_load(&dtors) != 1) *fail = 1;
	dispatch_release(q);
}

/* ---------------- queues ---------------- */

static void check_q_label_copy(char *detail, size_t cap, int *fail)
{
	char buf[32] = "c145.orig";
	dispatch_queue_t q = dispatch_queue_create(buf, NULL);
	strcpy(buf, "mutated");
	const char *l = dispatch_queue_get_label(q);
	__block const char *cur = NULL, *cur_null = NULL;
	dispatch_sync(q, ^{
		cur = dispatch_queue_get_label(DISPATCH_CURRENT_QUEUE_LABEL);
		cur_null = dispatch_queue_get_label(NULL);
	});
	detail_add(detail, cap, "label=%s current=%s null=%s", l,
			cur ? cur : "(null)", cur_null ? cur_null : "(null)");
	if (strcmp(l, "c145.orig") != 0 || strcmp(cur, "c145.orig") != 0 ||
	    strcmp(cur_null, "c145.orig") != 0) *fail = 1;
	dispatch_release(q);
}

static void check_q_target_concurrent(char *detail, size_t cap, int *fail)
{
	dispatch_queue_t t = dispatch_queue_create("c145.t", NULL);
	dispatch_queue_t c = dispatch_queue_create_with_target("c145.c",
			DISPATCH_QUEUE_CONCURRENT, t);
	dispatch_semaphore_t started_a = dispatch_semaphore_create(0);
	dispatch_semaphore_t started_b = dispatch_semaphore_create(0);
	dispatch_semaphore_t gate = dispatch_semaphore_create(0);
	dispatch_semaphore_t done_a = dispatch_semaphore_create(0);
	dispatch_async(c, ^{
		dispatch_semaphore_signal(started_a);
		dispatch_semaphore_wait(gate, DISPATCH_TIME_FOREVER);
		dispatch_semaphore_signal(done_a);
	});
	dispatch_async(c, ^{ dispatch_semaphore_signal(started_b); });
	dispatch_semaphore_wait(started_a, DISPATCH_TIME_FOREVER);
	long b_before_gate = dispatch_semaphore_wait(started_b, ms_from_now(100));
	dispatch_semaphore_signal(gate);
	dispatch_semaphore_wait(done_a, ms_from_now(2000));
	long b_after_gate = dispatch_semaphore_wait(started_b, ms_from_now(2000));
	detail_add(detail, cap, "b_before_gate=%d b_after_gate=%ld",
			b_before_gate != 0, b_after_gate);
	if (b_before_gate == 0 || b_after_gate != 0) *fail = 1;
	dispatch_release(c); dispatch_release(t);
}

/* ---------------- sources ---------------- */

static void check_src_registration(char *detail, size_t cap, int *fail)
{
	dispatch_queue_t q = dispatch_queue_create("c145.reg", NULL);
	char *order = calloc(1, 16);
	dispatch_semaphore_t ev = dispatch_semaphore_create(0);
	dispatch_semaphore_t cn = dispatch_semaphore_create(0);
	dispatch_source_t s = dispatch_source_create(DISPATCH_SOURCE_TYPE_DATA_ADD, 0, 0, q);
	dispatch_source_set_registration_handler(s, ^{ strcat(order, "R"); });
	dispatch_source_set_event_handler(s, ^{ strcat(order, "E"); dispatch_semaphore_signal(ev); });
	dispatch_source_set_cancel_handler(s, ^{ strcat(order, "C"); dispatch_semaphore_signal(cn); });
	dispatch_resume(s);
	dispatch_source_merge_data(s, 1);
	long ew = dispatch_semaphore_wait(ev, ms_from_now(2000));
	dispatch_source_cancel(s);
	long cw = dispatch_semaphore_wait(cn, ms_from_now(2000));
	detail_add(detail, cap, "order=%s ew=%ld cw=%ld", order, ew, cw);
	if (strcmp(order, "REC") != 0 || ew != 0 || cw != 0) *fail = 1;
	dispatch_release(s); dispatch_release(q);
}

static void *g_sctx;
static int g_reg_fp, g_ev_fp, g_cancel_fp;
static dispatch_semaphore_t g_fp_sem;
static void reg_fp(void *ctx) { if (ctx == &g_sctx) g_reg_fp++; }
static void ev_fp(void *ctx) { if (ctx == &g_sctx) g_ev_fp++; dispatch_semaphore_signal(g_fp_sem); }
static void cancel_fp(void *ctx) { if (ctx == &g_sctx) g_cancel_fp++; dispatch_semaphore_signal(g_fp_sem); }

static void check_src_fp_handlers(char *detail, size_t cap, int *fail)
{
	g_reg_fp = g_ev_fp = g_cancel_fp = 0;
	g_fp_sem = dispatch_semaphore_create(0);
	dispatch_source_t s = dispatch_source_create(DISPATCH_SOURCE_TYPE_DATA_ADD, 0, 0,
			dispatch_get_global_queue(0, 0));
	dispatch_set_context(s, &g_sctx);
	dispatch_source_set_registration_handler_f(s, reg_fp);
	dispatch_source_set_event_handler_f(s, ev_fp);
	dispatch_source_set_cancel_handler_f(s, cancel_fp);
	dispatch_resume(s);
	dispatch_source_merge_data(s, 1);
	long ew = dispatch_semaphore_wait(g_fp_sem, ms_from_now(2000));
	dispatch_source_cancel(s);
	long cw = dispatch_semaphore_wait(g_fp_sem, ms_from_now(2000));
	detail_add(detail, cap, "reg=%d ev=%d cancel=%d ew=%ld cw=%ld",
			g_reg_fp, g_ev_fp, g_cancel_fp, ew, cw);
	if (g_reg_fp != 1 || g_ev_fp != 1 || g_cancel_fp != 1 || ew != 0 || cw != 0) *fail = 1;
	dispatch_release(s);
}

static void check_src_timer_forever(char *detail, size_t cap, int *fail)
{
	dispatch_semaphore_t sem = dispatch_semaphore_create(0);
	__block int fires = 0;
	dispatch_source_t t = dispatch_source_create(DISPATCH_SOURCE_TYPE_TIMER, 0, 0,
			dispatch_get_global_queue(0, 0));
	dispatch_source_set_timer(t, DISPATCH_TIME_FOREVER, 10 * NSEC_PER_MSEC, 0);
	dispatch_source_set_event_handler(t, ^{ fires++; dispatch_semaphore_signal(sem); });
	dispatch_resume(t);
	long w = dispatch_semaphore_wait(sem, ms_from_now(150));
	dispatch_source_cancel(t);
	detail_add(detail, cap, "timeout=%d fires=%d", w != 0, fires);
	if (w == 0 || fires != 0) *fail = 1;
	dispatch_release(t);
}

/* ---------------- dispatch_io ---------------- */

static void check_io_path(char *detail, size_t cap, int *fail)
{
	char path[64];
	int fd = make_tmpfile(path, sizeof(path));
	if (fd < 0) { *fail = 1; detail_add(detail, cap, "mkstemp"); return; }
	(void)pwrite(fd, "pathdata", 8, 0);
	close(fd);
	dispatch_queue_t q = dispatch_queue_create("c145.iop", NULL);
	dispatch_semaphore_t sem = dispatch_semaphore_create(0);
	__block size_t total = 0;
	__block int done_count = 0;
	dispatch_io_t io = dispatch_io_create_with_path(DISPATCH_IO_RANDOM, path, O_RDONLY, 0, q,
			^(int e) { (void)e; });
	dispatch_io_read(io, 0, SIZE_MAX, q, ^(bool done, dispatch_data_t data, int e) {
		(void)e;
		if (data) total += dispatch_data_get_size(data);
		if (done) { done_count++; dispatch_semaphore_signal(sem); }
	});
	long w = dispatch_semaphore_wait(sem, ms_from_now(2000));
	dispatch_io_close(io, 0);
	detail_add(detail, cap, "wait=%ld total=%zu done=%d", w, total, done_count);
	if (w != 0 || total != 8 || done_count != 1) *fail = 1;
	dispatch_release(io); dispatch_release(q); unlink(path);
}

static void check_io_barrier(char *detail, size_t cap, int *fail)
{
	char path[64];
	int fd = make_tmpfile(path, sizeof(path));
	if (fd < 0) { *fail = 1; detail_add(detail, cap, "mkstemp"); return; }
	dispatch_queue_t q = dispatch_queue_create("c145.iob", NULL);
	dispatch_semaphore_t sem = dispatch_semaphore_create(0);
	char *order = calloc(1, 16);
	__block int done_count = 0;
	dispatch_io_t io = dispatch_io_create(DISPATCH_IO_RANDOM, fd, q, ^(int e) { (void)e; });
	dispatch_data_t d = dispatch_data_create("abc", 3, q, NULL);
	dispatch_io_write(io, 0, d, q, ^(bool done, dispatch_data_t rem, int e) {
		(void)rem; (void)e;
		if (done) { strcat(order, "W"); dispatch_semaphore_signal(sem); }
	});
	long ww = dispatch_semaphore_wait(sem, ms_from_now(2000));
	dispatch_io_barrier(io, ^{ strcat(order, "B"); dispatch_semaphore_signal(sem); });
	long wb = dispatch_semaphore_wait(sem, ms_from_now(2000));
	dispatch_io_read(io, 0, 3, q, ^(bool done, dispatch_data_t data, int e) {
		(void)e;
		if (data) strcat(order, "R");
		if (done) { done_count++; dispatch_semaphore_signal(sem); }
	});
	long wr = dispatch_semaphore_wait(sem, ms_from_now(2000));
	dispatch_io_close(io, 0);
	detail_add(detail, cap, "ww=%ld wb=%ld wr=%ld order=%s done=%d",
			ww, wb, wr, order, done_count);
	if (ww != 0 || wb != 0 || wr != 0 || strcmp(order, "WBR") != 0 || done_count != 1)
		*fail = 1;
	dispatch_release(io); dispatch_release(q); close(fd); unlink(path);
}

/* ---------------- blocks / groups / functions ---------------- */

static void check_block_notify(char *detail, size_t cap, int *fail)
{
	dispatch_queue_t q = dispatch_queue_create("c145.bn", NULL);
	dispatch_semaphore_t sem1 = dispatch_semaphore_create(0);
	dispatch_semaphore_t sem2 = dispatch_semaphore_create(0);
	char *order = calloc(1, 16);
	dispatch_block_t b = dispatch_block_create(0, ^{ strcat(order, "A"); dispatch_semaphore_signal(sem1); });
	dispatch_async(q, b);
	dispatch_semaphore_wait(sem1, ms_from_now(2000));
	dispatch_block_notify(b, q, ^{ strcat(order, "N"); dispatch_semaphore_signal(sem2); });
	long w = dispatch_semaphore_wait(sem2, ms_from_now(2000));
	detail_add(detail, cap, "wait=%ld order=%s", w, order);
	if (w != 0 || strcmp(order, "AN") != 0) *fail = 1;
	dispatch_release(q);
}

static dispatch_semaphore_t g_notify_sem;
static int g_notify_ran;
static void group_notify_f(void *ctx)
{
	if (ctx == &g_notify_ran) g_notify_ran = 1;
	dispatch_semaphore_signal(g_notify_sem);
}

static void check_group_notify_f(char *detail, size_t cap, int *fail)
{
	dispatch_group_t g = dispatch_group_create();
	g_notify_ran = 0;
	g_notify_sem = dispatch_semaphore_create(0);
	dispatch_group_enter(g);
	dispatch_group_notify_f(g, dispatch_get_global_queue(0, 0), &g_notify_ran, group_notify_f);
	dispatch_group_leave(g);
	long w = dispatch_semaphore_wait(g_notify_sem, ms_from_now(2000));
	detail_add(detail, cap, "wait=%ld ran=%d", w, g_notify_ran);
	if (w != 0 || g_notify_ran != 1) *fail = 1;
	dispatch_release(g);
}

static void async_wait_f(void *ctx) { int *p = ctx; *p += 1; }
static void barrier_wait_f(void *ctx) { int *p = ctx; *p += 10; }

static void check_async_wait_f(char *detail, size_t cap, int *fail)
{
	dispatch_queue_t q = dispatch_queue_create("c145.awf", DISPATCH_QUEUE_CONCURRENT);
	int v = 0;
	dispatch_async_and_wait_f(q, &v, async_wait_f);
	dispatch_barrier_async_and_wait_f(q, &v, barrier_wait_f);
	dispatch_sync_f(q, &v, async_wait_f);
	detail_add(detail, cap, "v=%d", v);
	if (v != 12) *fail = 1;
	dispatch_release(q);
}

/* ---------------- time ---------------- */

static void check_time_edges(char *detail, size_t cap, int *fail)
{
	dispatch_time_t now = dispatch_time(DISPATCH_TIME_NOW, 0);
	dispatch_time_t past = dispatch_time(DISPATCH_TIME_NOW, -1000 * 1000 * 1000);
	dispatch_time_t future = dispatch_time(now, 1000 * 1000 * 1000);
	dispatch_time_t forever = dispatch_time(DISPATCH_TIME_FOREVER, 1000 * 1000 * 1000);
	dispatch_time_t wall = dispatch_walltime(NULL, 0);
	dispatch_time_t wallneg = dispatch_walltime(NULL, -1000 * 1000 * 1000);
	detail_add(detail, cap, "past_lt_now=%d now_lt_future=%d forever_gt=%d wall_gt0=%d wallneg_lt_wall=%d",
			past < now, now < future, forever > future, wall > 0, wallneg < wall);
	if (!(past < now) || !(now < future) || !(forever > future) || !(wall > 0) ||
	    wallneg < wall) *fail = 1;
}

static void run_all(void)
{
	run_check("data_copy_region", check_data_copy_region);
	run_check("data_concat_subrange_dtor", check_data_concat_subrange_dtor);
	run_check("q_label_copy", check_q_label_copy);
	run_check("q_target_concurrent", check_q_target_concurrent);
	run_check("src_registration", check_src_registration);
	run_check("src_fp_handlers", check_src_fp_handlers);
	run_check("src_timer_forever", check_src_timer_forever);
	run_check("io_path", check_io_path);
	run_check("io_barrier", check_io_barrier);
	run_check("block_notify", check_block_notify);
	run_check("group_notify_f", check_group_notify_f);
	run_check("async_wait_f", check_async_wait_f);
	run_check("time_edges", check_time_edges);
}

static int check_golden(const char *path)
{
	int saved = dup(STDOUT_FILENO);
	FILE *tmp = tmpfile();
	if (saved < 0 || !tmp) return 2;
	fflush(stdout);
	dup2(fileno(tmp), STDOUT_FILENO);
	run_all();
	fflush(stdout);
	dup2(saved, STDOUT_FILENO);
	close(saved);

	FILE *gf = fopen(path, "r");
	if (!gf) {
		printf("C145-CHECK ERROR cannot open %s\n", path);
		fclose(tmp);
		return 2;
	}
	fseek(gf, 0, SEEK_END);
	long want_len = ftell(gf);
	fseek(gf, 0, SEEK_SET);
	char *want = malloc((size_t)want_len + 1);
	if (!want || fread(want, 1, (size_t)want_len, gf) != (size_t)want_len) {
		printf("C145-CHECK ERROR read\n");
		fclose(gf);
		fclose(tmp);
		return 2;
	}
	want[want_len] = '\0';
	fclose(gf);

	fseek(tmp, 0, SEEK_END);
	long got_len = ftell(tmp);
	fseek(tmp, 0, SEEK_SET);
	char *got = malloc((size_t)got_len + 1);
	if (!got || fread(got, 1, (size_t)got_len, tmp) != (size_t)got_len) {
		printf("C145-CHECK ERROR read\n");
		fclose(tmp);
		return 2;
	}
	got[got_len] = '\0';
	fclose(tmp);

	if (strcmp(want, got) == 0) {
		printf("C145-CHECK PASS\n");
		free(want);
		free(got);
		return 0;
	}
	char *w = want, *g = got;
	int shown = 0;
	while ((w && *w) || (g && *g)) {
		char *we = w ? strchr(w, '\n') : NULL;
		char *ge = g ? strchr(g, '\n') : NULL;
		size_t wl = w ? (we ? (size_t)(we - w) : strlen(w)) : 0;
		size_t gl = g ? (ge ? (size_t)(ge - g) : strlen(g)) : 0;
		if (wl != gl || (wl && memcmp(w, g, wl) != 0)) {
			if (shown < 40) {
				printf("C145-DIFF host: %.*s\n", (int)wl, w ? w : "");
				printf("C145-DIFF eden: %.*s\n", (int)gl, g ? g : "");
				shown++;
			}
		}
		w = we ? we + 1 : NULL;
		g = ge ? ge + 1 : NULL;
	}
	printf("C145-CHECK DIFF\n");
	free(want);
	free(got);
	return 1;
}

int main(int argc, char **argv)
{
	if (argc == 3 && strcmp(argv[1], "--check") == 0)
		return check_golden(argv[2]);
	run_all();
	return 0;
}
