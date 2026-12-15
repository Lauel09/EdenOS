// SPDX-License-Identifier: MPL-2.0
// C139 differential probe: libdispatch breadth 13 (data/source/semaphore/
// group/queue/io/main-queue edges). Each check runs in a forked child with a
// 5 s alarm; output is deterministic:
// C139 <id> PASS|FAIL|CRASH|TIMEOUT <detail>; --check <golden> compares all.

#include <dispatch/dispatch.h>
#include <errno.h>
#include <fcntl.h>
#include <pthread/qos.h>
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
	if (pipe(fds) != 0) {
		printf("C139 %s CRASH pipe\n", name);
		return;
	}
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
		printf("C139 %s TIMEOUT\n", name);
	} else if (WIFSIGNALED(status)) {
		printf("C139 %s CRASH sig=%d\n", name, WTERMSIG(status));
	} else {
		char *nl = strchr(buf, '\n');
		if (nl) *nl = 0;
		printf("C139 %s %s\n", name, buf);
	}
}

static int make_tmpfile(char *path, size_t cap)
{
	snprintf(path, cap, "/tmp/c139.XXXXXX");
	return mkstemp(path);
}

/* ---------------- dispatch_data ---------------- */

static char *data_bytes(dispatch_data_t d, size_t *len)
{
	size_t n = dispatch_data_get_size(d);
	char *out = malloc(n + 1);
	__block size_t off = 0;
	dispatch_data_apply(d, ^bool(dispatch_data_t region, size_t offset, const void *buf, size_t size) {
		(void)region; (void)offset;
		memcpy(out + off, buf, size);
		off += size;
		return true;
	});
	out[n] = 0;
	*len = n;
	return out;
}

/* Drain the destructor queue so destructor counters are stable. */
static void drain_dtors(dispatch_queue_t q)
{
	dispatch_semaphore_t sem = dispatch_semaphore_create(0);
	dispatch_data_t d = dispatch_data_create("", 0, q, ^{
		dispatch_semaphore_signal(sem);
	});
	dispatch_release(d);
	dispatch_semaphore_wait(sem, ms_from_now(2000));
}

static void check_data_flatten(char *detail, size_t cap, int *fail)
{
	dispatch_queue_t q = dispatch_queue_create("c139.dt1", NULL);
	__block atomic_int dtors = 0;
	void *b1 = malloc(3), *b2 = malloc(5);
	memcpy(b1, "abc", 3);
	memcpy(b2, "defgh", 5);
	dispatch_data_t d1 = dispatch_data_create(b1, 3, q, ^{ atomic_fetch_add(&dtors, 1); });
	dispatch_data_t d2 = dispatch_data_create(b2, 5, q, ^{ atomic_fetch_add(&dtors, 1); });
	dispatch_data_t c = dispatch_data_create_concat(d1, d2);
	dispatch_release(d1);
	dispatch_release(d2);
	__block int pieces = 0;
	dispatch_data_apply(c, ^bool(dispatch_data_t r, size_t o, const void *b, size_t s) {
		(void)r; (void)o; (void)b; (void)s; pieces++; return true;
	});
	const void *fbuf = NULL;
	dispatch_data_t f = dispatch_data_create_map(c, &fbuf, NULL);
	size_t len = 0;
	char *bytes = data_bytes(f, &len);
	__block int fpieces = 0;
	dispatch_data_apply(f, ^bool(dispatch_data_t r, size_t o, const void *b, size_t s) {
		(void)r; (void)o; (void)b; (void)s; fpieces++; return true;
	});
	dispatch_release(c);
	dispatch_release(f);
	drain_dtors(q);
	detail_add(detail, cap, "pieces=%d fpieces=%d size=%zu bytes=%s dtors=%d",
			pieces, fpieces, len, bytes, atomic_load(&dtors));
	if (strcmp(bytes, "abcdefgh") != 0 || pieces != 2 || fpieces != 1 ||
	    atomic_load(&dtors) != 2) *fail = 1;
	free(bytes);
	dispatch_release(q);
}

static void check_data_subrange(char *detail, size_t cap, int *fail)
{
	dispatch_queue_t q = dispatch_queue_create("c139.dt2", NULL);
	__block atomic_int dtors = 0;
	void *b = malloc(8);
	memcpy(b, "01234567", 8);
	dispatch_data_t d = dispatch_data_create(b, 8, q, ^{ atomic_fetch_add(&dtors, 1); });
	dispatch_data_t s0 = dispatch_data_create_subrange(d, 0, 0);
	dispatch_data_t s_end = dispatch_data_create_subrange(d, 8, 0);
	dispatch_data_t s_last = dispatch_data_create_subrange(d, 7, 1);
	dispatch_data_t s2 = dispatch_data_create_subrange(d, 2, 6);
	dispatch_data_t s3 = dispatch_data_create_subrange(s2, 2, 2);
	size_t l0 = dispatch_data_get_size(s0), le = dispatch_data_get_size(s_end);
	size_t ll = dispatch_data_get_size(s_last), l3b = 0, llast = 0;
	char *b3 = data_bytes(s3, &l3b);
	char *blast = data_bytes(s_last, &llast);
	dispatch_release(d);
	int after_d = atomic_load(&dtors);
	dispatch_release(s2);
	dispatch_release(s3);
	dispatch_release(s_last);
	dispatch_release(s0);
	dispatch_release(s_end);
	drain_dtors(q);
	detail_add(detail, cap, "sizes=%zu,%zu,%zu,%zu b3=%s last=%s after_parent=%d after_all=%d",
			l0, le, ll, l3b, b3, blast, after_d, atomic_load(&dtors));
	if (l0 != 0 || le != 0 || ll != 1 || l3b != 2 || strcmp(b3, "45") != 0 ||
	    strcmp(blast, "7") != 0 || after_d != 0 || atomic_load(&dtors) != 1) *fail = 1;
	free(b3);
	free(blast);
	dispatch_release(q);
}

