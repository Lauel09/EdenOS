/* SPDX-License-Identifier: MPL-2.0
 * C88 differential probe: the four residual libSystem districts used
 * through libSystem.B only - libcache, libsystem_coreservices,
 * libsystem_sandbox, libsystem_oslog. One deterministic line per check;
 * --check golden [variants] multiset-compares. Machine-specific values
 * (dirhelper hashes, extension tokens, pointers) are reduced to booleans.
 */
#include <cache.h>
#include <sysdir.h>
#include <NSSystemDirectories.h>
#include <os/log.h>
#include <dlfcn.h>
#include <errno.h>
#include <stdarg.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <limits.h>
#include <unistd.h>

/* Private SPI declared by the host .tbd, not by public headers. */
extern char *_dirhelper(int which, char *path, size_t pathlen);
extern char *_dirhelper_relative(int which, char *path, size_t pathlen,
    const char *relative);
extern char *_get_user_dir_suffix(void);
extern int _set_user_dir_suffix(const char *suffix);
extern void _libcoreservices_fork_child(void);
extern int _dirhelper_test(int which);
extern int _dirhelper_remove_test(int which);

/* libcache SPI: struct layouts host-probed by C70 (Docs/compat/C70.md). */
struct cache_info_s {
	uint32_t version;
	uint32_t keys;
	uint32_t values;
	uint32_t accesses;
	uint32_t hits;
	uint32_t reserved;
	uint64_t total_cost;
};
struct cache_info_for_key_s {
	uint8_t valid;
	uint8_t accesses;
};
extern const char *cache_get_name(cache_t *cache);
extern void cache_get(cache_t *cache, void *key, void (^block)(void *value));
extern void cache_set_name(cache_t *cache, const char *name);
extern size_t cache_get_count_hint(cache_t *cache);
extern void cache_set_count_hint(cache_t *cache, size_t hint);
extern size_t cache_get_cost_hint(cache_t *cache);
extern void cache_set_cost_hint(cache_t *cache, size_t hint);
extern size_t cache_get_minimum_values_hint(cache_t *cache);
extern void cache_set_minimum_values_hint(cache_t *cache, size_t hint);
extern void cache_get_info(cache_t *cache, struct cache_info_s *out);
extern int cache_get_info_for_key(cache_t *cache, void *key,
    struct cache_info_for_key_s *out);
extern int cache_get_info_for_keys(cache_t *cache, size_t count, void **keys,
    struct cache_info_for_key_s *out);
extern uintptr_t cache_key_hash_cb_cstring(void *key, void *unused);
extern uintptr_t cache_key_hash_cb_integer(void *key, void *unused);
extern bool cache_key_is_equal_cb_cstring(void *key1, void *key2, void *unused);
extern bool cache_key_is_equal_cb_integer(void *key1, void *key2, void *unused);
extern uintptr_t cache_hash_byte_string(const char *data, size_t bytes);

/* libsystem_sandbox: the macOS 26 SDK no longer declares the private
 * check/extension SPI; the .tbd still exports it. */
enum sandbox_filter_type {
	SANDBOX_FILTER_NONE = 0,
};
extern const unsigned long long SANDBOX_CHECK_NO_REPORT;
extern const unsigned long long SANDBOX_CHECK_CANONICAL;
extern const unsigned long long SANDBOX_CHECK_NO_APPROVAL;
extern const unsigned long long SANDBOX_CHECK_POSIX_READABLE;
extern const unsigned long long SANDBOX_EXTENSION_DEFAULT;
extern const unsigned long long SANDBOX_PROFILE_TYPE_PROCESS;
extern int sandbox_check(pid_t pid, const char *operation,
    enum sandbox_filter_type type, ...);

static char outbuf[1 << 20];
static size_t outlen;
static int check_mode;
static const char *golden_path, *variants_path;

static void
emit(const char *fmt, ...)
{
	va_list ap;
	int n;
	va_start(ap, fmt);
	n = vsnprintf(outbuf + outlen, sizeof(outbuf) - outlen, fmt, ap);
	va_end(ap);
	if (n > 0)
		outlen += (size_t)n < sizeof(outbuf) - outlen ? (size_t)n : sizeof(outbuf) - outlen - 1;
}

