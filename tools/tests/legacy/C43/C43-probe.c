/* SPDX-License-Identifier: MPL-2.0
 * C43 differential probe: dyld runtime surface used by unmodified macOS
 * binaries: _dyld_* introspection, dlopen/dlsym/dlerror/dladdr and the
 * DYLD_* environment variables.  One deterministic line per check, compared
 * host golden vs guest.  Usage:
 *   C43probe [libdir]
 *   C43probe --check <golden> <variants> [libdir]
 *   C43probe --child <case> <libdir>        (internal)
 */
#include <dlfcn.h>
#include <dirent.h>
#include <errno.h>
#include <limits.h>
#include <mach-o/dyld.h>
#include <mach-o/loader.h>
#include <poll.h>
#include <signal.h>
#include <stdarg.h>
#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <sys/wait.h>
#include <unistd.h>
#include <uuid/uuid.h>

extern intptr_t _dyld_get_image_slide(const struct mach_header *mh);
extern bool _dyld_get_image_uuid(const struct mach_header *mh, uuid_t uuid);
extern bool _dyld_is_memory_immutable(const void *addr, size_t length);
extern const void *_dyld_get_shared_cache_range(size_t *length);
extern bool _dyld_get_shared_cache_uuid(uuid_t uuid);
extern const char *dyld_image_path_containing_address(const void *address);

static char g_out[65536];
static size_t g_outlen;
static char g_self[PATH_MAX];
static char g_default_libdir[] = "/usr/local/share/C43";

static void
emitf(const char *fmt, ...)
{
	va_list ap;
	va_start(ap, fmt);
	int n = vsnprintf(g_out + g_outlen, sizeof(g_out) - g_outlen, fmt, ap);
	va_end(ap);
	if (n > 0) {
		size_t add = (size_t)n < sizeof(g_out) - g_outlen ? (size_t)n : sizeof(g_out) - g_outlen - 1;
		g_outlen += add;
	}
}

/* In --check mode each line is also streamed to stderr as it is produced, so a
 * guest crash still shows the last check reached in the serial log. */
static int g_trace;

static void
chk(const char *name, long long v)
{
	size_t before = g_outlen;
	emitf("c43.%s=%lld\n", name, v);
	if (g_trace) {
		fwrite(g_out + before, 1, g_outlen - before, stderr);
		fflush(stderr);
	}
}

static void
chks(const char *name, const char *v)
{
	size_t before = g_outlen;
	emitf("c43.%s=%s\n", name, v);
	if (g_trace) {
		fwrite(g_out + before, 1, g_outlen - before, stderr);
		fflush(stderr);
	}
}

static void
chkb(const char *name, bool v)
{
	chk(name, v ? 1 : 0);
}

static const char *
base(const char *p)
{
	const char *s = strrchr(p, '/');
	return s ? s + 1 : p;
}

static bool
image_contains(const struct mach_header *mh, const void *addr)
{
	if (mh == NULL)
		return false;
	uintptr_t a = (uintptr_t)addr;
	uintptr_t p = (uintptr_t)mh;
	const struct mach_header_64 *m = (const struct mach_header_64 *)mh;
	const uint8_t *cmds = (const uint8_t *)(m + 1);
	uint64_t text_vmaddr = 0;
	for (uint32_t i = 0; i < m->ncmds; i++) {
		const struct load_command *lc = (const struct load_command *)cmds;
		if (lc->cmd == LC_SEGMENT_64) {
			const struct segment_command_64 *seg = (const struct segment_command_64 *)lc;
			if (strcmp(seg->segname, "__TEXT") == 0) {
				text_vmaddr = seg->vmaddr;
				break;
			}
		}
		cmds += lc->cmdsize;
	}
	cmds = (const uint8_t *)(m + 1);
	for (uint32_t i = 0; i < m->ncmds; i++) {
		const struct load_command *lc = (const struct load_command *)cmds;
		if (lc->cmd == LC_SEGMENT_64) {
			const struct segment_command_64 *seg = (const struct segment_command_64 *)lc;
			uintptr_t start = p + (uintptr_t)(seg->vmaddr - text_vmaddr);
			if (a >= start && a < start + seg->vmsize)
				return true;
		}
		cmds += lc->cmdsize;
	}
	return false;
}

