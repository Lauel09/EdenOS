// SPDX-License-Identifier: MPL-2.0
// C78 differential probe: libdispatch serial-executor class/protocol
// hierarchy and os_workgroup behavior. Each check runs in a forked child
// with an alarm so a host-trapping call cannot take down the run. Output is
// deterministic: C78 <id> PASS|FAIL|CRASH|TIMEOUT <detail>; C78x lines are
// tracked expected differences filtered by the gate.

#include <dispatch/dispatch.h>
#include <mach/mach.h>
#include <errno.h>
#include <objc/runtime.h>
#include <poll.h>
#include <pthread.h>
#include <signal.h>
#include <stdarg.h>
#include <stdbool.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/wait.h>
#include <unistd.h>

#if __has_include(<os/workgroup.h>)
#include <os/workgroup.h>
// SPI: exported by libdispatch but not declared in the public headers.
extern os_workgroup_t os_workgroup_create(const char *name,
		os_workgroup_attr_t attr);
extern os_workgroup_t os_workgroup_interval_create(const char *name,
		os_workgroup_attr_t attr);
#else
#include "C78-workgroup-compat.h"
#endif

static void detail_add(char *detail, size_t cap, const char *fmt, ...)
{
	size_t used = strlen(detail);
	if (used >= cap - 1) return;
	va_list ap;
	va_start(ap, fmt);
	vsnprintf(detail + used, cap - used, fmt, ap);
	va_end(ap);
}

typedef void (*check_fn)(char *detail, size_t cap, int *fail, int fd);

static const char *const xfail_names[] = {
	"tlv",
	"pthread_tsd",
	NULL,
};

static int is_xfail(const char *name)
{
	for (size_t i = 0; xfail_names[i]; i++) {
		if (strcmp(xfail_names[i], name) == 0) return 1;
	}
	return 0;
}

static void run_check(const char *name, check_fn fn)
{
	int fds[2];
	if (pipe(fds) != 0) {
		printf("C78 %s CRASH pipe\n", name);
		return;
	}
	pid_t pid = fork();
	if (pid == 0) {
		close(fds[0]);
		alarm(5);
		char detail[512] = "";
		int fail = 0;
		fn(detail, sizeof(detail), &fail, fds[1]);
		char line[600];
		int n = snprintf(line, sizeof(line), "%s %s",
				fail ? "FAIL" : "PASS", detail);
		if (n > 0) write(fds[1], line, (size_t)n);
		_exit(0);
	}
	close(fds[1]);
	char buf[600] = "";
	size_t used = 0;
	struct pollfd pfd = { .fd = fds[0], .events = POLLIN };
	int pr = poll(&pfd, 1, 5000);
	if (pr > 0) {
		for (;;) {
			ssize_t n = read(fds[0], buf + used, sizeof(buf) - 1 - used);
			if (n <= 0) break;
			used += (size_t)n;
			if (used >= sizeof(buf) - 1) break;
		}
	}
	close(fds[0]);
	int st = 0;
	if (pr <= 0) {
		kill(pid, SIGKILL);
		waitpid(pid, &st, 0);
		printf("%s %s TIMEOUT\n", is_xfail(name) ? "C78x" : "C78", name);
		return;
	}
	waitpid(pid, &st, 0);
	buf[used] = '\0';
	if (used == 0) {
		printf("%s %s CRASH\n", is_xfail(name) ? "C78x" : "C78", name);
		return;
	}
	printf("%s %s %s\n", is_xfail(name) ? "C78x" : "C78", name, buf);
}

#pragma mark checks

static const char *super_name(const char *name)
{
	Class c = objc_getClass(name);
	if (!c) return "MISSING";
	Class s = class_getSuperclass(c);
	return s ? class_getName(s) : "nil";
}

static void check_hierarchy_serial(char *detail, size_t cap, int *fail, int fd)
{
	(void)fd;
	const char *ss = super_name("OS_dispatch_queue_serial");
	const char *es = super_name("OS_dispatch_queue_serial_executor");
	*fail = strcmp(ss, "OS_dispatch_queue_serial_executor") != 0 ||
			strcmp(es, "OS_dispatch_queue") != 0;
	detail_add(detail, cap, "serial_super=%s executor_super=%s", ss, es);
}