static void
line(const char *name, const char *fmt, ...)
{
	char tmp[1024];
	va_list ap;
	va_start(ap, fmt);
	vsnprintf(tmp, sizeof(tmp), fmt, ap);
	va_end(ap);
	emit("c88.%s=%s\n", name, tmp);
	if (getenv("C88_TRACE"))
		fprintf(stderr, "c88.%s=%s\n", name, tmp);
}

/* ---- libcache -------------------------------------------------------- */

static size_t rel_count;
static void
count_release(void *p, void *ud)
{
	(void)p; (void)ud;
	rel_count++;
}

static void
cache_section(void)
{
	cache_attributes_t attrs;
	cache_t *c = NULL;
	void *v = NULL;
	struct cache_info_s info;
	struct cache_info_for_key_s ki, kis[2];
	void *keys[2];
	int rc1;

	memset(&attrs, 0, sizeof(attrs));
	attrs.version = 2;
	attrs.key_hash_cb = cache_key_hash_cb_cstring;
	attrs.key_is_equal_cb = cache_key_is_equal_cb_cstring;
	attrs.key_release_cb = count_release;
	attrs.value_release_cb = count_release;

	line("cache.create.null_name", "%d", cache_create(NULL, &attrs, &c));
	line("cache.create.null_attrs", "%d", cache_create("x", NULL, &c));
	line("cache.create.null_out", "%d", cache_create("x", &attrs, NULL));
	line("cache.create", "%d", cache_create("com.eden.c88", &attrs, &c));
	line("cache.create.nonnull", "%d", c != NULL);
	line("cache.name", "%s", cache_get_name(c));
	cache_set_name(c, "com.eden.c88.renamed");
	line("cache.name.renamed", "%s", cache_get_name(c));
	line("cache.set.a", "%d", cache_set_and_retain(c, "a", "va", 10));
	line("cache.get.a", "%d", cache_get_and_retain(c, "a", &v));
	line("cache.get.a.match", "%d", v != NULL && strcmp((char *)v, "va") == 0);
	{
		__block int calls = 0, match = 0;
		cache_get(c, "a", ^(void *bv) { calls++; match = bv == v; });
		line("cache.get.block.hit", "%d match=%d", calls, match);
		cache_get(c, "zz", ^(void *bv) { (void)bv; calls++; });
		line("cache.get.block.miss", "%d", calls);
	}
	line("cache.get.missing", "%d", cache_get_and_retain(c, "zz", &v));
	cache_get_info(c, &info);
	line("cache.info", "v=%u keys=%u values=%u accesses=%u hits=%u cost=%llu",
	    info.version, info.keys, info.values, info.accesses, info.hits,
	    (unsigned long long)info.total_cost);
	memset(&ki, 0, sizeof(ki));
	line("cache.info_for_key.a", "%d valid=%u accesses=%u",
	    cache_get_info_for_key(c, "a", &ki), ki.valid, ki.accesses);
	keys[0] = "a";
	keys[1] = "zz";
	line("cache.info_for_keys", "%d v0=%u a0=%u v1=%u a1=%u",
	    cache_get_info_for_keys(c, 2, keys, kis),
	    kis[0].valid, kis[0].accesses, kis[1].valid, kis[1].accesses);
	line("cache.set.a.again", "%d", cache_set_and_retain(c, "a", "va", 20));
	line("cache.release.value", "%d", cache_release_value(c, v));
	line("cache.release.value.again", "%d", cache_release_value(c, v));
	line("cache.release.unknown", "%d", cache_release_value(c, "nope"));
	line("cache.get_count_hint", "%zu", cache_get_count_hint(c));
	cache_set_count_hint(c, 7);
	cache_set_cost_hint(c, 70);
	cache_set_minimum_values_hint(c, 700);
	line("cache.hints", "%zu %zu %zu", cache_get_count_hint(c),
	    cache_get_cost_hint(c), cache_get_minimum_values_hint(c));
	line("cache.remove", "%d", cache_remove(c, "a"));
	line("cache.remove.missing", "%d", cache_remove(c, "a"));
	line("cache.get.after_remove", "%d", cache_get_and_retain(c, "a", &v));
	cache_set_and_retain(c, "b", "vb", 1);
	line("cache.released.before_destroy", "%zu", rel_count);
	rc1 = cache_destroy(c);
	line("cache.destroy.retained", "%d", rc1);
	line("cache.hash.empty", "%lx", (unsigned long)cache_hash_byte_string("", 0));
	line("cache.hash.a", "%lx", (unsigned long)cache_hash_byte_string("a", 1));
	line("cache.hash.8", "%lx", (unsigned long)cache_hash_byte_string("abcdefgh", 8));
	line("cache.hash.9", "%lx", (unsigned long)cache_hash_byte_string("abcdefghi", 9));
	line("cache.hash.int5", "%lx", (unsigned long)cache_key_hash_cb_integer((void *)5, NULL));
	line("cache.hash.cstr5", "%lx", (unsigned long)cache_key_hash_cb_cstring("5", NULL));
	line("cache.equal.int", "%d", cache_key_is_equal_cb_integer((void *)5, (void *)5, NULL));
	line("cache.equal.str", "%d", cache_key_is_equal_cb_cstring("x", "x", NULL));
}

