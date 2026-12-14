/* SPDX-License-Identifier: MPL-2.0 */
/*
 * C98 differential probe: libsystem_trace (os_log/os_activity/os_signpost),
 * libsystem_sandbox (check/init/query/extensions), libsystem_info
 * (pwd/grp/netdb/ifaddrs) and libsystem_coreservices (dirhelper/sysdir).
 * Same source runs on the macOS host and in the ravynOS guest; output is
 * deterministic and normalized (no pointers, pids, times or user paths).
 *   C98-probe            emit all check lines
 *   C98-probe --check <golden> [variants]
 */
#include <dlfcn.h>
#include <errno.h>
#include <grp.h>
#include <ifaddrs.h>
#include <limits.h>
#include <netdb.h>
#include <net/if.h>
#include <netinet/in.h>
#include <os/activity.h>
#include <os/log.h>
#include <os/signpost.h>
#include <pwd.h>
#include <stdarg.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/socket.h>
#include <sys/types.h>
#include <sys/wait.h>
#include <unistd.h>
#include <mach/mach.h>

#define MAXKV 512
struct kv { char name[256]; char val[768]; };
static struct kv emitted[MAXKV];
static struct kv variants[MAXKV];
static int nemitted, nvariants;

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
		    "c98.%s", name);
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

static const char *
normalize_path(const char *p, char *buf, size_t cap)
{
	const char *home = getenv("HOME");
	size_t hl = home ? strlen(home) : 0;

	if (p == NULL) {
		snprintf(buf, cap, "(null)");
	} else if (hl && strncmp(p, home, hl) == 0) {
		snprintf(buf, cap, "$HOME%s", p + hl);
	} else if (strncmp(p, "/private/var/folders/", 21) == 0 ||
	    strncmp(p, "/var/folders/", 13) == 0) {
		snprintf(buf, cap, "/var/folders/#");
	} else {
		snprintf(buf, cap, "%s", p);
	}
	return buf;
}

/* ---------------- libsystem_trace ---------------- */

static void
trace_section(void)
{
	os_log_t lg = os_log_create("com.eden.c98", "probe");
	os_log_t lg2 = os_log_create("com.eden.c98", "probe");
	os_activity_t act;
	os_activity_id_t id, parent = 12345;
	struct os_activity_scope_state_s scope;
	static int block_ran;
	os_signpost_id_t spid;

	line("t.log.create", "%d", lg != NULL);
	line("t.log.create_same", "%d", lg == lg2);
	line("t.log.default", "%d", OS_LOG_DEFAULT != NULL);
	line("t.enabled.default", "%d", os_log_type_enabled(lg, OS_LOG_TYPE_DEFAULT));
	line("t.enabled.info", "%d", os_log_type_enabled(lg, OS_LOG_TYPE_INFO));
	line("t.enabled.debug", "%d", os_log_type_enabled(lg, OS_LOG_TYPE_DEBUG));
	line("t.enabled.error", "%d", os_log_type_enabled(lg, OS_LOG_TYPE_ERROR));
	line("t.enabled.fault", "%d", os_log_type_enabled(lg, OS_LOG_TYPE_FAULT));
	line("t.enabled.info_short", "%d", os_log_info_enabled(lg));
	line("t.enabled.debug_short", "%d", os_log_debug_enabled(lg));
	{
		bool (*shim)(os_log_t, os_log_type_t) =
		    (void *)dlsym(RTLD_DEFAULT, "os_log_shim_enabled");
		line("t.shim_enabled", "%d",
		    shim ? shim(lg, OS_LOG_TYPE_DEFAULT) : -2);
	}
	os_log(lg, "C98 probe %{public}d", 42);
	os_log_info(lg, "C98 info %{public}d", 43);
	os_log_debug(lg, "C98 debug %{public}d", 44);
	os_log_error(lg, "C98 error %{public}d", 45);
	os_log_fault(lg, "C98 fault %{public}d", 46);
	line("t.emit", "ok");

	act = os_activity_create("c98 activity", OS_ACTIVITY_CURRENT,
	    OS_ACTIVITY_FLAG_DEFAULT);
	line("t.activity.create", "%d", act != NULL);
	id = os_activity_get_identifier(act, &parent);
	line("t.activity.id_nonzero", "%d", id != 0);
	line("t.activity.parent_nonzero", "%d", parent != 0);
	memset(&scope, 0, sizeof(scope));
	os_activity_scope_enter(act, &scope);
	os_activity_scope_leave(&scope);
	line("t.activity.scope", "ok");
	os_activity_initiate("c98 initiate", OS_ACTIVITY_FLAG_DEFAULT, ^{
		block_ran = 1;
	});
	line("t.activity.initiate_ran", "%d", block_ran);
	line("t.signpost.id_null", "0x%llx",
	    (unsigned long long)OS_SIGNPOST_ID_NULL);
	line("t.signpost.id_invalid", "0x%llx",
	    (unsigned long long)OS_SIGNPOST_ID_INVALID);
	line("t.signpost.id_exclusive", "0x%llx",
	    (unsigned long long)OS_SIGNPOST_ID_EXCLUSIVE);
	line("t.signpost.enabled", "%d", os_signpost_enabled(lg));
	spid = os_signpost_id_generate(lg);
	line("t.signpost.id_nonzero", "%d", spid != 0);
	os_signpost_emit_with_type(lg, OS_SIGNPOST_EVENT, spid, "c98 event",
	    "value %d", 1);
	os_signpost_interval_begin(lg, spid, "c98 interval");
	os_signpost_interval_end(lg, spid, "c98 interval");
	line("t.signpost.emit", "ok");
}

