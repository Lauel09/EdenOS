/* SPDX-License-Identifier: MPL-2.0
 * C72 differential probe: libsystem_featureflags functional breadth.
 * dlopen /usr/lib/system/libsystem_featureflags.dylib; checks the two
 * SDK tbd exports (__os_feature_enabled_impl,
 * __os_feature_enabled_simple_impl, current 101; no version data
 * exports), real-domain answers from /System/Library/FeatureFlags/
 * Domain plists (enabled dict, dict without Enabled, nested keys and
 * string values as features, case/dotted/slash/long name shapes,
 * simple status sweep), custom-fixture shapes (guest variants), and
 * NULL-argument SIGSEGV with empty stderr (fork + pipe capture).
 * One line per check; --check golden [variants] multiset-compares.
 */
#include <dlfcn.h>
#include <signal.h>
#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/wait.h>
#include <unistd.h>

typedef int (*fi2)(const char *, const char *);
typedef int (*fi3)(const char *, const char *, int);

static char outbuf[65536];
static size_t outlen;
static int check_mode;
static const char *golden_path;
static const char *variants_path;

static void line(const char *name, const char *fmt, ...)
{
	char tmp[1024];
	va_list ap;
	int n;
	va_start(ap, fmt);
	vsnprintf(tmp, sizeof(tmp), fmt, ap);
	va_end(ap);
	n = snprintf(outbuf + outlen, sizeof(outbuf) - outlen, "c72.%s=%s\n",
	    name, tmp);
	if (n > 0)
		outlen += (size_t)n < sizeof(outbuf) - outlen ? (size_t)n :
		    sizeof(outbuf) - outlen - 1;
}

static char *mkstr(int ch, int n)
{
	char *s = malloc((size_t)n + 1);
	memset(s, ch, (size_t)n);
	s[n] = 0;
	return s;
}

static char *mkpre(const char *pre, int ch, int n)
{
	char *s = malloc((size_t)n + 1);
	memset(s, ch, (size_t)n);
	memcpy(s, pre, strlen(pre));
	s[n] = 0;
	return s;
}

static void null_case(const char *tag, int which, const char *d,
    const char *f, int status, fi2 impl, fi3 simple)
{
	int pfd[2];
	pid_t pid;
	char buf[1024];
	ssize_t nread;
	int st, sig = 0;
	char name[128];

	if (pipe(pfd) != 0) {
		line(tag, "pipefail");
		return;
	}
	pid = fork();
	if (pid == 0) {
		dup2(pfd[1], 2);
		close(pfd[0]);
		close(pfd[1]);
		signal(SIGABRT, SIG_DFL);
		signal(SIGSEGV, SIG_DFL);
		signal(SIGBUS, SIG_DFL);
		signal(SIGILL, SIG_DFL);
		signal(SIGFPE, SIG_DFL);
		signal(SIGTRAP, SIG_DFL);
		if (which == 0)
			(void)impl(d, f);
		else
			(void)simple(d, f, status);
		_exit(0);
	}
	close(pfd[1]);
	nread = 0;
	for (;;) {
		ssize_t r = read(pfd[0], buf + nread,
		    sizeof(buf) - 1 - (size_t)nread);
		if (r <= 0)
			break;
		nread += r;
		if ((size_t)nread >= sizeof(buf) - 1)
			break;
	}
	buf[nread] = 0;
	close(pfd[0]);
	while (nread > 0 && buf[nread - 1] == '\n')
		buf[--nread] = 0;
	for (ssize_t k = 0; k < nread; k++) {
		if (buf[k] == '\n')
			buf[k] = '|';
	}
	if (waitpid(pid, &st, 0) >= 0 && WIFSIGNALED(st))
		sig = WTERMSIG(st);
	snprintf(name, sizeof(name), "%s.sig", tag);
	line(name, "%d", sig);
	snprintf(name, sizeof(name), "%s.err", tag);
	line(name, "%s", buf);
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
	static char *gold[512];
	static char *got[512];
	static char *var[128];
	int ng, no, nv, x, y;
	if (!gbuf) {
		printf("C72-CHECK FAIL cannot read golden %s\n", golden_path);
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
			printf("C72-DIFF extra=%s\n", got[y]);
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
		printf("C72-VARIANT %s\n", got[y]);
		variants++;
	}
	for (x = 0; x < ng; x++) {
		if (gold[x]) {
			printf("C72-DIFF missing=%s\n", gold[x]);
			diffs++;
		}
	}
	if (diffs) {
		printf("C72-CHECK FAIL n=%d matched=%d diffs=%d variants=%d\n",
		    ng, matched, diffs, variants);
		return 1;
	}
	printf("C72-CHECK PASS n=%d matched=%d variants=%d\n",
	    ng, matched, variants);
	return 0;
}