/* ---- libsystem_coreservices ----------------------------------------- */

static void
sysdir_walk(const char *tag, sysdir_search_path_directory_t d,
    sysdir_search_path_domain_mask_t m)
{
	char path[PATH_MAX];
	sysdir_search_path_enumeration_state st;
	int n = 0;
	char joined[4096];
	size_t used = 0;

	joined[0] = 0;
	st = sysdir_start_search_path_enumeration(d, m);
	while ((st = sysdir_get_next_search_path_enumeration(st, path)) != 0) {
		int k = snprintf(joined + used, sizeof(joined) - used, "%s%s",
		    used ? "|" : "", path);
		if (k > 0)
			used += (size_t)k;
		if (++n > 12)
			break;
	}
	line(tag, "n=%d %s", n, joined);
}

static void
coreservices_section(void)
{
	char path[PATH_MAX];
	char *r;
	struct stat sb;
	int i;
	int ok_prefix = 0, ok_leaf = 0, ok_mode = 0;
	char *suffix;

	sysdir_walk("cs.sysdir.lib_system", SYSDIR_DIRECTORY_LIBRARY,
	    SYSDIR_DOMAIN_MASK_SYSTEM);
	sysdir_walk("cs.sysdir.lib_local_system", SYSDIR_DIRECTORY_LIBRARY,
	    SYSDIR_DOMAIN_MASK_LOCAL | SYSDIR_DOMAIN_MASK_SYSTEM);
	sysdir_walk("cs.sysdir.lib_all", SYSDIR_DIRECTORY_LIBRARY,
	    SYSDIR_DOMAIN_MASK_ALL);
	sysdir_walk("cs.sysdir.app_all", SYSDIR_DIRECTORY_APPLICATION,
	    SYSDIR_DOMAIN_MASK_ALL);
	sysdir_walk("cs.sysdir.desktop_system", SYSDIR_DIRECTORY_DESKTOP,
	    SYSDIR_DOMAIN_MASK_SYSTEM);
	sysdir_walk("cs.sysdir.bad_dir", (sysdir_search_path_directory_t)0,
	    SYSDIR_DOMAIN_MASK_SYSTEM);
	sysdir_walk("cs.sysdir.bad_mask", SYSDIR_DIRECTORY_LIBRARY,
	    (sysdir_search_path_domain_mask_t)0);

	{
		NSSearchPathEnumerationState ns = NSStartSearchPathEnumeration(
		    NSLibraryDirectory, NSSystemDomainMask);
		path[0] = 0;
		ns = NSGetNextSearchPathEnumeration(ns, path);
		line("cs.ns.lib_system", "%s", path);
	}

	errno = 0;
	r = _dirhelper(0, path, sizeof(path));
	line("cs.dirhelper.0", "%s", r ? "ok" : "null");
	if (r) {
		ok_prefix = strncmp(path, "/var/folders/", 13) == 0;
		ok_leaf = strstr(path, "/0/") != NULL;
		ok_mode = stat(path, &sb) == 0 && (sb.st_mode & 0777) == 0700;
		line("cs.dirhelper.0.shape", "prefix=%d leaf0=%d mode700=%d trailing=%d",
		    ok_prefix, ok_leaf, ok_mode, path[strlen(path) - 1] == '/');
	}
	r = _dirhelper(1, path, sizeof(path));
	line("cs.dirhelper.T", "%s", r ? "ok" : "null");
	r = _dirhelper(2, path, sizeof(path));
	line("cs.dirhelper.C", "%s", r ? "ok" : "null");
	errno = 0;
	r = _dirhelper(3, path, sizeof(path));
	line("cs.dirhelper.bad", "%d errno=%d", r == NULL, errno);

	suffix = _get_user_dir_suffix();
	line("cs.suffix.get_initial", "%d", suffix == NULL);
	free(suffix);
	line("cs.suffix.set", "%d", _set_user_dir_suffix("com.eden.c88"));
	suffix = _get_user_dir_suffix();
	line("cs.suffix.get2", "%s", suffix ? suffix : "(null)");
	free(suffix);
	_libcoreservices_fork_child();
	suffix = _get_user_dir_suffix();
	line("cs.suffix.after_fork_child", "%d", suffix == NULL);
	free(suffix);
	errno = 0;
	line("cs.dirhelper_test", "%d errno=%d", _dirhelper_test(0), errno);
	errno = 0;
	line("cs.dirhelper_remove_test", "%d errno=%d", _dirhelper_remove_test(0), errno);
	(void)i;
}