static void check_data_map_dtor(char *detail, size_t cap, int *fail)
{
	dispatch_queue_t q = dispatch_queue_create("c139.dt3", NULL);
	__block atomic_int dtors = 0;
	void *b = malloc(6);
	memcpy(b, "uvwxyz", 6);
	dispatch_data_t d = dispatch_data_create(b, 6, q, ^{ atomic_fetch_add(&dtors, 1); });
	const void *buf = NULL;
	dispatch_data_t mapped = dispatch_data_create_map(d, &buf, NULL);
	dispatch_release(d);
	int after_d = atomic_load(&dtors);
	char tmp[8] = "";
	memcpy(tmp, buf, 6);
	dispatch_release(mapped);
	drain_dtors(q);
	detail_add(detail, cap, "buf=%s after_parent=%d after_map=%d",
			tmp, after_d, atomic_load(&dtors));
	if (strcmp(tmp, "uvwxyz") != 0 || after_d != 0 || atomic_load(&dtors) != 1) *fail = 1;
	dispatch_release(q);
}

static void check_data_apply_offsets(char *detail, size_t cap, int *fail)
{
	dispatch_queue_t q = dispatch_get_global_queue(0, 0);
	void *b1 = malloc(3), *b2 = malloc(5);
	memcpy(b1, "abc", 3);
	memcpy(b2, "defgh", 5);
	dispatch_data_t d1 = dispatch_data_create(b1, 3, q, NULL);
	dispatch_data_t d2 = dispatch_data_create(b2, 5, q, NULL);
	dispatch_data_t c = dispatch_data_create_concat(d1, d2);
	dispatch_release(d1);
	dispatch_release(d2);
	dispatch_data_t sub = dispatch_data_create_subrange(c, 2, 4);
	__block int n = 0;
	dispatch_data_apply(c, ^bool(dispatch_data_t r, size_t o, const void *b, size_t s) {
		(void)r; (void)b;
		detail_add(detail, cap, " c%d:%zu@%zu", n, s, o);
		n++;
		return true;
	});
	n = 0;
	dispatch_data_apply(sub, ^bool(dispatch_data_t r, size_t o, const void *b, size_t s) {
		(void)r; (void)b;
		detail_add(detail, cap, " s%d:%zu@%zu", n, s, o);
		n++;
		return true;
	});
	size_t sub_size = dispatch_data_get_size(sub);
	detail_add(detail, cap, " sub=%zu", sub_size);
	if (strcmp(detail, " c0:3@0 c1:5@3 s0:1@0 s1:3@1 sub=4") != 0) *fail = 1;
	dispatch_release(sub);
	dispatch_release(c);
}

static void check_data_apply_stop(char *detail, size_t cap, int *fail)
{
	dispatch_queue_t q = dispatch_get_global_queue(0, 0);
	void *b1 = malloc(2), *b2 = malloc(2);
	dispatch_data_t d1 = dispatch_data_create(b1, 2, q, NULL);
	dispatch_data_t d2 = dispatch_data_create(b2, 2, q, NULL);
	dispatch_data_t c = dispatch_data_create_concat(d1, d2);
	dispatch_release(d1);
	dispatch_release(d2);
	__block int seen = 0;
	bool r = dispatch_data_apply(c, ^bool(dispatch_data_t rgn, size_t o, const void *b, size_t s) {
		(void)rgn; (void)o; (void)b; (void)s;
		seen++;
		return false;
	});
	detail_add(detail, cap, "ret=%d seen=%d", r, seen);
	if (r || seen != 1) *fail = 1;
	dispatch_release(c);
}

static void check_data_empty(char *detail, size_t cap, int *fail)
{
	dispatch_queue_t q = dispatch_get_global_queue(0, 0);
	dispatch_data_t e = dispatch_data_empty;
	void *b = malloc(4);
	memcpy(b, "wxyz", 4);
	dispatch_data_t d = dispatch_data_create(b, 4, q, NULL);
	dispatch_data_t c1 = dispatch_data_create_concat(e, d);
	dispatch_data_t c2 = dispatch_data_create_concat(d, e);
	dispatch_data_t c3 = dispatch_data_create_concat(e, e);
	size_t l1 = dispatch_data_get_size(c1), l2 = dispatch_data_get_size(c2);
	size_t l3 = dispatch_data_get_size(c3);
	const void *mbuf = NULL;
	dispatch_data_t m = dispatch_data_create_map(e, &mbuf, NULL);
	size_t lm = dispatch_data_get_size(m);
	detail_add(detail, cap, "sizes=%zu,%zu,%zu map_empty=%zu same=%d,%d",
			l1, l2, l3, lm, c1 == d, c2 == d);
	if (l1 != 4 || l2 != 4 || l3 != 0 || lm != 0) *fail = 1;
	dispatch_release(c1);
	dispatch_release(c2);
	dispatch_release(c3);
	dispatch_release(m);
	dispatch_release(d);

	dispatch_queue_t dq = dispatch_queue_create("c139.dt4", NULL);
	__block atomic_int runs = 0;
	dispatch_data_t ed = dispatch_data_create(malloc(4), 0, dq, ^{ atomic_fetch_add(&runs, 1); });
	int is_empty = ed == dispatch_data_empty;
	dispatch_release(ed);
	drain_dtors(dq);
	detail_add(detail, cap, " empty=%d dtor=%d", is_empty, atomic_load(&runs));
	if (!is_empty || atomic_load(&runs) != 1) *fail = 1;
	dispatch_release(dq);
}

