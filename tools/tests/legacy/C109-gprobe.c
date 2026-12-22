/* SPDX-License-Identifier: MPL-2.0 */
/*
 * C109 pattern probe: fnmatch flags and bracket expressions, glob options
 * (mark/brace/tilde/onlydir/nocheck), wordexp quoting, expansion and errors.
 */
#include "C109-probe.h"

#include <fnmatch.h>
#include <glob.h>
#include <limits.h>
#include <wordexp.h>
#include <unistd.h>
#include <sys/stat.h>

static char g_dir[PATH_MAX];
static char g_old[PATH_MAX];

static void
mkfile(const char *rel)
{
	FILE *f = fopen(rel, "w");

	if (f) {
		fputs("x", f);
		fclose(f);
	}
}

static void
setup(void)
{
	if (getcwd(g_old, sizeof g_old) == NULL)
		g_old[0] = 0;
	snprintf(g_dir, sizeof g_dir, "%s/c109gXXXXXX",
	    getenv("TMPDIR") ? getenv("TMPDIR") : "/tmp");
	if (mkdtemp(g_dir) == NULL)
		exit(2);
	if (chdir(g_dir) != 0)
		exit(2);
	mkfile("a.c");
	mkfile("b.c");
	mkfile(".h.c");
	mkfile("x[1].c");
	mkfile("a*b");
	mkfile("m1.c");
	mkfile("m2.c");
	if (mkdir("sub", 0755) != 0)
		exit(2);
	mkfile("sub/c.c");
	mkfile("sub/d.txt");
}

static void
teardown(void)
{
	if (g_old[0])
		(void)chdir(g_old);
}