static intptr_t
find_image_index(const struct mach_header *mh)
{
	uint32_t n = _dyld_image_count();
	for (uint32_t i = 0; i < n; i++) {
		if (_dyld_get_image_header(i) == mh)
			return (intptr_t)i;
	}
	return -1;
}

static const struct mach_header *
find_image_by_name(const char *needle)
{
	uint32_t n = _dyld_image_count();
	for (uint32_t i = 0; i < n; i++) {
		const char *nm = _dyld_get_image_name(i);
		if (nm && strstr(nm, needle))
			return _dyld_get_image_header(i);
	}
	return NULL;
}

static int g_addcount, g_remcount;
static void
add_cb(const struct mach_header *mh, intptr_t slide)
{
	(void)mh;
	(void)slide;
	g_addcount++;
}

static void
rem_cb(const struct mach_header *mh, intptr_t slide)
{
	(void)mh;
	(void)slide;
	g_remcount++;
}

static const char *const g_syms[] = {
	"_dyld_image_count",
	"_dyld_get_image_header",
	"_dyld_get_image_vmaddr_slide",
	"_dyld_get_image_name",
	"_dyld_get_image_slide",
	"_dyld_get_image_header_containing_address",
	"_dyld_image_containing_address",
	"_dyld_get_image_uuid",
	"_dyld_is_memory_immutable",
	"_dyld_register_func_for_add_image",
	"_dyld_register_func_for_remove_image",
	"_dyld_objc_notify_register",
	"_dyld_get_shared_cache_uuid",
	"_dyld_get_shared_cache_range",
	"_dyld_shared_cache_contains_path",
	"_dyld_get_all_image_infos",
	"_dyld_shared_cache_available",
	"_dyld_get_image_platform",
	"dyld_image_path_containing_address",
	"_dyld_process_info_create",
	"_dyld_process_info_release",
	"_dyld_process_info_for_each_image",
	"_NSGetExecutablePath",
	"dlopen",
	"dlsym",
	"dlclose",
	"dlerror",
	"dladdr",
	"dlopen_preflight",
	NULL
};

