/* SPDX-License-Identifier: MPL-2.0
 * C68 differential probe: libsystem_sandbox + libquarantine residual
 * semantics (C60 INFO_NEEDED shapes resolved by host probes). One
 * deterministic line per check; --check golden [variants] multiset-
 * compares. FREEDOM/host-crash divergences live in variants, never golden.
 */
#include <dlfcn.h>
#include <errno.h>
#include <fcntl.h>
#include <stdarg.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <sys/types.h>
#include <sys/wait.h>
#include <sys/xattr.h>
#include <unistd.h>
#include <mach/mach.h>

static char outbuf[1048576];
static size_t outlen;
static int check_mode;
static const char *golden_path, *variants_path;

static void emit(const char *fmt, ...)
{
	va_list ap;
	int n;
	va_start(ap, fmt);
	n = vsnprintf(outbuf + outlen, sizeof(outbuf) - outlen, fmt, ap);
	va_end(ap);
	if (n > 0)
		outlen += (size_t)n < sizeof(outbuf) - outlen ? (size_t)n :
		    sizeof(outbuf) - outlen - 1;
}

static void line(const char *name, const char *fmt, ...)
{
	char tmp[4096];
	va_list ap;
	va_start(ap, fmt);
	vsnprintf(tmp, sizeof(tmp), fmt, ap);
	va_end(ap);
	emit("c68.%s=%s\n", name, tmp);
}

static void *SB, *QT;
#define SYM(h, n) dlsym(h, n)
static int pclass(const void *p) { return p == NULL ? 0 : p == (const void *)-1 ? -1 : 1; }

static audit_token_t zerotok(void) { audit_token_t t; memset(&t, 0, sizeof t); return t; }
static audit_token_t ptok(void)
{
	audit_token_t t = zerotok();
	t.val[5] = (unsigned)getpid();
	t.val[1] = t.val[3] = (unsigned)getuid();
	t.val[2] = t.val[4] = (unsigned)getgid();
	return t;
}
static audit_token_t dtok(void) { audit_token_t t = ptok(); t.val[5] = 999999; return t; }

static void escn(char *dst, size_t cap, const char *s)
{
	size_t o = 0;
	if (!s) { snprintf(dst, cap, "(null)"); return; }
	for (const char *p = s; *p && o + 5 < cap; p++) {
		unsigned char c = (unsigned char)*p;
		if (c == '\n') { dst[o++] = '|'; dst[o++] = 'N'; dst[o++] = 'L'; dst[o++] = '|'; }
		else if (c == '\t') { memcpy(dst + o, "|TAB|", 5); o += 5; }
		else if (c >= 32 && c < 127) dst[o++] = (char)c;
		else o += (size_t)snprintf(dst + o, cap - o, "\\x%02x", c);
	}
	dst[o] = '\0';
}

/* ---- run fn in a forked child, appending its lines via pipe ---- */
static void child_section(void (*fn)(void))
{
	int pfd[2];
	pid_t pid;
	size_t start = outlen;
	if (pipe(pfd) != 0) { fn(); return; }
	pid = fork();
	if (pid == 0) {
		close(pfd[0]);
		fn();
		if (write(pfd[1], outbuf + start, outlen - start) < 0)
			_exit(2);
		_exit(0);
	}
	close(pfd[1]);
	{
		ssize_t r;
		while ((r = read(pfd[0], outbuf + outlen, sizeof(outbuf) - 1 - outlen)) > 0)
			outlen += (size_t)r;
		close(pfd[0]);
		waitpid(pid, NULL, 0);
	}
}

/* ---- sandbox_init profiles ---- */
static int saved_stderr = -1;
static void stderr_off(void)
{
	int devnull = open("/dev/null", O_WRONLY);
	saved_stderr = dup(2);
	if (devnull >= 0) { dup2(devnull, 2); close(devnull); }
}
static void stderr_on(void)
{
	if (saved_stderr >= 0) { dup2(saved_stderr, 2); close(saved_stderr); saved_stderr = -1; }
}

static void init_case(const char *name, const char *prof, uint64_t flags)
{
	char *err = (char *)1;
	char ebuf[8192];
	int r = ((int (*)(const char *, uint64_t, char **))SYM(SB, "sandbox_init"))(prof, flags, &err);
	int cls = pclass(err);
	if (err && cls == 1)
		escn(ebuf, sizeof(ebuf), err);
	else
		snprintf(ebuf, sizeof(ebuf), "(%ld)", (long)cls);
	line(name, "r=%d errclass=%d err=%s", r, cls, ebuf);
	if (err && cls == 1)
		((void (*)(char *))SYM(SB, "sandbox_free_error"))(err);
}

/* Each init case runs in a forked child: a successful host sandbox_init
 * sandboxes the calling process, which would poison later checks. */
