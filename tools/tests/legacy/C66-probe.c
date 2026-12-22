/* SPDX-License-Identifier: MPL-2.0
 * C66 differential probe: SDK system-library presence audit 2.
 * Enumerates every unique SDK system install name (MacOSX26.sdk
 * usr/lib/system tbd files, 45 incl. /usr/lib/libSystem.B.dylib; the
 * libmathCommon*.tbd first documents are libSystem.B) plus the ten
 * host-absent compat-stub names from C60/C65, checks load results,
 * home symbols for the nine libraries missing from the guest baseline
 * (libcorecrypto{,_noasm,_trace}, libkeymgr, libkxld,
 * libsystem_darwindirectory, libsystem_sanitizers, libsystem_trial,
 * libunc), and host-probed functional values for those nine.
 * One line per check; --check golden [variants] multiset-compares.
 */
#include <dlfcn.h>
#include <stdint.h>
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
	emit("c66.%s=%s\n", name, tmp);
}

static const char *const sys_libs[] = {
	"/usr/lib/libSystem.B.dylib",
	"/usr/lib/system/libcache.dylib",
	"/usr/lib/system/libcommonCrypto.dylib",
	"/usr/lib/system/libcompiler_rt.dylib",
	"/usr/lib/system/libcopyfile.dylib",
	"/usr/lib/system/libcorecrypto.dylib",
	"/usr/lib/system/libcorecrypto_noasm.dylib",
	"/usr/lib/system/libcorecrypto_trace.dylib",
	"/usr/lib/system/libdispatch.dylib",
	"/usr/lib/system/libdyld.dylib",
	"/usr/lib/system/libkeymgr.dylib",
	"/usr/lib/system/libkxld.dylib",
	"/usr/lib/system/liblaunch.dylib",
	"/usr/lib/system/libmacho.dylib",
	"/usr/lib/system/libquarantine.dylib",
	"/usr/lib/system/libremovefile.dylib",
	"/usr/lib/system/libsystem_asl.dylib",
	"/usr/lib/system/libsystem_blocks.dylib",
	"/usr/lib/system/libsystem_c.dylib",
	"/usr/lib/system/libsystem_collections.dylib",
	"/usr/lib/system/libsystem_configuration.dylib",
	"/usr/lib/system/libsystem_containermanager.dylib",
	"/usr/lib/system/libsystem_coreservices.dylib",
	"/usr/lib/system/libsystem_darwin.dylib",
	"/usr/lib/system/libsystem_darwindirectory.dylib",
	"/usr/lib/system/libsystem_dnssd.dylib",
	"/usr/lib/system/libsystem_eligibility.dylib",
	"/usr/lib/system/libsystem_featureflags.dylib",
	"/usr/lib/system/libsystem_info.dylib",
	"/usr/lib/system/libsystem_kernel.dylib",
	"/usr/lib/system/libsystem_m.dylib",
	"/usr/lib/system/libsystem_malloc.dylib",
	"/usr/lib/system/libsystem_networkextension.dylib",
	"/usr/lib/system/libsystem_notify.dylib",
	"/usr/lib/system/libsystem_platform.dylib",
	"/usr/lib/system/libsystem_pthread.dylib",
	"/usr/lib/system/libsystem_sandbox.dylib",
	"/usr/lib/system/libsystem_sanitizers.dylib",
	"/usr/lib/system/libsystem_secinit.dylib",
	"/usr/lib/system/libsystem_symptoms.dylib",
	"/usr/lib/system/libsystem_trace.dylib",
	"/usr/lib/system/libsystem_trial.dylib",
	"/usr/lib/system/libunc.dylib",
	"/usr/lib/system/libunwind.dylib",
	"/usr/lib/system/libxpc.dylib",
	"/usr/lib/system/libsystem_sysctl.dylib",
	"/usr/lib/system/libsystem_util.dylib",
	"/usr/lib/system/libsystem_voucher.dylib",
	"/usr/lib/system/libsystem_telemetry.dylib",
	"/usr/lib/system/libsystem_trust.dylib",
	"/usr/lib/system/libsystem_oslog.dylib",
	"/usr/lib/system/libsystem_kmod.dylib",
	"/usr/lib/system/libsystem_mach.dylib",
	"/usr/lib/system/libsystem_network.dylib",
	"/usr/lib/system/libsystem_extension.dylib",
};

static const char *stem_of(const char *path)
{
	const char *b = strrchr(path, '/');
	const char *s = b ? b + 1 : path;
	return s;
}

