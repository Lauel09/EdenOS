/* SPDX-License-Identifier: MPL-2.0 */
/*
 * C74: libsystem_oslog / libsystem_sysctl parity probe.
 *
 * Host golden: built and run on the macOS host, where neither dylib exists
 * (macOS 26 dyld cache and every SDK lack them), so the probe opens the
 * historical name first and falls back to the library that implements the
 * functionality today: libsystem_trace for os_log, libsystem_c for sysctl.
 * Guest: the same binary must load the real libsystem_oslog /
 * libsystem_sysctl artifacts; C74-gate enforces that.
 *
 * One key=value line per check; --check <golden> [variants] compares.
 * Variant keys are guest answers that legitimately differ (different
 * library layout, environment-dependent logging state, live sysctl values).
 */
#include <dlfcn.h>
#include <errno.h>
#include <stdarg.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/sysctl.h>
#include <sys/types.h>

typedef void *os_log_t;
typedef unsigned char os_log_type_t;

#define OS_LOG_TYPE_DEFAULT 0
#define OS_LOG_TYPE_ERROR 16

#define MAX_LINES 256

extern void *__dso_handle;

static char *lines[MAX_LINES];
static int nlines;
static int checking;

static void
emit(const char *key, const char *fmt, ...)
{
	char val[256];
	va_list ap;

	va_start(ap, fmt);
	vsnprintf(val, sizeof(val), fmt, ap);
	va_end(ap);
	if (nlines < MAX_LINES) {
		char *line = malloc(strlen(key) + strlen(val) + 2);

		if (line) {
			sprintf(line, "%s=%s", key, val);
			lines[nlines++] = line;
		}
	}
	if (!checking)
		printf("%s=%s\n", key, val);
}

static void *
open_pair(const char *primary, const char *fallback, const char *tag)
{
	void *h = dlopen(primary, RTLD_NOW | RTLD_LOCAL);

	if (h) {
		emit(tag, "primary");
		return h;
	}
	h = dlopen(fallback, RTLD_NOW | RTLD_LOCAL);
	emit(tag, "fallback");
	return h;
}

static int
missing_count(void *h, const char *const *names, size_t n)
{
	size_t i;
	int missing = 0;

	for (i = 0; i < n; i++)
		if (dlsym(h, names[i]) == NULL)
			missing++;
	return missing;
}

static void
check_oslog(void)
{
	/* Public os/log.h surface; the SPI (os_log_set_hook,
	 * os_log_is_enabled, os_log_is_debug_enabled) is not required: the
	 * warm baseline's trace predates it (C74.md). */
	static const char *const required[] = {
		"os_log_create", "os_log_type_enabled", "_os_log_impl",
		"_os_log_debug_impl", "_os_log_error_impl", "_os_log_fault_impl",
		"_os_log_internal", "_os_log_default", "_os_log_disabled",
		"os_log_with_args",
	};
	void *h = open_pair("/usr/lib/system/libsystem_oslog.dylib",
	    "/usr/lib/system/libsystem_trace.dylib", "oslog.lib");
	os_log_t (*create)(const char *, const char *);
	os_log_t (*create2)(const char *, const char *);
	int (*enabled)(os_log_t, os_log_type_t);
	void (*internal)(void *, os_log_t, os_log_type_t, const char *, ...);
	os_log_t *def, *dis, *umb;

	if (!h) {
		emit("oslog.load", "0");
		return;
	}
	create = (os_log_t (*)(const char *, const char *))
	    dlsym(h, "os_log_create");
	create2 = (os_log_t (*)(const char *, const char *))
	    dlsym(RTLD_DEFAULT, "os_log_create");
	enabled = (int (*)(os_log_t, os_log_type_t))
	    dlsym(h, "os_log_type_enabled");
	internal = (void (*)(void *, os_log_t, os_log_type_t, const char *,
	    ...))dlsym(h, "_os_log_internal");
	def = (os_log_t *)dlsym(h, "_os_log_default");
	dis = (os_log_t *)dlsym(h, "_os_log_disabled");
	umb = (os_log_t *)dlsym(RTLD_DEFAULT, "_os_log_default");
	emit("oslog.sym.missing", "%d",
	    missing_count(h, required, sizeof(required) / sizeof(required[0])));
	emit("oslog.objc_class", "%d",
	    dlsym(h, "OBJC_CLASS_$_OS_os_log") != NULL);
	if (create && create2) {
		os_log_t l1 = create("com.eden.c74", "cat");
		os_log_t l2 = create("com.eden.c74", "cat");
		os_log_t l3 = create("com.eden.c74", "other");
		os_log_t l4 = create(NULL, NULL);

		emit("oslog.create.nonnull", "%d", l1 != NULL);
		emit("oslog.create.same", "%d", l1 == l2);
		emit("oslog.create.diff", "%d", l1 != l3);
		emit("oslog.create.null.nonnull", "%d", l4 != NULL);
		emit("oslog.ptr.same", "%d", create == create2);
		emit("oslog.vs.umbrella.same", "%d",
		    def != NULL && umb != NULL && def == umb);
	} else {
		emit("oslog.create.nonnull", "0");
	}
	emit("oslog.default.nonnull", "%d", def != NULL);
	emit("oslog.disabled.nonnull", "%d", dis != NULL);
	emit("oslog.default.ne.disabled", "%d", def != dis);
	emit("oslog.enabled.disabled", "%d",
	    dis ? enabled(*dis, OS_LOG_TYPE_DEFAULT) : -1);
	emit("oslog.enabled.null", "%d", enabled(NULL, OS_LOG_TYPE_DEFAULT));
	if (internal && def) {
		internal(&__dso_handle, *def, OS_LOG_TYPE_DEFAULT,
		    "C74 probe %d", 42);
		internal(&__dso_handle, *def, OS_LOG_TYPE_ERROR,
		    "C74 probe error %s", "x");
		emit("oslog.internal.call", "ok");
	} else {
		emit("oslog.internal.call", "missing");
	}
}