static void
introspection_checks(void)
{
	uint32_t n = _dyld_image_count();
	chkb("image_count_positive", n > 0);

	const char *name0 = _dyld_get_image_name(0);
	const struct mach_header *hdr0 = _dyld_get_image_header(0);
	chkb("image0_name_basename_is_exe", name0 && strcmp(base(name0), base(g_self)) == 0);
	chkb("image0_header_contains_main", image_contains(hdr0, (const void *)&introspection_checks));

	Dl_info di;
	memset(&di, 0, sizeof(di));
	int dr = dladdr((const void *)&introspection_checks, &di);
	chkb("dladdr_main_ok", dr != 0);
	chkb("image0_header_eq_dladdr_fbase", dr != 0 && di.dli_fbase == (void *)hdr0);
	chkb("dladdr_main_fname_basename_eq_image0", dr != 0 && di.dli_fname && name0 &&
	    strcmp(base(di.dli_fname), base(name0)) == 0);

	chkb("slide0_matches_vmaddr", _dyld_get_image_slide(hdr0) == _dyld_get_image_vmaddr_slide(0));

	bool all_abs = true, all_unique = true;
	for (uint32_t i = 0; i < n; i++) {
		const char *nm = _dyld_get_image_name(i);
		if (nm == NULL || nm[0] != '/')
			all_abs = false;
		for (uint32_t j = 0; j < i; j++) {
			const char *om = _dyld_get_image_name(j);
			if (nm && om && strcmp(nm, om) == 0)
				all_unique = false;
		}
	}
	chkb("names_all_absolute", all_abs);
	chkb("names_unique", all_unique);

	bool inv = _dyld_get_image_header(n) == NULL && _dyld_get_image_name(n) == NULL &&
	    _dyld_get_image_vmaddr_slide(n) == 0;
	chkb("invalid_index", inv);

	uuid_t u;
	memset(u, 0, sizeof(u));
	bool uok = _dyld_get_image_uuid(hdr0, u);
	chkb("uuid0_ok", uok);
	chkb("uuid0_nonzero", uok && !uuid_is_null(u));
	const struct mach_header *lsh = find_image_by_name("libSystem");
	memset(u, 0, sizeof(u));
	bool luok = lsh && _dyld_get_image_uuid(lsh, u);
	chkb("uuid_libsystem_ok", luok && !uuid_is_null(u));

	const struct mach_header *lsh2 = find_image_by_name("libSystem");
	chkb("libsystem_image_found", lsh2 != NULL);

	int stackvar = 0;
	chkb("immutable_main_text", _dyld_is_memory_immutable((const void *)&introspection_checks, 4));
	chkb("immutable_stack", _dyld_is_memory_immutable(&stackvar, 4));

	char small[4];
	uint32_t sz = sizeof(small);
	int sr = _NSGetExecutablePath(small, &sz);
	chkb("exec_path_short_neg1", sr == -1);
	chkb("exec_path_short_size", sz > sizeof(small));
	char full[PATH_MAX];
	sz = sizeof(full);
	sr = _NSGetExecutablePath(full, &sz);
	chkb("exec_path_exact_ok", sr == 0 && strcmp(full, g_self) == 0);

	const struct mach_header *mh_malloc = _dyld_get_image_header_containing_address((const void *)&malloc);
	chkb("header_containing_malloc_nonnull", mh_malloc != NULL);
	Dl_info d2;
	memset(&d2, 0, sizeof(d2));
	int dr2 = dladdr((const void *)&malloc, &d2);
	chkb("header_containing_malloc_eq_dladdr", dr2 != 0 && d2.dli_fbase == (void *)mh_malloc);
	chkb("dladdr_malloc_ok", dr2 != 0);
	const char *pc = name0 ? dyld_image_path_containing_address((const void *)&introspection_checks) : NULL;
	chkb("path_containing_main_eq_name0", pc && name0 && strcmp(pc, name0) == 0);
	chkb("image_containing_main", _dyld_image_containing_address((const void *)&introspection_checks));

	size_t clen = 0x1234;
	const void *cr = _dyld_get_shared_cache_range(&clen);
	chkb("cache_range_present", cr != NULL && clen != 0);
	uuid_t cu;
	memset(cu, 0, sizeof(cu));
	chkb("cache_uuid_present", _dyld_get_shared_cache_uuid(cu) && !uuid_is_null(cu));

	for (const char *const *s = g_syms; *s; s++) {
		(void)dlerror();
		bool present = dlsym(RTLD_DEFAULT, *s) != NULL;
		(void)dlerror();
		emitf("c43.sym.%s=%d\n", *s + (**s == '_' ? 1 : 0), present ? 1 : 0);
	}
}