/* ---- libsystem_sandbox ---------------------------------------------- */

extern char *sandbox_container_path_for_pid(int pid);
extern char *sandbox_extension_issue_file(const char *extension,
    const char *path, uint64_t flags);
extern int sandbox_extension_consume(const char *token);
extern int sandbox_extension_release(const char *token);

static void
sandbox_section(void)
{
	char *tok;
	int rc;

	line("sb.const.no_report", "%llx",
	    (unsigned long long)SANDBOX_CHECK_NO_REPORT);
	line("sb.const.canonical", "%llx",
	    (unsigned long long)SANDBOX_CHECK_CANONICAL);
	line("sb.const.no_approval", "%llx",
	    (unsigned long long)SANDBOX_CHECK_NO_APPROVAL);
	line("sb.const.posix_readable", "%llx",
	    (unsigned long long)SANDBOX_CHECK_POSIX_READABLE);
	line("sb.const.ext_default", "%llx",
	    (unsigned long long)SANDBOX_EXTENSION_DEFAULT);
	line("sb.const.profile_process", "%llx",
	    (unsigned long long)SANDBOX_PROFILE_TYPE_PROCESS);
	line("sb.check.self_known", "%d",
	    sandbox_check(getpid(), "file-read-data", SANDBOX_FILTER_NONE,
	    "/tmp"));
	errno = 0;
	line("sb.check.unknown", "%d errno=%d",
	    sandbox_check(getpid(), "c88-no-such-op", SANDBOX_FILTER_NONE), errno);
	line("sb.check.null_op", "%d",
	    sandbox_check(getpid(), NULL, SANDBOX_FILTER_NONE));
	line("sb.check.neg_pid", "%d",
	    sandbox_check(-1, "file-read-data", SANDBOX_FILTER_NONE, "/tmp"));
	line("sb.check.dead_pid", "%d",
	    sandbox_check(999999, "file-read-data", SANDBOX_FILTER_NONE, "/tmp"));
	line("sb.container.self", "%d",
	    sandbox_container_path_for_pid(getpid()) == (char *)-1);
	line("sb.container.dead", "%d",
	    sandbox_container_path_for_pid(999999) == (char *)-1);
	tok = sandbox_extension_issue_file("com.apple.app-sandbox.read",
	    "/tmp", 0);
	line("sb.ext.issue_nonnull", "%d", tok != NULL);
	if (tok) {
		rc = sandbox_extension_consume(tok);
		line("sb.ext.consume", "%d", rc);
		line("sb.ext.release", "%d", sandbox_extension_release(tok));
		free(tok);
	}
	line("sb.ext.consume_bogus", "%d", sandbox_extension_consume("bogus"));
	line("sb.ext.release_bogus", "%d", sandbox_extension_release("bogus"));
}

/* ---- libsystem_oslog ------------------------------------------------ */

typedef void *(*getclass_fn)(const char *);
typedef const char *(*classname_fn)(void *);
typedef void *(*superclass_fn)(void *);