static void probe_loads(void)
{
	unsigned i;
	for (i = 0; i < sizeof(sys_libs) / sizeof(sys_libs[0]); i++) {
		void *h = dlopen(sys_libs[i], RTLD_LAZY);
		char name[256];
		const char *stem = stem_of(sys_libs[i]);
		char buf[256];
		snprintf(buf, sizeof(buf), "%s", stem);
		char *dot = strstr(buf, ".dylib");
		if (dot)
			*dot = 0;
		snprintf(name, sizeof(name), "load.%s", buf);
		line(name, "%d", h != NULL);
		if (h)
			dlclose(h);
	}
}

static int in_home_image(void *h, const char *sym, const char *wantbase)
{
	Dl_info info;
	const void *p = dlsym(h, sym);
	const char *base;
	if (!p)
		return 0;
	if (dladdr(p, &info) != 0 || !info.dli_fname)
		return 1;
	base = strrchr(info.dli_fname, '/');
	base = base ? base + 1 : info.dli_fname;
	return strcmp(base, wantbase) == 0;
}

static void home_checks(const char *path, const char *tag,
    const char *const *syms, unsigned n)
{
	void *h = dlopen(path, RTLD_LAZY);
	unsigned i;
	for (i = 0; i < n; i++) {
		char name[256];
		snprintf(name, sizeof(name), "home.%s.%s", tag, syms[i]);
		line(name, "%d", h ? in_home_image(h, syms[i], stem_of(path)) : 0);
	}
	if (h)
		dlclose(h);
}

static void *sym_of(void *h, const char *s)
{
	return h ? dlsym(h, s) : NULL;
}

