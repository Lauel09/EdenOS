/* SPDX-License-Identifier: MPL-2.0 */
/* C149-gprobe: regex, glob, fnmatch, wordexp and search.h behavior. */
#include <errno.h>
#include <fcntl.h>
#include <fnmatch.h>
#include <glob.h>
#include <limits.h>
#include <regex.h>
#include <search.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <unistd.h>
#include <wordexp.h>
#include "C149-probe.h"

static void
re_one(const char *name, const char *pat, const char *str, int flags,
    size_t nm, int use_startend)
{
	regex_t re;
	regmatch_t pm[4];
	int rc, i, matched = 0;
	char eb[128];
	char val[512];
	int off = 0;

	memset(&re, 0, sizeof re);
	memset(pm, 0xAA, sizeof pm);
	rc = regcomp(&re, pat, flags);
	if (rc != 0) {
		regerror(rc, &re, eb, sizeof eb);
		line(name, "comp=%d %s", rc != 0, esc(eb));
		regfree(&re);
		return;
	}
	if (use_startend) {
		pm[0].rm_so = 0;
		pm[0].rm_eo = (regoff_t)strlen(str);
	}
	rc = regexec(&re, str, nm, pm, use_startend ? REG_STARTEND : 0);
	off += snprintf(val + off, sizeof val - (size_t)off, "exec=%d",
	    rc == 0);
	if (rc == 0) {
		for (i = 0; i < (int)nm; i++)
			off += snprintf(val + off, sizeof val - (size_t)off,
			    " g%d=%d,%d", i, (int)pm[i].rm_so, (int)pm[i].rm_eo);
		matched = 1;
	} else {
		regerror(rc, &re, eb, sizeof eb);
		off += snprintf(val + off, sizeof val - (size_t)off, " %s",
		    esc(eb));
	}
	(void)matched;
	line(name, "%s", val);
	regfree(&re);
}

static void
regex_checks(void)
{
	re_one("re.ere", "a(b+)c", "xabbcy", REG_EXTENDED, 3, 0);
	re_one("re.bre", "\\(a\\)\\1", "zaab", 0, 3, 0);
	re_one("re.cls", "[[:digit:]]+", "ab123cd", REG_EXTENDED, 2, 0);
	re_one("re.anch", "^abc$", "abc", 0, 1, 0);
	re_one("re.anch.nl", "^abc$", "x\nabc", REG_NEWLINE, 1, 0);
	re_one("re.notbol", "^bc", "abc", REG_NOTBOL, 1, 0);
	re_one("re.icase", "HELLO", "hello", REG_ICASE, 1, 0);
	re_one("re.nosub", "b", "abc", REG_NOSUB, 0, 0);
	re_one("re.alt", "cat|dog", "hotdog", REG_EXTENDED, 1, 0);
	re_one("re.interval", "a{2,3}", "aaaa", REG_EXTENDED, 1, 0);
	re_one("re.empty", "x*", "abc", REG_EXTENDED, 1, 0);
	re_one("re.nomatch", "zzz", "abc", 0, 1, 0);
	re_one("re.startend", "^bc", "abc", 0, 1, 1);
	re_one("re.bad", "[a", "a", 0, 1, 0);
	re_one("re.bad2", "*a", "a", 0, 1, 0);
	re_one("re.backref", "(a)(b)\\2\\1", "abba", 0, 4, 0);
}

static void
glob_print(const char *name, glob_t *g)
{
	char val[1024];
	size_t i;
	int off = 0;

	off += snprintf(val + off, sizeof val - (size_t)off, "n=%zu", g->gl_pathc);
	for (i = 0; i < g->gl_pathc && i < 12; i++)
		off += snprintf(val + off, sizeof val - (size_t)off, " [%s]",
		    g->gl_pathv[i] ? g->gl_pathv[i] : "null");
	line(name, "%s", val);
}