/* ---------------- dispatch_source ---------------- */

static void check_src_data(char *detail, size_t cap, int *fail)
{
	struct { dispatch_source_type_t type; int a, b; unsigned long want; const char *name; } cases[] = {
		{ DISPATCH_SOURCE_TYPE_DATA_ADD, 3, 4, 7, "ADD" },
		{ DISPATCH_SOURCE_TYPE_DATA_OR, 1, 4, 5, "OR" },
		{ DISPATCH_SOURCE_TYPE_DATA_REPLACE, 5, 3, 3, "REPLACE" },
	};
	for (size_t i = 0; i < sizeof(cases) / sizeof(cases[0]); i++) {
		dispatch_queue_t q = dispatch_queue_create("c139.sd", NULL);
		dispatch_semaphore_t gate = dispatch_semaphore_create(0);
		dispatch_semaphore_t done = dispatch_semaphore_create(0);
		__block unsigned long got = 0;
		dispatch_source_t s = dispatch_source_create(cases[i].type, 0, 0, q);
		dispatch_source_set_event_handler(s, ^{
			dispatch_semaphore_wait(gate, DISPATCH_TIME_FOREVER);
			got = dispatch_source_get_data(s);
			dispatch_semaphore_signal(done);
		});
		dispatch_resume(s);
		dispatch_source_merge_data(s, (unsigned long)cases[i].a);
		dispatch_source_merge_data(s, (unsigned long)cases[i].b);
		dispatch_semaphore_signal(gate);
		long w = dispatch_semaphore_wait(done, ms_from_now(2000));
		dispatch_source_cancel(s);
		dispatch_release(s);
		dispatch_release(q);
		detail_add(detail, cap, " %s=%lu(w=%ld)", cases[i].name, got, w);
		if (w != 0 || got != cases[i].want) *fail = 1;
	}
}

static void check_src_timer_leeway(char *detail, size_t cap, int *fail)
{
	dispatch_semaphore_t sem = dispatch_semaphore_create(0);
	__block int fires = 0;
	dispatch_source_t t = dispatch_source_create(DISPATCH_SOURCE_TYPE_TIMER, 0, 0,
			dispatch_get_global_queue(0, 0));
	dispatch_source_set_timer(t, dispatch_time(DISPATCH_TIME_NOW, 0),
			10 * NSEC_PER_MSEC, 5 * NSEC_PER_MSEC);
	dispatch_source_set_event_handler(t, ^{
		fires++;
		if (fires >= 3) dispatch_semaphore_signal(sem);
	});
	dispatch_resume(t);
	long w = dispatch_semaphore_wait(sem, ms_from_now(2000));
	dispatch_source_cancel(t);
	dispatch_release(t);
	detail_add(detail, cap, "wait=%ld fires_ge3=%d", w, fires >= 3);
	if (w != 0) *fail = 1;
}

static void check_src_cancel_suspended(char *detail, size_t cap, int *fail)
{
	dispatch_semaphore_t sem = dispatch_semaphore_create(0);
	__block int canceled = 0;
	dispatch_source_t s = dispatch_source_create(DISPATCH_SOURCE_TYPE_TIMER, 0, 0,
			dispatch_get_global_queue(0, 0));
	dispatch_source_set_event_handler(s, ^{});
	dispatch_source_set_cancel_handler(s, ^{
		canceled++;
		dispatch_semaphore_signal(sem);
	});
	dispatch_source_cancel(s);
	long w0 = dispatch_semaphore_wait(sem, ms_from_now(200));
	int before = canceled;
	dispatch_resume(s);
	long w1 = dispatch_semaphore_wait(sem, ms_from_now(2000));
	detail_add(detail, cap, "before_timeout=%d canceled_before=%d wait=%ld canceled=%d",
			w0 != 0, before, w1, canceled);
	if (w0 == 0 || before != 0 || w1 != 0 || canceled != 1) *fail = 1;
	dispatch_release(s);
}

static void check_src_merge_before_resume(char *detail, size_t cap, int *fail)
{
	dispatch_semaphore_t sem = dispatch_semaphore_create(0);
	__block unsigned long got = 0;
	dispatch_source_t s = dispatch_source_create(DISPATCH_SOURCE_TYPE_DATA_ADD, 0, 0,
			dispatch_get_global_queue(0, 0));
	dispatch_source_set_event_handler(s, ^{
		got = dispatch_source_get_data(s);
		dispatch_semaphore_signal(sem);
	});
	dispatch_source_merge_data(s, 5);
	dispatch_source_merge_data(s, 6);
	dispatch_resume(s);
	long w = dispatch_semaphore_wait(sem, ms_from_now(2000));
	dispatch_source_cancel(s);
	dispatch_release(s);
	detail_add(detail, cap, "wait=%ld got=%lu", w, got);
	if (w != 0 || got != 11) *fail = 1;
}