static void check_hierarchy_other(char *detail, size_t cap, int *fail, int fd)
{
	(void)fd;
	const char *ms = super_name("OS_dispatch_queue_main");
	const char *ws = super_name("OS_dispatch_workloop");
	const char *cs = super_name("OS_dispatch_queue_concurrent");
	const char *gs = super_name("OS_dispatch_queue_global");
	*fail = strcmp(ms, "OS_dispatch_queue_serial") != 0 ||
			strcmp(ws, "OS_dispatch_queue_serial_executor") != 0 ||
			strcmp(cs, "OS_dispatch_queue") != 0 ||
			strcmp(gs, "OS_dispatch_queue") != 0;
	detail_add(detail, cap, "main_super=%s workloop_super=%s conc_super=%s global_super=%s",
			ms, ws, cs, gs);
}

static void check_protocols(char *detail, size_t cap, int *fail, int fd)
{
	(void)fd;
	Protocol *sp = objc_getProtocol("OS_dispatch_queue_serial");
	Protocol *ep = objc_getProtocol("OS_dispatch_queue_serial_executor");
	Protocol *qp = objc_getProtocol("OS_dispatch_queue");
	Protocol *mp = objc_getProtocol("OS_dispatch_queue_main");
	int s_e = sp && ep ? protocol_conformsToProtocol(sp, ep) : -1;
	int e_q = ep && qp ? protocol_conformsToProtocol(ep, qp) : -1;
	int s_q = sp && qp ? protocol_conformsToProtocol(sp, qp) : -1;
	int m_s = mp && sp ? protocol_conformsToProtocol(mp, sp) : -1;
	*fail = !(s_e == 1 && e_q == 1 && s_q == 1 && m_s == 1);
	detail_add(detail, cap, "serial_to_executor=%d executor_to_queue=%d serial_to_queue=%d main_to_serial=%d",
			s_e, e_q, s_q, m_s);
}

static int class_conforms(const char *cn, const char *pn)
{
	Class c = objc_getClass(cn);
	Protocol *p = objc_getProtocol(pn);
	if (!c || !p) return -1;
	return class_conformsToProtocol(c, p);
}

static void check_conformance(char *detail, size_t cap, int *fail, int fd)
{
	(void)fd;
	int se = class_conforms("OS_dispatch_queue_serial",
			"OS_dispatch_queue_serial_executor");
	int ss = class_conforms("OS_dispatch_queue_serial",
			"OS_dispatch_queue_serial");
	int ee = class_conforms("OS_dispatch_queue_serial_executor",
			"OS_dispatch_queue_serial_executor");
	int mm = class_conforms("OS_dispatch_queue_main", "OS_dispatch_queue_main");
	int ww = class_conforms("OS_dispatch_workloop", "OS_dispatch_workloop");
	int cc = class_conforms("OS_dispatch_queue_concurrent",
			"OS_dispatch_queue_serial_executor");
	*fail = !(se == 1 && ss == 1 && ee == 1 && mm == 1 && ww == 1 && cc == 0);
	detail_add(detail, cap, "serial_to_executor=%d serial_to_serial=%d executor=%d main=%d workloop=%d concurrent_to_executor=%d",
			se, ss, ee, mm, ww, cc);
}

static void check_instance_classes(char *detail, size_t cap, int *fail, int fd)
{
	(void)fd;
	dispatch_queue_t q = dispatch_queue_create("c78.serial", NULL);
	dispatch_queue_t qc = dispatch_queue_create("c78.conc",
			DISPATCH_QUEUE_CONCURRENT);
	dispatch_queue_t qg = dispatch_get_global_queue(QOS_CLASS_DEFAULT, 0);
	dispatch_queue_t qm = dispatch_get_main_queue();
	dispatch_workloop_t wl = dispatch_workloop_create("c78.wl");
	const char *qcn = q ? object_getClassName((id)q) : "NULL";
	const char *ccn = qc ? object_getClassName((id)qc) : "NULL";
	const char *gcn = qg ? object_getClassName((id)qg) : "NULL";
	const char *mcn = qm ? object_getClassName((id)qm) : "NULL";
	const char *wcn = wl ? object_getClassName((id)wl) : "NULL";
	*fail = strcmp(qcn, "OS_dispatch_queue_serial") != 0 ||
			strcmp(ccn, "OS_dispatch_queue_concurrent") != 0 ||
			strcmp(gcn, "OS_dispatch_queue_global") != 0 ||
			strcmp(mcn, "OS_dispatch_queue_main") != 0 ||
			strcmp(wcn, "OS_dispatch_workloop") != 0;
	detail_add(detail, cap, "serial=%s concurrent=%s global=%s main=%s workloop=%s",
			qcn, ccn, gcn, mcn, wcn);
	dispatch_release(wl);
	dispatch_release(qc);
	dispatch_release(q);
}