static const char *g_init_prof, *g_init_name;
static uint64_t g_init_flags;
static void init_one(void)
{
	stderr_off();
	if (g_init_prof)
		init_case(g_init_name, g_init_prof, g_init_flags);
	else {
		char *err = (char *)1;
		char ebuf[1024];
		int r = ((int (*)(const char *, uint64_t, char **))SYM(SB, "sandbox_init"))(NULL, 0, &err);
		int cls = err == (char *)1 ? 99 : pclass(err);
		if (cls == 1)
			escn(ebuf, sizeof(ebuf), err);
		else
			snprintf(ebuf, sizeof(ebuf), "(%d)", cls);
		line("init.nullprof", "r=%d errclass=%d err=%s", r, cls, ebuf);
	}
	stderr_on();
}

struct initdef { const char *name, *prof; uint64_t flags; };
static void sb_init(void)
{
	static const struct initdef cs[] = {
		{ "init.v1", "(version 1)", 0 },
		{ "init.v1allow", "(version 1)(allow default)", 0 },
		{ "init.v2allow", "(version 2)(allow default)", 0 },
		{ "init.leadingspace", " (version 1)(allow default)", 0 },
		{ "init.comment", "(version 1) ; comment", 0 },
		{ "init.extrarp", "(version 1))", 0 },
		{ "init.denyglob", "(version 1)(allow default)(deny file-write*)", 0 },
		{ "init.multiline", "(version 1)\n(allow default)", 0 },
		{ "init.garbage", "(version 1) garbage", 0 },
		{ "init.bogushead", "(version 1)(bogus-thing)", 0 },
		{ "init.bogusop", "(version 1)(allow bogus-verb)", 0 },
		{ "init.capital", "(Version 1)", 0 },
		{ "init.doublelp", "((version 1))", 0 },
		{ "init.empty", "", 0 },
		{ "init.noversion", "(allow default)", 0 },
		{ "init.extraatom", "(version 1)(allow default) extra", 0 },
		{ "init.versionx", "(version x)", 0 },
		{ "init.multibad", "(version 1)\ngarbage", 0 },
		{ "init.multibadop", "(version 1)\n(allow bogus-verb)", 0 },
		{ "init.named0", "no-internet", 0 },
		{ "init.namedok", "no-internet", 1 },
		{ "init.namedbogus", "bogus-name", 1 },
		{ "init.namednonet", "no-network", 1 },
		{ "init.namedempty", "", 1 },
		{ "init.nullprof", NULL, 0 },
	};
	for (unsigned i = 0; i < sizeof(cs) / sizeof(cs[0]); i++) {
		g_init_name = cs[i].name;
		g_init_prof = cs[i].prof;
		g_init_flags = cs[i].flags;
		child_section(init_one);
	}
}