static void
dlopen_checks(const char *libdir)
{
	chkb("dlerror_initial_null", dlerror() == NULL);

	void *h1 = dlopen("libSystem.B.dylib", RTLD_LAZY);
	chkb("libsystem_leaf_nonnull", h1 != NULL);
	void *h2 = dlopen("/usr/lib/libSystem.B.dylib", RTLD_LAZY);
	chkb("libsystem_path_nonnull", h2 != NULL);
	chkb("libsystem_same_handle", h1 == h2);
	chkb("dlsym_malloc_eq", dlsym(h1, "malloc") == (void *)&malloc);

	void *ms = dlsym(h1, "no_such_symbol_xyz");
	const char *me = dlerror();
	chkb("dlsym_missing_null", ms == NULL);
	chkb("dlsym_missing_msg_symbol_not_found", me && strstr(me, "symbol not found") != NULL);
	chkb("dlsym_missing_msg_has_name", me && strstr(me, "no_such_symbol_xyz") != NULL);

	void *hm = dlopen("/nonexistent/libnope.dylib", RTLD_LAZY);
	const char *mm = dlerror();
	chkb("missing_dylib_null", hm == NULL);
	chkb("missing_dylib_msg_has_path", mm && strstr(mm, "/nonexistent/libnope.dylib") != NULL);
	chkb("missing_dylib_msg_has_reason", mm && (strstr(mm, "not found") || strstr(mm, "no such file")));
	chks("missing_dylib_msg_kind", mm && strstr(mm, "tried:") ? "tried" : "notfound");

	void *hn = dlopen("/usr/lib/libSystem.B.dylib", RTLD_LAZY | RTLD_NOLOAD);
	chkb("noload_loaded_nonnull_same", hn != NULL && hn == h1);
	void *hn2 = dlopen("/nonexistent/libnope.dylib", RTLD_LAZY | RTLD_NOLOAD);
	chkb("noload_missing_null", hn2 == NULL);
	(void)dlerror();

	chkb("dlsym_rtld_default_malloc", dlsym(RTLD_DEFAULT, "malloc") == (void *)&malloc);
	chkb("dlsym_rtld_main_only_main", dlsym(RTLD_MAIN_ONLY, "main") != NULL);
	chkb("dlsym_rtld_next_malloc", dlsym(RTLD_NEXT, "malloc") == (void *)&malloc);
	chkb("dlsym_rtld_self_malloc", dlsym(RTLD_SELF, "malloc") != NULL);

	void *hself = dlopen(g_self, RTLD_LAZY | RTLD_NOLOAD);
	chkb("dlopen_self_noload_nonnull", hself != NULL);

	Dl_info d3;
	memset(&d3, 0, sizeof(d3));
	chkb("dladdr_bogus_zero", dladdr((const void *)1, &d3) == 0);
	chkb("preflight_self", dlopen_preflight(g_self) != 0);
	chkb("preflight_missing", dlopen_preflight("/nonexistent/libnope.dylib") == 0);
	(void)dlerror();

	char path[PATH_MAX];
	snprintf(path, sizeof(path), "%s/libC43env.dylib", libdir);
	uint32_t before = _dyld_image_count();
	void *hl = dlopen(path, RTLD_NOW | RTLD_LOCAL);
	uint32_t after_open = _dyld_image_count();
	chkb("local_open_nonnull", hl != NULL);
	chk("open_image_delta", (long long)after_open - (long long)before);
	chkb("local_marker_hidden", dlsym(RTLD_DEFAULT, "c43_env_marker") == NULL);
	(void)dlerror();
	void *hg = dlopen(path, RTLD_NOW | RTLD_GLOBAL);
	chkb("global_promote_same_handle", hg == hl);
	chkb("global_marker_visible", dlsym(RTLD_DEFAULT, "c43_env_marker") != NULL);
	void *mk = dlsym(hg, "c43_env_marker");
	const struct mach_header *markh = mk ? _dyld_get_image_header_containing_address(mk) : NULL;
	intptr_t envidx = find_image_index(markh);
	chkb("opened_image_in_list", envidx >= 0);
	if (envidx >= 0) {
		const char *nm = _dyld_get_image_name((uint32_t)envidx);
		chkb("opened_image_name", nm && strcmp(base(nm), "libC43env.dylib") == 0);
	}
	int c1 = dlclose(hl);
	int c2 = dlclose(hg);
	chkb("dlclose_ok", c1 == 0 && c2 == 0);
	chk("final_image_delta", (long long)_dyld_image_count() - (long long)before);

	uint32_t ic = _dyld_image_count();
	g_addcount = 0;
	_dyld_register_func_for_add_image(add_cb);
	chk("add_cb_initial_eq_image_count", g_addcount == (int)ic);
	g_remcount = 0;
	_dyld_register_func_for_remove_image(rem_cb);
	void *ha = dlopen(path, RTLD_NOW | RTLD_LOCAL);
	chk("add_cb_delta_on_open", g_addcount - (int)ic);
	dlclose(ha);
	chk("remove_cb_on_close", g_remcount);
}

struct childres {
	int v;
	char out[4096];
	char err[524288];
};

static volatile pid_t g_child;

static void
alarm_handler(int sig)
{
	(void)sig;
	if (g_child > 0)
		kill(g_child, SIGKILL);
}