static void check_timer_reschedule(char *detail, size_t cap, int *fail)
{
	dispatch_queue_t q = dispatch_queue_create("c139.tr", NULL);
	dispatch_semaphore_t sem = dispatch_semaphore_create(0);
	__block int fires = 0;
	dispatch_source_t t = dispatch_source_create(DISPATCH_SOURCE_TYPE_TIMER, 0, 0, q);
	dispatch_source_set_timer(t, dispatch_time(DISPATCH_TIME_NOW, 5 * NSEC_PER_MSEC),
			5 * NSEC_PER_MSEC, 0);
	dispatch_source_set_event_handler(t, ^{
		fires++;
		if (fires == 1) {
			dispatch_source_set_timer(t, dispatch_time(DISPATCH_TIME_NOW, 5 * NSEC_PER_MSEC),
					5 * NSEC_PER_MSEC, 0);
		} else if (fires == 2) {
			dispatch_source_set_timer(t, DISPATCH_TIME_FOREVER, 0, 0);
			dispatch_semaphore_signal(sem);
		}
	});
	dispatch_resume(t);
	long w = dispatch_semaphore_wait(sem, ms_from_now(2000));
	dispatch_source_cancel(t);
	dispatch_release(t);
	dispatch_release(q);
	detail_add(detail, cap, "wait=%ld fires=%d", w, fires);
	if (w != 0 || fires != 2) *fail = 1;
}

/* ---------------- semaphore / group ---------------- */

static void check_sem_edges(char *detail, size_t cap, int *fail)
{
	dispatch_semaphore_t s = dispatch_semaphore_create(2);
	long w0 = dispatch_semaphore_wait(s, DISPATCH_TIME_NOW);
	long w1 = dispatch_semaphore_wait(s, DISPATCH_TIME_NOW);
	long w2 = dispatch_semaphore_wait(s, ms_from_now(10));
	dispatch_semaphore_signal(s);
	long w3 = dispatch_semaphore_wait(s, DISPATCH_TIME_NOW);
	dispatch_time_t past = dispatch_time(DISPATCH_TIME_NOW, -1000 * 1000 * 1000);
	long w4 = dispatch_semaphore_wait(s, past);
	detail_add(detail, cap, "two_ok=%d,%d timeout=%d signal=%d past_timeout=%d",
			w0 == 0, w1 == 0, w2 != 0, w3 == 0, w4 != 0);
	if (w0 != 0 || w1 != 0 || w2 == 0 || w3 != 0 || w4 == 0) *fail = 1;
}

static void check_group_edges(char *detail, size_t cap, int *fail)
{
	dispatch_group_t g = dispatch_group_create();
	long empty_now = dispatch_group_wait(g, DISPATCH_TIME_NOW);
	dispatch_group_enter(g);
	long timed = dispatch_group_wait(g, ms_from_now(20));
	dispatch_group_leave(g);
	long after = dispatch_group_wait(g, ms_from_now(1000));
	dispatch_semaphore_t sem = dispatch_semaphore_create(0);
	char *order = calloc(1, 16);
	dispatch_group_enter(g);
	dispatch_group_notify(g, dispatch_get_global_queue(0, 0), ^{
		strcat(order, "N");
		dispatch_semaphore_signal(sem);
	});
	strcat(order, "L");
	dispatch_group_leave(g);
	long nw = dispatch_semaphore_wait(sem, ms_from_now(2000));
	dispatch_group_notify(g, dispatch_get_global_queue(0, 0), ^{
		dispatch_semaphore_signal(sem);
	});
	long ew = dispatch_semaphore_wait(sem, ms_from_now(2000));
	__block atomic_int notify = 0;
	dispatch_group_enter(g);
	dispatch_group_notify(g, dispatch_get_global_queue(0, 0), ^{
		atomic_fetch_add(&notify, 1);
		dispatch_semaphore_signal(sem);
	});
	dispatch_group_leave(g);
	long rw = dispatch_semaphore_wait(sem, ms_from_now(2000));
	dispatch_group_enter(g);
	dispatch_group_leave(g);
	usleep(30000);
	detail_add(detail, cap, "empty=%ld timeout=%d after=%ld order=%s notify_wait=%ld empty_notify=%ld reenter_wait=%ld reenter_notify=%d",
			empty_now, timed != 0, after, order, nw, ew, rw, atomic_load(&notify));
	if (empty_now != 0 || timed == 0 || after != 0 || strcmp(order, "LN") != 0 ||
	    nw != 0 || ew != 0 || rw != 0 || atomic_load(&notify) != 1) *fail = 1;
	dispatch_release(g);
}

/* ---------------- queues ---------------- */