/* ---- spawnattrs ---- */
static void sb_spawn(void)
{
	char *buf = calloc(1, 8192);
	void *ir = ((void *(*)(void *))SYM(SB, "sandbox_spawnattrs_init"))(buf);
	uint32_t hdr[4];
	char *o1 = (char *)1, *o2 = (char *)1;
	int g1, g2, r;
	memcpy(hdr, buf, 16);
	line("spawn.init", "eq=%d hdr=%u,%u,%u,%u", ir == buf, hdr[0], hdr[1], hdr[2], hdr[3]);
	g1 = ((int (*)(void *, char **))SYM(SB, "sandbox_spawnattrs_getprofilename"))(buf, &o1);
	line("spawn.freshprof", "r=%d len=%zu off=%ld", g1, o1 ? strlen(o1) : 0, o1 ? (long)(o1 - buf) : -1L);
	g2 = ((int (*)(void *, char **))SYM(SB, "sandbox_spawnattrs_getcontainer"))(buf, &o2);
	line("spawn.freshcont", "r=%d len=%zu off=%ld", g2, o2 ? strlen(o2) : 0, o2 ? (long)(o2 - buf) : -1L);
	r = ((int (*)(void *, const char *))SYM(SB, "sandbox_spawnattrs_setcontainer"))(buf, "com.example");
	line("spawn.setcont", "%d", r);
	o2 = NULL;
	g2 = ((int (*)(void *, char **))SYM(SB, "sandbox_spawnattrs_getcontainer"))(buf, &o2);
	line("spawn.getcont", "r=%d val=%s off=%ld", g2, o2 ? o2 : "(null)", o2 ? (long)(o2 - buf) : -1L);
	r = ((int (*)(void *, const char *))SYM(SB, "sandbox_spawnattrs_setprofilename"))(buf, "pure-computation");
	line("spawn.setprof", "%d", r);
	o1 = NULL;
	g1 = ((int (*)(void *, char **))SYM(SB, "sandbox_spawnattrs_getprofilename"))(buf, &o1);
	line("spawn.getprof", "r=%d val=%s off=%ld", g1, o1 ? o1 : "(null)", o1 ? (long)(o1 - buf) : -1L);
	free(buf);

	/* boundaries, fresh buffer per case */
	{
		struct { int which, len; const char *nm; } cs[] = {
			{0, 63, "spawn.prof63"}, {0, 64, "spawn.prof64"},
			{1, 1023, "spawn.cont1023"}, {1, 1024, "spawn.cont1024"},
		};
		for (int i = 0; i < 4; i++) {
			char *b = calloc(1, 8192);
			char *s = malloc(cs[i].len + 1);
			char *o = NULL;
			int rr, gg;
			memset(s, cs[i].which ? 'C' : 'P', cs[i].len);
			s[cs[i].len] = 0;
			((void *(*)(void *))SYM(SB, "sandbox_spawnattrs_init"))(b);
			rr = ((int (*)(void *, const char *))SYM(SB, cs[i].which ? "sandbox_spawnattrs_setcontainer" : "sandbox_spawnattrs_setprofilename"))(b, s);
			gg = ((int (*)(void *, char **))SYM(SB, cs[i].which ? "sandbox_spawnattrs_getcontainer" : "sandbox_spawnattrs_getprofilename"))(b, &o);
			line(cs[i].nm, "set=%d get=%d len=%zu off=%ld", rr, gg, o ? strlen(o) : 0, o ? (long)(o - b) : -1L);
			free(s); free(b);
		}
	}
	/* failed overlong set preserves previous value */
	{
		char *b = calloc(1, 8192);
		char big[100];
		char *o = NULL;
		int r1, r2, gg;
		memset(big, 'P', 99); big[99] = 0;
		((void *(*)(void *))SYM(SB, "sandbox_spawnattrs_init"))(b);
		r1 = ((int (*)(void *, const char *))SYM(SB, "sandbox_spawnattrs_setprofilename"))(b, "PROF");
		r2 = ((int (*)(void *, const char *))SYM(SB, "sandbox_spawnattrs_setprofilename"))(b, big);
		gg = ((int (*)(void *, char **))SYM(SB, "sandbox_spawnattrs_getprofilename"))(b, &o);
		line("spawn.overwrite_invalid", "r1=%d r2=%d get=%d val=%s len=%zu", r1, r2, gg, o ? o : "(null)", o ? strlen(o) : 0);
		((void *(*)(void *))SYM(SB, "sandbox_spawnattrs_init"))(b);
		o = (char *)1;
		gg = ((int (*)(void *, char **))SYM(SB, "sandbox_spawnattrs_getcontainer"))(b, &o);
		line("spawn.reinit", "get=%d len=%zu", gg, o ? strlen(o) : 0);
		free(b);
	}
}

