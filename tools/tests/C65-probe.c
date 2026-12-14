/* SPDX-License-Identifier: MPL-2.0
 * C65 differential probe: presence audit for libsystem_sysctl/util/
 * voucher/telemetry/trust (absent on macOS 26 host: no SDK .tbd, no
 * dyld image; C60 host enum) plus presence of the same symbol families
 * in their real host homes (libsystem_c, libsystem_kernel). One line
 * per check; --check golden [variants] multiset-compares (C60 pattern).
 * Guest load=1 lines for our compat stubs live in the variants file.
 * Absent-lib symbols are measured as defined in the on-disk image
 * (guest dlsym(handle) falls back to flat namespace on Eden dyld);
 * home-lib symbols via dlsym+dladdr defined-in-image.
 */
#include <dlfcn.h>
#include <mach-o/loader.h>
#include <mach-o/nlist.h>
#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>

static char outbuf[65536];
static size_t outlen;
static int check_mode;
static const char *golden_path;
static const char *variants_path;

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
	char tmp[512];
	va_list ap;
	va_start(ap, fmt);
	vsnprintf(tmp, sizeof(tmp), fmt, ap);
	va_end(ap);
	emit("c65.%s=%s\n", name, tmp);
}

struct libspec {
	const char *lib;
	const char *const *syms;
	unsigned n;
};

static const char *const sym_sysctl[] = {
	"sysctl", "sysctlbyname", "sysctlnametomib",
};
static const char *const sym_voucher[] = {
	"host_create_mach_voucher", "mach_voucher_deallocate",
	"mach_voucher_extract_attr_recipe", "mach_voucher_attr_command",
};
static const char *const sym_telemetry[] = { "telemetry_notification" };
static const char *const sym_trust[] = {
	"SecTrustCreateWithCertificates", "SecTrustEvaluate",
};

static const struct libspec absent_libs[] = {
	{ "libsystem_sysctl", sym_sysctl, 3 },
	{ "libsystem_util", NULL, 0 },
	{ "libsystem_voucher", sym_voucher, 4 },
	{ "libsystem_telemetry", sym_telemetry, 1 },
	{ "libsystem_trust", sym_trust, 2 },
};
static const struct libspec home_c[] = {
	{ "libsystem_c", sym_sysctl, 3 },
};
static const struct libspec home_kernel[] = {
	{ "libsystem_kernel", sym_voucher, 4 },
};

static int file_exports(const char *path, const char *sym)
{
	FILE *f = fopen(path, "rb");
	struct symtab_command st;
	const struct mach_header_64 *mh;
	const struct load_command *lc;
	char *buf;
	long sz;
	uint32_t i;
	int found = 0;
	if (!f)
		return 0;
	fseek(f, 0, SEEK_END);
	sz = ftell(f);
	fseek(f, 0, SEEK_SET);
	if (sz < (long)sizeof(struct mach_header_64)) {
		fclose(f);
		return 0;
	}
	buf = malloc((size_t)sz);
	if (!buf || fread(buf, 1, (size_t)sz, f) != (size_t)sz) {
		free(buf);
		fclose(f);
		return 0;
	}
	fclose(f);
	mh = (const struct mach_header_64 *)buf;
	if (mh->magic != MH_MAGIC_64) {
		free(buf);
		return 0;
	}
	memset(&st, 0, sizeof(st));
	lc = (const struct load_command *)(mh + 1);
	for (i = 0; i < mh->ncmds; i++) {
		if (lc->cmd == LC_SYMTAB) {
			st = *(const struct symtab_command *)lc;
			break;
		}
		if (lc->cmdsize < sizeof(struct load_command))
			break;
		lc = (const struct load_command *)((const char *)lc + lc->cmdsize);
	}
	if (st.nsyms && st.symoff && st.stroff &&
	    st.symoff + (uint64_t)st.nsyms * sizeof(struct nlist_64) <= (uint64_t)sz &&
	    st.stroff + st.strsize <= (uint64_t)sz) {
		const char *str_base = buf + st.stroff;
		const struct nlist_64 *syms =
		    (const struct nlist_64 *)(buf + st.symoff);
		for (i = 0; i < st.nsyms; i++) {
			const char *nm;
			if ((syms[i].n_type & N_TYPE) != N_SECT)
				continue;
			if (!(syms[i].n_type & N_EXT) || syms[i].n_un.n_strx == 0 ||
			    syms[i].n_un.n_strx >= st.strsize)
				continue;
			nm = str_base + syms[i].n_un.n_strx;
			if (nm[0] == '_')
				nm++;
			if (strcmp(nm, sym) == 0) {
				found = 1;
				break;
			}
		}
	}
	free(buf);
	return found;
}

