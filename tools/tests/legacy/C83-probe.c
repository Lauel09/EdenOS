/* SPDX-License-Identifier: MPL-2.0
 * C83 differential probe: libsystem_notify + libsystem_configuration
 * functional breadth, plus sysconf/confstr/getdtablesize/getpagesize/
 * getloadavg shapes. Self.* notify names exercise the in-process state
 * machine on any host; non-self names need notifyd (unreachable in the
 * agent sandbox, hence variant lines). Configuration cases dlopen
 * libsystem_configuration and fork-isolate NULL-argument calls.
 * One line per check; --check golden [variants] multiset-compares.
 */
#define _DARWIN_C_SOURCE 1
#include <arpa/inet.h>
#include <dispatch/dispatch.h>
#include <dlfcn.h>
#include <errno.h>
#include <fcntl.h>
#include <limits.h>
#include <mach/mach.h>
#include <netinet/in.h>
#include <notify.h>
#include <signal.h>
#include <stdarg.h>
#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/socket.h>
#include <sys/wait.h>
#include <unistd.h>
#include <uuid/uuid.h>
#include <xpc/xpc.h>

extern uint32_t notify_register_plain(const char *, int *);
extern uint32_t notify_peek(int, uint32_t *);
extern uint32_t notify_get_event(int, int *, char *, int *);
extern uint32_t notify_monitor_file(int, char *, int);
extern uint32_t notify_simple_post(const char *);

static char outbuf[262144];
static size_t outlen;
static int check_mode;
static const char *golden_path, *variants_path;

static void line(const char *name, const char *fmt, ...)
{
	char tmp[1024];
	va_list ap;
	int n;
	va_start(ap, fmt);
	vsnprintf(tmp, sizeof(tmp), fmt, ap);
	va_end(ap);
	n = snprintf(outbuf + outlen, sizeof(outbuf) - outlen, "c83.%s=%s\n",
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
		printf("C83-CHECK FAIL cannot read golden %s\n", golden_path);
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
			printf("C83-DIFF extra=%s\n", got[y]);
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
		printf("C83-VARIANT %s\n", got[y]);
		variants++;
	}
	for (x = 0; x < ng; x++) {
		if (gold[x]) {
			printf("C83-DIFF missing=%s\n", gold[x]);
			diffs++;
		}
	}
	if (diffs) {
		printf("C83-CHECK FAIL n=%d matched=%d diffs=%d variants=%d\n",
		    ng, matched, diffs, variants);
		return 1;
	}
	printf("C83-CHECK PASS n=%d matched=%d variants=%d\n",
	    ng, matched, variants);
	return 0;
}

/* ---- fork-isolated cases: child writes result string to pipe ---- */
typedef void *(*symfn_t)(void);
static void *conf_lib;
static symfn_t S(const char *n) { return (symfn_t)dlsym(conf_lib, n); }

static void child_result(int fd, const char *fmt, ...)
{
	char tmp[512];
	va_list ap;
	va_start(ap, fmt);
	vsnprintf(tmp, sizeof(tmp), fmt, ap);
	va_end(ap);
	(void)!write(fd, tmp, strlen(tmp));
}

