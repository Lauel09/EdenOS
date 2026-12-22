/* SPDX-License-Identifier: MPL-2.0
 * C131 differential probe: libsystem_notify breadth beyond C42/C83.
 * Token-type matrix (self.* in-process and daemon-backed), cross-process
 * state/post/cancel, fd/port/signal delivery and suspend coalescing,
 * multi-token names, fork survival, pathwatch. One line per check;
 * --check golden [variants] multiset-compares.
 */
#define _DARWIN_C_SOURCE 1
#include <dispatch/dispatch.h>
#include <errno.h>
#include <fcntl.h>
#include <mach/mach.h>
#include <netinet/in.h>
#include <notify.h>
#include <poll.h>
#include <signal.h>
#include <spawn.h>
#include <stdarg.h>
#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <sys/wait.h>
#include <time.h>
#include <unistd.h>

extern char **environ;
extern uint32_t notify_register_plain(const char *, int *);
extern uint32_t notify_peek(int, uint32_t *);
extern uint32_t notify_get_event(int, int *, char *, int *);
extern uint32_t notify_monitor_file(int, char *, int);
extern uint32_t notify_suspend_pid(pid_t);
extern uint32_t notify_resume_pid(pid_t);

static char outbuf[262144];
static size_t outlen;
static const char *golden_path, *variants_path;

static void line(const char *name, const char *fmt, ...)
{
	char tmp[1024];
	va_list ap;
	int n;
	va_start(ap, fmt);
	vsnprintf(tmp, sizeof(tmp), fmt, ap);
	va_end(ap);
	n = snprintf(outbuf + outlen, sizeof(outbuf) - outlen, "c131.%s=%s\n",
	    name, tmp);
	if (n > 0)
		outlen += (size_t)n < sizeof(outbuf) - outlen ? (size_t)n :
		    sizeof(outbuf) - outlen - 1;
}

static char *read_file(const char *path)
{
	FILE *f = fopen(path, "r");
	long n;
	char *buf;
	if (!f)
		return NULL;
	fseek(f, 0, SEEK_END);
	n = ftell(f);
	fseek(f, 0, SEEK_SET);
	buf = malloc((size_t)n + 1);
	if (buf && fread(buf, 1, (size_t)n, f) != (size_t)n) {
		free(buf);
		buf = NULL;
	}
	if (buf)
		buf[n] = 0;
	fclose(f);
	return buf;
}

static int split_lines(char *buf, char **lines, int max)
{
	int n = 0;
	char *p = buf;
	while (p && *p && n < max) {
		char *nl = strchr(p, '\n');
		if (nl)
			*nl = 0;
		if (*p)
			lines[n++] = p;
		p = nl ? nl + 1 : NULL;
	}
	return n;
}

static int check_output(void)
{
	int diffs = 0, variants = 0, matched = 0;
	char *gbuf = read_file(golden_path);
	char *vbuf = variants_path ? read_file(variants_path) : NULL;
	static char *gold[1024];
	static char *got[1024];
	static char *var[256];
	int ng, no, nv, x, y;
	if (!gbuf) {
		printf("C131-CHECK FAIL cannot read golden %s\n", golden_path);
		return 1;
	}
	ng = split_lines(gbuf, gold, 1024);
	no = split_lines(outbuf, got, 1024);
	nv = vbuf ? split_lines(vbuf, var, 256) : 0;
	for (x = 0; x < ng; x++) {
		for (y = 0; y < no; y++) {
			if (gold[x] && got[y] && strcmp(gold[x], got[y]) == 0) {
				gold[x] = got[y] = NULL;
				matched++;
				break;
			}
		}
	}
	for (y = 0; y < no; y++) {
		int isv = 0, k, len;
		char *eq;
		if (!got[y])
			continue;
		for (k = 0; k < nv; k++) {
			if (var[k][0] != '#' && strcmp(var[k], got[y]) == 0) {
				isv = 1;
				break;
			}
		}
		if (!isv) {
			printf("C131-DIFF extra=%s\n", got[y]);
			diffs++;
			continue;
		}
		eq = strchr(got[y], '=');
		len = eq ? (int)(eq - got[y]) : (int)strlen(got[y]);
		for (x = 0; x < ng; x++) {
			if (gold[x] && strncmp(gold[x], got[y], (size_t)len) == 0 &&
			    gold[x][len] == '=')
				gold[x] = NULL;
		}
		printf("C131-VARIANT %s\n", got[y]);
		variants++;
	}
	for (x = 0; x < ng; x++) {
		if (gold[x]) {
			printf("C131-DIFF missing=%s\n", gold[x]);
			diffs++;
		}
	}
	if (diffs) {
		printf("C131-CHECK FAIL n=%d matched=%d diffs=%d variants=%d\n",
		    ng, matched, diffs, variants);
		return 1;
	}
	printf("C131-CHECK PASS n=%d matched=%d variants=%d\n",
	    ng, matched, variants);
	return 0;
}