static int
run_child(const char *libdir, const char *cname, const char *k1, const char *v1,
    const char *k2, const char *v2, struct childres *r)
{
	memset(r, 0, sizeof(*r));
	char e1[2048], e2[2048];
	const char *envp[6];
	int ne = 0;
	envp[ne++] = "PATH=/usr/bin:/bin";
	envp[ne++] = "HOME=/nonexistent-home";
	if (k1) {
		snprintf(e1, sizeof(e1), "%s=%s", k1, v1);
		envp[ne++] = e1;
	}
	if (k2) {
		snprintf(e2, sizeof(e2), "%s=%s", k2, v2);
		envp[ne++] = e2;
	}
	envp[ne] = NULL;

	int op[2], ep[2];
	if (pipe(op) != 0 || pipe(ep) != 0)
		return -1;
	pid_t pid = fork();
	if (pid == 0) {
		dup2(op[1], 1);
		dup2(ep[1], 2);
		close(op[0]);
		close(op[1]);
		close(ep[0]);
		close(ep[1]);
		if (chdir("/") != 0)
			_exit(126);
		char *argv[] = {g_self, "--child", (char *)cname, (char *)libdir, NULL};
		execve(g_self, argv, (char *const *)envp);
		_exit(127);
	}
	close(op[1]);
	close(ep[1]);
	g_child = pid;
	struct sigaction sa, old;
	memset(&sa, 0, sizeof(sa));
	sa.sa_handler = alarm_handler;
	sigaction(SIGALRM, &sa, &old);
	alarm(120);
	size_t olen = 0, elen = 0;
	int open_fds = 2;
	struct pollfd pfd[2] = {{op[0], POLLIN, 0}, {ep[0], POLLIN, 0}};
	while (open_fds > 0) {
		int pr = poll(pfd, 2, 5000);
		if (pr <= 0)
			break;
		for (int i = 0; i < 2; i++) {
			if (pfd[i].fd < 0 || !(pfd[i].revents & (POLLIN | POLLHUP | POLLERR)))
				continue;
			char buf[8192];
			ssize_t n = read(pfd[i].fd, buf, sizeof(buf));
			if (n <= 0) {
				close(pfd[i].fd);
				pfd[i].fd = -1;
				open_fds--;
				continue;
			}
			if (i == 0) {
				size_t room = sizeof(r->out) - 1 - olen;
				size_t cp = (size_t)n < room ? (size_t)n : room;
				memcpy(r->out + olen, buf, cp);
				olen += cp;
			} else {
				size_t room = sizeof(r->err) - 1 - elen;
				size_t cp = (size_t)n < room ? (size_t)n : room;
				memcpy(r->err + elen, buf, cp);
				elen += cp;
			}
		}
	}
	alarm(0);
	sigaction(SIGALRM, &old, NULL);
	int status = 0;
	waitpid(pid, &status, 0);
	g_child = 0;
	r->out[olen] = 0;
	r->err[elen] = 0;
	const char *v = strstr(r->out, "v=");
	r->v = v ? atoi(v + 2) : -1;
	return 0;
}

static int
child_main(const char *cname, const char *libdir)
{
	(void)libdir;
	int v = 0;
	if (strcmp(cname, "load") == 0)
		v = dlopen("libC43env.dylib", RTLD_LAZY) != NULL;
	else if (strcmp(cname, "fallback") == 0)
		v = dlopen("libC43fb.dylib", RTLD_LAZY) != NULL;
	else if (strcmp(cname, "insert") == 0)
		v = dlsym(RTLD_DEFAULT, "c43_insert_marker") != NULL;
	else if (strcmp(cname, "suffix") == 0)
		v = dlopen("libC43env.dylib", RTLD_LAZY) != NULL;
	else if (strcmp(cname, "root") == 0)
		v = dlopen("/usr/lib/libC43env.dylib", RTLD_LAZY) != NULL;
	else if (strcmp(cname, "framework") == 0)
		v = dlopen("/Frameworks/C43Fw.framework/C43Fw", RTLD_LAZY) != NULL;
	else if (strcmp(cname, "print") == 0)
		v = 1;
	printf("v=%d\n", v);
	fflush(stdout);
	return 0;
}

static void
env_pair(const char *libdir, const char *name, const char *cname,
    const char *k1, const char *v1, const char *k2, const char *v2)
{
	static struct childres a, b;	/* 2x528KB: too big for the 1MB guest stack */
	run_child(libdir, cname, NULL, NULL, NULL, NULL, &a);
	run_child(libdir, cname, k1, v1, k2, v2, &b);
	char nn[128];
	snprintf(nn, sizeof(nn), "%s_noenv", name);
	chk(nn, a.v);
	snprintf(nn, sizeof(nn), "%s_env", name);
	chk(nn, b.v);
}

static bool
err_has(const struct childres *r, const char *needle)
{
	return strstr(r->err, needle) != NULL;
}

/* Mirror a system directory as absolute symlinks so a DYLD_ROOT_PATH child
 * can still load the real libraries. Existing entries are kept. */