/* ---- token / check shapes ---- */
static void sb_checks(void)
{
	audit_token_t zt = zerotok(), pt = ptok(), dt = dtok();
	int r;
	char *o;
	{
		const char *ops[] = { "file-read-data", "file-write-data" };
		int res[2] = { -77, -77 };
		errno = 0;
		r = ((int (*)(audit_token_t, const char *const *, unsigned, int *))SYM(SB, "sandbox_check_bulk"))(zt, ops, 2, res);
		line("bulk.count2", "r=%d res=%d,%d errno=%d", r, res[0], res[1], errno);
		errno = 0;
		r = ((int (*)(audit_token_t, const char *const *, unsigned, int *))SYM(SB, "sandbox_check_bulk"))(zt, NULL, 0, NULL);
		line("bulk.count0", "r=%d errno=%d", r, errno);
		errno = 0;
		r = ((int (*)(audit_token_t, const char *const *, unsigned, int *))SYM(SB, "sandbox_check_bulk"))(zt, ops, 1, NULL);
		line("bulk.nullres", "r=%d errno=%d", r, errno);
	}
	line("sigproc.zero", "%d", ((int (*)(audit_token_t, pid_t))SYM(SB, "sandbox_check_process_signal_target"))(zt, getpid()));
	line("sigproc.deadtarget", "%d", ((int (*)(audit_token_t, pid_t))SYM(SB, "sandbox_check_process_signal_target"))(zt, 999999));
	line("sigproc.deadtok", "%d", ((int (*)(audit_token_t, pid_t))SYM(SB, "sandbox_check_process_signal_target"))(dt, getpid()));
	line("sigself.pidtok", "%d", ((int (*)(pid_t, audit_token_t))SYM(SB, "sandbox_check_self_signal_target"))(getpid(), zt));
	o = (char *)1;
	r = ((int (*)(audit_token_t, pid_t, char **))SYM(SB, "sandbox_proc_getcontainer"))(pt, getpid(), &o);
	line("procgetcont", "r=%d untouched=%d", r, o == (char *)1);
	o = (char *)1;
	r = ((int (*)(audit_token_t, pid_t, char **))SYM(SB, "sandbox_proc_getprofilename"))(pt, getpid(), &o);
	line("procgetprof", "r=%d untouched=%d", r, o == (char *)1);
	o = (char *)1;
	r = ((int (*)(audit_token_t, char **))SYM(SB, "sandbox_get_container_expected"))(zt, &o);
	line("expect.zero", "r=%d class=%ld", r, (long)pclass(o));
	o = (char *)1;
	r = ((int (*)(audit_token_t, char **))SYM(SB, "sandbox_get_container_expected"))(pt, &o);
	line("expect.self", "r=%d class=%ld", r, (long)pclass(o));
	o = (char *)1;
	r = ((int (*)(audit_token_t, char **))SYM(SB, "sandbox_get_container_expected"))(dt, &o);
	line("expect.dead", "r=%d class=%ld", r, (long)pclass(o));
	r = ((int (*)(audit_token_t, char **))SYM(SB, "sandbox_get_container_expected"))(zt, NULL);
	line("expect.nullout", "r=%d", r);
	errno = 0;
	line("uniq.bogus", "v=%d errno=%d", ((int (*)(uint64_t, const char *, int, ...))SYM(SB, "sandbox_check_by_uniqueid"))(0, "bogus.op", 0), errno);
	errno = 0;
	line("uniq.known", "v=%d errno=%d", ((int (*)(uint64_t, const char *, int, ...))SYM(SB, "sandbox_check_by_uniqueid"))(0, "file-read-data", 0), errno);
	line("uniq.nullop", "%d", ((int (*)(uint64_t, const char *, int, ...))SYM(SB, "sandbox_check_by_uniqueid"))(0, NULL, 0));
	{
		const char *ps[] = { "/tmp", "/System", "/" };
		for (int i = 0; i < 3; i++) {
			char *go = (char *)1;
			int gr = ((int (*)(const char *, char **))SYM(SB, "gpu_bundle_find_trusted"))(ps[i], &go);
			line("gpu.path", "%s r=%d class=%ld", ps[i], gr, (long)pclass(go));
		}
		o = (char *)1;
		r = ((int (*)(const char *, char **))SYM(SB, "gpu_bundle_find_trusted"))(NULL, &o);
		line("gpu.nullpath", "r=%d untouched=%d", r, o == (char *)1);
		r = ((int (*)(const char *, char **))SYM(SB, "gpu_bundle_find_trusted"))("/tmp", NULL);
		line("gpu.nullout", "r=%d", r);
	}
	line("preflight.tmp", "%d", ((int (*)(const char *, int))SYM(SB, "rootless_preflight"))("/tmp", 0));
	line("preflight.system", "%d", ((int (*)(const char *, int))SYM(SB, "rootless_preflight"))("/System", 0));
	line("preflight.noexist", "%d", ((int (*)(const char *, int))SYM(SB, "rootless_preflight"))("/nonexistent-c68", 0));
	{
		const char *ns[] = { "com.example.msg", "", NULL };
		for (int i = 0; i < 3; i++) {
			void *mo = (void *)1;
			int mr = ((int (*)(const char *, void **))SYM(SB, "sandbox_message_filter_query"))(ns[i], &mo);
			line("msgq", "name=%s r=%d untouched=%d", ns[i] ? ns[i] : "(null)", mr, mo == (void *)1);
		}
		r = ((int (*)(const char *, void **))SYM(SB, "sandbox_message_filter_query"))("com.example.msg", NULL);
		line("msgq.nullout", "r=%d", r);
	}
	line("finder.flags0", "%d", ((int (*)(audit_token_t, const char *, uint64_t))SYM(SB, "sandbox_check_finder_automation_for_path"))(zt, "/tmp", 0));
	line("trust.zero", "%d", ((int (*)(audit_token_t))SYM(SB, "rootless_trusted_by_self_token"))(zt));
	line("trust.self", "%d", ((int (*)(audit_token_t))SYM(SB, "rootless_trusted_by_self_token"))(pt));
	line("verify.void", "%d", ((int (*)(void))SYM(SB, "rootless_verify_trusted_by_self_token"))());
	line("manifest.sip", "%ld", (long)pclass(((void *(*)(const char *))SYM(SB, "rootless_manifest_parse"))("/System/Library/SIP")));
	line("manifest.noexist", "%ld", (long)pclass(((void *(*)(const char *))SYM(SB, "rootless_manifest_parse"))("/nonexistent-c68")));
}

/* fork-isolated host-crash shapes: outcome normalized, divergences variant */
static void fork_outcome(void (*call)(void), const char *name)
{
	int pfd[2];
	pid_t pid;
	char buf[64];
	if (pipe(pfd) != 0) { line(name, "nopipe"); return; }
	pid = fork();
	if (pid == 0) {
		int dn = open("/dev/null", O_WRONLY);
		close(pfd[0]);
		if (dn >= 0) { dup2(dn, 2); close(dn); }
		call();
		dprintf(pfd[1], "ret\n");
		_exit(0);
	}
	close(pfd[1]);
	{
		ssize_t n = read(pfd[0], buf, sizeof(buf) - 1);
		int st = 0;
		waitpid(pid, &st, 0);
		close(pfd[0]);
		if (n > 0)
			line(name, "ret");
		else if (WIFSIGNALED(st))
			line(name, "signaled:%d", WTERMSIG(st));
		else
			line(name, "exit:%d", WIFEXITED(st) ? WEXITSTATUS(st) : -1);
	}
}