static int kind_of(const void *obj, Class target)
{
	Class c = object_getClass((id)obj);
	while (c) {
		if (c == target) return 1;
		c = class_getSuperclass(c);
	}
	return 0;
}

static void check_is_kind_of(char *detail, size_t cap, int *fail, int fd)
{
	(void)fd;
	dispatch_queue_t q = dispatch_queue_create("c78.serial", NULL);
	dispatch_queue_t qm = dispatch_get_main_queue();
	dispatch_workloop_t wl = dispatch_workloop_create("c78.wl");
	Class ex = objc_getClass("OS_dispatch_queue_serial_executor");
	Class se = objc_getClass("OS_dispatch_queue_serial");
	int q_ex = q ? kind_of(q, ex) : -1;
	int q_se = q ? kind_of(q, se) : -1;
	int m_se = qm ? kind_of(qm, se) : -1;
	int w_ex = wl ? kind_of(wl, ex) : -1;
	int w_se = wl ? kind_of(wl, se) : -1;
	*fail = !(q_ex == 1 && q_se == 1 && m_se == 1 && w_ex == 1 && w_se == 0);
	detail_add(detail, cap, "serial_executor=%d serial_serial=%d main_serial=%d workloop_executor=%d workloop_serial=%d",
			q_ex, q_se, m_se, w_ex, w_se);
	dispatch_release(wl);
	dispatch_release(q);
}

static os_workgroup_t wg_parallel(const char *name)
{
	return os_workgroup_parallel_create(name, NULL);
}

static void check_wg_parallel(char *detail, size_t cap, int *fail, int fd)
{
	(void)fd;
	os_workgroup_t wg = wg_parallel("c78.wg.par");
	const char *cn = wg ? object_getClassName((id)wg) : "NULL";
	int max = wg ? os_workgroup_max_parallel_threads(wg, NULL) : -1;
	*fail = !wg || strcmp(cn, "OS_os_workgroup_parallel") != 0 || max <= 0;
	detail_add(detail, cap, "class=%s max_positive=%d", cn, max > 0);
}

static void check_wg_join(char *detail, size_t cap, int *fail, int fd)
{
	(void)fd;
	os_workgroup_t wg = wg_parallel("c78.wg.join");
	os_workgroup_join_token_s tok;
	memset(&tok, 0, sizeof(tok));
	int j1 = wg ? os_workgroup_join(wg, &tok) : -1;
	int j2 = wg ? os_workgroup_join(wg, &tok) : -1;
	if (wg && j1 == 0) os_workgroup_leave(wg, &tok);
	int j3 = wg ? os_workgroup_join(wg, &tok) : -1;
	if (wg && j3 == 0) os_workgroup_leave(wg, &tok);
	*fail = !(j1 == 0 && j2 != 0 && j3 == 0);
	detail_add(detail, cap, "join=%d join_again=%d join_again_nonzero=%d join_after_leave=%d",
			j1, j2, j2 != 0, j3);
}

static void check_wg_arena(char *detail, size_t cap, int *fail, int fd)
{
	(void)fd;
	static int arena;
	os_workgroup_t wg = wg_parallel("c78.wg.arena");
	int set = wg ? os_workgroup_set_working_arena(wg, &arena, 4, NULL) : -1;
	os_workgroup_join_token_s tok;
	memset(&tok, 0, sizeof(tok));
	int j = wg ? os_workgroup_join(wg, &tok) : -1;
	os_workgroup_index idx = 99;
	void *during = (wg && j == 0) ? os_workgroup_get_working_arena(wg, &idx) : NULL;
	int during_ok = during == &arena && idx < 4;
	int set_joined = wg ? os_workgroup_set_working_arena(wg, &arena, 4, NULL) : -1;
	if (wg && j == 0) os_workgroup_leave(wg, &tok);
	*fail = !(set == 0 && j == 0 && during_ok && set_joined == EBUSY);
	detail_add(detail, cap, "set=%d join=%d get_ok=%d set_joined_ebusy=%d",
			set, j, during_ok, set_joined == EBUSY);
}