static void fork_case(const char *tag, int id)
{
	int rpfd[2], epfd[2];
	pid_t pid;
	char rbuf[600], ebuf[64];
	ssize_t rn = 0, en = 0, r;
	int st = 0, sig = 0;

	if (pipe(rpfd) != 0 || pipe(epfd) != 0) {
		line(tag, "pipefail");
		return;
	}
	pid = fork();
	if (pid == 0) {
		int out = rpfd[1];
		dup2(epfd[1], 2);
		close(rpfd[0]); close(epfd[0]); close(epfd[1]);
		signal(SIGABRT, SIG_DFL);
		signal(SIGSEGV, SIG_DFL);
		signal(SIGBUS, SIG_DFL);
		signal(SIGILL, SIG_DFL);
		signal(SIGFPE, SIG_DFL);
		signal(SIGTRAP, SIG_DFL);
		switch (id) {
		case 101: { int t = -77; uint32_t s = notify_register_plain("self.c83.fc", NULL); (void)t; child_result(out, "st=%u", s); break; }
		case 102: child_result(out, "st=%u", notify_register_signal("self.c83.fc", SIGUSR1, NULL)); break;
		case 103: { int f = -77; child_result(out, "st=%u fdpos=%d", notify_register_file_descriptor("self.c83.fc", &f, 0, NULL), f >= 0); break; }
		case 104: { mach_port_t p = MACH_PORT_NULL; child_result(out, "st=%u portnul=%d", notify_register_mach_port("self.c83.fc", &p, 0, NULL), p == MACH_PORT_NULL); break; }
		case 105: { int t = -77; child_result(out, "st=%u tok=%d", notify_register_dispatch(NULL, &t, dispatch_get_global_queue(DISPATCH_QUEUE_PRIORITY_DEFAULT, 0), ^(int x){(void)x;}), t); break; }
		case 106: child_result(out, "st=%u", notify_register_dispatch("self.c83.fc", NULL, dispatch_get_global_queue(DISPATCH_QUEUE_PRIORITY_DEFAULT, 0), ^(int x){(void)x;})); break;
		case 201: { uint64_t (*f)(void*) = (void*)S("nwi_state_get_generation"); child_result(out, "v=%llu", (unsigned long long)f(NULL)); break; }
		case 202: { uint64_t (*f)(void*) = (void*)S("nwi_ifstate_get_generation"); child_result(out, "v=%llu", (unsigned long long)f(NULL)); break; }
		case 203: { uint32_t (*f)(void*) = (void*)S("nwi_ifstate_get_flags"); child_result(out, "v=%x", f(NULL)); break; }
		case 204: { const char *(*f)(void*) = (void*)S("nwi_ifstate_get_ifname"); child_result(out, "nul=%d", f(NULL) == NULL); break; }
		case 205: { uint32_t (*f)(void*,int) = (void*)S("nwi_state_get_reachability_flags"); child_result(out, "v=%x", f(NULL, 0)); break; }
		case 206: { uint32_t (*f)(void*,int) = (void*)S("nwi_state_get_reachability_flags"); child_result(out, "v=%x", f(NULL, 2)); break; }
		case 207: { uint32_t (*f)(void*) = (void*)S("nwi_ifstate_get_reachability_flags"); child_result(out, "v=%x", f(NULL)); break; }
		case 208: { int (*f)(void*,void*) = (void*)S("nwi_ifstate_compare_rank"); child_result(out, "v=%d", f(NULL, NULL)); break; }
		case 209: { void *(*f)(void*,int) = (void*)S("nwi_state_get_first_ifstate"); child_result(out, "nul=%d", f(NULL, 0) == NULL); break; }
		case 210: { void *(*f)(void*,int) = (void*)S("nwi_state_get_first_ifstate"); child_result(out, "nul=%d", f(NULL, 2) == NULL); break; }
		case 211: { void *(*f)(void*,const char*) = (void*)S("nwi_state_get_ifstate"); child_result(out, "nul=%d", f(NULL, "en0") == NULL); break; }
		case 212: { void *(*f)(void*,const char*) = (void*)S("nwi_state_get_ifstate"); child_result(out, "nul=%d", f(NULL, NULL) == NULL); break; }
		case 213: { void *(*f)(void*,int) = (void*)S("nwi_ifstate_get_next"); child_result(out, "nul=%d", f(NULL, 0) == NULL); break; }
		case 214: { void *(*f)(void*) = (void*)S("nwi_ifstate_get_vpn_server"); child_result(out, "nul=%d", f(NULL) == NULL); break; }
		case 215: { const uint8_t *(*f)(void*,int,int*) = (void*)S("nwi_ifstate_get_signature"); int len = 777; const uint8_t *p = f(NULL, 0, &len); child_result(out, "nul=%d len=%d", p == NULL, len); break; }
		case 216: { const uint8_t *(*f)(void*,int,int*) = (void*)S("nwi_ifstate_get_signature"); int len = 777; const uint8_t *p = f(NULL, 10, &len); child_result(out, "nul=%d len=%d", p == NULL, len); break; }
		case 217: { const uint8_t *(*f)(void*,int,int*) = (void*)S("nwi_ifstate_get_signature"); int len = 777; const uint8_t *p = f(NULL, 999, &len); child_result(out, "nul=%d len=%d", p == NULL, len); break; }
		case 218: { const uint8_t *(*f)(void*,int,int*) = (void*)S("nwi_ifstate_get_signature"); const uint8_t *p = f(NULL, 0, NULL); child_result(out, "nul=%d", p == NULL); break; }
		case 219: { const uint8_t *(*f)(void*,int*) = (void*)S("nwi_ifstate_get_dns_signature"); int len = 777; const uint8_t *p = f(NULL, &len); child_result(out, "nul=%d len=%d", p == NULL, len); break; }
		case 220: { const uint8_t *(*f)(void*,int*) = (void*)S("nwi_ifstate_get_dns_signature"); const uint8_t *p = f(NULL, NULL); child_result(out, "nul=%d", p == NULL); break; }
		case 221: { unsigned (*f)(void*,const char**,unsigned) = (void*)S("nwi_state_get_interface_names"); child_result(out, "v=%u", f(NULL, NULL, 0)); break; }
		case 222: { unsigned (*f)(void*,const char**,unsigned) = (void*)S("nwi_state_get_interface_names"); const char *nm[8] = {0}; child_result(out, "v=%u", f(NULL, nm, 8)); break; }
		case 223: { void (*f)(void*) = (void*)S("nwi_state_release"); f(NULL); child_result(out, "returned"); break; }
		case 224: { void (*f)(void*,const char*) = (void*)S("_nwi_state_ack"); f(NULL, NULL); child_result(out, "returned"); break; }
		case 225: { void (*f)(void*,const char*) = (void*)S("_nwi_state_ack"); f(NULL, "com.apple.c83"); child_result(out, "returned"); break; }
		case 226: { void (*f)(void*,const char*) = (void*)S("_dns_configuration_ack"); f(NULL, NULL); child_result(out, "returned"); break; }
		case 227: { void (*f)(void*,const char*) = (void*)S("_dns_configuration_ack"); f(NULL, "com.apple.c83"); child_result(out, "returned"); break; }
		case 228: { double la[3]; int r = getloadavg(NULL, 3); (void)la; child_result(out, "r=%d", r); break; }
		case 229: { void (*f)(void) = (void*)S("_nwi_state_force_refresh"); f(); child_result(out, "returned"); break; }
		case 230: { void (*f)(void*) = (void*)S("config_agent_free_dns_information"); f(NULL); child_result(out, "returned"); break; }
		case 231: { void (*f)(void*) = (void*)S("config_agent_free_proxy_information"); f(NULL); child_result(out, "returned"); break; }
		default: child_result(out, "badid"); break;
		}
		_exit(0);
	}
	close(rpfd[1]); close(epfd[1]);
	while ((r = read(rpfd[0], rbuf + rn, sizeof(rbuf) - 1 - (size_t)rn)) > 0)
		rn += r;
	while ((r = read(epfd[0], ebuf + en, sizeof(ebuf) - 1 - (size_t)en)) > 0)
		en += r;
	rbuf[rn] = 0; ebuf[en] = 0;
	close(rpfd[0]); close(epfd[0]);
	if (waitpid(pid, &st, 0) >= 0 && WIFSIGNALED(st))
		sig = WTERMSIG(st);
	line(tag, "sig=%d errnz=%d res=%s", sig, en > 0, sig ? "-" : rbuf);
}

/* ---- notify helpers ---- */
static int tok_base = -1;
static int toff(int tok) { return tok < 0 || tok_base < 0 ? tok : tok - tok_base; }

static volatile int got_sig;
static void sighandler(int s) { got_sig = s; }

static int wait_sig(int want, int ms)
{
	for (int i = 0; i < ms / 10; i++) {
		if (got_sig == want)
			return 1;
		usleep(10000);
	}
	return got_sig == want;
}