static audit_token_t g_zt;
static void call_finder1(void) { ((int (*)(audit_token_t, const char *, uint64_t))SYM(SB, "sandbox_check_finder_automation_for_path"))(g_zt, "/tmp", 1); }
static void call_preflight_null(void) { ((int (*)(const char *, int))SYM(SB, "rootless_preflight"))(NULL, 0); }
static void call_manifest_tmp(void) { ((void *(*)(const char *))SYM(SB, "rootless_manifest_parse"))("/tmp"); }
static void call_issue_fs(void) { ((void *(*)(const char *, const char *, uint64_t))SYM(SB, "sandbox_issue_fs_extension"))("com.apple.app-sandbox.read", "/tmp", 0); }
static void call_consume_fs(void)
{
	char *tok = ((char *(*)(const char *, const char *, uint64_t))SYM(SB, "sandbox_extension_issue_file"))("com.apple.app-sandbox.read", "/tmp", 0);
	((int (*)(const char *))SYM(SB, "sandbox_consume_fs_extension"))(tok);
}

static void sb_fork_cases(void)
{
	g_zt = zerotok();
	fork_outcome(call_finder1, "finder.flags1");
	fork_outcome(call_preflight_null, "preflight.null");
	fork_outcome(call_manifest_tmp, "manifest.tmp");
	fork_outcome(call_issue_fs, "issuefs");
	fork_outcome(call_consume_fs, "consume_fs");
}

/* ---- quarantine ---- */
typedef struct _qtn_file *qtn_file_t;
typedef struct _qtn_proc *qtn_proc_t;
#define QF(name) ((void *)SYM(QT, "_qtn_file_" name))
#define QP(name) ((void *)SYM(QT, "_qtn_proc_" name))
typedef void *(*allocfn)(void);

static void qf_fresh(qtn_file_t q)
{
	((void (*)(void *))QF("init"))(q);
}
static void qf_set(qtn_file_t q, uint32_t fl, const char *id, int64_t ts, const void *md, size_t mdn)
{
	((void (*)(void *, uint32_t))QF("set_flags"))(q, fl);
	if (id)
		((int (*)(void *, const char *))QF("set_identifier"))(q, id);
	((void (*)(void *, time_t))QF("set_timestamp"))(q, (time_t)ts);
	if (md)
		((int (*)(void *, const void *, size_t))QF("set_metadata"))(q, md, mdn);
}
static void md_hex(char *dst, size_t cap, const void *md, size_t n)
{
	size_t o = 0;
	const unsigned char *b = md;
	for (size_t i = 0; i < n && o + 3 < cap; i++)
		o += (size_t)snprintf(dst + o, cap - o, "%02x", b[i]);
	dst[o] = '\0';
}

static void qt_ids(void)
{
	qtn_file_t q = ((allocfn)QF("alloc"))();
	int (*setid)(void *, const char *) = (int (*)(void *, const char *))QF("set_identifier");
	const char *(*getid)(void *) = (const char *(*)(void *))QF("get_identifier");
	char big[301];
	int r;
	qf_fresh(q);
	memset(big, 'a', 300); big[300] = 0;
	r = setid(q, "com.example.app");
	line("qid.set1", "r=%d id=%s", r, getid(q));
	r = setid(q, big);
	line("qid.set300", "r=%d len=%zu", r, strlen(getid(q)));
	r = setid(q, big + 45);
	line("qid.set255", "r=%d len=%zu", r, strlen(getid(q)));
	r = setid(q, big + 44);
	line("qid.set256", "r=%d len=%zu", r, strlen(getid(q)));
	r = setid(q, "z");
	line("qid.setz", "r=%d id=%s", r, getid(q));
	((void (*)(void *))QF("free"))(q);

	{
		qtn_proc_t p = ((allocfn)QP("alloc"))();
		int (*pset)(void *, const char *) = (int (*)(void *, const char *))QP("set_identifier");
		const char *(*pget)(void *) = (const char *(*)(void *))QP("get_identifier");
		((void (*)(void *))QP("init"))(p);
		r = pset(p, "com.example");
		line("qpid.set1", "r=%d id=%s", r, pget(p));
		r = pset(p, big);
		line("qpid.set300", "r=%d len=%zu", r, strlen(pget(p)));
		((void (*)(void *))QP("free"))(p);
	}
}