static void
glob_checks(void)
{
	char tdir[] = "/tmp/c149-g.XXXXXX";
	char cwd[PATH_MAX];
	int fd;

	if (getcwd(cwd, sizeof cwd) == NULL)
		cwd[0] = 0;
	if (mkdtemp(tdir) == NULL) {
		line("glob.mkdtemp", "fail errno=%d", errno);
		return;
	}
	if (chdir(tdir) != 0) {
		line("glob.chdir", "fail errno=%d", errno);
		return;
	}
	{
		static const char *files[] = { "a.c", "b.c", ".h.c", "x y.c",
		    "aa.c", "bb.c", "sub" };
		size_t i;

		for (i = 0; i < sizeof files / sizeof files[0]; i++) {
			if (strcmp(files[i], "sub") == 0)
				mkdir(files[i], 0755);
			else {
				fd = open(files[i], O_CREAT | O_WRONLY, 0644);
				if (fd >= 0)
					close(fd);
			}
		}
		fd = open("sub/d.c", O_CREAT | O_WRONLY, 0644);
		if (fd >= 0)
			close(fd);
		fd = open("sub/e.h", O_CREAT | O_WRONLY, 0644);
		if (fd >= 0)
			close(fd);
	}
	{
		glob_t g;

		memset(&g, 0, sizeof g);
		line("glob.basic.rc", "%d", glob("*.c", 0, NULL, &g));
		glob_print("glob.basic", &g);
		globfree(&g);
		memset(&g, 0, sizeof g);
		line("glob.dot.rc", "%d", glob(".*", 0, NULL, &g));
		glob_print("glob.dot", &g);
		globfree(&g);
		memset(&g, 0, sizeof g);
		line("glob.sub.rc", "%d", glob("sub/*", 0, NULL, &g));
		glob_print("glob.sub", &g);
		globfree(&g);
		memset(&g, 0, sizeof g);
		line("glob.mark.rc", "%d", glob("*/", GLOB_MARK, NULL, &g));
		glob_print("glob.mark", &g);
		globfree(&g);
		memset(&g, 0, sizeof g);
		g.gl_offs = 2;
		line("glob.doofs.rc", "%d", glob("a.c", GLOB_DOOFFS, NULL, &g));
		line("glob.doofs", "%zu %d %d %s", g.gl_pathc, g.gl_pathv[0] == NULL,
		    g.gl_pathv[1] == NULL, g.gl_pathv[2] ? g.gl_pathv[2] : "null");
		globfree(&g);
		memset(&g, 0, sizeof g);
		line("glob.nomatch.rc", "%d", glob("nomatch*", 0, NULL, &g));
		glob_print("glob.nomatch", &g);
		globfree(&g);
		memset(&g, 0, sizeof g);
		line("glob.nocheck.rc", "%d", glob("nomatch*", GLOB_NOCHECK, NULL, &g));
		glob_print("glob.nocheck", &g);
		globfree(&g);
		memset(&g, 0, sizeof g);
		line("glob.append1.rc", "%d", glob("a*.c", 0, NULL, &g));
		line("glob.append2.rc", "%d", glob("b*.c", GLOB_APPEND, NULL, &g));
		glob_print("glob.append", &g);
		globfree(&g);
		memset(&g, 0, sizeof g);
		{
			char cwd[PATH_MAX], home[PATH_MAX];

			if (getcwd(cwd, sizeof cwd) == NULL)
				cwd[0] = 0;
			mkdir("home", 0755);
			snprintf(home, sizeof home, "%s/home", cwd);
			setenv("HOME", home, 1);
			line("glob.tilde.rc", "%d", glob("~", GLOB_TILDE, NULL, &g));
			line("glob.tilde", "n=%zu eq=%d sfx=%s", g.gl_pathc,
			    g.gl_pathc == 1 && strcmp(g.gl_pathv[0], home) == 0,
			    g.gl_pathc == 1 ? g.gl_pathv[0] + strlen(cwd) : "");
			globfree(&g);
		}
		memset(&g, 0, sizeof g);
		line("glob.brace.rc", "%d", glob("{aa,bb}.c", GLOB_BRACE, NULL, &g));
		glob_print("glob.brace", &g);
		globfree(&g);
		memset(&g, 0, sizeof g);
		line("glob.nomagic.rc", "%d", glob("a.c", GLOB_NOMAGIC, NULL, &g));
		glob_print("glob.nomagic", &g);
		globfree(&g);
	}
	if (cwd[0])
		chdir(cwd);
	{
		char cmd[64];

		snprintf(cmd, sizeof cmd, "rm -rf %s", tdir);
		if (system(cmd) != 0)
			rmdir(tdir);
	}
}