static void
oslog_section(void)
{
	os_log_t l1, l2, l3, l4;
	void *cls;
	getclass_fn getclass = (getclass_fn)dlsym(RTLD_DEFAULT, "objc_getClass");
	classname_fn classname = (classname_fn)dlsym(RTLD_DEFAULT, "class_getName");
	superclass_fn superclass = (superclass_fn)dlsym(RTLD_DEFAULT, "class_getSuperclass");

	l1 = os_log_create("com.eden.c88", "cat");
	l2 = os_log_create("com.eden.c88", "cat");
	l3 = os_log_create("com.eden.c88", "other");
	l4 = os_log_create(NULL, NULL);
	line("oslog.create.nonnull", "%d", l1 != NULL);
	line("oslog.create.same", "%d", l1 == l2);
	line("oslog.create.diff", "%d", l1 != l3);
	line("oslog.create.null", "%d", l4 != NULL);
	{
		void *(*objclass)(void *) = (void *(*)(void *))dlsym(RTLD_DEFAULT, "object_getClass");
		line("oslog.handle.class", "%s",
		    objclass && classname ? (objclass(l1) ? classname(objclass(l1)) : "(null)") : "(no-runtime)");
	}
	line("oslog.enabled.null", "%d", os_log_type_enabled(NULL, OS_LOG_TYPE_DEFAULT));
	cls = dlsym(RTLD_DEFAULT, "OBJC_CLASS_$_OS_os_log");
	line("oslog.class.exported", "%d", cls != NULL);	if (cls && getclass && classname && superclass) {
		void *c = getclass("OS_os_log");
		void *s = c ? superclass(c) : NULL;
		line("oslog.class", "%s super=%s", c ? classname(c) : "(null)",
		    s ? classname(s) : "(null)");
	}
}

static char *
read_file(const char *path)
{
	FILE *f = fopen(path, "rb");
	char *buf;
	long n;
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

static int
split_lines(char *buf, char **lines, int max)
{
	int n = 0;
	char *p = buf;
	while (p && *p && n < max) {
		char *nl = strchr(p, '\n');
		size_t l;
		if (nl)
			*nl = 0;
		l = strlen(p);
		if (l && p[l - 1] == '\r')
			p[l - 1] = 0;
		if (*p)
			lines[n++] = p;
		p = nl ? nl + 1 : NULL;
	}
	return n;
}

static int
check_output(void)
{
	int diffs = 0, variants = 0, matched = 0;
	char *gbuf = read_file(golden_path);
	char *vbuf = variants_path ? read_file(variants_path) : NULL;
	static char *gold[4096];
	static char *got[4096];
	static char *var[1024];
	int ng, no, nv, x, y;
	if (!gbuf) {
		printf("C88-CHECK FAIL cannot read golden %s\n", golden_path);
		return 1;
	}
	ng = split_lines(gbuf, gold, 4096);
	no = split_lines(outbuf, got, 4096);
	nv = vbuf ? split_lines(vbuf, var, 1024) : 0;
	for (x = 0; x < ng; x++)
		for (y = 0; y < no; y++)
			if (gold[x] && got[y] && strcmp(gold[x], got[y]) == 0) {
				gold[x] = got[y] = NULL;
				matched++;
				break;
			}
	for (y = 0; y < no; y++) {
		int isv = 0, k, len;
		char *eq;
		if (!got[y])
			continue;
		for (k = 0; k < nv; k++)
			if (var[k][0] != '#' && strcmp(var[k], got[y]) == 0) {
				isv = 1;
				break;
			}
		if (!isv) {
			printf("C88-DIFF extra=%s\n", got[y]);
			diffs++;
			continue;
		}
		eq = strchr(got[y], '=');
		len = eq ? (int)(eq - got[y]) : (int)strlen(got[y]);
		for (x = 0; x < ng; x++)
			if (gold[x] && strncmp(gold[x], got[y], (size_t)len) == 0 &&
			    gold[x][len] == '=') {
				gold[x] = NULL;
				break;
			}
		printf("C88-VARIANT %s\n", got[y]);
		variants++;
	}
	for (x = 0; x < ng; x++)
		if (gold[x]) {
			printf("C88-DIFF missing=%s\n", gold[x]);
			diffs++;
		}
	if (diffs) {
		printf("C88-CHECK FAIL n=%d matched=%d diffs=%d variants=%d\n",
		    ng, matched, diffs, variants);
		return 1;
	}
	printf("C88-CHECK PASS n=%d matched=%d variants=%d\n", ng, matched, variants);
	return 0;
}

int
main(int argc, char **argv)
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
	setvbuf(stdout, NULL, _IONBF, 0);
	cache_section();
	coreservices_section();
	sandbox_section();
	oslog_section();
	emit("c88.end=1\n");
	if (!check_mode) {
		fwrite(outbuf, 1, outlen, stdout);
		return 0;
	}
	return check_output();
}