static void notify_section(void)
{
	int tok = -99, tok2 = -99, ptok = -99, chk = -88;
	uint32_t st, pv = 0;
	uint64_t state;

	line("post_null", "%u", notify_post(NULL));
	line("post_self_pre", "%u", notify_post("self.c83.pre"));
	line("regchk_nullname", "%u/%d", notify_register_check(NULL, &tok), tok);
	line("regchk_nullout_self", "%u", notify_register_check("self.c83.test", NULL));
	line("regplain_nullname", "%u", notify_register_plain(NULL, &tok));
	line("regsig_nullname", "%u", notify_register_signal(NULL, SIGUSR1, &tok));
	{ int df = -99; line("regfd_nullname", "%u", notify_register_file_descriptor(NULL, &df, 0, &tok)); }
	line("regfd_nullfdptr", "%u", notify_register_file_descriptor("self.c83.fd", NULL, 0, &tok));
	{ mach_port_t dp = MACH_PORT_NULL; line("regport_nullname", "%u", notify_register_mach_port(NULL, &dp, 0, &tok)); }
	line("regport_nullportptr", "%u", notify_register_mach_port("self.c83.mach", NULL, 0, &tok));
	{
		dispatch_queue_t q = dispatch_get_global_queue(DISPATCH_QUEUE_PRIORITY_DEFAULT, 0);
		line("regdisp_nullqueue", "%u", notify_register_dispatch("self.c83.disp", &tok, NULL, ^(int x){(void)x;}));
		line("regdisp_nullhandler", "%u", notify_register_dispatch("self.c83.disp", &tok, q, NULL));
	}
	line("simplepost_null", "%u", notify_simple_post(NULL));
	line("simplepost_self", "%u", notify_simple_post("self.c83.test"));

	/* main self check/state sequence */
	tok = -99;
	st = notify_register_check("self.c83.test", &tok);
	tok_base = tok;
	line("regchk0", "st=%u tokoff=%d rawpos=%d", st, toff(tok), tok > 0);
	st = notify_register_check("self.c83.test", &tok2);
	line("regchk1", "st=%u tokoff=%d", st, toff(tok2));
	st = notify_register_plain("self.c83.test", &ptok);
	line("regplain0", "st=%u tokoff=%d", st, toff(ptok));
	{ int t = -99; uint32_t s = notify_register_check("self.", &t); line("regchk_selfdot", "st=%u tokoff=%d", s, toff(t)); if (t >= 0) notify_cancel(t); }

	chk = -88; st = notify_check(tok, &chk);
	line("check_first", "st=%u chk=%d", st, chk);
	line("post_self0", "%u", notify_post("self.c83.test"));
	chk = -88; st = notify_check(tok, &chk);
	line("check_after1", "st=%u chk=%d", st, chk);
	chk = -88; st = notify_check(tok, &chk);
	line("check_after2", "st=%u chk=%d", st, chk);
	chk = -88; st = notify_check(tok2, &chk);
	line("check_tok2", "st=%u chk=%d", st, chk);
	chk = -88; st = notify_check(ptok, &chk);
	line("check_plain", "st=%u chk=%d", st, chk);

	pv = 777; st = notify_peek(tok, &pv);
	line("peek0", "st=%u val=%u", st, pv);
	line("peek_badtok", "%u", notify_peek(-1, &pv));
	line("peek_nullout", "%u", notify_peek(tok, NULL));

	state = 12345; st = notify_get_state(tok, &state);
	line("getstate_init", "st=%u state=%llu", st, (unsigned long long)state);
	line("setstate_big", "%u", notify_set_state(tok, 0xDEADBEEF12345678ULL));
	state = 0; st = notify_get_state(tok, &state);
	line("getstate_big", "st=%u state=%llx", st, (unsigned long long)state);
	state = 0; st = notify_get_state(tok2, &state);
	line("getstate_tok2", "st=%u state=%llx", st, (unsigned long long)state);
	line("setstate_tok2_42", "%u", notify_set_state(tok2, 42));
	state = 0; st = notify_get_state(tok, &state);
	line("getstate_after42", "st=%u state=%llu", st, (unsigned long long)state);
	line("getstate_nullout", "%u", notify_get_state(tok, NULL));
	line("setstate_zero", "%u", notify_set_state(tok, 0));
	state = 9; st = notify_get_state(tok, &state);
	line("getstate_zeroed", "st=%u state=%llu", st, (unsigned long long)state);

	chk = -88; notify_check(tok, &chk);
	line("resume_unsusp", "%u", notify_resume(tok));
	line("suspend1", "%u", notify_suspend(tok));
	line("suspend2", "%u", notify_suspend(tok));
	notify_post("self.c83.test");
	chk = -88; st = notify_check(tok, &chk);
	line("check_suspended", "st=%u chk=%d", st, chk);
	line("resume1", "%u", notify_resume(tok));
	chk = -88; st = notify_check(tok, &chk);
	line("check_resume1", "st=%u chk=%d", st, chk);
	line("resume2", "%u", notify_resume(tok));
	chk = -88; st = notify_check(tok, &chk);
	line("check_resume2", "st=%u chk=%d", st, chk);
	line("resume_extra", "%u", notify_resume(tok));

	/* signal self */
	got_sig = 0;
	signal(SIGUSR1, sighandler);
	{ int stok = -99; uint32_t s = notify_register_signal("self.c83.sig", SIGUSR1, &stok);
	line("regsig_self", "st=%u tokoff=%d", s, toff(stok));
	int bads[4] = { -1, 0, 32, 999 };
	for (int i = 0; i < 4; i++) { int t = -99; uint32_t bs = notify_register_signal("self.c83.sigbad", bads[i], &t); char tn[48];
		snprintf(tn, sizeof tn, "regsig_bad%d", i);
		line(tn, "st=%u tokoff=%d", bs, toff(t)); if (t >= 0) notify_cancel(t); }
	if (stok >= 0) {
		notify_post("self.c83.sig");
		line("sig_delivered", "%d", wait_sig(SIGUSR1, 300));
		chk = 0; st = notify_check(stok, &chk);
		line("sig_check", "st=%u chk=%d", st, chk);
		pv = 777; st = notify_peek(stok, &pv);
		line("sig_peek", "st=%u val=%u", st, pv);
		got_sig = 0;
		line("sig_suspend", "%u", notify_suspend(stok));
		notify_post("self.c83.sig");
		usleep(80000);
		line("sig_while_susp", "got=%d", got_sig);
		line("sig_resume", "%u", notify_resume(stok));
		line("sig_after_resume", "%d", wait_sig(SIGUSR1, 300));
		line("sig_cancel", "%u", notify_cancel(stok));
	} }

	/* fd self */
	{ int fd = -99, ftok = -99, fd2 = -99, ftok2 = -99;
	st = notify_register_file_descriptor("self.c83.fd", &fd, 0, &ftok);
	line("regfd_self", "st=%u tokoff=%d fdpos=%d", st, toff(ftok), fd >= 0);
	if (fd >= 0) {
		st = notify_register_file_descriptor("self.c83.fd2", &fd2, NOTIFY_REUSE, &ftok2);
		/* fd2 input was -99 preset via fd var? reuse needs *notify_fd preset: redo properly below */
		line("regfd_reuse_presetbad", "st=%u", st);
		int fdsave = fd;
		fd2 = fdsave;
		st = notify_register_file_descriptor("self.c83.fd2", &fd2, NOTIFY_REUSE, &ftok2);
		line("regfd_reuse_ours", "st=%u tokoff=%d fdsame=%d", st, toff(ftok2), fd2 == fdsave);
		notify_post("self.c83.fd");
		int v = 0; ssize_t r = read(fd, &v, 4);
		line("fd_read1", "r=%zd ntohlmatch=%d", r, r == 4 && ntohl((uint32_t)v) == (uint32_t)ftok);
		int fl = fcntl(fd, F_GETFL);
		fcntl(fd, F_SETFL, fl | O_NONBLOCK);
		v = 0; r = read(fd, &v, 4);
		int e = errno;
		line("fd_read_reuse_extra", "r=%zd errno=%d", r, e);
		fcntl(fd, F_SETFL, fl);
		line("fd_suspend", "%u", notify_suspend(ftok));
		notify_post("self.c83.fd");
		usleep(50000);
		fcntl(fd, F_SETFL, fl | O_NONBLOCK);
		v = 0; r = read(fd, &v, 4); e = errno;
		line("fd_read_suspended", "r=%zd errno=%d", r, e);
		fcntl(fd, F_SETFL, fl);
		line("fd_resume", "%u", notify_resume(ftok));
		usleep(30000);
		v = 0; r = read(fd, &v, 4);
		line("fd_read_resumed", "r=%zd ntohlmatch=%d", r, r == 4 && ntohl((uint32_t)v) == (uint32_t)ftok);
		if (ftok2 >= 0) line("fd_cancel2", "%u", notify_cancel(ftok2));
		line("fd_cancel", "%u", notify_cancel(ftok));
	}
	{ int fb = 9999, bt = -99; uint32_t s = notify_register_file_descriptor("self.c83.fdbad", &fb, NOTIFY_REUSE, &bt);
	line("regfd_reuse_badfd", "st=%u tok=%d fd=%d", s, bt, fb); }
	{ int ff = -99, tft = -99; uint32_t s = notify_register_file_descriptor("self.c83.fdflag2", &ff, 2, &tft);
	line("regfd_flags2", "st=%u tokoff=%d fdpos=%d", s, toff(tft), ff >= 0); if (tft >= 0) notify_cancel(tft); } }

	/* mach port self */
	{ mach_port_t port = MACH_PORT_NULL; int mtok = -99;
	st = notify_register_mach_port("self.c83.mach", &port, 0, &mtok);
	line("regport_self", "st=%u tokoff=%d portval=%d", st, toff(mtok), port != MACH_PORT_NULL);
	if (port != MACH_PORT_NULL) {
		char buf[256];
		notify_post("self.c83.mach");
		memset(buf, 0, sizeof buf);
		mach_msg_header_t *h = (void *)buf;
		h->msgh_size = sizeof(buf);
		kern_return_t kr = mach_msg(h, MACH_RCV_MSG, sizeof(buf), sizeof(buf), port, 1000, 0);
		line("port_recv", "kr=%x idoffmatch=%d size=%u bits=%x", kr, h->msgh_id == (mach_msg_id_t)mtok, h->msgh_size, h->msgh_bits);
		memset(buf, 0, sizeof buf); h = (void *)buf; h->msgh_size = sizeof(buf);
		kr = mach_msg(h, MACH_RCV_MSG | MACH_RCV_TIMEOUT, sizeof(buf), sizeof(buf), port, 100, 0);
		line("port_recv_timeout", "kr=%x", kr);
		line("port_suspend", "%u", notify_suspend(mtok));
		notify_post("self.c83.mach");
		memset(buf, 0, sizeof buf); h = (void *)buf; h->msgh_size = sizeof(buf);
		kr = mach_msg(h, MACH_RCV_MSG | MACH_RCV_TIMEOUT, sizeof(buf), sizeof(buf), port, 150, 0);
		line("port_recv_susp", "kr=%x", kr);
		line("port_resume", "%u", notify_resume(mtok));
		memset(buf, 0, sizeof buf); h = (void *)buf; h->msgh_size = sizeof(buf);
		kr = mach_msg(h, MACH_RCV_MSG | MACH_RCV_TIMEOUT, sizeof(buf), sizeof(buf), port, 1000, 0);
		line("port_recv_resumed", "kr=%x idoffmatch=%d", kr, h->msgh_id == (mach_msg_id_t)mtok);
		int mtok2 = -99;
		uint32_t s = notify_register_mach_port("self.c83.machb", &port, NOTIFY_REUSE, &mtok2);
		line("regport_reuse", "st=%u tokoff=%d", s, toff(mtok2));
		if (s == 0 && mtok2 >= 0) {
			notify_post("self.c83.machb");
			memset(buf, 0, sizeof buf); h = (void *)buf; h->msgh_size = sizeof(buf);
			kr = mach_msg(h, MACH_RCV_MSG | MACH_RCV_TIMEOUT, sizeof(buf), sizeof(buf), port, 1000, 0);
			line("port_recv2", "kr=%x idmatch=%d", kr, h->msgh_id == (mach_msg_id_t)mtok2);
			line("port_cancel2", "%u", notify_cancel(mtok2));
		}
		line("port_cancel", "%u", notify_cancel(mtok));
		mach_port_deallocate(mach_task_self(), port);
	}
	{ mach_port_t bp = 9999; int bt = -99; uint32_t s = notify_register_mach_port("self.c83.machbad", &bp, NOTIFY_REUSE, &bt);
	line("regport_reuse_badport", "st=%u tok=%d", s, bt); }
	{ mach_port_t p2 = MACH_PORT_NULL; int t2 = -99; uint32_t s = notify_register_mach_port("self.c83.machf2", &p2, 2, &t2);
	line("regport_flags2", "st=%u tokoff=%d portval=%d", s, toff(t2), p2 != MACH_PORT_NULL);
	if (t2 >= 0) notify_cancel(t2); if (p2 != MACH_PORT_NULL) mach_port_deallocate(mach_task_self(), p2); } }

	/* dispatch: always emit same line names */
	{ __block int hits = 0; __block int seen = -99;
	int dtok = -99;
	dispatch_queue_t q = dispatch_get_global_queue(DISPATCH_QUEUE_PRIORITY_DEFAULT, 0);
	st = notify_register_dispatch("self.c83.disp", &dtok, q, ^(int t){ hits++; seen = t; });
	line("regdisp_self", "st=%u tokoff=%d eq=%d", st, toff(dtok), dtok == -99 ? -1 : (seen == dtok));
	notify_post("self.c83.disp");
	for (int i = 0; i < 30 && hits == 0; i++) usleep(10000);
	line("disp_hits1", "%d", hits);
	line("disp_suspend", "%u", dtok >= 0 ? notify_suspend(dtok) : notify_suspend(-1));
	notify_post("self.c83.disp");
	usleep(80000);
	line("disp_hits_susp", "%d", hits);
	line("disp_resume", "%u", dtok >= 0 ? notify_resume(dtok) : notify_resume(-1));
	for (int i = 0; i < 30 && hits < 2; i++) usleep(10000);
	line("disp_hits_resumed", "%d", hits);
	line("disp_cancel", "%u", dtok >= 0 ? notify_cancel(dtok) : notify_cancel(-1)); }

	/* invalid-token and cancel semantics */
	{ int inv[6] = { -1, -2, 0, 99999, INT_MAX, INT_MIN };
	for (int i = 0; i < 6; i++) {
		int c = 77;
		uint32_t s = notify_check(inv[i], &c);
		char tn[48];
		snprintf(tn, sizeof tn, "check_inv%d", i);
		line(tn, "st=%u chk=%d valid=%d", s, c, notify_is_valid_token(inv[i]));
	} }
	line("check_nullout_valid", "%u", notify_check(tok, NULL));
	line("getstate_badtok", "%u", notify_get_state(-1, &state));
	{ uint64_t sv = 999; uint32_t s = notify_get_state(-1, &sv); line("getstate_badtok_val", "st=%u state=%llu", s, (unsigned long long)sv); }
	line("setstate_badtok", "%u", notify_set_state(-1, 42));
	line("suspend_badtok", "%u", notify_suspend(-1));
	line("resume_badtok", "%u", notify_resume(-1));
	line("cancel_badtok", "%u", notify_cancel(-1));
	line("valid_tok", "%d", notify_is_valid_token(tok));
	line("valid_tok2", "%d", notify_is_valid_token(tok2));
	line("monitor_badtok", "%u", notify_monitor_file(-1, "/tmp/c83x", 0));
	line("monitor_nullpath", "%u", notify_monitor_file(tok, NULL, 0));
	line("monitor_selftok", "%u", notify_monitor_file(tok, "/tmp/c83x", 0));
	{ int ev = 77, len = 77; char b[64]; uint32_t s = notify_get_event(-1, &ev, b, &len);
	line("getevent_badtok", "st=%u ev=%d len=%d", s, ev, len); }
	line("getevent_nulls", "%u", notify_get_event(tok, NULL, NULL, NULL));

	line("cancel_tok2", "%u", notify_cancel(tok2));
	line("valid_after_cancel_tok2", "%d", notify_is_valid_token(tok2));
	line("cancel_tok2_again", "%u", notify_cancel(tok2));
	chk = 55; st = notify_check(tok2, &chk);
	line("check_cancelled", "st=%u chk=%d", st, chk);
	line("cancel_tok", "%u", notify_cancel(tok));
	line("valid_after_cancel_tok", "%d", notify_is_valid_token(tok));
	line("cancel_plain", "%u", notify_cancel(ptok));

	/* non-self server-backed paths (variants where notifyd unreachable) */
	line("post_nonself", "%u", notify_post("com.apple.c83.test"));
	line("post_nonself_x", "%u", notify_post("x"));
	line("post_empty", "%u", notify_post(""));
	{ int t = -99; uint32_t s = notify_register_check("com.apple.c83.test", &t);
	line("regchk_nonself", "st=%u tok=%d", s, t); if (t >= 0) notify_cancel(t); }
	{ int t = -99; uint32_t s = notify_register_check("", &t);
	line("regchk_empty", "st=%u tok=%d", s, t); }
	{ int t = -99; uint32_t s = notify_register_signal("com.apple.c83.sig", SIGUSR1, &t);
	line("regsig_nonself", "st=%u tok=%d", s, t); if (t >= 0) notify_cancel(t); }
	{ int f = -99, t = -99; uint32_t s = notify_register_file_descriptor("com.apple.c83.fd", &f, 0, &t);
	line("regfd_nonself", "st=%u tok=%d fdpos=%d", s, t, f >= 0); if (t >= 0) notify_cancel(t); if (f >= 0 && s != 0) close(f); }
	{ mach_port_t p = MACH_PORT_NULL; int t = -99; uint32_t s = notify_register_mach_port("com.apple.c83.mach", &p, 0, &t);
	line("regport_nonself", "st=%u tok=%d portnul=%d", s, t, p == MACH_PORT_NULL); if (t >= 0) notify_cancel(t); if (p != MACH_PORT_NULL) mach_port_deallocate(mach_task_self(), p); }

	/* fork-isolated crash cases */
	fork_case("fc_regplain_nullout", 101);
	fork_case("fc_regsig_nullout", 102);
	fork_case("fc_regfd_nulltok", 103);
	fork_case("fc_regport_nulltok", 104);
	fork_case("fc_regdisp_nullname", 105);
	fork_case("fc_regdisp_nulltok", 106);
}