static void functional(void)
{
	void *h;
	/* libunc */
	h = dlopen("/usr/lib/system/libunc.dylib", RTLD_LAZY);
	{
		double *vn = (double *)sym_of(h, "uncVersionNumber");
		char *vs = (char *)sym_of(h, "uncVersionString");
		line("unc.vn", "%d", vn ? (int)*vn : -1);
		line("unc.vs", "%d", vs && strcmp(vs,
		    "@(#)PROGRAM:unc  PROJECT:UserNotification-31\n") == 0);
	}
	if (h)
		dlclose(h);
	/* libkeymgr */
	h = dlopen("/usr/lib/system/libkeymgr.dylib", RTLD_LAZY);
	{
		typedef void *(*fget)(void *);
		typedef void (*fset)(void *, void *);
		typedef int (*fcnt)(void *);
		typedef void (*fmode)(void *, int);
		typedef int (*fgetmode)(void *);
		fget getl = (fget)sym_of(h, "_keymgr_get_and_lock_processwide_ptr");
		fset setu = (fset)sym_of(h, "_keymgr_set_and_unlock_processwide_ptr");
		fcnt cnt = (fcnt)sym_of(h, "_keymgr_get_lock_count_processwide_ptr");
		fmode setm = (fmode)sym_of(h, "_keymgr_set_lockmode_processwide_ptr");
		fgetmode getm = (fgetmode)sym_of(h, "_keymgr_get_lockmode_processwide_ptr");
		double *vn = (double *)sym_of(h, "keymgrVersionNumber");
		static int obj;
		void *r1 = NULL, *r2 = NULL;
		int c1 = -1, m1 = -1;
		if (getl && setu && cnt && setm && getm) {
			setu(&obj, (void *)0xAAAA);
			r1 = getl(&obj);
			c1 = cnt(&obj);
			r2 = getl(&obj);
			setu(&obj, (void *)0xAAAA);
			setm(&obj, 1);
			m1 = getm(&obj);
		}
		line("keymgr.vn", "%d", vn ? (int)*vn : -1);
		line("keymgr.get", "%d", r1 == (void *)0xAAAA);
		line("keymgr.cntlocked", "%d", c1);
		line("keymgr.getsecond", "%d", r2 == NULL);
		line("keymgr.mode", "%d", m1);
	}
	if (h)
		dlclose(h);
	/* libsystem_trial */
	h = dlopen("/usr/lib/system/libsystem_trial.dylib", RTLD_LAZY);
	{
		typedef int (*fhas)(const char *);
		typedef int (*fbool)(const char *, const char *, int);
		typedef long (*flong)(const char *, long);
		fhas has = (fhas)sym_of(h, "_os_trial_factor_has_impl");
		fbool gb = (fbool)sym_of(h, "_os_trial_factor_get_bool_impl");
		flong gl = (flong)sym_of(h, "_os_trial_factor_get_long_impl");
		int *mx = (int *)sym_of(h, "MAX_FACTOR_STRING_LENGTH");
		double *vn = (double *)sym_of(h, "libsystem_trialVersionNumber");
		line("trial.has", "%d", has ? has("a") : -1);
		line("trial.bool1", "%d", gb ? gb("a", "b", 1) : -1);
		line("trial.bool0", "%d", gb ? gb("a", "b", 0) : -1);
		line("trial.long", "%ld", gl ? gl("a", 42) : -1L);
		line("trial.max", "%d", mx ? *mx : -1);
		line("trial.vn", "%d", vn ? (int)*vn : -1);
	}
	if (h)
		dlclose(h);
	/* libsystem_darwindirectory */
	h = dlopen("/usr/lib/system/libsystem_darwindirectory.dylib", RTLD_LAZY);
	{
		typedef unsigned long long (*fgen)(void);
		fgen g = (fgen)sym_of(h, "DarwinDirectoryGetGeneration");
		line("darwindirectory.gen", "%llu", g ? g() : 999ULL);
	}
	if (h)
		dlclose(h);
	/* libsystem_sanitizers */
	h = dlopen("/usr/lib/system/libsystem_sanitizers.dylib", RTLD_LAZY);
	{
		typedef int (*frp)(void);
		typedef int (*faip)(const void *);
		typedef void *(*fsm)(unsigned long, unsigned long);
		typedef unsigned long (*fload)(const void *, unsigned long);
		typedef void (*fstore)(void *, unsigned long, unsigned long);
		typedef void *(*fmem)(void *, const void *, unsigned long);
		frp rp = (frp)sym_of(h, "__asan_report_present");
		faip aip = (faip)sym_of(h, "__asan_abi_address_is_poisoned");
		fsm sm = (fsm)sym_of(h, "__asan_abi_stack_malloc_n");
		fload ld = (fload)sym_of(h, "__asan_abi_load_n");
		fstore st = (fstore)sym_of(h, "__asan_abi_store_n");
		fmem mc = (fmem)sym_of(h, "__asan_abi_memcpy");
		char buf[16];
		char dst[16];
		memset(buf, 0x5a, sizeof(buf));
		memset(dst, 0, sizeof(dst));
		line("sanitizers.rp", "%d", rp ? rp() : -1);
		line("sanitizers.aip", "%d", aip ? aip(buf) : -1);
		line("sanitizers.stackmallocnull", "%d", sm ? sm(32, 8) == NULL : -1);
		line("sanitizers.loadn", "%lu", ld ? ld(buf, 8) : 999UL);
		if (st)
			st(buf, 0x1122334455667788UL, 8);
		line("sanitizers.storenocheckwrite", "%d",
		    (unsigned char)buf[0] == 0x5a);
		line("sanitizers.memcpy", "%d",
		    mc && mc(dst, "hello", 6) == dst && strcmp(dst, "hello") == 0);
	}
	if (h)
		dlclose(h);
	/* libkxld */
	h = dlopen("/usr/lib/system/libkxld.dylib", RTLD_LAZY);
	{
		typedef unsigned long (*fpage)(void *);
		typedef unsigned long (*fround)(unsigned long);
		typedef int (*fval)(const char *);
		fpage gep = (fpage)sym_of(h, "kxld_get_effective_page_size");
		fround rnd = (fround)sym_of(h, "kxld_round_page_cross_safe");
		fval val = (fval)sym_of(h, "kxld_validate_copyright_string");
		void **kas = (void **)sym_of(h, "kaslr_offsets");
		int *kc = (int *)sym_of(h, "kaslr_offsets_count");
		int *ki = (int *)sym_of(h, "kaslr_offsets_index");
		line("kxld.page", "%lu", gep ? gep(NULL) : 999UL);
		line("kxld.round0", "%lu", rnd ? rnd(0) : 999UL);
		line("kxld.round1", "%lu", rnd ? rnd(1) : 999UL);
		line("kxld.roundbig", "%lu", rnd ? rnd(16385) : 999UL);
		line("kxld.validate", "%d", val ? val("x") : -1);
		line("kxld.kaslrnull", "%d", kas ? *kas == NULL : -1);
		line("kxld.kaslrfields", "%d,%d", kc ? *kc : -1, ki ? *ki : -1);
	}
	if (h)
		dlclose(h);
	/* libcorecrypto */
	h = dlopen("/usr/lib/system/libcorecrypto.dylib", RTLD_LAZY);
	{
		typedef void (*fclr)(size_t, void *);
		typedef int (*fcmp)(size_t, const void *, const void *);
		fclr clr = (fclr)sym_of(h, "cc_clear");
		fcmp cmp = (fcmp)sym_of(h, "cc_cmp_safe");
		unsigned char *p256 = (unsigned char *)sym_of(h, "CCSS_PRIME_P256");
		unsigned char *p192 = (unsigned char *)sym_of(h, "CCSS_PRIME_P192");
		char b[8] = "ABCDEFG";
		line("corecrypto.cmp_eq", "%d", cmp ? cmp(2, "ab", "ab") : -1);
		line("corecrypto.cmp_ne", "%d", cmp ? cmp(2, "ab", "ac") : -1);
		line("corecrypto.cmp_zero", "%d", cmp ? cmp(0, "ab", "ab") : -1);
		if (clr)
			clr(4, b);
		line("corecrypto.clear", "%d", b[0] == 0 && b[4] == 'E');
		line("corecrypto.p256head", "%02x%02x%02x%02x",
		    p256 ? p256[0] : 0, p256 ? p256[1] : 0,
		    p256 ? p256[2] : 0, p256 ? p256[3] : 0);
		line("corecrypto.p192mid", "%02x", p192 ? p192[15] : 0);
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
		printf("C66-CHECK FAIL cannot read golden %s\n", golden_path);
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
			printf("C66-DIFF extra=%s\n", got[y]);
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
		printf("C66-VARIANT %s\n", got[y]);
		variants++;
	}
	for (x = 0; x < ng; x++) {
		if (gold[x]) {
			printf("C66-DIFF missing=%s\n", gold[x]);
			diffs++;
		}
	}
	if (diffs) {
		printf("C66-CHECK FAIL n=%d matched=%d diffs=%d variants=%d\n",
		    ng, matched, diffs, variants);
		return 1;
	}
	printf("C66-CHECK PASS n=%d matched=%d variants=%d\n",
	    ng, matched, variants);
	return 0;
}