static void
fnmatch_checks(void)
{
	line("fnm.basic", "%d %d", fnmatch("*.c", "a.c", 0),
	    fnmatch("*.c", "a.h", 0));
	line("fnm.path", "%d %d", fnmatch("a/*.c", "a/b.c", FNM_PATHNAME),
	    fnmatch("a/*.c", "a/b/c.c", FNM_PATHNAME));
	line("fnm.nopath", "%d", fnmatch("a/*.c", "a/b/c.c", 0));
	line("fnm.period", "%d %d", fnmatch("*", ".foo", FNM_PERIOD),
	    fnmatch("*", ".foo", 0));
	line("fnm.period.path", "%d", fnmatch("a/*", "a/.x", FNM_PERIOD | FNM_PATHNAME));
	line("fnm.noescape", "%d %d", fnmatch("a\\*b", "a*b", 0),
	    fnmatch("a\\*b", "a*b", FNM_NOESCAPE));
	line("fnm.escape2", "%d", fnmatch("a\\*b", "a\\*b", FNM_NOESCAPE));
	line("fnm.casefold", "%d %d", fnmatch("ABC", "abc", FNM_CASEFOLD),
	    fnmatch("ABC", "abc", 0));
	line("fnm.bracket", "%d %d %d", fnmatch("[a-c]", "b", 0),
	    fnmatch("[!a]", "b", 0), fnmatch("[^a]", "a", 0));
	line("fnm.bracket2", "%d %d", fnmatch("[]a]", "]", 0),
	    fnmatch("[", "[", 0));
	line("fnm.star.empty", "%d", fnmatch("*", "", 0));
	line("fnm.trailbs", "%d", fnmatch("a\\", "a\\", 0));
	line("fnm.leadingdir", "%d", fnmatch("a", "a/b", FNM_LEADING_DIR));
	line("fnm.range.rev", "%d", fnmatch("[c-a]", "b", 0));
}

static void
wordexp_print(const char *name, wordexp_t *we)
{
	char val[1024];
	size_t i;
	int off = 0;

	off += snprintf(val + off, sizeof val - (size_t)off, "n=%zu",
	    we->we_wordc);
	for (i = 0; i < we->we_wordc && i < 8; i++)
		off += snprintf(val + off, sizeof val - (size_t)off, " [%s]",
		    esc(we->we_wordv[i]));
	line(name, "%s", val);
}

static void
wordexp_checks(void)
{
	wordexp_t we;

	memset(&we, 0, sizeof we);
	line("we.basic.rc", "%d", wordexp("a b  c", &we, 0));
	wordexp_print("we.basic", &we);
	wordfree(&we);
	memset(&we, 0, sizeof we);
	line("we.quote.rc", "%d", wordexp("'a b' c \"d e\"", &we, 0));
	wordexp_print("we.quote", &we);
	wordfree(&we);
	memset(&we, 0, sizeof we);
	line("we.esc.rc", "%d", wordexp("a\\ b", &we, 0));
	wordexp_print("we.esc", &we);
	wordfree(&we);
	setenv("FOO", "bar", 1);
	memset(&we, 0, sizeof we);
	line("we.var.rc", "%d", wordexp("$FOO x ${FOO}y", &we, 0));
	wordexp_print("we.var", &we);
	wordfree(&we);
	unsetenv("NOPE");
	memset(&we, 0, sizeof we);
	line("we.undef.rc", "%d", wordexp("$NOPE", &we, WRDE_UNDEF));
	wordfree(&we);
	memset(&we, 0, sizeof we);
	line("we.cmdsub.rc", "%d", wordexp("`echo hi`", &we, WRDE_NOCMD));
	wordfree(&we);
	memset(&we, 0, sizeof we);
	line("we.syntax.rc", "%d", wordexp("'unbalanced", &we, 0));
	wordfree(&we);
	memset(&we, 0, sizeof we);
	we.we_offs = 2;
	line("we.offs.rc", "%d", wordexp("p q", &we, WRDE_DOOFFS));
	line("we.offs", "%zu %d %d %s", we.we_wordc, we.we_wordv[0] == NULL,
	    we.we_wordv[1] == NULL, we.we_wordv[2] ? we.we_wordv[2] : "null");
	wordfree(&we);
	memset(&we, 0, sizeof we);
	line("we.empty.rc", "%d", wordexp("", &we, 0));
	line("we.empty.n", "%zu", we.we_wordc);
	wordfree(&we);
	setenv("HOME", "/tmp/fakehome", 1);
	memset(&we, 0, sizeof we);
	line("we.tilde.rc", "%d", wordexp("~", &we, 0));
	wordexp_print("we.tilde", &we);
	wordfree(&we);
}