/* ---- configuration ---- */
#pragma pack(4)
typedef struct { struct in_addr address; struct in_addr mask; } x_dns_sortaddr_t;
#pragma pack()
#pragma pack(4)
typedef struct {
	union { char *domain; uint64_t _pd; };
	int32_t n_nameserver;
	union { struct sockaddr **nameserver; uint64_t _pn; };
	uint16_t port;
	int32_t n_search;
	union { char **search; uint64_t _ps; };
	int32_t n_sortaddr;
	union { x_dns_sortaddr_t **sortaddr; uint64_t _psa; };
	union { char *options; uint64_t _po; };
	uint32_t timeout;
	uint32_t search_order;
	uint32_t if_index;
	uint32_t flags;
	uint32_t reach_flags;
	uint32_t service_identifier;
	union { char *cid; uint64_t _pc; };
	union { char *if_name; uint64_t _pi; };
} x_dns_resolver_t;
#pragma pack()
#pragma pack(4)
typedef struct {
	int32_t n_resolver;
	union { x_dns_resolver_t **resolver; uint64_t _pr; };
	int32_t n_scoped_resolver;
	union { x_dns_resolver_t **scoped_resolver; uint64_t _psc; };
	uint64_t generation;
	int32_t n_service_specific_resolver;
	union { x_dns_resolver_t **service_specific_resolver; uint64_t _psv; };
	uint32_t version;
} x_dns_config_t;
#pragma pack()