int main(int argc, char **argv)
{
	int x;
	static const char *const s_unc[] = {
		"uncVersionNumber", "uncVersionString" };
	static const char *const s_keymgr[] = {
		"_keymgr_get_and_lock_processwide_ptr",
		"_keymgr_set_and_unlock_processwide_ptr", "keymgrVersionNumber" };
	static const char *const s_trial[] = {
		"_os_trial_factor_has_impl", "_os_trial_factor_get_bool_impl",
		"_os_trial_factor_get_long_impl", "MAX_FACTOR_STRING_LENGTH",
		"libsystem_trialVersionNumber" };
	static const char *const s_dd[] = {
		"DarwinDirectoryGetGeneration", "DarwinDirectoryRecordStoreApply" };
	static const char *const s_kxld[] = {
		"kxld_round_page_cross_safe", "kxld_get_effective_page_size",
		"kaslr_offsets", "kaslr_offsets_count" };
	static const char *const s_san[] = {
		"__asan_report_present", "__asan_abi_load_n", "__asan_abi_memcpy",
		"_sanitizers_init", "sanitizers_report_globals",
		"sanitizers_diagnose_memory_error" };
	static const char *const s_cc[] = {
		"cc_clear", "cc_cmp_safe", "ccaes_cbc_encrypt_mode", "ccsha512_di",
		"CCSS_PRIME_P256", "cc_abort" };
	static const char *const s_ccnoasm[] = {
		"cc_clear", "ccaes_cbc_encrypt_mode", "CCEC_FAULT_CANARY" };
	static const char *const s_cctrace[] = {
		"cc_clear", "ccsha512_di", "CCRSA_PSS_FAULT_CANARY" };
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
	probe_loads();
	home_checks("/usr/lib/system/libunc.dylib", "libunc", s_unc, 2);
	home_checks("/usr/lib/system/libkeymgr.dylib", "libkeymgr", s_keymgr, 3);
	home_checks("/usr/lib/system/libsystem_trial.dylib", "libsystem_trial",
	    s_trial, 5);
	home_checks("/usr/lib/system/libsystem_darwindirectory.dylib",
	    "libsystem_darwindirectory", s_dd, 2);
	home_checks("/usr/lib/system/libkxld.dylib", "libkxld", s_kxld, 4);
	home_checks("/usr/lib/system/libsystem_sanitizers.dylib",
	    "libsystem_sanitizers", s_san, 6);
	home_checks("/usr/lib/system/libcorecrypto.dylib", "libcorecrypto",
	    s_cc, 6);
	home_checks("/usr/lib/system/libcorecrypto_noasm.dylib",
	    "libcorecrypto_noasm", s_ccnoasm, 3);
	home_checks("/usr/lib/system/libcorecrypto_trace.dylib",
	    "libcorecrypto_trace", s_cctrace, 3);
	functional();
	line("end", "1");
	fputs(outbuf, stdout);
	return check_mode ? check_output() : 0;
}