static int64_t now_ms(void)
{
	struct timespec ts;
	clock_gettime(CLOCK_MONOTONIC, &ts);
	return (int64_t)ts.tv_sec * 1000 + ts.tv_nsec / 1000000;
}

static int fd_drain(int fd, int want, int ms, uint32_t *vals, int max)
{
	int n = 0;
	int64_t deadline = now_ms() + ms;
	for (;;) {
		int64_t left = deadline - now_ms();
		struct pollfd p = { .fd = fd, .events = POLLIN };
		if (left <= 0 || (want >= 0 && n >= want))
			break;
		if (poll(&p, 1, (int)left) <= 0)
			break;
		uint32_t v = 0;
		ssize_t r = read(fd, &v, sizeof(v));
		if (r != (ssize_t)sizeof(v))
			break;
		if (n < max)
			vals[n] = ntohl(v);
		n++;
	}
	return n;
}

static int port_drain(mach_port_t port, int want, int ms, mach_msg_id_t *ids,
    int max)
{
	int n = 0;
	int64_t deadline = now_ms() + ms;
	for (;;) {
		int64_t left = deadline - now_ms();
		char buf[256];
		mach_msg_header_t *h = (void *)buf;
		if (left <= 0 || (want >= 0 && n >= want))
			break;
		h->msgh_size = sizeof(buf);
		kern_return_t kr = mach_msg(h, MACH_RCV_MSG | MACH_RCV_TIMEOUT,
		    0, sizeof(buf), port, (mach_msg_timeout_t)left,
		    MACH_PORT_NULL);
		if (kr != MACH_MSG_SUCCESS)
			break;
		if (n < max)
			ids[n] = h->msgh_id;
		n++;
	}
	return n;
}

static volatile sig_atomic_t sigcount;
static void sighandler(int s) { (void)s; sigcount++; }

static int check_wait(int token, int ms)
{
	int64_t deadline = now_ms() + ms;
	int c = -7;
	while (now_ms() < deadline) {
		c = -7;
		if (notify_check(token, &c) != 0)
			return -1;
		if (c == 1)
			return 1;
		usleep(10000);
	}
	return c;
}

static void child_result(int fd, const char *fmt, ...)
{
	char tmp[512];
	va_list ap;
	va_start(ap, fmt);
	vsnprintf(tmp, sizeof(tmp), fmt, ap);
	va_end(ap);
	(void)!write(fd, tmp, strlen(tmp));
}

static void spawn_child(const char *self, const char *name, const char *mode,
    char *out, size_t outn)
{
	static int seq;
	char path[128];
	pid_t pid;
	int rc, ws = 0;
	out[0] = 0;
	snprintf(path, sizeof(path), "/tmp/c131-spawn-%d-%d.txt", getpid(), seq++);
	unlink(path);
	char *argv[] = { (char *)self, "--child", (char *)name, (char *)mode, path,
	    NULL };
	rc = posix_spawn(&pid, self, NULL, NULL, argv, environ);
	if (rc != 0) {
		snprintf(out, outn, "spawnfail=%d", rc);
		return;
	}
	waitpid(pid, &ws, 0);
	FILE *f = fopen(path, "r");
	if (f == NULL) {
		snprintf(out, outn, "noresult");
		return;
	}
	size_t n = fread(out, 1, outn - 1, f);
	fclose(f);
	out[n] = 0;
	for (char *q = out; *q; q++)
		if (*q == '\n')
			*q = ' ';
	unlink(path);
}

static void namesetup(char *buf, size_t n, const char *suffix)
{
	snprintf(buf, n, "com.apple.c131.%d.%s", getpid(), suffix);
}

/* ---- type matrix: same sequence on a self name and a daemon name ---- */
static dispatch_queue_t mq;
static volatile int mhits;