struct x_netagent {
	uuid_t netagent_uuid;
	char netagent_domain[32];
	char netagent_type[32];
	char netagent_desc[128];
	uint32_t netagent_flags;
	uint32_t netagent_data_size;
	uint8_t netagent_data[0];
};

static const char *xaddr(struct sockaddr *sa, char *buf, size_t n)
{
	if (!sa)
		return "(null)";
	if (sa->sa_family == AF_INET) {
		struct sockaddr_in *s = (void *)sa;
		inet_ntop(AF_INET, &s->sin_addr, buf, n);
		char p[16];
		snprintf(p, sizeof p, ":%u", ntohs(s->sin_port));
		strncat(buf, p, n - strlen(buf) - 1);
		return buf;
	}
	if (sa->sa_family == AF_INET6) {
		struct sockaddr_in6 *s = (void *)sa;
		inet_ntop(AF_INET6, &s->sin6_addr, buf, n);
		return buf;
	}
	snprintf(buf, n, "fam%u", sa->sa_family);
	return buf;
}

static void dump_res(const char *tag, x_dns_resolver_t *r)
{
	if (!r) {
		line(tag, "NULL");
		return;
	}
	line(tag, "dom=%s nns=%d port=%u nsearch=%d nsort=%d opts=%s timeout=%u so=%u ifidx=%u flags=%x reach=%x svc=%u cid=%s ifname=%s",
	    r->domain ? r->domain : "(null)", r->n_nameserver, r->port,
	    r->n_search, r->n_sortaddr, r->options ? r->options : "(null)",
	    r->timeout, r->search_order, r->if_index, r->flags,
	    r->reach_flags, r->service_identifier,
	    r->cid ? r->cid : "(null)", r->if_name ? r->if_name : "(null)");
	for (int i = 0; i < r->n_nameserver; i++) {
		char b[160], t[64];
		snprintf(t, sizeof t, "%s_ns%d", tag, i);
		line(t, "%s", xaddr(r->nameserver[i], b, sizeof b));
	}
	for (int i = 0; i < r->n_search; i++) {
		char t[64];
		snprintf(t, sizeof t, "%s_search%d", tag, i);
		line(t, "%s", r->search[i] ? r->search[i] : "(null)");
	}
}