static int in_home_image(void *h, const char *sym, const char *lib)
{
	Dl_info info;
	const void *p = dlsym(h, sym);
	const char *base;
	char want[160];
	if (!p)
		return 0;
	if (dladdr(p, &info) != 0 || !info.dli_fname)
		return 1;
	base = strrchr(info.dli_fname, '/');
	base = base ? base + 1 : info.dli_fname;
	snprintf(want, sizeof(want), "%s.dylib", lib);
	return strcmp(base, want) == 0;
}

static void probe_lib(const struct libspec *ls, int from_file)
{
	char path[128], name[256];
	unsigned i;
	void *h;
	snprintf(path, sizeof(path), "/usr/lib/system/%s.dylib", ls->lib);
	h = dlopen(path, RTLD_LAZY);
	snprintf(name, sizeof(name), "%s.load", ls->lib);
	line(name, "%d", h != NULL);
	for (i = 0; i < ls->n; i++) {
		snprintf(name, sizeof(name), "%s.%s", ls->lib, ls->syms[i]);
		line(name, "%d", from_file ? file_exports(path, ls->syms[i]) :
		    (h && in_home_image(h, ls->syms[i], ls->lib)));
	}
	if (ls->n == 0) {
		snprintf(name, sizeof(name), "%s.syms", ls->lib);
		line(name, "0");
	}
	if (h)
		dlclose(h);
}

static char *read_file(const char *path)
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
	static char *gold[512];
	static char *got[512];
	static char *var[128];
	int ng, no, nv, x, y;
	if (!gbuf) {
		printf("C65-CHECK FAIL cannot read golden %s\n", golden_path);
		return 1;
	}
	ng = split_lines(gbuf, gold, 512);
	no = split_lines(outbuf, got, 512);
	nv = vbuf ? split_lines(vbuf, var, 128) : 0;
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
			printf("C65-DIFF extra=%s\n", got[y]);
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
		printf("C65-VARIANT %s\n", got[y]);
		variants++;
	}
	for (x = 0; x < ng; x++) {
		if (gold[x]) {
			printf("C65-DIFF missing=%s\n", gold[x]);
			diffs++;
		}
	}
	if (diffs) {
		printf("C65-CHECK FAIL n=%d matched=%d diffs=%d variants=%d\n",
		    ng, matched, diffs, variants);
		return 1;
	}
	printf("C65-CHECK PASS n=%d matched=%d variants=%d\n",
	    ng, matched, variants);
	return 0;
}

int main(int argc, char **argv)
{
	unsigned i;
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
	alarm(60);
	for (i = 0; i < sizeof(absent_libs) / sizeof(absent_libs[0]); i++)
		probe_lib(&absent_libs[i], 1);
	for (i = 0; i < sizeof(home_c) / sizeof(home_c[0]); i++)
		probe_lib(&home_c[i], 0);
	for (i = 0; i < sizeof(home_kernel) / sizeof(home_kernel[0]); i++)
		probe_lib(&home_kernel[i], 0);
	line("end", "1");
	fputs(outbuf, stdout);
	return check_mode ? check_output() : 0;
}