static void qt_todata(void)
{
	struct { const char *id; const char *nm; } cs[] = {
		{ "plainid", "todata.plain" }, { "hello;id", "todata.semi" }, { NULL, "todata.nullid" },
	};
	for (int i = 0; i < 3; i++) {
		qtn_file_t q = ((allocfn)QF("alloc"))();
		char buf[256];
		size_t len = sizeof(buf);
		int r;
		qf_fresh(q);
		qf_set(q, 0x41, cs[i].id, 777, "AB", 2);
		r = ((int (*)(void *, void *, size_t *))QF("to_data"))(q, buf, &len);
		line(cs[i].nm, "r=%d data=%.*s", r, (int)len - 1, buf);
		((void (*)(void *))QF("free"))(q);
	}
}

static void qt_apply_matrix(void)
{
	struct { uint32_t fl; const char *id; int64_t ts; const char *md; const char *nm; } cs[] = {
		{ 0, NULL, 0, NULL, "apply.zero" },
		{ 1, "myid", 111, "m", "apply.dl" },
		{ 0x41, "hello;id", 1234567890, "m;\x01z", "apply.approved" },
		{ 2, NULL, 0, NULL, "apply.sandboxflag" },
	};
	for (int i = 0; i < 4; i++) {
		char path[64];
		char raw[512] = "";
		char mdh[128];
		qtn_file_t q = ((allocfn)QF("alloc"))();
		qtn_file_t q2 = ((allocfn)QF("alloc"))();
		int fd, r, rr;
		ssize_t n;
		snprintf(path, sizeof(path), "/tmp/c68m%d.bin", i);
		unlink(path);
		fd = open(path, O_CREAT | O_RDWR, 0644);
		if (fd >= 0) close(fd);
		qf_fresh(q);
		qf_set(q, cs[i].fl, cs[i].id, cs[i].ts, cs[i].md, cs[i].md ? strlen(cs[i].md) : 0);
		r = ((int (*)(void *, const char *))QF("apply_to_path"))(q, path);
		n = getxattr(path, "com.apple.quarantine", raw, sizeof(raw) - 1, 0, 0);
		if (n > 0) raw[n] = '\0'; else raw[0] = '\0';
		qf_fresh(q2);
		rr = ((int (*)(void *, const char *))QF("init_with_path"))(q2, path);
		md_hex(mdh, sizeof(mdh), ((const void *(*)(void *))QF("get_metadata"))(q2),
		    ((size_t (*)(void *))QF("get_metadata_size"))(q2));
		line(cs[i].nm, "apply=%d raw=%s readback=%d flags=%04x ts=%lld id=%s mdsz=%zu mdhex=%s",
		    r, raw, rr,
		    ((uint32_t (*)(void *))QF("get_flags"))(q2),
		    (long long)((time_t (*)(void *))QF("get_timestamp"))(q2),
		    ((const char *(*)(void *))QF("get_identifier"))(q2),
		    ((size_t (*)(void *))QF("get_metadata_size"))(q2), mdh);
		((void (*)(void *))QF("free"))(q);
		((void (*)(void *))QF("free"))(q2);
		unlink(path);
	}
	{
		qtn_file_t q = ((allocfn)QF("alloc"))();
		qf_fresh(q);
		line("noxattr", "r=%d", ((int (*)(void *, const char *))QF("init_with_path"))(q, "/tmp/c68-noxattr-none"));
		((void (*)(void *))QF("free"))(q);
	}
}

static void proc_apply_mode(int mode, const char *prefix)
{
	qtn_proc_t q = ((allocfn)QP("alloc"))();
	qtn_proc_t q2 = ((allocfn)QP("alloc"))();
	int r, rs;
	char buf[256], buf2[256];
	size_t len = sizeof(buf), len2 = sizeof(buf2);
	int rt, rt2;
	const char *pat;
	((void (*)(void *))QP("init"))(q);
	if (mode == 2) {
		((void (*)(void *, uint32_t))QP("set_flags"))(q, 0x81);
		((int (*)(void *, const char *))QP("set_identifier"))(q, "pid1");
		((int (*)(void *, const char *))QP("set_path_exclusion_pattern"))(q, "/tmp/pat");
		((int (*)(void *, const void *, size_t))QP("set_metadata"))(q, "MD", 2);
		((int (*)(void *, const void *, size_t))QP("set_tracking_data"))(q, "TR", 2);
	} else if (mode == 8) {
		((void (*)(void *, uint32_t))QP("set_flags"))(q, 0x41);
		((int (*)(void *, const char *))QP("set_identifier"))(q, "pid2");
	} else if (mode == 5) {
		((int (*)(void *, const void *, size_t))QP("set_tracking_data"))(q, "TR", 2);
	} else {
		((int (*)(void *, const char *))QP("set_identifier"))(q, "pid1");
	}
	r = ((int (*)(void *))QP("apply_to_self"))(q);
	((void (*)(void *))QP("init"))(q2);
	rs = ((int (*)(void *))QP("init_with_self"))(q2);
	pat = ((const char *(*)(void *))QP("get_path_exclusion_pattern"))(q2);
	line(prefix, "apply=%d self=%d flags=%04x id=%s pat=%s mdsz=%zu trsz=%zu",
	    r, rs,
	    ((uint32_t (*)(void *))QP("get_flags"))(q2),
	    ((const char *(*)(void *))QP("get_identifier"))(q2),
	    pat ? pat : "(null)",
	    ((size_t (*)(void *))QP("get_metadata_size"))(q2),
	    ((size_t (*)(void *))QP("get_tracking_size"))(q2));
	rt = ((int (*)(void *, void *, size_t *))QP("to_data"))(q2, buf, &len);
	line("procapply.selftodata", "%s r=%d data=%.*s", prefix, rt, (int)len - 1, buf);
	rt2 = ((int (*)(void *, void *, size_t *))QP("to_data"))(q, buf2, &len2);
	line("procapply.objtodata", "%s r=%d data=%.*s", prefix, rt2, (int)len2 - 1, buf2);
	((void (*)(void *))QP("free"))(q);
	((void (*)(void *))QP("free"))(q2);
}