static const char *xtype(xpc_object_t o)
{
	xpc_type_t t;
	if (!o)
		return "NULL";
	t = xpc_get_type(o);
	if (t == XPC_TYPE_DICTIONARY) return "DICT";
	if (t == XPC_TYPE_ARRAY) return "ARRAY";
	if (t == XPC_TYPE_STRING) return "STRING";
	if (t == XPC_TYPE_BOOL) return "BOOL";
	if (t == XPC_TYPE_DATA) return "DATA";
	return "OTHER";
}

static struct x_netagent *mkagent(const char *dom, const char *type, const char *desc, const char *data)
{
	size_t dl = data ? strlen(data) : 0;
	struct x_netagent *a = calloc(1, sizeof(*a) + dl + 1);
	uuid_clear(a->netagent_uuid);
	strncpy(a->netagent_domain, dom, 31);
	strncpy(a->netagent_type, type, 31);
	strncpy(a->netagent_desc, desc, 127);
	a->netagent_data_size = (uint32_t)dl;
	if (data)
		memcpy(a->netagent_data, data, dl);
	return a;
}

static void conf_section(void)
{
	static const char *names[] = {
		"dns_configuration_copy", "dns_configuration_free",
		"dns_configuration_notify_key", "_dns_configuration_ack",
		"nwi_state_copy", "nwi_state_release", "nwi_state_get_notify_key",
		"nwi_state_get_generation", "nwi_state_get_first_ifstate",
		"nwi_state_get_ifstate", "nwi_ifstate_get_next",
		"nwi_ifstate_get_ifname", "nwi_ifstate_get_flags",
		"nwi_ifstate_get_generation", "nwi_ifstate_compare_rank",
		"nwi_state_get_reachability_flags",
		"nwi_ifstate_get_reachability_flags",
		"nwi_state_get_interface_names", "nwi_ifstate_get_vpn_server",
		"nwi_ifstate_get_signature", "nwi_ifstate_get_dns_signature",
		"_nwi_state_ack", "_nwi_state_force_refresh",
		"_nwi_config_agent_copy_data", "_libSC_info_fork_prepare",
		"_libSC_info_fork_parent", "_libSC_info_fork_child",
		"is_config_agent_type_dns", "is_config_agent_type_proxy",
		"config_agent_copy_dns_information",
		"config_agent_copy_proxy_information",
		"config_agent_get_dns_nameservers",
		"config_agent_get_dns_searchdomains",
		"config_agent_update_proxy_information",
		"config_agent_free_dns_information",
		"config_agent_free_proxy_information",
	};
	conf_lib = dlopen("/usr/lib/system/libsystem_configuration.dylib", RTLD_NOW);
	line("conf_load", "%d", conf_lib != NULL);
	for (unsigned i = 0; i < sizeof(names) / sizeof(names[0]); i++) {
		char t[96];
		snprintf(t, sizeof t, "sym_%s", names[i]);
		line(t, "%d", dlsym(conf_lib, names[i]) != NULL);
	}
	if (!conf_lib)
		return;
	{
		const char *(*nk)(void) = (void*)S("dns_configuration_notify_key");
		x_dns_config_t *(*copy)(void) = (void*)S("dns_configuration_copy");
		void (*freefn)(void *) = (void*)S("dns_configuration_free");
		const char *(*nwk)(void) = (void*)S("nwi_state_get_notify_key");
		line("dns_notify_key", "%s", nk ? nk() : "(nullfn)");
		line("nwi_notify_key", "%s", nwk ? nwk() : "(nullfn)");
		x_dns_config_t *c = copy ? copy() : NULL;
		if (!c) {
			line("dnscopy", "NULL");
		} else {
			char t[64];
			snprintf(t, sizeof t, "dnscopy");
			line(t, "ver=%u gen=%llu nres=%d nscoped=%d nsvc=%d", c->version,
			    (unsigned long long)c->generation, c->n_resolver,
			    c->n_scoped_resolver, c->n_service_specific_resolver);
			for (int i = 0; i < c->n_resolver; i++) {
				snprintf(t, sizeof t, "resolver%d", i);
				dump_res(t, c->resolver[i]);
			}
			for (int i = 0; i < c->n_scoped_resolver; i++) {
				snprintf(t, sizeof t, "scoped%d", i);
				dump_res(t, c->scoped_resolver[i]);
			}
			for (int i = 0; i < c->n_service_specific_resolver; i++) {
				snprintf(t, sizeof t, "svc%d", i);
				dump_res(t, c->service_specific_resolver[i]);
			}
			if (freefn)
				freefn(c);
			line("dnscopy_freed", "1");
		}
		if (freefn) {
			freefn(NULL);
			line("dnsfree_null", "returned");
		}
	}
	{
		void *(*copy)(void) = (void*)S("nwi_state_copy");
		void (*rel)(void *) = (void*)S("nwi_state_release");
		uint64_t (*gen)(void *) = (void*)S("nwi_state_get_generation");
		void *st = copy ? copy() : NULL;
		if (!st) {
			line("nwstate_copy", "NULL");
		} else {
			line("nwstate_copy", "gen=%llu", (unsigned long long)(gen ? gen(st) : 999));
			void *(*first)(void*,int) = (void*)S("nwi_state_get_first_ifstate");
			const char *(*ifname)(void*) = (void*)S("nwi_ifstate_get_ifname");
			uint32_t (*ifflags)(void*) = (void*)S("nwi_ifstate_get_flags");
			uint64_t (*ifgen)(void*) = (void*)S("nwi_ifstate_get_generation");
			uint32_t (*ifreach)(void*) = (void*)S("nwi_ifstate_get_reachability_flags");
			uint32_t (*reach)(void*,int) = (void*)S("nwi_state_get_reachability_flags");
			unsigned (*namesfn)(void*,const char**,unsigned) = (void*)S("nwi_state_get_interface_names");
			line("nw_reach", "%x/%x/%x", reach ? reach(st, 0) : 999, reach ? reach(st, 2) : 999, reach ? reach(st, 10) : 999);
			const char *nm[8] = {0};
			unsigned cnt = namesfn ? namesfn(st, nm, 8) : 999;
			char nb[256] = "";
			for (unsigned i = 0; i < cnt && i < 8; i++) {
				strncat(nb, nm[i] ? nm[i] : "(null)", sizeof(nb) - strlen(nb) - 2);
				strncat(nb, ",", sizeof(nb) - strlen(nb) - 1);
			}
			line("nw_names", "cnt=%u list=%s", cnt, nb);
			void *ifs = NULL;
			int afs[4] = { 0, 2, 10, -1 };
			for (int i = 0; i < 4 && !ifs; i++)
				ifs = first ? first(st, afs[i]) : NULL;
			if (ifs) {
				line("nw_firstif", "name=%s flags=%x gen=%llu reach=%x",
				    ifname && ifname(ifs) ? ifname(ifs) : "(null)",
				    ifflags ? ifflags(ifs) : 999,
				    (unsigned long long)(ifgen ? ifgen(ifs) : 999),
				    ifreach ? ifreach(ifs) : 999);
			} else {
				line("nw_firstif", "NULL");
			}
			if (rel)
				rel(st);
		}
	}
	fork_case("fc_nwigen_null", 201);
	fork_case("fc_nwiifgen_null", 202);
	fork_case("fc_nwiflags_null", 203);
	fork_case("fc_nwiifname_null", 204);
	fork_case("fc_nwireach0_null", 205);
	fork_case("fc_nwireach2_null", 206);
	fork_case("fc_nwiifreac_null", 207);
	fork_case("fc_nwicmp_nn", 208);
	fork_case("fc_nwifirst0_null", 209);
	fork_case("fc_nwifirst2_null", 210);
	fork_case("fc_nwigetif_en0_null", 211);
	fork_case("fc_nwigetif_nullname", 212);
	fork_case("fc_nwinext_null", 213);
	fork_case("fc_nwivpn_null", 214);
	fork_case("fc_nwisig0_null", 215);
	fork_case("fc_nwisig10_null", 216);
	fork_case("fc_nwisig999_null", 217);
	fork_case("fc_nwisig_nulllen", 218);
	fork_case("fc_nwidsig_null", 219);
	fork_case("fc_nwidsig_nulllen", 220);
	fork_case("fc_nwinames_null0", 221);
	fork_case("fc_nwinames_nullarr", 222);
	fork_case("fc_nwirelease_null", 223);
	fork_case("fc_nwiack_nullnull", 224);
	fork_case("fc_nwiack_nullstr", 225);
	fork_case("fc_dnsack_nullnull", 226);
	fork_case("fc_dnsack_nullstr", 227);
	fork_case("fc_freerelease_dns_null", 230);
	fork_case("fc_freerelease_proxy_null", 231);

	/* config_agent_info behaviour */
	{
		bool (*isdns)(const void *) = (void*)S("is_config_agent_type_dns");
		bool (*isproxy)(const void *) = (void*)S("is_config_agent_type_proxy");
		xpc_object_t (*cadns)(const void *) = (void*)S("config_agent_copy_dns_information");
		xpc_object_t (*caproxy)(const void *) = (void*)S("config_agent_copy_proxy_information");
		xpc_object_t (*getns)(xpc_object_t) = (void*)S("config_agent_get_dns_nameservers");
		xpc_object_t (*getsearch)(xpc_object_t) = (void*)S("config_agent_get_dns_searchdomains");
		xpc_object_t (*updproxy)(xpc_object_t) = (void*)S("config_agent_update_proxy_information");
		void (*freedns)(xpc_object_t) = (void*)S("config_agent_free_dns_information");
		const void *(*ncad)(const void *, uint64_t *) = (void*)S("_nwi_config_agent_copy_data");
		static const char *dnsplist =
			"<?xml version=\"1.0\" encoding=\"UTF-8\"?>\n"
			"<!DOCTYPE plist PUBLIC \"-//Apple//DTD PLIST 1.0//EN\" \"http://www.apple.com/DTDs/PropertyList-1.0.dtd\">\n"
			"<plist version=\"1.0\"><dict>"
			"<key>NameServers</key><array><string>1.1.1.1</string><string>8.8.8.8</string></array>"
			"<key>SearchDomains</key><array><string>example.com</string></array>"
			"</dict></plist>\n";
		static const char *proxyplist =
			"<?xml version=\"1.0\" encoding=\"UTF-8\"?>\n"
			"<!DOCTYPE plist PUBLIC \"-//Apple//DTD PLIST 1.0//EN\" \"http://www.apple.com/DTDs/PropertyList-1.0.dtd\">\n"
			"<plist version=\"1.0\"><dict><key>Enabled</key><true/><key>HTTPProxy</key><string>proxy.example.com</string></dict></plist>\n";
		line("ca_isdns_null", "%d", isdns ? isdns(NULL) : -9);
		line("ca_isproxy_null", "%d", isproxy ? isproxy(NULL) : -9);
		line("ca_cadns_null", "%s", cadns ? xtype(cadns(NULL)) : "?");
		line("ca_caproxy_null", "%s", caproxy ? xtype(caproxy(NULL)) : "?");
		line("ca_getns_null", "%s", getns ? xtype(getns(NULL)) : "?");
		line("ca_getsearch_null", "%s", getsearch ? xtype(getsearch(NULL)) : "?");
		line("ca_updproxy_null", "%s", updproxy ? xtype(updproxy(NULL)) : "?");
		struct x_netagent *a = mkagent("SystemConfig", "DNSAgent", "testdns", dnsplist);
		line("ca_isdns_good", "%d/%d", isdns ? isdns(a) : -9, isproxy ? isproxy(a) : -9);
		xpc_object_t d = cadns ? cadns(a) : NULL;
		line("ca_cadns_good", "%s", xtype(d));
		if (d && getns && getsearch) {
			xpc_object_t ns = getns(d);
			unsigned long cnt = (ns && xpc_get_type(ns) == XPC_TYPE_ARRAY) ? xpc_array_get_count(ns) : 999;
			const char *e0 = (ns && xpc_get_type(ns) == XPC_TYPE_ARRAY) ? xpc_array_get_string(ns, 0) : "?";
			line("ca_getns_good", "type=%s cnt=%lu e0=%s", xtype(ns), cnt, e0 ? e0 : "(null)");
			xpc_object_t sd = getsearch(d);
			cnt = (sd && xpc_get_type(sd) == XPC_TYPE_ARRAY) ? xpc_array_get_count(sd) : 999;
			e0 = (sd && xpc_get_type(sd) == XPC_TYPE_ARRAY) ? xpc_array_get_string(sd, 0) : "?";
			line("ca_getsearch_good", "type=%s cnt=%lu e0=%s", xtype(sd), cnt, e0 ? e0 : "(null)");
			if (freedns)
				freedns(d);
			line("ca_freedns_good", "returned");
		}
		struct x_netagent *b = mkagent("Other", "DNSAgent", "x", dnsplist);
		line("ca_wrongdom", "isdns=%d copy=%s", isdns ? isdns(b) : -9, cadns ? xtype(cadns(b)) : "?");
		struct x_netagent *c = mkagent("SystemConfig", "DNSAgent(m)", "x", dnsplist);
		line("ca_multicasttype", "isdns=%d copy=%s", isdns ? isdns(c) : -9, cadns ? xtype(cadns(c)) : "?");
		struct x_netagent *e = mkagent("SystemConfig", "DNSAgent", "x", NULL);
		line("ca_nodata", "isdns=%d copy=%s", isdns ? isdns(e) : -9, cadns ? xtype(cadns(e)) : "?");
		struct x_netagent *f = mkagent("SystemConfig", "DNSAgent", "x", "not a plist at all");
		line("ca_garbage", "%s", cadns ? xtype(cadns(f)) : "?");
		struct x_netagent *g = mkagent("SystemConfig", "ProxyAgent", "p", proxyplist);
		line("ca_isproxy_good", "%d/%d", isproxy ? isproxy(g) : -9, isdns ? isdns(g) : -9);
		xpc_object_t px = caproxy ? caproxy(g) : NULL;
		line("ca_caproxy_good", "%s", xtype(px));
		line("ca_updproxy_plain", "%s", updproxy ? xtype(updproxy(px)) : "?");
		xpc_object_t dict = xpc_dictionary_create(NULL, NULL, 0);
		uint8_t ub[16] = { 1,2,3,4,5,6,7,8,9,10,11,12,13,14,15,16 };
		xpc_dictionary_set_data(dict, "OutOfBandDataUUID", ub, 16);
		line("ca_updproxy_uuid", "%s", updproxy ? xtype(updproxy(dict)) : "?");
		xpc_release(dict);
		if (px)
			xpc_release(px);
		xpc_object_t s = xpc_string_create("hello");
		line("ca_getns_string", "%s/%s", getns ? xtype(getns(s)) : "?", getsearch ? xtype(getsearch(s)) : "?");
		xpc_release(s);
		xpc_object_t d2 = xpc_dictionary_create(NULL, NULL, 0);
		line("ca_getns_emptydict", "%s", getns ? xtype(getns(d2)) : "?");
		xpc_dictionary_set_string(d2, "NameServers", "notarray");
		line("ca_getns_weirdval", "%s", getns ? xtype(getns(d2)) : "?");
		uint64_t len = 777;
		const void *bufp = ncad ? ncad(NULL, &len) : (void *)1;
		line("ca_ncad_nullagent", "nul=%d len=%llu", bufp == NULL, (unsigned long long)len);
		line("ca_ncad_nulllen", "nul=%d", ncad ? ncad(a, NULL) == NULL : -9);
		len = 777;
		bufp = ncad ? ncad(a, &len) : (void *)1;
		line("ca_ncad_fakeagent", "nul=%d len=%llu", bufp == NULL, (unsigned long long)len);
		if (bufp && bufp != (void *)1)
			free((void *)bufp);
		xpc_release(d2);
		free(a); free(b); free(c); free(e); free(f); free(g);
	}
	{
		void (*fp1)(void) = (void*)S("_libSC_info_fork_prepare");
		void (*fp2)(void) = (void*)S("_libSC_info_fork_parent");
		void (*fp3)(void) = (void*)S("_libSC_info_fork_child");
		if (fp1) fp1();
		if (fp2) fp2();
		if (fp3) fp3();
		line("ca_forkhooks", "returned");
	}
}