/* ---------------- libsystem_info ---------------- */

static void
info_section(void)
{
	struct passwd *pw;
	struct group *gr;
	struct ifaddrs *ifa, *ifp;
	int n, ngroups;
	gid_t groups[16];
	struct addrinfo hints, *res = NULL;
	char host[NI_MAXHOST], serv[NI_MAXSERV];
	struct sockaddr_in sin;

	pw = getpwnam("root");
	line("i.pw_root.nonnull", "%d", pw != NULL);
	if (pw) {
		line("i.pw_root.name", "%s", pw->pw_name);
		line("i.pw_root.uid", "%u", (unsigned)pw->pw_uid);
		line("i.pw_root.gid", "%u", (unsigned)pw->pw_gid);
		line("i.pw_root.dir_abs", "%d", pw->pw_dir && pw->pw_dir[0] == '/');
		line("i.pw_root.shell_abs", "%d",
		    pw->pw_shell && pw->pw_shell[0] == '/');
	}
	pw = getpwuid(0);
	line("i.pw_uid0.name_root", "%d", pw && strcmp(pw->pw_name, "root") == 0);
	pw = getpwnam("c98-no-such-user");
	line("i.pw_missing.null", "%d", pw == NULL);

	gr = getgrgid(0);
	line("i.gr_gid0.nonnull", "%d", gr != NULL);
	if (gr)
		line("i.gr_gid0.gid", "%u", (unsigned)gr->gr_gid);
	gr = getgrnam("c98-no-such-group");
	line("i.gr_missing.null", "%d", gr == NULL);

	setpwent();
	n = 0;
	while (getpwent() != NULL && n < 3)
		n++;
	endpwent();
	line("i.pwent.count_ge1", "%d", n >= 1);
	setgrent();
	n = 0;
	while (getgrent() != NULL && n < 3)
		n++;
	endgrent();
	line("i.grent.count_ge1", "%d", n >= 1);

	ngroups = 16;
	memset(groups, 0, sizeof(groups));
	n = getgrouplist("root", 0, (int *)groups, &ngroups);
	line("i.grouplist.rc_ge0", "%d", n >= 0);
	line("i.grouplist.ngroups_ge1", "%d", ngroups >= 1);

	line("i.ifaddrs.rc", "%d", getifaddrs(&ifa));
	if (ifa) {
		int nlo = 0, nlink = 0, badname = 0;
		for (ifp = ifa; ifp; ifp = ifp->ifa_next) {
			if (ifp->ifa_flags & IFF_LOOPBACK) {
				nlo++;
				if (!ifp->ifa_name || strncmp(ifp->ifa_name, "lo", 2))
					badname++;
			}
			if (ifp->ifa_addr && ifp->ifa_addr->sa_family == AF_LINK)
				nlink++;
		}
		line("i.ifaddrs.loopback_ge1", "%d", nlo >= 1);
		line("i.ifaddrs.loopback_name_lo", "%d", nlo > 0 && badname == 0);
		line("i.ifaddrs.af_link_ge1", "%d", nlink >= 1);
		freeifaddrs(ifa);
		line("i.ifaddrs.free", "ok");
	}

	memset(&hints, 0, sizeof(hints));
	hints.ai_family = AF_INET;
	hints.ai_socktype = SOCK_STREAM;
	hints.ai_flags = AI_NUMERICHOST | AI_NUMERICSERV;
	line("i.gai.numeric.rc", "%d",
	    getaddrinfo("127.0.0.1", "80", &hints, &res));
	if (res) {
		line("i.gai.numeric.family", "%d", res->ai_family);
		line("i.gai.numeric.socktype", "%d", res->ai_socktype);
		line("i.gai.numeric.len", "%d", res->ai_addrlen == sizeof(struct sockaddr_in));
		freeaddrinfo(res);
	}
	memset(&sin, 0, sizeof(sin));
	sin.sin_family = AF_INET;
	sin.sin_port = htons(80);
	sin.sin_addr.s_addr = htonl(INADDR_LOOPBACK);
	memset(host, 0, sizeof(host));
	memset(serv, 0, sizeof(serv));
	line("i.gni.numeric.rc", "%d",
	    getnameinfo((struct sockaddr *)&sin, sizeof(sin), host, sizeof(host),
	    serv, sizeof(serv), NI_NUMERICHOST | NI_NUMERICSERV));
	line("i.gni.numeric.host", "%s", host);
	line("i.gni.numeric.serv", "%s", serv);
	line("i.gai_strerror.noname", "%s", gai_strerror(EAI_NONAME));
}