static void proc_mode1(void) { proc_apply_mode(1, "procapply.idonly"); }
static void proc_mode2(void) { proc_apply_mode(2, "procapply.full"); }
static void proc_mode8(void) { proc_apply_mode(8, "procapply.flags41"); }
static void proc_mode5(void) { proc_apply_mode(5, "procapply.trackonly"); }

static void qt_proc(void)
{
	{
		qtn_proc_t q = ((allocfn)QP("alloc"))();
		int r;
		((void (*)(void *))QP("init"))(q);
		r = ((int (*)(void *))QP("init_with_self"))(q);
		line("procself.fresh", "r=%d flags=%04x", r,
		    ((uint32_t (*)(void *))QP("get_flags"))(q));
		((void (*)(void *))QP("free"))(q);
	}
	child_section(proc_mode1);
	child_section(proc_mode2);
	child_section(proc_mode8);
	child_section(proc_mode5);
	{
		const char *datas[] = { "q/0081;id1;pat1", "q/0001;id2;", "q/0041;;pat3" };
		for (int i = 0; i < 3; i++) {
			qtn_proc_t q = ((allocfn)QP("alloc"))();
			int r;
			const char *pat;
			((void (*)(void *))QP("init"))(q);
			r = ((int (*)(void *, const void *, size_t))QP("init_with_data"))(q, datas[i], strlen(datas[i]));
			pat = ((const char *(*)(void *))QP("get_path_exclusion_pattern"))(q);
			line("procparse", "i=%d r=%d flags=%04x id=%s pat=%s", i, r,
			    ((uint32_t (*)(void *))QP("get_flags"))(q),
			    ((const char *(*)(void *))QP("get_identifier"))(q),
			    pat ? pat : "(null)");
			((void (*)(void *))QP("free"))(q);
		}
	}
}

static void qt_mount_disk(void)
{
	struct { const char *path; const char *nm; } dc[] = {
		{ "/", "diskinfo.slash" }, { "/tmp", "diskinfo.tmp" },
		{ "/nonexistent-c68", "diskinfo.noexist" },
	};
	int fd = open("/tmp/c68regfile", O_CREAT | O_RDWR, 0644);
	if (fd >= 0) close(fd);
	for (int i = 0; i < 3; i++) {
		qtn_file_t q = ((allocfn)QF("alloc"))();
		int r;
		qf_fresh(q);
		r = ((int (*)(void *, const char *))QF("init_with_disk_image_backing_store"))(q, dc[i].path);
		line(dc[i].nm, "r=%d flags=%04x id=%s ts=%lld mdsz=%zu", r,
		    ((uint32_t (*)(void *))QF("get_flags"))(q),
		    ((const char *(*)(void *))QF("get_identifier"))(q),
		    (long long)((time_t (*)(void *))QF("get_timestamp"))(q),
		    ((size_t (*)(void *))QF("get_metadata_size"))(q));
		((void (*)(void *))QF("free"))(q);
	}
	{
		qtn_file_t q = ((allocfn)QF("alloc"))();
		int r;
		qf_fresh(q);
		r = ((int (*)(void *, const char *))QF("init_with_disk_image_backing_store"))(q, "/tmp/c68regfile");
		line("diskinfo.regfile", "r=%d flags=%04x", r, ((uint32_t (*)(void *))QF("get_flags"))(q));
		((void (*)(void *))QF("free"))(q);
	}
	unlink("/tmp/c68regfile");
	{
		struct { const char *path; const char *nm; } mc[] = {
			{ "/", "mountinit.slash" }, { "/tmp", "mountinit.tmp" },
			{ "/nonexistent-c68", "mountinit.noexist" },
		};
		for (int i = 0; i < 3; i++) {
			qtn_file_t q = ((allocfn)QF("alloc"))();
			int r;
			qf_fresh(q);
			r = ((int (*)(void *, const char *))QF("init_with_mount_point"))(q, mc[i].path);
			line(mc[i].nm, "r=%d flags=%04x", r, ((uint32_t (*)(void *))QF("get_flags"))(q));
			((void (*)(void *))QF("free"))(q);
		}
	}
	{
		qtn_file_t q = ((allocfn)QF("alloc"))();
		int r;
		qf_fresh(q);
		r = ((int (*)(void *, const char *))QF("apply_to_mount_point"))(q, "/nonexistent-c68");
		line("mountapply.noexist", "r=%d", r);
		((void (*)(void *))QF("free"))(q);
	}
}