/* --- search.h --- */

static int walked[32];
static int nwalked;

static void
twalk_cb(const void *nodep, VISIT which, int depth)
{
	int v = **(const int *const *)nodep;

	(void)depth;
	switch (which) {
	case postorder:
	case leaf:
		if (nwalked < 32)
			walked[nwalked++] = v;
		break;
	case preorder:
	case endorder:
		break;
	}
}

static int
tree_cmp(const void *a, const void *b)
{
	return *(const int *)a - *(const int *)b;
}

static int
elem_cmp(const void *a, const void *b)
{
	return *(const int *)a - *(const int *)b;
}

static void
search_checks(void)
{
	void *root = NULL, *p;
	int i, vals[8] = { 5, 3, 8, 1, 9, 2, 7, 0 };
	int dup = 8;

	for (i = 0; i < 8; i++)
		tsearch(&vals[i], &root, tree_cmp);
	p = tfind(&dup, &root, tree_cmp);
	line("tsearch.find", "%d %d", p != NULL, p ? **(int **)p : -1);
	{
		int miss = 4;

		line("tsearch.miss", "%d", tfind(&miss, &root,
		    tree_cmp) == NULL);
	}
	{
		int again = 8;
		void *q = tsearch(&again, &root, tree_cmp);
		int *found = *(int **)q;

		line("tsearch.dup", "%d", *found);
	}
	nwalked = 0;
	twalk(root, twalk_cb);
	{
		char val[256];
		int off = 0;

		for (i = 0; i < nwalked; i++)
			off += snprintf(val + off, sizeof val - (size_t)off, "%d,", walked[i]);
		line("twalk", "%s", val);
	}
	{
		int del = 1;
		void *r = tdelete(&del, &root, tree_cmp);

		line("tdelete.leaf", "%d", r != NULL);
		r = tdelete(&del, &root, tree_cmp);
		line("tdelete.missing", "%d", r == NULL);
	}
	nwalked = 0;
	twalk(root, twalk_cb);
	{
		char val[256];
		int off = 0;

		for (i = 0; i < nwalked; i++)
			off += snprintf(val + off, sizeof val - (size_t)off, "%d,", walked[i]);
		line("twalk2", "%s", val);
	}
	{
		ENTRY e, *ep;

		line("hcreate", "%d", hcreate(8));
		line("hcreate.again", "%d", hcreate(8));
		e.key = (char *)"k1";
		e.data = (char *)"v1";
		ep = hsearch(e, ENTER);
		line("hsearch.enter", "%d %s", ep != NULL, ep ? (char *)ep->data : "null");
		e.key = (char *)"k1";
		e.data = (char *)"v2";
		ep = hsearch(e, ENTER);
		line("hsearch.dup", "%d %s", ep != NULL, ep ? (char *)ep->data : "null");
		e.key = (char *)"k1";
		ep = hsearch(e, FIND);
		line("hsearch.find", "%d %s", ep != NULL, ep ? (char *)ep->data : "null");
		e.key = (char *)"nope";
		ep = hsearch(e, FIND);
		line("hsearch.miss", "%d", ep == NULL);
		/* hdestroy() crashes the macOS 26 host libc (SIGABRT), so it
		 * is not probed; the small table leak ends with the process. */
	}
	{
		int arr[6] = { 10, 20, 30, 40, 0, 0 };
		int key = 30, miss = 99;
		size_t n = 4;
		int *q;

		q = lfind(&key, arr, &n, sizeof(int), elem_cmp);
		line("lfind.hit", "%d", q ? *q : -1);
		q = lfind(&miss, arr, &n, sizeof(int), elem_cmp);
		line("lfind.miss", "%d n=%zu", q == NULL, n);
		q = lsearch(&miss, arr, &n, sizeof(int), elem_cmp);
		line("lsearch.add", "%d n=%zu", q ? *q : -1, n);
		q = lsearch(&key, arr, &n, sizeof(int), elem_cmp);
		line("lsearch.dup", "%d n=%zu", q ? *q : -1, n);
	}
}

int
main(int argc, char **argv)
{
	regex_checks();
	glob_checks();
	fnmatch_checks();
	wordexp_checks();
	search_checks();
	return c149_finish(argc, argv, "C149-gprobe");
}