static void type_matrix(const char *tag, const char *name)
{
	int t;
	char tn[64];
	uint32_t st, v;
	uint64_t sv;

	mhits = 0;
	tn[0] = 0;
#define TM(typ, reg_expr) do { \
	v = 0; st = (reg_expr); \
	line(tn, "reg st=%u tokpos=%d", st, t > 0); \
	sv = 111; st = notify_get_state(t, &sv); \
	line(tn, "get0 st=%u val=%llu", st, (unsigned long long)sv); \
	st = notify_set_state(t, 1234); \
	line(tn, "set st=%u", st); \
	sv = 222; st = notify_get_state(t, &sv); \
	line(tn, "get1 st=%u val=%llu", st, (unsigned long long)sv); \
	v = 333; st = notify_peek(t, &v); \
	line(tn, "peek st=%u val=%u", st, v); \
	int ck = -7; st = notify_check(t, &ck); \
	line(tn, "check st=%u ck=%d", st, ck); \
	st = notify_suspend(t); \
	line(tn, "susp st=%u", st); \
	st = notify_resume(t); \
	line(tn, "res st=%u", st); \
	st = notify_cancel(t); \
	line(tn, "cancel st=%u", st); \
	ck = -7; st = notify_check(t, &ck); \
	line(tn, "checkX st=%u ck=%d valid=%d", st, ck, notify_is_valid_token(t)); \
} while (0)

	snprintf(tn, sizeof(tn), "%s.chk", tag);
	TM(tn, notify_register_check(name, &t));
	snprintf(tn, sizeof(tn), "%s.pln", tag);
	TM(tn, notify_register_plain(name, &t));
	snprintf(tn, sizeof(tn), "%s.sig", tag);
	signal(SIGUSR2, sighandler);
	TM(tn, notify_register_signal(name, SIGUSR2, &t));
	snprintf(tn, sizeof(tn), "%s.fd", tag);
	{ int fd = -1; TM(tn, notify_register_file_descriptor(name, &fd, 0, &t)); }
	snprintf(tn, sizeof(tn), "%s.port", tag);
	{ mach_port_t p = MACH_PORT_NULL; TM(tn, notify_register_mach_port(name, &p, 0, &t));
	  if (p != MACH_PORT_NULL) mach_port_deallocate(mach_task_self(), p); }
	snprintf(tn, sizeof(tn), "%s.disp", tag);
	TM(tn, notify_register_dispatch(name, &t, mq, ^(int x) { (void)x; mhits++; }));
#undef TM
}

/* ---- delivery through the daemon ---- */
static void delivery_section(const char *self)
{
	char nm[128];
	uint32_t st, vals[16];
	mach_msg_id_t ids[16];

	namesetup(nm, sizeof(nm), "dfd");
	{
		int fd = -1, t = -1;
		st = notify_register_file_descriptor(nm, &fd, 0, &t);
		line("fd.reg", "st=%u fdpos=%d", st, fd >= 0);
		struct stat sb;
		line("fd.fstat", "st=%d isfifo=%d", fstat(fd, &sb), S_ISFIFO(sb.st_mode));
		notify_post(nm);
		notify_post(nm);
		notify_post(nm);
		int n = fd_drain(fd, 3, 500, vals, 16);
		line("fd.n3", "n=%d vtok=%d vtok2=%d", n, n > 0 && vals[0] == (uint32_t)t,
		    n > 1 && vals[1] == (uint32_t)t);
		notify_post(nm);
		n = fd_drain(fd, 1, 500, vals, 16);
		line("fd.n1", "n=%d vtok=%d", n, n > 0 && vals[0] == (uint32_t)t);
		notify_cancel(t);
	}

	namesetup(nm, sizeof(nm), "dport");
	{
		mach_port_t p = MACH_PORT_NULL;
		int t = -1;
		st = notify_register_mach_port(nm, &p, 0, &t);
		line("port.reg", "st=%u portpos=%d", st, p != MACH_PORT_NULL);
		mach_port_type_t ptype = 0;
		line("port.type", "st=%d recv=%d", mach_port_type(mach_task_self(), p, &ptype),
		    (ptype & MACH_PORT_TYPE_RECEIVE) != 0);
		notify_post(nm);
		notify_post(nm);
		int n = port_drain(p, 2, 500, ids, 16);
		line("port.n2", "n=%d idmatch=%d", n, n > 0 && ids[0] == (mach_msg_id_t)t);
		notify_cancel(t);
		mach_port_deallocate(mach_task_self(), p);
	}

	namesetup(nm, sizeof(nm), "dsig");
	{
		int t = -1;
		signal(SIGUSR1, sighandler);
		sigcount = 0;
		st = notify_register_signal(nm, SIGUSR1, &t);
		line("sig.reg", "st=%u", st);
		notify_post(nm);
		for (int i = 0; i < 50 && sigcount == 0; i++)
			usleep(10000);
		line("sig.got", "n=%d", (int)sigcount);
		notify_cancel(t);
	}

	/* suspend coalescing on an fd token */
	namesetup(nm, sizeof(nm), "dsusp");
	{
		int fd = -1, t = -1;
		st = notify_register_file_descriptor(nm, &fd, 0, &t);
		line("susp.reg", "st=%u", st);
		line("susp.s1", "%u", notify_suspend(t));
		notify_post(nm);
		notify_post(nm);
		int n0 = fd_drain(fd, 0, 150, vals, 16);
		line("susp.while", "n=%d", n0);
		line("susp.r1", "%u", notify_resume(t));
		int n1 = fd_drain(fd, 1, 500, vals, 16);
		line("susp.after1", "n=%d", n1 > 0);
		notify_post(nm);
		int n2 = fd_drain(fd, 1, 500, vals, 16);
		line("susp.after2", "n=%d", n2 > 0);
		notify_cancel(t);
	}

	/* post from a child process reaches the parent's token */
	namesetup(nm, sizeof(nm), "dchild");
	{
		int fd = -1, t = -1;
		char res[128];
		st = notify_register_file_descriptor(nm, &fd, 0, &t);
		spawn_child(self, nm, "post", res, sizeof(res));
		int n = fd_drain(fd, 1, 500, vals, 16);
		line("childpost", "child=%s n=%d vtok=%d", res, n,
		    n > 0 && vals[0] == (uint32_t)t);
		notify_cancel(t);
	}
}