static void
mirror_tree(const char *src, const char *dst)
{
	DIR *d = opendir(src);
	if (d == NULL)
		return;
	struct dirent *e;
	while ((e = readdir(d)) != NULL) {
		if (strcmp(e->d_name, ".") == 0 || strcmp(e->d_name, "..") == 0)
			continue;
		char s[PATH_MAX], t[PATH_MAX];
		snprintf(s, sizeof(s), "%s/%s", src, e->d_name);
		snprintf(t, sizeof(t), "%s/%s", dst, e->d_name);
		struct stat st;
		if (lstat(s, &st) != 0)
			continue;
		if (S_ISDIR(st.st_mode)) {
			mkdir(t, 0755);
			mirror_tree(s, t);
		} else {
			struct stat tt;
			if (lstat(t, &tt) == 0)
				continue;
			symlink(s, t);
		}
	}
	closedir(d);
}

static void
env_checks(const char *libdir)
{
	char path[PATH_MAX], sfx[PATH_MAX], root[PATH_MAX], fw[PATH_MAX], root_usr_lib[PATH_MAX];
	snprintf(path, sizeof(path), "%s/libC43env.dylib", libdir);
	snprintf(sfx, sizeof(sfx), "%s/sfx", libdir);
	snprintf(root, sizeof(root), "%s/root", libdir);
	snprintf(fw, sizeof(fw), "%s/Fw", libdir);
	snprintf(root_usr_lib, sizeof(root_usr_lib), "%s/usr/lib", root);

	env_pair(libdir, "library_path", "load", "DYLD_LIBRARY_PATH", libdir, NULL, NULL);
	env_pair(libdir, "fallback_path", "fallback", "DYLD_FALLBACK_LIBRARY_PATH", libdir, NULL, NULL);
	env_pair(libdir, "insert", "insert", "DYLD_INSERT_LIBRARIES", path, NULL, NULL);
	env_pair(libdir, "plain", "insert", "DYLD_LIBRARY_PATH", libdir, NULL, NULL);
	env_pair(libdir, "suffix", "suffix", "DYLD_IMAGE_SUFFIX", "_sfx", "DYLD_LIBRARY_PATH", sfx);
	mirror_tree("/usr/lib", root_usr_lib);
	env_pair(libdir, "root_path", "root", "DYLD_ROOT_PATH", root, NULL, NULL);
	env_pair(libdir, "framework_path", "framework", "DYLD_FRAMEWORK_PATH", fw, NULL, NULL);

	struct childres r;
	run_child(libdir, "print", "DYLD_PRINT_LIBRARIES", "1", NULL, NULL, &r);
	chkb("print_libraries_exe", err_has(&r, base(g_self)));
	chkb("print_libraries_libsystem", err_has(&r, "libSystem"));
	run_child(libdir, "print", "DYLD_PRINT_OPTS", "1", NULL, NULL, &r);
	chk("print_opts_optlines", err_has(&r, "opt[0]") ? 1 : 0);
	run_child(libdir, "print", "DYLD_PRINT_ENV", "1", NULL, NULL, &r);
	chkb("print_env_dyld_print_env", err_has(&r, "DYLD_PRINT_ENV=1"));
	run_child(libdir, "print", "DYLD_PRINT_INITIALIZERS", "1", NULL, NULL, &r);
	chkb("print_initializers_seen", err_has(&r, "initializer"));
}

static void
run_all(const char *libdir)
{
	g_outlen = 0;
	introspection_checks();
	dlopen_checks(libdir);
	env_checks(libdir);
}

