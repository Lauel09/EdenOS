/* SPDX-License-Identifier: MPL-2.0
 * C69 differential probe: libsystem_trial functional breadth.
 * dlopen /usr/lib/system/libsystem_trial.dylib; checks the six host
 * exports (SDK tbd: three _os_trial_*_impl functions, current 474;
 * dyld also exports MAX_FACTOR_STRING_LENGTH and the version pair),
 * no-daemon answers (has=0, getters return default verbatim), the
 * get_long length quirk (strlen >= MAX_FACTOR_STRING_LENGTH returns
 * 0, not the default), and NULL-argument aborts with exact host
 * assertion text (fork + pipe capture of stderr).
 * One line per check; --check golden [variants] multiset-compares.
 */
#include <dlfcn.h>
#include <limits.h>
#include <signal.h>
#include <stdarg.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/wait.h>
#include <unistd.h>

typedef int (*fhas)(const char *);
typedef int (*fbool)(const char *, const char *, int);
typedef long (*flong)(const char *, long);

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
	n = snprintf(outbuf + outlen, sizeof(outbuf) - outlen, "c69.%s=%s\n",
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

/* Run fn in a forked child with stderr captured; emit sig + err lines. */
static void null_case(const char *tag, int which, const char *a,
    const char *b, long d, fhas has, fbool gb, flong gl)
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
		/* Raw host semantics: die by the signal itself, without any
		 * runtime fatal-signal backtrace handler printing. */
		signal(SIGABRT, SIG_DFL);
		signal(SIGSEGV, SIG_DFL);
		signal(SIGBUS, SIG_DFL);
		signal(SIGILL, SIG_DFL);
		signal(SIGFPE, SIG_DFL);
		signal(SIGTRAP, SIG_DFL);
		if (which == 0)
			(void)has(a);
		else if (which == 1)
			(void)gb(a, b, (int)d);
		else
			(void)gl(a, d);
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
		printf("C69-CHECK FAIL cannot read golden %s\n", golden_path);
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
			printf("C69-DIFF extra=%s\n", got[y]);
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
		printf("C69-VARIANT %s\n", got[y]);
		variants++;
	}
	for (x = 0; x < ng; x++) {
		if (gold[x]) {
			printf("C69-DIFF missing=%s\n", gold[x]);
			diffs++;
		}
	}
	if (diffs) {
		printf("C69-CHECK FAIL n=%d matched=%d diffs=%d variants=%d\n",
		    ng, matched, diffs, variants);
		return 1;
	}
	printf("C69-CHECK PASS n=%d matched=%d variants=%d\n",
	    ng, matched, variants);
	return 0;
}

