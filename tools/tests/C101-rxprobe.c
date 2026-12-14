/* SPDX-License-Identifier: MPL-2.0 */
/*
 * C101 differential probe 3: libsystem_c regex / glob / fnmatch.
 * Deterministic lines only; glob fixtures live under a fixed /tmp path and
 * only basenames are printed.
 *   C101-rxprobe                     emit all check lines
 *   C101-rxprobe --check <golden> [variants]
 */
#include <errno.h>
#include <fnmatch.h>
#include <glob.h>
#include <pwd.h>
#include <regex.h>
#include <stdarg.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <unistd.h>

#define MAXKV 2048
struct kv { char name[160]; char val[640]; };
static struct kv emitted[MAXKV];
static struct kv variants[MAXKV];
static int nemitted, nvariants;

static void
line(const char *name, const char *fmt, ...)
{
	char tmp[640];
	va_list ap;

	va_start(ap, fmt);
	vsnprintf(tmp, sizeof(tmp), fmt, ap);
	va_end(ap);
	if (nemitted < MAXKV) {
		snprintf(emitted[nemitted].name, sizeof(emitted[nemitted].name),
		    "c101r.%s", name);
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

/* ---------------- fnmatch ---------------- */

static void
fn_section(void)
{
	static const struct { const char *pat, *str; int flags; } t[] = {
		{ "*.txt", "a.txt", 0 },
		{ "*.txt", "a.txtx", 0 },
		{ "a?c", "abc", 0 },
		{ "a?c", "ac", 0 },
		{ "[abc]x", "bx", 0 },
		{ "[!abc]x", "bx", 0 },
		{ "[a-c]x", "bx", 0 },
		{ "[a-c]x", "dx", 0 },
		{ "[]]", "]", 0 },
		{ "[", "[", 0 },
		{ "\\*", "*", 0 },
		{ "\\*", "a", 0 },
		{ "*", "a/b", FNM_PATHNAME },
		{ "*", "ab", FNM_PATHNAME },
		{ "a/*", "a/b", FNM_PATHNAME },
		{ ".*", ".x", FNM_PERIOD },
		{ "*", ".x", FNM_PERIOD },
		{ ".*", ".x", 0 },
		{ "*.TXT", "a.txt", FNM_CASEFOLD },
		{ "*.TXT", "a.txt", 0 },
		{ "*a", "ba", FNM_NOESCAPE },
		{ "\\a", "a", FNM_NOESCAPE },
		{ "\\a", "\\a", FNM_NOESCAPE },
		{ "", "", 0 },
		{ "", "x", 0 },
		{ "a*b*c", "aXbYc", 0 },
		{ "a*b*c", "aXbY", 0 },
	};
	size_t i;

	for (i = 0; i < sizeof(t) / sizeof(t[0]); i++) {
		char nm[32];

		snprintf(nm, sizeof nm, "fnm%d", (int)i);
		line(nm, "%s|%s|%x=%d", t[i].pat, t[i].str, t[i].flags,
		    fnmatch(t[i].pat, t[i].str, t[i].flags));
	}
}

/* ---------------- glob ---------------- */

static void
glob_dump(const char *tag, glob_t *g)
{
	size_t i;
	char base[128];

	{
		char nm[128];

		snprintf(nm, sizeof nm, "%s.hdr", tag);
		line(nm, "rc=0 pc=%zu mc=%zu", g->gl_pathc, g->gl_matchc);
	}
	for (i = 0; i < g->gl_pathc && i < 8; i++) {
		const char *p = g->gl_pathv[i];
		const char *b = strrchr(p, '/');
		char nm[128];

		snprintf(base, sizeof base, "%s", b ? b + 1 : p);
		if (b && b[1] == 0)
			snprintf(base, sizeof base, "/");
		snprintf(nm, sizeof nm, "%s.p%zu", tag, i);
		line(nm, "%s", base);
	}
}

static void
glob_section(void)
{
	glob_t g;
	int r;
	char cwd[256];
	char oldcwd[1024];

	if (getcwd(oldcwd, sizeof oldcwd) == NULL)
		oldcwd[0] = 0;
	snprintf(cwd, sizeof cwd, "/tmp/C101-glob-%ld", (long)getpid());
	mkdir(cwd, 0755);
	chdir(cwd);
	mkdir("sub", 0755);
	{
		FILE *f;
		const char *names[] = { "a.txt", "b.txt", "c.dat", ".hidden",
		    "sub/x.txt", "sub/y.dat" };
		size_t i;
		for (i = 0; i < sizeof(names) / sizeof(names[0]); i++) {
			f = fopen(names[i], "w");
			if (f) { fputs("x", f); fclose(f); }
		}
	}

	memset(&g, 0, sizeof g);
	r = glob("*.txt", 0, NULL, &g);
	line("glob.txt.rc", "%d", r);
	glob_dump("glob.txt", &g);
	globfree(&g);

	memset(&g, 0, sizeof g);
	r = glob("*.nope", 0, NULL, &g);
	line("glob.nomatch.rc", "%d", r);
	line("glob.nomatch.pc", "%zu", g.gl_pathc);
	globfree(&g);

	memset(&g, 0, sizeof g);
	r = glob("*.nope", GLOB_NOCHECK, NULL, &g);
	line("glob.nocheck.rc", "%d", r);
	glob_dump("glob.nocheck", &g);
	globfree(&g);

	memset(&g, 0, sizeof g);
	r = glob("{a,b}.txt", GLOB_BRACE, NULL, &g);
	line("glob.brace.rc", "%d", r);
	glob_dump("glob.brace", &g);
	globfree(&g);

	memset(&g, 0, sizeof g);
	r = glob("sub", GLOB_MARK, NULL, &g);
	line("glob.mark.rc", "%d", r);
	glob_dump("glob.mark", &g);
	globfree(&g);

	memset(&g, 0, sizeof g);
	r = glob("*.txt", 0, NULL, &g);
	r = glob("*.dat", GLOB_APPEND, NULL, &g);
	line("glob.append.rc", "%d", r);
	glob_dump("glob.append", &g);
	globfree(&g);

	memset(&g, 0, sizeof g);
	r = glob("\\*.txt", GLOB_NOESCAPE, NULL, &g);
	line("glob.noescape.rc", "%d", r);
	globfree(&g);

	/*
	 * Tilde expansion reads $HOME (or the passwd entry), so pin HOME to
	 * the fixture directory: host and guest then exercise the same path.
	 */
	{
		char *oldhome = getenv("HOME") ? strdup(getenv("HOME")) : NULL;

		setenv("HOME", cwd, 1);
		memset(&g, 0, sizeof g);
		r = glob("~", GLOB_TILDE, NULL, &g);
		line("glob.tilde.rc", "%d", r);
		line("glob.tilde.is_home", "%d",
		    r == 0 && g.gl_pathc == 1 &&
		    strcmp(g.gl_pathv[0], cwd) == 0);
		globfree(&g);

		memset(&g, 0, sizeof g);
		r = glob("~/sub", GLOB_TILDE, NULL, &g);
		line("glob.tilde.sub.rc", "%d", r);
		line("glob.tilde.sub.p0", "%d",
		    r == 0 && g.gl_pathc == 1 &&
		    strcmp(g.gl_pathv[0] + strlen(cwd), "/sub") == 0);
		globfree(&g);

		if (oldhome != NULL) {
			setenv("HOME", oldhome, 1);
			free(oldhome);
		} else
			unsetenv("HOME");
	}

	unlink("sub/x.txt"); unlink("sub/y.dat"); rmdir("sub");
	unlink("a.txt"); unlink("b.txt"); unlink("c.dat"); unlink(".hidden");
	rmdir(cwd);
	if (oldcwd[0] != 0)
		chdir(oldcwd);
}

/* ---------------- regex ---------------- */

static void
rx_exec(const char *tag, regex_t *re, const char *str, int flags, int nm)
{
	regmatch_t m[4];
	int r, i;

	for (i = 0; i < 4; i++) {
		m[i].rm_so = -2;
		m[i].rm_eo = -2;
	}
	r = regexec(re, str, (size_t)nm, m, flags);
	{
		char nb[128];

		snprintf(nb, sizeof nb, "%s.rc", tag);
		line(nb, "%d", r);
		for (i = 0; i < nm && i < 4; i++) {
			snprintf(nb, sizeof nb, "%s.m%d", tag, i);
			line(nb, "%d,%d", (int)m[i].rm_so, (int)m[i].rm_eo);
		}
	}
}

static void
rx_section(void)
{
	regex_t re;
	int r;
	char err[128];

	r = regcomp(&re, "(a+)(b*)c", REG_EXTENDED);
	line("rx.ere.comp", "%d", r);
	rx_exec("rx.ere", &re, "xxaaabbczz", 0, 3);
	rx_exec("rx.ere.nomatch", &re, "xxabx", 0, 3);
	rx_exec("rx.ere.notbol", &re, "xxaaabbczz", REG_NOTBOL, 3);
	regfree(&re);

	r = regcomp(&re, "^a+$", REG_EXTENDED);
	line("rx.anch.comp", "%d", r);
	rx_exec("rx.anch.yes", &re, "aaa", 0, 1);
	rx_exec("rx.anch.no", &re, "aaa\n", 0, 1);
	rx_exec("rx.anch.newline", &re, "aaa\n", REG_NEWLINE, 1);
	regfree(&re);

	r = regcomp(&re, "AB", REG_EXTENDED | REG_ICASE);
	line("rx.icase.comp", "%d", r);
	rx_exec("rx.icase", &re, "xaby", 0, 1);
	regfree(&re);

	r = regcomp(&re, "b", REG_EXTENDED | REG_NOSUB);
	line("rx.nosub.comp", "%d", r);
	rx_exec("rx.nosub", &re, "abc", 0, 1);
	regfree(&re);

	r = regcomp(&re, "\\(a*\\)b\\1", 0);
	line("rx.bre.comp", "%d", r);
	rx_exec("rx.bre", &re, "xaabax", 0, 2);
	rx_exec("rx.bre.no", &re, "xaabx", 0, 2);
	regfree(&re);

	r = regcomp(&re, "[[:digit:]]+", REG_EXTENDED);
	line("rx.class.comp", "%d", r);
	rx_exec("rx.class", &re, "ab123cd", 0, 1);
	regfree(&re);

	r = regcomp(&re, "(x)(y)", REG_EXTENDED);
	line("rx.startend.comp", "%d", r);
	{
		regmatch_t m[3];
		const char *s = "zxyw";
		m[0].rm_so = 1;
		m[0].rm_eo = 3;
		r = regexec(&re, s, 3, m, REG_STARTEND);
		line("rx.startend.rc", "%d", r);
		line("rx.startend.m0", "%d,%d", (int)m[0].rm_so, (int)m[0].rm_eo);
		line("rx.startend.m1", "%d,%d", (int)m[1].rm_so, (int)m[1].rm_eo);
	}
	regfree(&re);

	errno = 0;
	r = regcomp(&re, "[", REG_EXTENDED);
	line("rx.bad.comp", "%d:%d", r, errno);
	if (r) {
		memset(err, 0, sizeof err);
		r = regerror(r, &re, err, sizeof err);
		line("rx.bad.errlen", "%d", r);
		line("rx.bad.err", "%s", err);
	}

	errno = 0;
	r = regcomp(&re, "a\\(", REG_EXTENDED);
	line("rx.bad2.comp", "%d:%d", r, errno);

	{
		static const char *alts[] = {
			"^([0-9]{1,3})\\.([0-9]{1,3})\\.([0-9]{1,3})$",
			"alpha|beta|gamma",
			"(a|ab)(c|bcd)(d*)",
		};
		static const char *strs[] = {
			"192.168.0.1", "192.168.0.256x", "beta", "delta",
			"abcd", "abcdd",
		};
		size_t i, j;

		for (i = 0; i < sizeof(alts) / sizeof(alts[0]); i++) {
			char nm[64];

			r = regcomp(&re, alts[i], REG_EXTENDED);
			snprintf(nm, sizeof nm, "rx.alt.comp%d", (int)i);
			line(nm, "%d", r);
			for (j = 0; j < sizeof(strs) / sizeof(strs[0]); j++) {
				regmatch_t m[4];
				int k;

				for (k = 0; k < 4; k++) {
					m[k].rm_so = -2;
					m[k].rm_eo = -2;
				}
				r = regexec(&re, strs[j], 4, m, 0);
				snprintf(nm, sizeof nm, "rx.alt%d.%d", (int)i, (int)j);
				line(nm, "rc=%d m0=%d,%d m1=%d,%d m2=%d,%d m3=%d,%d",
				    r, (int)m[0].rm_so, (int)m[0].rm_eo,
				    (int)m[1].rm_so, (int)m[1].rm_eo,
				    (int)m[2].rm_so, (int)m[2].rm_eo,
				    (int)m[3].rm_so, (int)m[3].rm_eo);
			}
			regfree(&re);
		}
	}
}

int
main(int argc, char **argv)
{
	int check = argc >= 3 && strcmp(argv[1], "--check") == 0;
	int n = 0, matched = 0, nvar = 0, diffs = 0, i;

	if (check)
		load_variants(argc >= 4 ? argv[3] : NULL);
	fn_section();
	glob_section();
	rx_section();

	if (!check) {
		for (i = 0; i < nemitted; i++)
			printf("%s=%s\n", emitted[i].name, emitted[i].val);
		return 0;
	}
	{
		FILE *f = fopen(argv[2], "r");
		char buf[1024];

		if (!f) {
			fprintf(stderr, "C101: cannot open golden %s\n", argv[2]);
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
						printf("C101-DIFF %s host=%s guest=%s\n",
						    buf, eq + 1, emitted[i].val);
					}
				}
				break;
			}
			if (!found) {
				diffs++;
				printf("C101-DIFF %s host=%s guest=(missing)\n",
				    buf, eq + 1);
			}
		}
		fclose(f);
	}
	printf("C101-CHECK %s n=%d matched=%d variants=%d diffs=%d\n",
	    diffs == 0 ? "PASS" : "FAIL", n, matched, nvar, diffs);
	return diffs == 0 ? 0 : 1;
}