static void sweep(const char *name, const char *d, const char *f, fi3 simple)
{
	static const int sts[] = { 0, 1, 2, -1, 255 };
	char v[8];
	for (unsigned i = 0; i < sizeof(sts) / sizeof(sts[0]); i++)
		v[i] = simple(d, f, sts[i]) ? '1' : '0';
	v[5] = 0;
	line(name, "%s", v);
}

int main(int argc, char **argv)
{
	void *h;
	fi2 impl;
	fi3 simple;
	void *vn, *vs;
	char *x1023, *x1024, *x4999, *gel4999;

	for (int i2 = 1; i2 < argc; i2++) {
		if (strcmp(argv[i2], "--check") == 0)
			check_mode = 1;
		else if (check_mode && golden_path == NULL)
			golden_path = argv[i2];
		else if (check_mode)
			variants_path = argv[i2];
	}

	h = dlopen("/usr/lib/system/libsystem_featureflags.dylib", RTLD_LAZY);
	line("load", "%d", h != NULL);
	impl = (fi2)dlsym(h, "_os_feature_enabled_impl");
	simple = (fi3)dlsym(h, "_os_feature_enabled_simple_impl");
	vn = dlsym(h, "libsystem_featureflagsVersionNumber");
	vs = dlsym(h, "libsystem_featureflagsVersionString");
	line("sym_impl", "%d", impl != NULL);
	line("sym_simple", "%d", simple != NULL);
	line("sym_vn", "%d", vn != NULL);
	line("sym_vs", "%d", vs != NULL);
	if (!impl || !simple) {
		line("end", "1");
		fputs(outbuf, stdout);
		return check_mode ? check_output() : 0;
	}

	x1023 = mkstr('x', 1023);
	x1024 = mkstr('x', 1024);
	x4999 = mkstr('x', 4999);
	gel4999 = mkpre("Gelato", 'x', 4999);

	line("appkit_gelato", "%d", impl("AppKit", "Gelato"));
	line("objc4_classrx", "%d", impl("objc4", "classRxSigning"));
	line("libmalloc_probguard", "%d", impl("libmalloc", "ProbGuard"));
	line("security_enablesecure", "%d",
	    impl("Security", "EnableSecureObjectSync"));
	line("interstellar_livability", "%d", impl("Interstellar", "Livability"));

	line("appkit_prevent_noen", "%d",
	    impl("AppKit", "PreventAutomaticTerminationBackgrounding"));
	line("libmalloc_securenano_noen", "%d",
	    impl("libmalloc", "SecureAllocator_Nano"));
	line("security_earlyanchor_noen", "%d",
	    impl("Security", "EarlyAnchorExpiration"));
	line("accessibility_ast_noen", "%d",
	    impl("Accessibility", "ASTVirtualTrackpad"));
	line("agx_airnt_noen", "%d",
	    impl("AGX", "enable_airnt_interfaces_for_metal3"));
	line("authexp_signin_noen", "%d",
	    impl("AuthenticationExperience", "SignInWithAppleCredentialSharing"));

	line("appkit_enabled_nested", "%d", impl("AppKit", "Enabled"));
	line("appkit_devphase_nested", "%d", impl("AppKit", "DevelopmentPhase"));
	line("appkit_disclosure_nested", "%d",
	    impl("AppKit", "DisclosureRequired"));
	line("interstellar_disclosure_nested", "%d",
	    impl("Interstellar", "DisclosureRequired"));
	line("security_devphase_nested", "%d",
	    impl("Security", "DevelopmentPhase"));
	line("libmalloc_enabled_nested", "%d", impl("libmalloc", "Enabled"));
	line("accessibility_enabled_nested", "%d",
	    impl("Accessibility", "Enabled"));

	line("siri_name_string", "%d",
	    impl("com.apple.siri.metrics.SiriTurnRestatement", "name"));
	line("siri_bundleid_string", "%d",
	    impl("com.apple.siri.metrics.SiriTurnRestatement",
	    "bundleIdentifier"));
	line("siri_unknown", "%d",
	    impl("com.apple.siri.metrics.SiriTurnRestatement", "NoSuchXYZ"));

	line("unknown_feature", "%d", impl("AppKit", "NoSuchFeatureXYZ"));
	line("unknown_domain", "%d", impl("NoSuchDomainXYZ", "NoSuchFeature"));
	line("empty_domain", "%d", impl("", "Gelato"));
	line("empty_feature", "%d", impl("AppKit", ""));
	line("empty_both", "%d", impl("", ""));

	line("case_domain", "%d", impl("appkit", "Gelato"));
	line("case_feature", "%d", impl("AppKit", "gelato"));
	line("case_both_upper", "%d", impl("APPKIT", "GELATO"));

	line("dotted_domain_unknown", "%d", impl("com.apple.AppKit", "Gelato"));
	line("dotted_feature", "%d", impl("AppKit", "Gelato.x"));
	line("domain_plist_suffix", "%d", impl("AppKit.plist", "Gelato"));
	line("domain_space", "%d", impl("App Kit", "Gelato"));
	line("domain_pct", "%d", impl("%s%n", "Gelato"));
	line("feature_pct", "%d", impl("AppKit", "%n"));
	line("feature_slash", "%d", impl("AppKit", "a/b"));
	line("domain_trail_space", "%d", impl("AppKit ", "Gelato"));
	line("feature_trail_space", "%d", impl("AppKit", "Gelato "));
	line("feature_lead_space", "%d", impl("AppKit", " Gelato"));

	line("slash_dot_domain", "%d", impl("./AppKit", "Gelato"));
	line("slash_mid_domain", "%d", impl("a/b", "Gelato"));
	line("slash_abs_domain", "%d", impl("/AppKit", "Gelato"));
	line("slash_trail_domain", "%d", impl("AppKit/", "Gelato"));
	line("slash_dotdot_domain", "%d",
	    impl("../FeatureFlags/Domain/AppKit", "Gelato"));
	line("dotdot_domain", "%d", impl("..", "Gelato"));
	line("domain_slash_domain", "%d", impl("Domain/AppKit", "Gelato"));

	line("long_domain_4999", "%d", impl(x4999, "Gelato"));
	line("long_feature_4999", "%d", impl("AppKit", x4999));
	line("long_domain_1023", "%d", impl(x1023, "Gelato"));
	line("long_domain_1024", "%d", impl(x1024, "Gelato"));
	line("long_feature_gelato4999", "%d", impl("AppKit", gel4999));

	line("repeat_gelato", "%d%d%d", impl("AppKit", "Gelato"),
	    impl("AppKit", "Gelato"), impl("AppKit", "Gelato"));

	sweep("simp_true", "AppKit", "Gelato", simple);
	sweep("simp_noenabled", "AppKit",
	    "PreventAutomaticTerminationBackgrounding", simple);
	sweep("simp_unknown", "AppKit", "NoSuchFeatureXYZ", simple);
	sweep("simp_nested_enabled", "AppKit", "Enabled", simple);
	sweep("simp_siri_name", "com.apple.siri.metrics.SiriTurnRestatement",
	    "name", simple);
	sweep("simp_empty", "", "", simple);
	sweep("simp_case_domain", "appkit", "Gelato", simple);

	line("custom_on", "%d", impl("C72Test", "On"));
	line("custom_off", "%d", impl("C72Test", "Off"));
	line("custom_noenabled", "%d", impl("C72Test", "NoEnabled"));
	line("custom_baretrue", "%d", impl("C72Test", "BareTrue"));
	line("custom_barefalse", "%d", impl("C72Test", "BareFalse"));
	line("custom_string", "%d", impl("C72Test", "StringVal"));
	line("custom_int", "%d", impl("C72Test", "IntVal"));
	line("custom_emptydict", "%d", impl("C72Test", "EmptyDict"));
	line("custom_enabledstring", "%d", impl("C72Test", "EnabledString"));
	line("custom_offafterother", "%d", impl("C72Test", "OffAfterOther"));
	line("custom_unknown", "%d", impl("C72Test", "NoSuchXYZ"));

	line("bin_on", "%d", impl("C72Bin", "On"));
	line("bad_on", "%d", impl("C72Bad", "On"));

	line("local_on", "%d", impl("C72Local", "LocalOn"));
	line("local_only_local", "%d", impl("C72Local", "LocalOnlyLocal"));
	line("local_fallback_system", "%d", impl("C72Local", "LocalOnlySys"));
	line("local_unknown", "%d", impl("C72Local", "NoSuchXYZ"));

	null_case("null_impl_domain", 0, NULL, "Gelato", 0, impl, simple);
	null_case("null_impl_feature", 0, "AppKit", NULL, 0, impl, simple);
	null_case("null_impl_both", 0, NULL, NULL, 0, impl, simple);
	null_case("null_simple_domain0", 1, NULL, "Gelato", 0, impl, simple);
	null_case("null_simple_domain1", 1, NULL, "Gelato", 1, impl, simple);
	null_case("null_simple_feature", 1, "AppKit", NULL, 1, impl, simple);
	null_case("null_simple_both1", 1, NULL, NULL, 1, impl, simple);

	free(x1023);
	free(x1024);
	free(x4999);
	free(gel4999);

	line("end", "1");
	fputs(outbuf, stdout);
	return check_mode ? check_output() : 0;
}