int main(int argc, char **argv)
{
	void *h;
	fhas has;
	fbool gb;
	flong gl;
	int *mx;
	double *vn;
	char *vs;
	char esc[128];
	size_t i;
	char *s2047, *s2048, *s2049, *s4999;

	for (int i2 = 1; i2 < argc; i2++) {
		if (strcmp(argv[i2], "--check") == 0)
			check_mode = 1;
		else if (check_mode && golden_path == NULL)
			golden_path = argv[i2];
		else if (check_mode)
			variants_path = argv[i2];
	}

	h = dlopen("/usr/lib/system/libsystem_trial.dylib", RTLD_LAZY);
	line("load", "%d", h != NULL);
	has = (fhas)dlsym(h, "_os_trial_factor_has_impl");
	gb = (fbool)dlsym(h, "_os_trial_factor_get_bool_impl");
	gl = (flong)dlsym(h, "_os_trial_factor_get_long_impl");
	mx = (int *)dlsym(h, "MAX_FACTOR_STRING_LENGTH");
	vn = (double *)dlsym(h, "libsystem_trialVersionNumber");
	vs = (char *)dlsym(h, "libsystem_trialVersionString");
	line("sym_has", "%d", has != NULL);
	line("sym_get_bool", "%d", gb != NULL);
	line("sym_get_long", "%d", gl != NULL);
	line("sym_max", "%d", mx != NULL);
	line("sym_vn", "%d", vn != NULL);
	line("sym_vs", "%d", vs != NULL);
	line("max", "%d", mx ? *mx : -1);
	line("vn", "%a", vn ? *vn : 0.0);
	line("vn_int", "%d", vn ? (int)*vn : -1);
	if (vs) {
		size_t o = 0;
		for (i = 0; vs[i] && o + 2 < sizeof(esc); i++) {
			if (vs[i] == '\n') {
				esc[o++] = '\\';
				esc[o++] = 'n';
			} else
				esc[o++] = vs[i];
		}
		esc[o] = 0;
		line("vs_len", "%zu", strlen(vs));
		line("vs", "%s", esc);
	} else {
		line("vs_len", "-1");
		line("vs", "(null)");
	}
	if (!has || !gb || !gl) {
		line("end", "1");
		fputs(outbuf, stdout);
		return check_mode ? check_output() : 0;
	}

	s2047 = mkstr('x', 2047);
	s2048 = mkstr('x', 2048);
	s2049 = mkstr('x', 2049);
	s4999 = mkstr('x', 4999);

	line("has_a", "%d", has("a"));
	line("has_empty", "%d", has(""));
	line("has_dotted", "%d", has("com.apple.trial.test"));
	line("has_space", "%d", has("hello world"));
	line("has_pct", "%d", has("%s%n%x"));
	line("has_slash", "%d", has("a/b:c"));
	line("has_2047", "%d", has(s2047));
	line("has_2048", "%d", has(s2048));
	line("has_4999", "%d", has(s4999));
	line("has_repeat", "%d%d%d", has("a"), has("a"), has("a"));

	line("bool_def1", "%d", gb("a", "b", 1));
	line("bool_def0", "%d", gb("a", "b", 0));
	line("bool_def2", "%d", gb("a", "b", 2));
	line("bool_defneg", "%d", gb("a", "b", -7));
	line("bool_defmax", "%d", gb("a", "b", INT_MAX));
	line("bool_defmin", "%d", gb("a", "b", INT_MIN));
	line("bool_empty", "%d", gb("", "", 5));
	line("bool_dotted", "%d", gb("com.apple.trial", "someFactor", 5));
	line("bool_same", "%d", gb("same", "same", 5));
	line("bool_longA2048", "%d", gb(s2048, "b", 5));
	line("bool_longB2049", "%d", gb("a", s2049, 5));
	line("bool_longboth4999", "%d", gb(s4999, s4999, 5));

	line("long_def42", "%ld", gl("a", 42));
	line("long_def0", "%ld", gl("a", 0));
	line("long_defneg", "%ld", gl("a", -123456789L));
	line("long_defmax", "%ld", gl("a", LONG_MAX));
	line("long_defmin", "%ld", gl("a", LONG_MIN));
	line("long_empty", "%ld", gl("", 7));
	line("long_dotted", "%ld", gl("com.apple.trial.someFactor", 7));
	line("long_2047", "%ld", gl(s2047, 7));
	line("long_2048", "%ld", gl(s2048, 7));
	line("long_2048_defneg", "%ld", gl(s2048, -99));
	line("long_2049", "%ld", gl(s2049, 7));
	line("long_4999", "%ld", gl(s4999, 7));

	null_case("null_has", 0, NULL, NULL, 0, has, gb, gl);
	null_case("null_bool_true", 1, NULL, "b", 1, has, gb, gl);
	null_case("null_bool_false", 1, "a", NULL, 1, has, gb, gl);
	null_case("null_bool_both", 1, NULL, NULL, 1, has, gb, gl);
	null_case("null_long", 2, NULL, NULL, 7, has, gb, gl);

	free(s2047);
	free(s2048);
	free(s2049);
	free(s4999);

	line("end", "1");
	fputs(outbuf, stdout);
	return check_mode ? check_output() : 0;
}