/* ---------------- libsystem_coreservices ---------------- */

static void
coreservices_section(void)
{
	void *cs = dlopen("/usr/lib/system/libsystem_coreservices.dylib",
	    RTLD_NOW);
	char buf[PATH_MAX], nb[PATH_MAX];
	char *(*dh)(int, char *, size_t);
	char *(*get_suf)(void);
	int (*set_suf)(const char *);
	uint32_t (*start)(int, int);
	uint32_t (*next)(uint32_t, char *);
	uint32_t state;

	line("cs.dlopen", "%d", cs != NULL);
	if (!cs)
		return;
	dh = (void *)dlsym(cs, "_dirhelper");
	get_suf = (void *)dlsym(cs, "_get_user_dir_suffix");
	set_suf = (void *)dlsym(cs, "_set_user_dir_suffix");
	start = (void *)dlsym(cs, "sysdir_start_search_path_enumeration");
	next = (void *)dlsym(cs, "sysdir_get_next_search_path_enumeration");

	{
		char *p;
		memset(buf, 0, sizeof(buf));
		p = dh ? dh(0, buf, sizeof(buf)) : NULL;
		line("cs.dh0.null", "%d", p == NULL);
		line("cs.dh0.path", "%s", p ? normalize_path(p, nb, sizeof(nb)) : "");
		memset(buf, 0, sizeof(buf));
		p = dh ? dh(2, buf, sizeof(buf)) : NULL;
		line("cs.dh2.has_C", "%d",
		    p != NULL && strstr(buf, "/C/") != NULL);
	}

	line("cs.dh_test", "%d", ((int (*)(int))dlsym(cs, "_dirhelper_test"))(0));
	line("cs.dh_remtest", "%d",
	    ((int (*)(int))dlsym(cs, "_dirhelper_remove_test"))(0));

	line("cs.suffix.initial_null", "%d",
	    get_suf == NULL || get_suf() == NULL);
	if (set_suf) {
		char *s;
		line("cs.suffix.set", "%d", set_suf("com.eden.c98"));
		s = get_suf();
		line("cs.suffix.roundtrip", "%d",
		    s && strcmp(s, "com.eden.c98") == 0);
		free(s);
		line("cs.suffix.clear", "%d", set_suf(NULL));
		line("cs.suffix.cleared", "%d", get_suf() == NULL);
	}

	if (start && next) {
		state = start(1 /* APPLICATION */, 65535 /* ALL */);
		line("cs.sysdir.app.state_nonzero", "%d", state != 0);
		memset(buf, 0, sizeof(buf));
		state = next(state, buf);
		line("cs.sysdir.app.first", "%s",
		    normalize_path(buf, nb, sizeof(nb)));
		memset(buf, 0, sizeof(buf));
		state = next(state, buf);
		line("cs.sysdir.app.second", "%s",
		    normalize_path(buf, nb, sizeof(nb)));
		state = start(13 /* CACHES */, 1 /* USER */);
		memset(buf, 0, sizeof(buf));
		state = next(state, buf);
		line("cs.sysdir.caches_user.first", "%s",
		    normalize_path(buf, nb, sizeof(nb)));
	}
}

/* ---------------- libsystem_sandbox ---------------- */