static void check_q_target(char *detail, size_t cap, int *fail)
{
	dispatch_queue_t t = dispatch_queue_create("c139.target", NULL);
	dispatch_queue_t c1 = dispatch_queue_create_with_target("c139.child", NULL, t);
	dispatch_queue_t c2 = dispatch_queue_create_with_target(NULL, NULL, t);
	dispatch_queue_t c3 = dispatch_queue_create_with_target("c139.conc",
			DISPATCH_QUEUE_CONCURRENT, t);
	detail_add(detail, cap, "labels=%s,%s,%s target=%s",
			dispatch_queue_get_label(c1), dispatch_queue_get_label(c2),
			dispatch_queue_get_label(c3), dispatch_queue_get_label(t));
	if (strcmp(dispatch_queue_get_label(c1), "c139.child") != 0 ||
	    strcmp(dispatch_queue_get_label(c2), "") != 0 ||
	    strcmp(dispatch_queue_get_label(c3), "c139.conc") != 0) *fail = 1;
	dispatch_release(c1);
	dispatch_release(c2);
	dispatch_release(c3);
	dispatch_release(t);
}

static void check_q_specific_chain(char *detail, size_t cap, int *fail)
{
	static char key;
	dispatch_queue_t a = dispatch_queue_create("c139.a", NULL);
	dispatch_queue_t b = dispatch_queue_create_with_target("c139.b", NULL, a);
	dispatch_queue_t c = dispatch_queue_create_with_target("c139.c", NULL, b);
	dispatch_queue_set_specific(a, &key, (void *)7, NULL);
	__block void *from_c = NULL, *from_b = NULL, *from_a = NULL;
	dispatch_sync(c, ^{ from_c = dispatch_get_specific(&key); });
	dispatch_sync(b, ^{ from_b = dispatch_get_specific(&key); });
	dispatch_sync(a, ^{ from_a = dispatch_get_specific(&key); });
	detail_add(detail, cap, "from_c=%ld from_b=%ld from_a=%ld direct_c=%d",
			(long)from_c, (long)from_b, (long)from_a,
			dispatch_queue_get_specific(c, &key) != NULL);
	if (from_c != (void *)7 || from_b != (void *)7 || from_a != (void *)7) *fail = 1;
	dispatch_release(c);
	dispatch_release(b);
	dispatch_release(a);
}

static void check_q_target_inactive(char *detail, size_t cap, int *fail)
{
	dispatch_queue_attr_t ia = dispatch_queue_attr_make_initially_inactive(NULL);
	dispatch_queue_t target = dispatch_queue_create("c139.it", ia);
	dispatch_queue_t child = dispatch_queue_create_with_target("c139.ic", NULL, target);
	dispatch_semaphore_t sem = dispatch_semaphore_create(0);
	dispatch_async(child, ^{ dispatch_semaphore_signal(sem); });
	long w0 = dispatch_semaphore_wait(sem, ms_from_now(200));
	dispatch_activate(target);
	long w1 = dispatch_semaphore_wait(sem, ms_from_now(2000));
	detail_add(detail, cap, "before_timeout=%d after=%ld", w0 != 0, w1);
	if (w0 == 0 || w1 != 0) *fail = 1;
	dispatch_release(child);
	dispatch_release(target);
}

static void check_q_target_suspended(char *detail, size_t cap, int *fail)
{
	dispatch_queue_t t = dispatch_queue_create("c139.st", NULL);
	dispatch_queue_t c = dispatch_queue_create_with_target("c139.sc", NULL, t);
	dispatch_suspend(t);
	dispatch_semaphore_t sem = dispatch_semaphore_create(0);
	__block int ran = 0;
	dispatch_async(c, ^{ ran = 1; dispatch_semaphore_signal(sem); });
	long w0 = dispatch_semaphore_wait(sem, ms_from_now(200));
	dispatch_resume(t);
	long w1 = dispatch_semaphore_wait(sem, ms_from_now(2000));
	detail_add(detail, cap, "before_timeout=%d after=%ld ran=%d", w0 != 0, w1, ran);
	if (w0 == 0 || w1 != 0 || ran != 1) *fail = 1;
	dispatch_release(c);
	dispatch_release(t);
}

static void check_q_suspend_release(char *detail, size_t cap, int *fail)
{
	dispatch_queue_t q = dispatch_queue_create("c139.sr", NULL);
	dispatch_suspend(q);
	dispatch_semaphore_t sem = dispatch_semaphore_create(0);
	__block int ran = 0;
	dispatch_async(q, ^{ ran = 1; dispatch_semaphore_signal(sem); });
	dispatch_resume(q);
	long w = dispatch_semaphore_wait(sem, ms_from_now(2000));
	detail_add(detail, cap, "wait=%ld ran=%d", w, ran);
	if (w != 0 || ran != 1) *fail = 1;
	dispatch_release(q);
}