static void
check_sysctl(void)
{
	static const char *const required[] = {
		"sysctl", "sysctlbyname", "sysctlnametomib",
	};
	void *h = open_pair("/usr/lib/system/libsystem_sysctl.dylib",
	    "/usr/lib/system/libsystem_c.dylib", "sysctl.lib");
	int (*sy)(int *, unsigned, void *, size_t *, void *, size_t);
	int (*sbn)(const char *, void *, size_t *, void *, size_t);
	int (*sntm)(const char *, int *, size_t *);
	int (*sy2)(int *, unsigned, void *, size_t *, void *, size_t);
	char buf[256], buf2[256];
	size_t len, len2;
	int mib[CTL_MAXNAME + 2], mib2[CTL_MAXNAME + 2];
	size_t miblen, miblen2;
	int r, v;
	uint64_t u64;
	int ncpu;

	if (!h) {
		emit("sysctl.load", "0");
		return;
	}
	sy = (int (*)(int *, unsigned, void *, size_t *, void *, size_t))
	    dlsym(h, "sysctl");
	sbn = (int (*)(const char *, void *, size_t *, void *, size_t))
	    dlsym(h, "sysctlbyname");
	sntm = (int (*)(const char *, int *, size_t *))
	    dlsym(h, "sysctlnametomib");
	sy2 = (int (*)(int *, unsigned, void *, size_t *, void *, size_t))
	    dlsym(RTLD_DEFAULT, "sysctl");
	emit("sysctl.sym.missing", "%d",
	    missing_count(h, required, sizeof(required) / sizeof(required[0])));
	emit("sysctl.ptr.same", "%d", sy == sy2);

	memset(buf, 0, sizeof(buf));
	len = sizeof(buf);
	errno = 0;
	r = sbn("kern.ostype", buf, &len, NULL, 0);
	emit("sysctl.ostype", "%s", r == 0 ? buf : "(error)");
	emit("sysctl.ostype.len", "%zu", r == 0 ? len : (size_t)0);

	len = sizeof(buf);
	errno = 0;
	r = sbn("kern.osrelease", buf, &len, NULL, 0);
	emit("sysctl.osrelease.nonempty", "%d",
	    r == 0 && len > 1 && buf[0] != 0);

	ncpu = 0;
	len = sizeof(ncpu);
	r = sbn("hw.ncpu", &ncpu, &len, NULL, 0);
	emit("sysctl.ncpu.gt0", "%d", r == 0 && len == sizeof(int) && ncpu > 0);

	u64 = 0;
	len = sizeof(u64);
	r = sbn("hw.memsize", &u64, &len, NULL, 0);
	emit("sysctl.memsize.size", "%d", r == 0 && len == sizeof(uint64_t));
	emit("sysctl.memsize.gt0", "%d", r == 0 && u64 > 0);

	u64 = 0;
	len = sizeof(u64);
	r = sbn("hw.pagesize", &u64, &len, NULL, 0);
	emit("sysctl.pagesize.pow2", "%d",
	    r == 0 && u64 > 0 && (u64 & (u64 - 1)) == 0);

	miblen = sizeof(mib) / sizeof(mib[0]);
	memset(mib, 0, sizeof(mib));
	errno = 0;
	r = sntm("kern.ostype", mib, &miblen);
	emit("sysctl.mib.ret", "%d", r);
	emit("sysctl.mib.len", "%zu", miblen);
	emit("sysctl.mib.head", "%d.%d", mib[0], mib[1]);
	memset(buf, 0, sizeof(buf));
	len = sizeof(buf);
	r = sy(mib, (unsigned)miblen, buf, &len, NULL, 0);
	emit("sysctl.mib.ostype", "%s", r == 0 ? buf : "(error)");

	len = sizeof(buf);
	errno = 0;
	r = sbn("no.such.name", buf, &len, NULL, 0);
	emit("sysctl.unknown.ret", "%d", r);
	emit("sysctl.unknown.errno", "%d", errno);

	len = sizeof(buf);
	errno = 0;
	r = sbn("", buf, &len, NULL, 0);
	emit("sysctl.empty.ret", "%d", r);
	emit("sysctl.empty.errno", "%d", errno);

	len = 2;
	errno = 0;
	r = sbn("kern.ostype", buf, &len, NULL, 0);
	emit("sysctl.small.ret", "%d", r);
	emit("sysctl.small.errno", "%d", errno);

	len = 0;
	errno = 0;
	r = sbn("kern.ostype", buf, &len, NULL, 0);
	emit("sysctl.zerolen.ret", "%d", r);
	emit("sysctl.zerolen.errno", "%d", errno);

	len = sizeof(buf);
	errno = 0;
	r = sbn("kern.ostype", NULL, &len, NULL, 0);
	emit("sysctl.oldpnull.ret", "%d", r);
	emit("sysctl.oldpnull.len", "%zu", len);

	len = sizeof(buf);
	errno = 0;
	r = sbn("kern.ostype", buf, NULL, NULL, 0);
	emit("sysctl.oldlenpnull.ret", "%d", r);
	emit("sysctl.oldlenpnull.errno", "%d", errno);

	len = sizeof(u64);
	u64 = 1;
	errno = 0;
	r = sbn("hw.memsize", &u64, &len, &u64, sizeof(u64));
	emit("sysctl.write.ret", "%d", r);
	emit("sysctl.write.errno", "%d", errno);

	mib[0] = CTL_USER;
	mib[1] = USER_POSIX2_VERSION;
	v = -1;
	len = sizeof(v);
	errno = 0;
	r = sy(mib, 2, &v, &len, NULL, 0);
	emit("sysctl.user.ret", "%d", r);
	emit("sysctl.user.posix2", "%d", v);

	v = 0;
	len = sizeof(v);
	errno = 0;
	r = sy(mib, 2, &v, &len, &v, 0);
	emit("sysctl.user.write.ret", "%d", r);
	emit("sysctl.user.write.errno", "%d", errno);

	mib[1] = 9999;
	v = 0;
	len = sizeof(v);
	errno = 0;
	r = sy(mib, 2, &v, &len, NULL, 0);
	emit("sysctl.user.bad.ret", "%d", r);
	emit("sysctl.user.bad.errno", "%d", errno);

	/* Wrapper vs the libSystem copy in the same process. */
	memset(buf, 0, sizeof(buf));
	memset(buf2, 0, sizeof(buf2));
	len = sizeof(buf);
	len2 = sizeof(buf2);
	r = sbn("kern.ostype", buf, &len, NULL, 0);
	v = sysctlbyname("kern.ostype", buf2, &len2, NULL, 0);
	emit("sysctl.vs.libc.ostype", "%d",
	    r == 0 && v == 0 && len == len2 && memcmp(buf, buf2, len) == 0);

	ncpu = 0;
	v = 0;
	len = sizeof(ncpu);
	len2 = sizeof(v);
	r = sbn("hw.ncpu", &ncpu, &len, NULL, 0);
	{
		int r2 = sysctlbyname("hw.ncpu", &v, &len2, NULL, 0);

		emit("sysctl.vs.libc.ncpu", "%d",
		    r == 0 && r2 == 0 && ncpu == v);
	}

	miblen = miblen2 = sizeof(mib) / sizeof(mib[0]);
	r = sntm("kern.ostype", mib, &miblen);
	v = sysctlnametomib("kern.ostype", mib2, &miblen2);
	emit("sysctl.vs.libc.mib", "%d",
	    r == 0 && v == 0 && miblen == miblen2 &&
	    memcmp(mib, mib2, miblen * sizeof(int)) == 0);
}