/* ---- cross-process state sharing ---- */
static void xproc_section(const char *self)
{
	char nm[128];
	int t = -1;
	uint32_t st;
	uint64_t sv;

	namesetup(nm, sizeof(nm), "xstate");
	st = notify_register_check(nm, &t);
	line("xp.reg", "st=%u tokpos=%d", st, t > 0);
	int ck = -7;
	st = notify_check(t, &ck);
	line("xp.first", "st=%u ck=%d", st, ck);

	{
		char rb[256];
		spawn_child(self, nm, "state", rb, sizeof(rb));
		line("xp.child", "%s", rb);
	}
	sv = 0;
	st = notify_get_state(t, &sv);
	line("xp.parent_get", "st=%u val=%llu", st, (unsigned long long)sv);
	line("xp.parent_check", "ck=%d", check_wait(t, 500));
	notify_cancel(t);

	/* state after every client of the name is gone */
	{
		int t2 = -1;
		uint64_t sv2 = 55;
		st = notify_register_check(nm, &t2);
		uint32_t gs = notify_get_state(t2, &sv2);
		line("xp.reget", "reg=%u get=%u val=%llu", st, gs,
		    (unsigned long long)sv2);
		notify_cancel(t2);
	}
}

/* ---- several tokens for one name ---- */
static void multi_section(void)
{
	char nm[128];
	int t1 = -1, t2 = -1;
	uint32_t st;
	uint64_t sv;

	namesetup(nm, sizeof(nm), "multi");
	st = notify_register_check(nm, &t1);
	int c1 = -7;
	notify_check(t1, &c1);
	st = notify_register_check(nm, &t2);
	int c2 = -7;
	notify_check(t2, &c2);
	line("multi.reg", "st=%u t1valid=%d t2valid=%d", st, notify_is_valid_token(t1),
	    notify_is_valid_token(t2));
	line("multi.set1", "%u", notify_set_state(t1, 4242));
	sv = 0;
	st = notify_get_state(t2, &sv);
	line("multi.get2", "st=%u val=%llu", st, (unsigned long long)sv);
	line("multi.cancel1", "%u", notify_cancel(t1));
	c2 = -7;
	st = notify_check(t2, &c2);
	line("multi.t2after", "st=%u ck=%d valid=%d", st, c2, notify_is_valid_token(t2));
	notify_post(nm);
	line("multi.t2post", "ck=%d", check_wait(t2, 500));
	notify_cancel(t2);
}