/* ---- sysconf / confstr / misc ---- */
static void misc_section(void)
{
	for (int sc = -2; sc <= 205; sc++) {
		errno = 42;
		long v = sysconf(sc);
		char t[32];
		snprintf(t, sizeof t, "sysconf_%d", sc);
		line(t, "%ld,%d", v, errno);
	}
	{
		int cs[] = { -1, 0, 1, 2, 3, 4, 5, 6, 7, 8, 9, 10, 11, 12, 13, 14,
			15, 16, 17, 18, 19, 20, 21, 22, 23, 24, 25, 26, 27, 28, 29,
			30, 31, 32, 33, 34, 35, 36, 100, 65536, 65537, 65538, 65539 };
		for (unsigned i = 0; i < sizeof(cs) / sizeof(cs[0]); i++) {
			char buf[512], t[40];
			memset(buf, 'X', sizeof buf);
			errno = 42;
			size_t r = confstr(cs[i], buf, sizeof buf);
			snprintf(t, sizeof t, "confstr_%d", cs[i]);
			line(t, "ret=%zu errno=%d buf=%s", r, errno, r ? buf : "(empty)");
		}
		char buf[64];
		memset(buf, 'X', sizeof buf);
		errno = 42;
		size_t r = confstr(_CS_PATH, buf, 5);
		line("confstr_path_len5", "ret=%zu errno=%d buf=%s", r, errno, buf);
		memset(buf, 'X', sizeof buf);
		errno = 42;
		r = confstr(_CS_PATH, buf, 1);
		line("confstr_path_len1", "ret=%zu errno=%d buf0=%d", r, errno, buf[0]);
		memset(buf, 'X', sizeof buf);
		errno = 42;
		r = confstr(_CS_PATH, buf, 30);
		line("confstr_path_len30", "ret=%zu errno=%d buf=%s", r, errno, buf);
		errno = 42;
		r = confstr(_CS_PATH, NULL, 0);
		line("confstr_path_null0", "ret=%zu errno=%d", r, errno);
		errno = 42;
		r = confstr(_CS_PATH, NULL, 100);
		line("confstr_path_null100", "ret=%zu errno=%d", r, errno);
		errno = 42;
		r = confstr(9999, NULL, 0);
		line("confstr_bad_null0", "ret=%zu errno=%d", r, errno);
	}
	line("getdtablesize", "%d", getdtablesize());
	line("getpagesize", "%d", getpagesize());
	{
		int negs[] = { -100, -3, -2, -1, 0, 1, 2, 3, 4, 100 };
		for (unsigned i = 0; i < sizeof(negs) / sizeof(negs[0]); i++) {
			double la[6];
			char cats[8], t[40];
			for (int j = 0; j < 6; j++)
				la[j] = -9;
			errno = 42;
			int r = getloadavg(la, negs[i]);
			for (int j = 0; j < 6; j++)
				cats[j] = la[j] >= 0 ? '1' : '0';
			cats[6] = 0;
			snprintf(t, sizeof t, "getloadavg_%d", negs[i]);
			line(t, "r=%d errno=%d cats=%s", r, errno, cats);
		}
		double lb[3] = { -9, -9, -9 };
		line("getloadavg_null0", "r=%d", getloadavg(NULL, 0));
		(void)lb;
	}
	fork_case("fc_getloadavg_null3", 228);
	fork_case("fc_nwiforcerefresh", 229);
}

int main(int argc, char **argv)
{
	for (int i = 1; i < argc; i++) {
		if (strcmp(argv[i], "--check") == 0)
			check_mode = 1;
		else if (check_mode && golden_path == NULL)
			golden_path = argv[i];
		else if (check_mode)
			variants_path = argv[i];
	}
	notify_section();
	conf_section();
	misc_section();
	line("end", "1");
	fputs(outbuf, stdout);
	return check_mode ? check_output() : 0;
}