static void
sandbox_section(void)
{
	void *sb = dlopen("/usr/lib/system/libsystem_sandbox.dylib",
	    RTLD_NOW);
	int (*chk)(pid_t, const char *, int, ...);
	char *(*issue)(const char *, const char *, uint64_t);
	int (*consume)(const char *);
	int (*release)(const char *);
	audit_token_t at;
	mach_msg_type_number_t cnt = TASK_AUDIT_TOKEN_COUNT;

	line("sb.dlopen", "%d", sb != NULL);
	if (!sb)
		return;
	chk = (void *)dlsym(sb, "sandbox_check");
	issue = (void *)dlsym(sb, "sandbox_extension_issue_file");
	consume = (void *)dlsym(sb, "sandbox_extension_consume");
	release = (void *)dlsym(sb, "sandbox_extension_release");

	errno = 0;
	line("sb.check.self", "%d", chk(getpid(), "file-read-data", 0));
	errno = 0;
	line("sb.check.pid0", "%d", chk(0, "file-read-data", 0));
	errno = 0;
	line("sb.check.bogus", "%d", chk(getpid(), "c98-bogus-op", 0));
	line("sb.check.bogus_errno", "%d", errno);
	line("sb.check.neg", "%d", chk(-1, "file-read-data", 0));
	{
		pid_t pid = fork();
		if (pid == 0)
			_exit(0);
		if (pid > 0) {
			int st;
			waitpid(pid, &st, 0);
			line("sb.check.dead", "%d", chk(pid, "file-read-data", 0));
		}
	}
	if (task_info(mach_task_self(), TASK_AUDIT_TOKEN,
	    (task_info_t)&at, &cnt) == KERN_SUCCESS) {
		line("sb.check.token", "%d",
		    ((int (*)(audit_token_t, const char *, int, ...))
		    dlsym(sb, "sandbox_check_by_audit_token"))(at,
		    "file-read-data", 0));
	}
	{
		int pfd[2];
		pid_t pid;
		char cbuf[128];
		ssize_t cn = 0, rr;

		if (pipe(pfd) != 0)
			pfd[0] = pfd[1] = -1;
		pid = fork();
		if (pid == 0) {
			char *err = (char *)1;
			int rc;
			close(pfd[0]);
			rc = ((int (*)(const char *, uint64_t, char **))
			    dlsym(sb, "sandbox_init"))("(version 1)(allow default)",
			    0, &err);
			dprintf(pfd[1], "%d %d\n", rc, err == NULL);
			_exit(0);
		}
		close(pfd[1]);
		while ((rr = read(pfd[0], cbuf + cn,
		    sizeof(cbuf) - 1 - (size_t)cn)) > 0)
			cn += rr;
		close(pfd[0]);
		cbuf[cn] = 0;
		{
			int st = 0, cr = -1, ce = -1;
			waitpid(pid, &st, 0);
			sscanf(cbuf, "%d %d", &cr, &ce);
			line("sb.init.allow.rc", "%d", cr);
			line("sb.init.allow.errnull", "%d", ce);
			line("sb.init.allow.exit", "%d",
			    WIFEXITED(st) ? WEXITSTATUS(st) : -1);
		}
	}
	{
		char *err = (char *)1;
		int rc = ((int (*)(const char *, uint64_t, char **))
		    dlsym(sb, "sandbox_init"))("c98-bogus-profile", 0, &err);
		line("sb.init.bogus.rc", "%d", rc);
		line("sb.init.bogus.err_nonnull", "%d", err != NULL && err != (char *)1);
		if (err && err != (char *)1)
			((void (*)(char *))dlsym(sb, "sandbox_free_error"))(err);
	}
	if (issue && consume && release) {
		char *tok = issue("com.apple.app-sandbox.read", "/tmp", 0);
		line("sb.ext.issue_class", "%d",
		    tok == NULL ? 0 : tok == (char *)-1 ? -1 : 1);
		if (tok && tok != (char *)-1) {
			line("sb.ext.consume_issued", "%d", consume(tok));
			line("sb.ext.release_issued", "%d", release(tok));
		}
		line("sb.ext.consume_bogus", "%d", consume("c98-bogus-token"));
		line("sb.ext.release_bogus", "%d", release("c98-bogus-token"));
	}
	{
		int out = -77;
		int rc = ((int (*)(const char *, uint64_t, int *))
		    dlsym(sb, "sandbox_query_approval_policy_for_path"))("/tmp", 0,
		    &out);
		line("sb.query.approval.rc", "%d", rc);
		line("sb.query.approval.out", "%d", out);
	}
}

int
main(int argc, char **argv)
{
	int check = argc >= 3 && strcmp(argv[1], "--check") == 0;
	int n = 0, matched = 0, nvar = 0, diffs = 0, i;

	if (check)
		load_variants(argc >= 4 ? argv[3] : NULL);
	trace_section();
	info_section();
	coreservices_section();
	sandbox_section();

	if (!check) {
		for (i = 0; i < nemitted; i++)
			printf("%s=%s\n", emitted[i].name, emitted[i].val);
		return 0;
	}
	{
		FILE *f = fopen(argv[2], "r");
		char buf[1024];

		if (!f) {
			fprintf(stderr, "C98: cannot open golden %s\n", argv[2]);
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
						printf("C98-DIFF %s host=%s guest=%s\n",
						    buf, eq + 1, emitted[i].val);
					}
				}
				break;
			}
			if (!found) {
				diffs++;
				printf("C98-DIFF %s host=%s guest=(missing)\n",
				    buf, eq + 1);
			}
		}
		fclose(f);
	}
	printf("C98-CHECK %s n=%d matched=%d variants=%d diffs=%d\n",
	    diffs == 0 ? "PASS" : "FAIL", n, matched, nvar, diffs);
	return diffs == 0 ? 0 : 1;
}