/* ---- fork survival ---- */
static void fork_section(void)
{
	char nm[128];
	int t = -1, rp[2];
	uint32_t st;
	uint64_t sv = 0;

	namesetup(nm, sizeof(nm), "fork");
	st = notify_register_check(nm, &t);
	notify_set_state(t, 99);
	line("fork.reg", "st=%u tokpos=%d", st, t > 0);
	if (pipe(rp) == 0) {
		pid_t pid = fork();
		if (pid == 0) {
			close(rp[0]);
			int ck = -7;
			uint32_t cs = notify_check(t, &ck);
			uint64_t cv = 0;
			uint32_t gs = notify_get_state(t, &cv);
			child_result(rp[1], "chk=%u/%d get=%u/%llu valid=%d\n", cs, ck, gs,
			    (unsigned long long)cv, notify_is_valid_token(t));
			uint32_t cc = notify_cancel(t);
			child_result(rp[1], "cancel=%u valid=%d\n", cc, notify_is_valid_token(t));
			close(rp[1]);
			_exit(0);
		}
		close(rp[1]);
		int wst = 0;
		char rb[512];
		ssize_t rn = read(rp[0], rb, sizeof(rb) - 1);
		close(rp[0]);
		waitpid(pid, &wst, 0);
		rb[rn > 0 ? rn : 0] = 0;
		line("fork.child", "exit=%d %s", WIFEXITED(wst) ? WEXITSTATUS(wst) : -1, rb);
	}
	int ck = -7;
	st = notify_check(t, &ck);
	line("fork.parent", "st=%u ck=%d valid=%d", st, ck, notify_is_valid_token(t));
	st = notify_get_state(t, &sv);
	line("fork.parent_get", "st=%u val=%llu", st, (unsigned long long)sv);
	notify_cancel(t);
}

/* ---- suspend_pid / resume_pid ---- */
static void susp_pid_section(void)
{
	char nm[128];
	int fd = -1, t = -1;
	uint32_t vals[8];

	namesetup(nm, sizeof(nm), "spid");
	uint32_t st = notify_register_file_descriptor(nm, &fd, 0, &t);
	line("spid.reg", "st=%u", st);
	line("spid.susp", "%u", notify_suspend_pid(getpid()));
	notify_post(nm);
	int n0 = fd_drain(fd, 0, 150, vals, 8);
	line("spid.while", "n=%d", n0);
	line("spid.res", "%u", notify_resume_pid(getpid()));
	int n1 = fd_drain(fd, -1, 300, vals, 8);
	line("spid.after", "n=%d", n1);
	notify_cancel(t);
}

int main(int argc, char **argv)
{
	if (argc >= 5 && strcmp(argv[1], "--child") == 0) {
		const char *nm = argv[2];
		FILE *cf = fopen(argv[4], "w");
		int t = -1;
		uint64_t v = 0;
		uint32_t s;
		if (cf == NULL)
			return 1;
		if (strcmp(argv[3], "state") == 0) {
			s = notify_register_check(nm, &t);
			uint32_t g0 = notify_get_state(t, &v);
			fprintf(cf, "reg=%u get0=%u val=%llu", s, g0,
			    (unsigned long long)v);
			s = notify_set_state(t, 777);
			fprintf(cf, " set=%u", s);
			s = notify_post(nm);
			fprintf(cf, " post=%u", s);
			notify_cancel(t);
		} else if (strcmp(argv[3], "post") == 0) {
			s = notify_post(nm);
			fprintf(cf, "post=%u", s);
		}
		fclose(cf);
		return 0;
	}
	int check_mode = 0;
	for (int i = 1; i < argc; i++) {
		if (strcmp(argv[i], "--check") == 0)
			check_mode = 1;
		else if (check_mode && golden_path == NULL)
			golden_path = argv[i];
		else if (check_mode)
			variants_path = argv[i];
	}
	mq = dispatch_queue_create("c131.mq", DISPATCH_QUEUE_SERIAL);

	fork_section();
	xproc_section(argv[0]);
	delivery_section(argv[0]);

	type_matrix("self.m", "self.c131.m");
	line("self.end", "1");

	char base[128];
	snprintf(base, sizeof(base), "com.apple.c131.%d", getpid());
	type_matrix("dmn.m", base);
	multi_section();
	susp_pid_section();
	line("end", "1");
	fputs(outbuf, stdout);
	return check_mode ? check_output() : 0;
}