int
main(int argc, char **argv)
{
	static const struct {
		const char *pat, *str;
		int flags;
	} fn[] = {
		{"*.c", "a.c", 0}, {"*.c", "a.h", 0}, {"a?c", "abc", 0},
		{"a?c", "a/c", 0}, {"a?c", "a/c", FNM_PATHNAME},
		{"a/*", "a/b", FNM_PATHNAME}, {"a/*", "a/b/c", FNM_PATHNAME},
		{"a*/b", "a/b", FNM_PATHNAME}, {"*/b", "a/b", FNM_PATHNAME},
		{"a[B-D]c", "aCc", 0}, {"a[B-D]c", "aEc", 0},
		{"[!a]", "b", 0}, {"[!a]", "a", 0}, {"[]a]", "]", 0},
		{"[]a]", "a", 0}, {"[[:digit:]]", "7", 0},
		{"[[:digit:]]", "x", 0}, {"[^a-c]", "d", 0},
		{"\\*", "*", 0}, {"\\*", "\\x", 0}, {"\\*", "*", FNM_NOESCAPE},
		{"a\\*b", "a*b", 0}, {"a\\*b", "axb", 0},
		{"*", ".x", 0}, {"*", ".x", FNM_PERIOD}, {".*", ".x", 0},
		{".*", ".x", FNM_PERIOD}, {"?*", "", 0}, {"*", "", 0},
		{"AbC", "abc", FNM_CASEFOLD}, {"[A-Z]", "q", FNM_CASEFOLD},
		{"[A-Z]", "q", 0}, {"*.C", "a.c", FNM_CASEFOLD},
		{"a/b", "a/b", FNM_PATHNAME}, {"a/*/b", "a/x/b", FNM_PATHNAME},
		{"a/*/b", "a/x/y/b", FNM_PATHNAME},
		{"", "", 0}, {"\\", "\\", 0}, {"a\\", "a", 0}, {"[a", "[a", 0},
		{"[!]", "x", 0}, {"a/*", "a/", FNM_PATHNAME},
		{"*/", "a/", FNM_PATHNAME}, {"//a", "//a", FNM_PATHNAME},
		{"a\\/b", "a/b", FNM_PATHNAME}, {"[[:alpha:]]", "A", 0},
		{"[[:space:]]", " ", 0}, {"*/*", ".a/b", FNM_PERIOD},
		{"*/*", "a/.b", FNM_PERIOD}, {"[a-c-e]", "d", 0},
		{"[a-c-e]", "-", 0}, {"\\\\", "\\\\", 0},
	};
	static const struct {
		const char *pat;
		int flags;
	} gl[] = {
		{"*.c", 0}, {"*", 0}, {".*", 0}, {"sub/*", 0}, {"sub/*.c", 0},
		{"no*", GLOB_NOCHECK}, {"no*", 0}, {"*", GLOB_MARK},
		{"{a,b}.c", GLOB_BRACE}, {"~", GLOB_TILDE | GLOB_NOCHECK},
		{"nomagic", GLOB_NOMAGIC}, {"[ab].c", 0}, {"?.c", 0},
	};
	static const struct {
		const char *words;
		int flags;
	} we[] = {
		{"a b  c", 0}, {"'a b' c", 0}, {"\"x y\"", 0}, {"a\\ b", 0},
		{"$WVAR", 0}, {"${WVAR}", 0}, {"pre${WVAR}post", 0},
		{"$WUNSET", 0}, {"$WUNSET", WRDE_UNDEF}, {"$(echo hi)", WRDE_NOCMD},
		{"m*", 0}, {"b*", 0},
		{"`echo hi`", WRDE_NOCMD}, {"'abc", 0}, {"abc\\", 0},
		{"*.txt", 0}, {"", 0}, {"   ", 0},
	};
	char buf[PATH_MAX];
	size_t i, j;
	int rc;
	glob_t g;
	wordexp_t w;

	setup();
	setenv("WVAR", "hello world", 1);
	unsetenv("WUNSET");
	setenv("HOME", "/fixed/home", 1);

	for (i = 0; i < sizeof fn / sizeof fn[0]; i++) {
		char nm[32];

		rc = fnmatch(fn[i].pat, fn[i].str, fn[i].flags);
		snprintf(nm, sizeof nm, "fn.%zu", i);
		line(nm, "rc=%d", rc);
	}

	for (i = 0; i < sizeof gl / sizeof gl[0]; i++) {
		char nm[32];
		int flags = gl[i].flags;

		memset(&g, 0, sizeof g);
		rc = glob(gl[i].pat, flags, NULL, &g);
		snprintf(nm, sizeof nm, "gl.%zu", i);
		if (rc == 0) {
			line(nm, "rc=0 n=%zu", g.gl_pathc);
			for (j = 0; j < g.gl_pathc && j < 12; j++) {
				char pn[48];

				snprintf(pn, sizeof pn, "gl.%zu.p.%zu", i, j);
				line_str(pn, g.gl_pathv[j]);
			}
			globfree(&g);
		} else {
			line(nm, "rc=%d n=%zu", rc, g.gl_pathc);
			if (rc == GLOB_NOMATCH || rc == GLOB_NOSPACE || rc == GLOB_ABORTED)
				globfree(&g);
		}
	}

	for (i = 0; i < sizeof we / sizeof we[0]; i++) {
		char nm[32];

		memset(&w, 0, sizeof w);
		rc = wordexp(we[i].words, &w, we[i].flags);
		snprintf(nm, sizeof nm, "we.%zu", i);
		if (rc == 0) {
			line(nm, "rc=0 n=%zu", w.we_wordc);
			for (j = 0; j < w.we_wordc && j < 8; j++) {
				char wn[48];

				snprintf(wn, sizeof wn, "we.%zu.w.%zu", i, j);
				line_str(wn, w.we_wordv[j]);
			}
			wordfree(&w);
		} else {
			line(nm, "rc=%d", rc);
		}
	}

	/* glob: DOOFFS, APPEND, MAGCHAR */
	memset(&g, 0, sizeof g);
	g.gl_offs = 2;
	rc = glob("a.c", GLOB_DOOFFS, NULL, &g);
	line("gl.doffs", "rc=%d n=%zu p0n=%d p1n=%d p2=%s", rc, g.gl_pathc,
	    g.gl_pathv[0] == NULL, g.gl_pathv[1] == NULL,
	    g.gl_pathv[2] ? g.gl_pathv[2] : "null");
	globfree(&g);
	memset(&g, 0, sizeof g);
	rc = glob("a.c", 0, NULL, &g);
	line("gl.app.1", "rc=%d n=%zu", rc, g.gl_pathc);
	rc = glob("b.c", GLOB_APPEND, NULL, &g);
	line("gl.app.2", "rc=%d n=%zu last=%s", rc, g.gl_pathc,
	    g.gl_pathv[g.gl_pathc - 1]);
	line("gl.magchar", "mag=%d", (g.gl_flags & GLOB_MAGCHAR) != 0);
	globfree(&g);

	/* wordext extras */
	{
		static const struct { const char *s; int fl; } w2[] = {
			{"~", 0}, {"$((1+2))", 0}, {"\\$WVAR", 0},
			{"\"$WVAR\"", 0}, {"a'b'c", 0}, {"$WVAR$WVAR", 0},
			{"  a  ", 0}, {"''", 0}, {"\"\"", 0}, {"$(echo hi)", 0},
			{"$((", 0}, {"a b", WRDE_NOCMD},
		};

		for (i = 0; i < sizeof w2 / sizeof w2[0]; i++) {
			char nm[32];

			memset(&w, 0, sizeof w);
			rc = wordexp(w2[i].s, &w, w2[i].fl);
			snprintf(nm, sizeof nm, "we2.%zu", i);
			if (rc == 0) {
				line(nm, "rc=0 n=%zu", w.we_wordc);
				for (j = 0; j < w.we_wordc && j < 4; j++) {
					char wn[48];

					snprintf(wn, sizeof wn, "we2.%zu.w.%zu", i, j);
					line_str(wn, w.we_wordv[j]);
				}
				wordfree(&w);
			} else {
				line(nm, "rc=%d", rc);
			}
		}
	}
	memset(&w, 0, sizeof w);
	rc = wordexp("x", &w, 0);
	rc = wordexp("y z", &w, WRDE_APPEND);
	line("we2.append", "rc=%d n=%zu", rc, w.we_wordc);
	for (j = 0; j < w.we_wordc; j++) {
		char wn[48];

		snprintf(wn, sizeof wn, "we2.append.w.%zu", j);
		line_str(wn, w.we_wordv[j]);
	}
	wordfree(&w);

	/* reuse/append flags on a freed-but-kept vector */
	memset(&w, 0, sizeof w);
	rc = wordexp("one", &w, 0);
	line("we.reuse.1", "rc=%d n=%zu", rc, w.we_wordc);
	rc = wordexp("two", &w, WRDE_REUSE);
	line("we.reuse.2", "rc=%d n=%zu", rc, w.we_wordc);
	wordfree(&w);

	/* doffs: first N words stay untouched */
	memset(&w, 0, sizeof w);
	rc = wordexp("x y", &w, WRDE_DOOFFS);
	line("we.doffs.1", "rc=%d n=%zu", rc, w.we_wordc);
	wordfree(&w);

	(void)buf;
	teardown();
	return c109_finish(argc, argv, "C109-G");
}