static void check_q_qos_class(char *detail, size_t cap, int *fail)
{
	dispatch_queue_attr_t ua = dispatch_queue_attr_make_with_qos_class(
			DISPATCH_QUEUE_SERIAL, QOS_CLASS_UTILITY, 0);
	dispatch_queue_t u = dispatch_queue_create("c139.qc.u", ua);
	dispatch_queue_t def = dispatch_queue_create("c139.qc.def", NULL);
	dispatch_queue_t child = dispatch_queue_create_with_target("c139.qc.ch", NULL, u);
	dispatch_queue_t global = dispatch_get_global_queue(QOS_CLASS_BACKGROUND, 0);
	int prio = 0;
	qos_class_t c1 = dispatch_queue_get_qos_class(u, &prio);
	qos_class_t c2 = dispatch_queue_get_qos_class(def, &prio);
	qos_class_t c3 = dispatch_queue_get_qos_class(child, &prio);
	qos_class_t c4 = dispatch_queue_get_qos_class(global, &prio);
	qos_class_t c5 = dispatch_queue_get_qos_class(dispatch_get_main_queue(), &prio);
	detail_add(detail, cap, "attr=%d default=%d child=%d global=%d main=%d",
			(int)c1, (int)c2, (int)c3, (int)c4, (int)c5);
	if (c1 != QOS_CLASS_UTILITY || c2 != QOS_CLASS_UNSPECIFIED ||
	    c3 != QOS_CLASS_UNSPECIFIED || c4 != QOS_CLASS_BACKGROUND ||
	    c5 != QOS_CLASS_USER_INTERACTIVE) *fail = 1;
	dispatch_release(child);
	dispatch_release(def);
	dispatch_release(u);
}

/* ---------------- dispatch_io ---------------- */

static void check_io_read_limit(char *detail, size_t cap, int *fail)
{
	char path[64];
	int fd = make_tmpfile(path, sizeof(path));
	if (fd < 0) { *fail = 1; detail_add(detail, cap, "mkstemp"); return; }
	(void)pwrite(fd, "0123456789", 10, 0);
	dispatch_queue_t q = dispatch_queue_create("c139.io", NULL);
	dispatch_semaphore_t sem = dispatch_semaphore_create(0);
	__block size_t total = 0, maxchunk = 0;
	__block int chunks = 0, done_count = 0;
	dispatch_io_t io = dispatch_io_create(DISPATCH_IO_RANDOM, fd, q, ^(int e) { (void)e; });
	dispatch_io_set_low_water(io, 3);
	dispatch_io_set_high_water(io, 3);
	dispatch_io_read(io, 0, 10, q, ^(bool done, dispatch_data_t data, int e) {
		(void)e;
		if (data) {
			size_t s = dispatch_data_get_size(data);
			total += s;
			if (s > maxchunk) maxchunk = s;
			chunks++;
		}
		if (done) { done_count++; dispatch_semaphore_signal(sem); }
	});
	long w = dispatch_semaphore_wait(sem, ms_from_now(2000));
	dispatch_io_close(io, 0);
	detail_add(detail, cap, "wait=%ld total=%zu chunks=%d max=%zu done=%d",
			w, total, chunks, maxchunk, done_count);
	if (w != 0 || total != 10 || maxchunk != 3 || done_count != 1) *fail = 1;
	dispatch_release(io);
	dispatch_release(q);
	close(fd);
	unlink(path);
}

static void check_io_read_eof(char *detail, size_t cap, int *fail)
{
	char path[64];
	int fd = make_tmpfile(path, sizeof(path));
	if (fd < 0) { *fail = 1; detail_add(detail, cap, "mkstemp"); return; }
	(void)pwrite(fd, "0123456789", 10, 0);
	dispatch_queue_t q = dispatch_queue_create("c139.io2", NULL);
	dispatch_semaphore_t sem = dispatch_semaphore_create(0);
	__block size_t total = 0;
	__block int done_count = 0;
	dispatch_io_t io = dispatch_io_create(DISPATCH_IO_RANDOM, fd, q, ^(int e) { (void)e; });
	dispatch_io_read(io, 0, SIZE_MAX, q, ^(bool done, dispatch_data_t data, int e) {
		(void)e;
		if (data) total += dispatch_data_get_size(data);
		if (done) { done_count++; dispatch_semaphore_signal(sem); }
	});
	long w = dispatch_semaphore_wait(sem, ms_from_now(2000));
	dispatch_io_close(io, 0);
	detail_add(detail, cap, "wait=%ld total=%zu done=%d", w, total, done_count);
	if (w != 0 || total != 10 || done_count != 1) *fail = 1;
	dispatch_release(io);
	dispatch_release(q);
	close(fd);
	unlink(path);
}

static void check_io_write_roundtrip(char *detail, size_t cap, int *fail)
{
	char path[64];
	int fd = make_tmpfile(path, sizeof(path));
	if (fd < 0) { *fail = 1; detail_add(detail, cap, "mkstemp"); return; }
	dispatch_queue_t q = dispatch_queue_create("c139.io3", NULL);
	dispatch_semaphore_t sem = dispatch_semaphore_create(0);
	__block int done_count = 0, werr = -1;
	dispatch_io_t io = dispatch_io_create(DISPATCH_IO_RANDOM, fd, q, ^(int e) { (void)e; });
	dispatch_data_t d = dispatch_data_create("hello", 5, q, NULL);
	dispatch_io_write(io, 0, d, q, ^(bool done, dispatch_data_t rem, int e) {
		(void)rem;
		if (e) werr = e;
		if (done) { done_count++; dispatch_semaphore_signal(sem); }
	});
	long w = dispatch_semaphore_wait(sem, ms_from_now(2000));
	dispatch_io_close(io, 0);
	char buf[8] = "";
	ssize_t r = pread(fd, buf, sizeof(buf) - 1, 0);
	detail_add(detail, cap, "wait=%ld done=%d err=%d read=%zd bytes=%s",
			w, done_count, werr, r, buf);
	if (w != 0 || done_count != 1 || werr != -1 || r != 5 || strcmp(buf, "hello") != 0)
		*fail = 1;
	dispatch_release(io);
	dispatch_release(q);
	close(fd);
	unlink(path);
}