/* ---- check machinery (C44 harness pattern, as in C60) ---- */
static char *read_file(const char *path)
{
	FILE *f = fopen(path, "rb");
	char *buf;
	long n;
	if (!f) return NULL;
	fseek(f, 0, SEEK_END);
	n = ftell(f);
	fseek(f, 0, SEEK_SET);
	buf = malloc((size_t)n + 1);
	if (buf && fread(buf, 1, (size_t)n, f) != (size_t)n) { free(buf); buf = NULL; }
	if (buf) buf[n] = 0;
	fclose(f);
	return buf;
}

static int split_lines(char *buf, char **lines, int max)
{
	int n = 0;
	char *p = buf;
	while (p && *p && n < max) {
		char *nl = strchr(p, '\n');
		size_t l;
		if (nl) *nl = 0;
		l = strlen(p);
		if (l && p[l - 1] == '\r') p[l - 1] = 0;
		if (*p) lines[n++] = p;
		p = nl ? nl + 1 : NULL;
	}
	return n;
}

static int check_output(void)
{
	int diffs = 0, variants = 0, matched = 0;
	char *gbuf = read_file(golden_path);
	char *vbuf = variants_path ? read_file(variants_path) : NULL;
	static char *gold[8192], *got[8192], *var[1024];
	int ng, no, nv, x, y;
	if (!gbuf) { printf("C68-CHECK FAIL cannot read golden %s\n", golden_path); return 1; }
	ng = split_lines(gbuf, gold, 8192);
	no = split_lines(outbuf, got, 8192);
	nv = vbuf ? split_lines(vbuf, var, 1024) : 0;
	for (x = 0; x < ng; x++)
		for (y = 0; y < no; y++)
			if (gold[x] && got[y] && strcmp(gold[x], got[y]) == 0) {
				gold[x] = got[y] = NULL; matched++; break;
			}
	for (y = 0; y < no; y++) {
		int isv = 0, k, len;
		char *eq;
		if (!got[y]) continue;
		for (k = 0; k < nv; k++)
			if (var[k][0] != '#' && strcmp(var[k], got[y]) == 0) { isv = 1; break; }
		if (!isv) { printf("C68-DIFF extra=%s\n", got[y]); diffs++; continue; }
		eq = strchr(got[y], '=');
		len = eq ? (int)(eq - got[y]) : (int)strlen(got[y]);
		for (x = 0; x < ng; x++)
			if (gold[x] && strncmp(gold[x], got[y], (size_t)len) == 0 && gold[x][len] == '=') {
				gold[x] = NULL; break;
			}
		printf("C68-VARIANT %s\n", got[y]);
		variants++;
	}
	for (x = 0; x < ng; x++)
		if (gold[x]) { printf("C68-DIFF missing=%s\n", gold[x]); diffs++; }
	if (diffs) {
		printf("C68-CHECK FAIL n=%d matched=%d diffs=%d variants=%d\n", ng, matched, diffs, variants);
		return 1;
	}
	printf("C68-CHECK PASS n=%d matched=%d variants=%d\n", ng, matched, variants);
	return 0;
}

int main(int argc, char **argv)
{
	int x;
	for (x = 1; x < argc; x++) {
		if (strcmp(argv[x], "--check") == 0 && x + 1 < argc) {
			check_mode = 1;
			golden_path = argv[++x];
			if (x + 1 < argc && strncmp(argv[x + 1], "--", 2) != 0)
				variants_path = argv[++x];
		} else {
			fprintf(stderr, "usage: %s [--check golden [variants]]\n", argv[0]);
			return 2;
		}
	}
	alarm(120);
	setvbuf(stdout, NULL, _IONBF, 0);
	QT = dlopen("/usr/lib/system/libquarantine.dylib", RTLD_LAZY);
	SB = dlopen("/usr/lib/system/libsystem_sandbox.dylib", RTLD_LAZY);
	line("load.sandbox", "%d", SB != NULL);
	line("load.quarantine", "%d", QT != NULL);
	if (SB) {
		sb_init();
		sb_spawn();
		sb_checks();
		sb_fork_cases();
	}
	if (QT) {
		qt_ids();
		qt_todata();
		qt_apply_matrix();
		qt_proc();
		qt_mount_disk();
	}
	line("end", "1");
	fputs(outbuf, stdout);
	return check_mode ? check_output() : 0;
}