static char *
read_file(const char *path)
{
	FILE *f = fopen(path, "r");
	long sz;
	char *buf;

	if (!f)
		return NULL;
	fseek(f, 0, SEEK_END);
	sz = ftell(f);
	fseek(f, 0, SEEK_SET);
	buf = malloc((size_t)sz + 1);
	if (buf && fread(buf, 1, (size_t)sz, f) == (size_t)sz)
		buf[sz] = 0;
	else {
		free(buf);
		buf = NULL;
	}
	fclose(f);
	return buf;
}

static int
find_value(const char *text, const char *key, char *out, size_t outsz)
{
	size_t klen = strlen(key);
	const char *p = text;

	if (!text)
		return 0;
	while (p && *p) {
		const char *nl = strchr(p, '\n');
		size_t len = nl ? (size_t)(nl - p) : strlen(p);

		if (len > klen && strncmp(p, key, klen) == 0 && p[klen] == '=') {
			size_t vlen = len - klen - 1;

			if (vlen >= outsz)
				vlen = outsz - 1;
			memcpy(out, p + klen + 1, vlen);
			out[vlen] = 0;
			return 1;
		}
		p = nl ? nl + 1 : NULL;
	}
	return 0;
}

static int
check_mode(const char *golden_path, const char *variants_path)
{
	char *golden = read_file(golden_path);
	char *variants = variants_path ? read_file(variants_path) : NULL;
	int matched = 0, variant = 0, diffs = 0, i;

	checking = 1;
	check_oslog();
	check_sysctl();
	emit("c74.end", "1");
	if (!golden) {
		printf("C74-CHECK FAIL cannot read golden %s\n", golden_path);
		return 1;
	}
	for (i = 0; i < nlines; i++) {
		char *line = lines[i];
		char *eq = strchr(line, '=');
		char goldv[512], varv[512];
		int hasg, hasv;
		const char *key;

		if (!eq)
			continue;
		*eq = 0;
		key = line;
		hasg = find_value(golden, key, goldv, sizeof(goldv));
		hasv = find_value(variants, key, varv, sizeof(varv));
		if (hasg && strcmp(goldv, eq + 1) == 0) {
			matched++;
			continue;
		}
		if (hasv && strcmp(varv, eq + 1) == 0) {
			variant++;
			continue;
		}
		diffs++;
		printf("DIFF %s=%s golden=%s variant=%s\n", key, eq + 1,
		    hasg ? goldv : "(none)", hasv ? varv : "(none)");
	}
	if (diffs) {
		printf("C74-CHECK FAIL n=%d matched=%d variants=%d diffs=%d\n",
		    nlines, matched, variant, diffs);
		return 1;
	}
	printf("C74-CHECK PASS n=%d matched=%d variants=%d\n", nlines,
	    matched, variant);
	return 0;
}

int
main(int argc, char **argv)
{
	if (argc > 2 && strcmp(argv[1], "--check") == 0)
		return check_mode(argv[2], argc > 3 ? argv[3] : NULL);
	check_oslog();
	check_sysctl();
	emit("c74.end", "1");
	return 0;
}