/* ---------------- main queue drain ---------------- */

static void check_block_cancel(char *detail, size_t cap, int *fail)
{
	dispatch_queue_t q = dispatch_queue_create("c139.bc", NULL);
	dispatch_semaphore_t done = dispatch_semaphore_create(0);
	dispatch_block_t b = dispatch_block_create(0, ^{ dispatch_semaphore_signal(done); });
	dispatch_block_cancel(b);
	int canceled = dispatch_block_testcancel(b) != 0;
	dispatch_async(q, b);
	long w = dispatch_semaphore_wait(done, ms_from_now(200));
	long bw = dispatch_block_wait(b, ms_from_now(2000));
	detail_add(detail, cap, "ran=%d canceled=%d wait=%ld", w == 0, canceled, bw);
	if (w == 0 || !canceled || bw != 0) *fail = 1;
	dispatch_release(q);
}

static void check_barrier_order(char *detail, size_t cap, int *fail)
{
	dispatch_queue_t q = dispatch_queue_create("c139.bo", DISPATCH_QUEUE_CONCURRENT);
	__block atomic_int before = 0, after = 0, mids = 0;
	for (int i = 0; i < 4; i++) dispatch_async(q, ^{ atomic_fetch_add(&before, 1); });
	dispatch_barrier_sync(q, ^{ atomic_fetch_add(&mids, 1); });
	int b = atomic_load(&before);
	for (int i = 0; i < 4; i++) dispatch_async(q, ^{ atomic_fetch_add(&after, 1); });
	dispatch_barrier_sync(q, ^{
		atomic_fetch_add(&mids, 1);
		detail_add(detail, cap, " at_barrier=%d,%d", atomic_load(&before), atomic_load(&after));
	});
	detail_add(detail, cap, " before=%d mids=%d after=%d", b, atomic_load(&mids), atomic_load(&after));
	if (b != 4 || atomic_load(&mids) != 2 || atomic_load(&after) != 4) *fail = 1;
	dispatch_release(q);
}

static void check_apply(char *detail, size_t cap, int *fail)
{
	dispatch_queue_t q = dispatch_queue_create("c139.ap", DISPATCH_QUEUE_SERIAL);
	__block atomic_int n = 0;
	dispatch_apply(10, q, ^(size_t i) { if (i < 10) atomic_fetch_add(&n, 1); });
	detail_add(detail, cap, "n=%d", atomic_load(&n));
	if (atomic_load(&n) != 10) *fail = 1;
	dispatch_release(q);
}

static void check_once(char *detail, size_t cap, int *fail)
{
	static dispatch_once_t once;
	__block atomic_int n = 0;
	dispatch_apply(8, dispatch_get_global_queue(0, 0), ^(size_t i) {
		(void)i;
		dispatch_once(&once, ^{ atomic_fetch_add(&n, 1); });
	});
	detail_add(detail, cap, "n=%d", atomic_load(&n));
	if (atomic_load(&n) != 1) *fail = 1;
}

static void check_sem_presignal(char *detail, size_t cap, int *fail)
{
	dispatch_semaphore_t s = dispatch_semaphore_create(0);
	dispatch_semaphore_signal(s);
	dispatch_semaphore_signal(s);
	long w1 = dispatch_semaphore_wait(s, DISPATCH_TIME_NOW);
	long w2 = dispatch_semaphore_wait(s, DISPATCH_TIME_NOW);
	long w3 = dispatch_semaphore_wait(s, ms_from_now(10));
	detail_add(detail, cap, "w=%ld,%ld,%d", w1, w2, w3 != 0);
	if (w1 != 0 || w2 != 0 || w3 == 0) *fail = 1;
}

static dispatch_semaphore_t g_dtor_sem;
static void dtor_signal(void *ctx)
{
	(void)ctx;
	dispatch_semaphore_signal(g_dtor_sem);
}

static void check_q_specific_dtor(char *detail, size_t cap, int *fail)
{
	static char key;
	dispatch_queue_t q = dispatch_queue_create("c139.qd", NULL);
	dispatch_semaphore_t sem = g_dtor_sem = dispatch_semaphore_create(0);
	dispatch_queue_set_specific(q, &key, (void *)9, dtor_signal);
	void *v = dispatch_queue_get_specific(q, &key);
	dispatch_release(q);
	long w = dispatch_semaphore_wait(sem, ms_from_now(2000));
	detail_add(detail, cap, "value=%ld wait=%ld", (long)v, w);
	if (v != (void *)9 || w != 0) *fail = 1;
}

static void check_data_map_size(char *detail, size_t cap, int *fail)
{
	dispatch_queue_t q = dispatch_get_global_queue(0, 0);
	void *b = malloc(6);
	memcpy(b, "012345", 6);
	dispatch_data_t d = dispatch_data_create(b, 6, q, NULL);
	size_t sz = 0, want = dispatch_data_get_size(d);
	const void *buf = NULL;
	dispatch_data_t m = dispatch_data_create_map(d, &buf, &sz);
	int same = (m == d);
	char tmp[8] = "";
	if (buf && sz <= 6) memcpy(tmp, buf, sz);
	dispatch_release(m);
	dispatch_release(d);
	detail_add(detail, cap, "want=%zu got=%zu same=%d bytes=%s", want, sz, same, tmp);
	if (want != 6 || sz != 6 || strcmp(tmp, "012345") != 0) *fail = 1;
}