static void check_wg_cancel(char *detail, size_t cap, int *fail, int fd)
{
	(void)fd;
	os_workgroup_t wg = wg_parallel("c78.wg.cancel");
	int fresh = wg ? os_workgroup_testcancel(wg) : -1;
	if (wg) os_workgroup_cancel(wg);
	int cancelled = wg ? os_workgroup_testcancel(wg) : -1;
	os_workgroup_join_token_s tok;
	memset(&tok, 0, sizeof(tok));
	int j = wg ? os_workgroup_join(wg, &tok) : -1;
	if (wg && j == 0) os_workgroup_leave(wg, &tok);
	*fail = !(fresh == 0 && cancelled == 1 && j != 0);
	detail_add(detail, cap, "fresh=%d cancelled=%d join_after_cancel_nonzero=%d",
			fresh, cancelled, j != 0);
}

static void check_wg_copy_port(char *detail, size_t cap, int *fail, int fd)
{
	(void)fd;
	os_workgroup_t wg = wg_parallel("c78.wg.port");
	mach_port_t port = 0;
	errno = 0;
	int kr = wg ? os_workgroup_copy_port(wg, &port) : -1;
	*fail = !(kr == EINVAL && port == 0);
	detail_add(detail, cap, "copy_port_einval=%d port_zero=%d",
			kr == EINVAL, port == 0);
}

static void check_wg_derived(char *detail, size_t cap, int *fail, int fd)
{
	(void)fd;
	os_workgroup_t wg = wg_parallel("c78.wg.parent");
	os_workgroup_t d = wg ? os_workgroup_create_with_workgroup("c78.wg.child", wg) : NULL;
	const char *cn = d ? object_getClassName((id)d) : "NULL";
	*fail = !d || strcmp(cn, "OS_os_workgroup") != 0;
	detail_add(detail, cap, "nonnull=%d class=%s", d != NULL, cn);
}

static __thread int c78_tls_scalar;
static __thread char c78_tls_array[16];

static __attribute__((noinline)) void *c78_tls_addr(void)
{
	return &c78_tls_scalar;
}

static __attribute__((noinline)) int c78_tls_read(void)
{
	return c78_tls_scalar;
}

static void check_tlv(char *detail, size_t cap, int *fail, int fd)
{
	(void)fd;
	c78_tls_scalar = 41;
	c78_tls_array[3] = 42;
	void *a1 = c78_tls_addr();
	int r1 = c78_tls_read();
	void *a2 = c78_tls_addr();
	int r2 = c78_tls_read();
	int arr = c78_tls_array[3];
	*fail = !(a1 == a2 && r1 == 41 && r2 == 41 && arr == 42);
	detail_add(detail, cap, "addr_stable=%d read1=%d read2=%d array=%d",
			a1 == a2, r1, r2, arr);
}

static void check_pthread_tsd(char *detail, size_t cap, int *fail, int fd)
{
	(void)fd;
	static char payload;
	pthread_key_t key = 0;
	int create = pthread_key_create(&key, NULL);
	int set = create == 0 ? pthread_setspecific(key, &payload) : -1;
	void *got = create == 0 ? pthread_getspecific(key) : NULL;
	if (create == 0) pthread_key_delete(key);
	*fail = !(create == 0 && set == 0 && got == &payload);
	detail_add(detail, cap, "create=%d set=%d roundtrip=%d",
			create, set, got == &payload);
}

int main(void)
{
	run_check("hierarchy_serial", check_hierarchy_serial);
	run_check("hierarchy_other", check_hierarchy_other);
	run_check("protocols", check_protocols);
	run_check("conformance", check_conformance);
	run_check("instance_classes", check_instance_classes);
	run_check("is_kind_of", check_is_kind_of);
	run_check("wg_parallel", check_wg_parallel);
	run_check("wg_join", check_wg_join);
	run_check("wg_arena", check_wg_arena);
	run_check("wg_cancel", check_wg_cancel);
	run_check("wg_copy_port", check_wg_copy_port);
	run_check("wg_derived", check_wg_derived);
	run_check("tlv", check_tlv);
	run_check("pthread_tsd", check_pthread_tsd);
	printf("C78-END\n");
	return 0;
}