static int
check_mode(const char *golden, const char *variants)
{
	FILE *gf = fopen(golden, "r");
	if (gf == NULL) {
		printf("C43-CHECK FAIL cannot open golden %s\n", golden);
		return 1;
	}
	static char gold[65536];
	size_t gl = fread(gold, 1, sizeof(gold) - 1, gf);
	gold[gl] = 0;
	fclose(gf);

	static struct variant {
		char name[128];
		char host[256];
		char guest[256];
	} vars[256];
	int nvars = 0;
	FILE *vf = fopen(variants, "r");
	if (vf != NULL) {
		char line[1024];
		while (fgets(line, sizeof(line), vf) && nvars < 256) {
			char *s = line;
			while (*s == ' ' || *s == '\t')
				s++;
			if (*s == '#' || *s == '\n' || *s == 0)
				continue;
			char reason[512];
			if (sscanf(s, "%127s %255s %255s %511[^\n]", vars[nvars].name, vars[nvars].host,
			    vars[nvars].guest, reason) >= 3)
				nvars++;
		}
		fclose(vf);
	}

	static char goldcopy[65536];
	snprintf(goldcopy, sizeof(goldcopy), "%s", gold);

	int total = 0, matched = 0, nvar = 0, diffs = 0;
	char *save = NULL;
	char *line = strtok_r(gold, "\n", &save);
	while (line != NULL) {
		char *eq = strchr(line, '=');
		const char *hval = eq ? eq + 1 : "";
		char name[160];
		snprintf(name, sizeof(name), "%.*s", eq ? (int)(eq - line) : 0, line);
		const char *mval = "missing";
		static char rest[65536];
		snprintf(rest, sizeof(rest), "%s\n", g_out);
		char *rsave = NULL;
		char *rl = strtok_r(rest, "\n", &rsave);
		size_t namelen = strlen(name);
		while (rl) {
			if (strncmp(rl, name, namelen) == 0 && rl[namelen] == '=') {
				mval = rl + namelen + 1;
				break;
			}
			rl = strtok_r(NULL, "\n", &rsave);
		}
		total++;
		if (strcmp(mval, hval) == 0) {
			matched++;
		} else {
			bool isvar = false;
			for (int i = 0; i < nvars; i++) {
				if (strcmp(vars[i].name, name) == 0 && strcmp(vars[i].host, hval) == 0 &&
				    strcmp(vars[i].guest, mval) == 0) {
					isvar = true;
					printf("C43-VARIANT %s host=%s guest=%s\n", name, hval, mval);
					break;
				}
			}
			if (isvar)
				nvar++;
			else {
				printf("C43-DIFF %s host=%s guest=%s\n", name, hval, mval);
				diffs++;
			}
		}
		line = strtok_r(NULL, "\n", &save);
	}
	/* lines only in the guest run */
	static char rest2[65536];
	snprintf(rest2, sizeof(rest2), "%s\n", g_out);
	char *rsave = NULL;
	char *rl = strtok_r(rest2, "\n", &rsave);
	while (rl) {
		bool found = false;
		const char *p = goldcopy;
		size_t rlname = strcspn(rl, "=");
		while (p && *p) {
			const char *nl = strchr(p, '\n');
			size_t len = nl ? (size_t)(nl - p) : strlen(p);
			if (len > rlname && strncmp(p, rl, rlname) == 0 && p[rlname] == '=') {
				found = true;
				break;
			}
			p = nl ? nl + 1 : NULL;
		}
		if (!found) {
			total++;
			printf("C43-EXTRA %s\n", rl);
			diffs++;
		}
		rl = strtok_r(NULL, "\n", &rsave);
	}
	if (diffs == 0)
		printf("C43-CHECK PASS n=%d matched=%d variants=%d\n", total, matched, nvar);
	else
		printf("C43-CHECK FAIL n=%d matched=%d variants=%d diffs=%d\n", total, matched, nvar, diffs);
	return diffs == 0 ? 0 : 1;
}

int
main(int argc, char **argv)
{
	uint32_t sz = sizeof(g_self);
	if (_NSGetExecutablePath(g_self, &sz) != 0)
		return 2;
	char real[PATH_MAX];
	if (realpath(g_self, real) != NULL)
		snprintf(g_self, sizeof(g_self), "%s", real);

	if (argc >= 4 && strcmp(argv[1], "--child") == 0)
		return child_main(argv[2], argv[3]);

	const char *libdir = g_default_libdir;
	int check = 0;
	const char *golden = NULL, *variants = NULL;
	if (argc >= 4 && strcmp(argv[1], "--check") == 0) {
		check = 1;
		g_trace = 1;
		golden = argv[2];
		variants = argv[3];
		if (argc >= 5)
			libdir = argv[4];
	} else if (argc >= 2) {
		libdir = argv[1];
	}
	static char libabs[PATH_MAX];
	if (realpath(libdir, libabs) != NULL)
		libdir = libabs;

	run_all(libdir);
	if (check)
		return check_mode(golden, variants);
	fputs(g_out, stdout);
	return 0;
}