static void check_group_async(char *detail, size_t cap, int *fail)
{
	dispatch_group_t g = dispatch_group_create();
	dispatch_queue_t q = dispatch_get_global_queue(0, 0);
	__block atomic_int ran = 0;
	dispatch_semaphore_t sem = dispatch_semaphore_create(0);
	for (int i = 0; i < 5; i++) {
		dispatch_group_async(g, q, ^{ atomic_fetch_add(&ran, 1); });
	}
	dispatch_group_notify(g, q, ^{ dispatch_semaphore_signal(sem); });
	long w = dispatch_semaphore_wait(sem, ms_from_now(2000));
	detail_add(detail, cap, "wait=%ld ran=%d", w, atomic_load(&ran));
	if (w != 0 || atomic_load(&ran) != 5) *fail = 1;
	dispatch_release(g);
}

static void check_main_drain(void)
{
	int fds[2];
	fflush(stdout);
	if (pipe(fds) != 0) { printf("C139 main_drain CRASH pipe\n"); return; }
	pid_t pid = fork();
	if (pid == 0) {
		close(fds[0]);
		dup2(fds[1], STDOUT_FILENO);
		close(fds[1]);
		alarm(5);
		dispatch_async(dispatch_get_main_queue(), ^{
			printf("PASS in_main=%d label=%s",
					dispatch_get_current_queue() == dispatch_get_main_queue(),
					dispatch_queue_get_label(dispatch_get_current_queue()));
			fflush(stdout);
			_exit(0);
		});
		dispatch_main();
		_exit(0);
	}
	close(fds[1]);
	char buf[512] = "";
	size_t used = 0;
	for (;;) {
		ssize_t r = read(fds[0], buf + used, sizeof(buf) - 1 - used);
		if (r <= 0) break;
		used += (size_t)r;
	}
	close(fds[0]);
	int status = 0;
	waitpid(pid, &status, 0);
	buf[used] = 0;
	char *nl = strchr(buf, '\n');
	if (nl) *nl = 0;
	if (WIFSIGNALED(status) && WTERMSIG(status) == SIGALRM)
		printf("C139 main_drain TIMEOUT\n");
	else
		printf("C139 main_drain %s\n", buf[0] ? buf : "EMPTY");
}

static void run_all(void)
{
	run_check("data_flatten", check_data_flatten);
	run_check("data_subrange", check_data_subrange);
	run_check("data_map_dtor", check_data_map_dtor);
	run_check("data_apply_offsets", check_data_apply_offsets);
	run_check("data_apply_stop", check_data_apply_stop);
	run_check("data_empty", check_data_empty);
	run_check("src_data", check_src_data);
	run_check("src_timer_leeway", check_src_timer_leeway);
	run_check("src_cancel_suspended", check_src_cancel_suspended);
	run_check("src_merge_before_resume", check_src_merge_before_resume);
	run_check("timer_reschedule", check_timer_reschedule);
	run_check("sem_edges", check_sem_edges);
	run_check("group_edges", check_group_edges);
	run_check("q_target", check_q_target);
	run_check("q_specific_chain", check_q_specific_chain);
	run_check("q_target_inactive", check_q_target_inactive);
	run_check("q_target_suspended", check_q_target_suspended);
	run_check("q_suspend_release", check_q_suspend_release);
	run_check("q_qos_class", check_q_qos_class);
	run_check("io_read_limit", check_io_read_limit);
	run_check("io_read_eof", check_io_read_eof);
	run_check("io_write_roundtrip", check_io_write_roundtrip);
	run_check("block_cancel", check_block_cancel);
	run_check("barrier_order", check_barrier_order);
	run_check("apply", check_apply);
	run_check("once", check_once);
	run_check("sem_presignal", check_sem_presignal);
	run_check("q_specific_dtor", check_q_specific_dtor);
	run_check("data_map_size", check_data_map_size);
	run_check("group_async", check_group_async);
	check_main_drain();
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
		printf("C139-CHECK ERROR cannot open %s\n", path);
		fclose(tmp);
		return 2;
	}
	fseek(gf, 0, SEEK_END);
	long want_len = ftell(gf);
	fseek(gf, 0, SEEK_SET);
	char *want = malloc((size_t)want_len + 1);
	if (!want || fread(want, 1, (size_t)want_len, gf) != (size_t)want_len) {
		printf("C139-CHECK ERROR read\n");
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
		printf("C139-CHECK ERROR read\n");
		fclose(tmp);
		return 2;
	}
	got[got_len] = '\0';
	fclose(tmp);

	if (strcmp(want, got) == 0) {
		printf("C139-CHECK PASS\n");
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
				printf("C139-DIFF host: %.*s\n", (int)wl, w ? w : "");
				printf("C139-DIFF eden: %.*s\n", (int)gl, g ? g : "");
				shown++;
			}
		}
		w = we ? we + 1 : NULL;
		g = ge ? ge + 1 : NULL;
	}
	printf("C139-CHECK DIFF\n");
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
