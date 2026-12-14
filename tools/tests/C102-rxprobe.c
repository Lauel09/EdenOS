/* SPDX-License-Identifier: MPL-2.0 */
/*
 * C102 differential probe 3: libsystem_c regex/glob/fnmatch edge cases.
 * regex: back-references (matched, unmatched, nonexistent), regcomp
 * error codes and regerror text, REG_STARTEND with embedded NUL,
 * REG_NOTBOL/NOTEOL/NEWLINE, word boundaries, UTF-8 multibyte match.
 * glob: GLOB_APPEND/NOSORT/MARK/DOOFFS/NOCHECK/LIMIT/ALTDIRFUNC and
 * magic corner cases. fnmatch: FNM_LEADING_DIR and flag combinations.
 *   C102-rxprobe                   emit all check lines
 *   C102-rxprobe --check <golden> [variants]
 */
#include "C102-probe.h"

#include <dirent.h>
#include <errno.h>
#include <fnmatch.h>
#include <glob.h>
#include <limits.h>
#include <locale.h>
#include <regex.h>
#include <stdint.h>
#include <sys/stat.h>
#include <unistd.h>

/* ---------------- fnmatch ---------------- */

static void
fn_section(void)
{
	static const struct { const char *pat, *str; int flags; } t[] = {
		{ "a*b", "a/b", FNM_PATHNAME },
		{ "a/*/b", "a/x/b", FNM_PATHNAME },
		{ "a/*/b", "a/x/y/b", FNM_PATHNAME },
		{ "*", ".x", FNM_PERIOD | FNM_PATHNAME },
		{ "a/*", "a/.x", FNM_PERIOD | FNM_PATHNAME },
		{ "a/.*", "a/.x", FNM_PERIOD | FNM_PATHNAME },
		{ "a/*", "a/b/c", FNM_LEADING_DIR },
		{ "a/*", "a/b/c", 0 },
		{ "a/b", "a/b/c", FNM_LEADING_DIR },
		{ "*", "a/b/c", FNM_LEADING_DIR },
		{ "A*", "abc", FNM_CASEFOLD },
		{ "[A-Z]*", "abc", FNM_CASEFOLD },
		{ "[a-z]*", "ABC", FNM_CASEFOLD },
		{ "[!a-z]*", "ABC", FNM_CASEFOLD },
		{ "[[:alpha:]]*", "1x", 0 },
		{ "[[:alpha:]]*", "ax", 0 },
		{ "[[:space:]]", "\t", 0 },
		{ "\\[a]", "[a]", 0 },
		{ "\\[a]", "[a]", FNM_NOESCAPE },
		{ "[\\]]", "]", 0 },
		{ "a[", "a[", 0 },
		{ "a\\", "a\\", 0 },
		{ "*", "", 0 },
		{ "?", "", 0 },
		{ "a*b*c*d", "aXbYcZd", 0 },
	};
	size_t i;

	for (i = 0; i < sizeof(t) / sizeof(t[0]); i++) {
		char nm[32];

		snprintf(nm, sizeof nm, "fnm%zu", i);
		line(nm, "%s|%s|%x=%d", t[i].pat, t[i].str, t[i].flags,
		    fnmatch(t[i].pat, t[i].str, t[i].flags));
	}
}

/* ---------------- glob ---------------- */

static void
glob_dump(const char *tag, glob_t *g)
{
	size_t i;
	char nm[128];

	snprintf(nm, sizeof nm, "%s.hdr", tag);
	line(nm, "pc=%zu mc=%zu", g->gl_pathc, g->gl_matchc);
	for (i = 0; i < g->gl_pathc && i < 8; i++) {
		const char *p = g->gl_pathv[i];
		const char *b;

		snprintf(nm, sizeof nm, "%s.p%zu", tag, i);
		if (p == NULL) {
			line(nm, "(null)");
			continue;
		}
		b = strrchr(p, '/');
		line(nm, "%s", b ? b + 1 : p);
	}
}

/* Sorted, so filesystem order does not matter when NOSORT is used. */
static void
glob_dump_sorted(const char *tag, glob_t *g)
{
	char items[8][64];
	size_t n = 0, i, j;

	for (i = 0; i < g->gl_pathc && n < 8; i++) {
		const char *p = g->gl_pathv[i];
		const char *b = strrchr(p, '/');

		snprintf(items[n], sizeof items[n], "%s", b ? b + 1 : p);
		n++;
	}
	for (i = 0; i < n; i++)
		for (j = i + 1; j < n; j++)
			if (strcmp(items[j], items[i]) < 0) {
				char tmp[64];

				strcpy(tmp, items[i]);
				strcpy(items[i], items[j]);
				strcpy(items[j], tmp);
			}
	line(tag, "pc=%zu", g->gl_pathc);
	for (i = 0; i < n; i++) {
		char nm[64];

		snprintf(nm, sizeof nm, "%s.s%zu", tag, i);
		line(nm, "%s", items[i]);
	}
}

static int alt_entry;

static void *
alt_opendir(const char *path)
{
	(void)path;
	alt_entry = 0;
	return (void *)&alt_entry;
}

static struct dirent *
alt_readdir(void *dirloc)
{
	static struct dirent de;
	static const char *names[] = { "alt-a", "alt-b" };
	int *n = dirloc;

	if (*n >= 2)
		return NULL;
	memset(&de, 0, sizeof de);
	de.d_ino = 1;
	de.d_type = DT_REG;
	snprintf(de.d_name, sizeof de.d_name, "%s", names[(*n)++]);
	return &de;
}

static void
alt_closedir(void *dirloc)
{
	(void)dirloc;
}

static int
alt_stat(const char *path, struct stat *sb)
{
	memset(sb, 0, sizeof *sb);
	sb->st_mode = S_IFREG | 0644;
	(void)path;
	return 0;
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
	snprintf(cwd, sizeof cwd, "/tmp/C102-glob-%ld", (long)getpid());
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
			if (f) {
				fputs("x", f);
				fclose(f);
			}
		}
	}

	memset(&g, 0, sizeof g);
	r = glob("*.txt", 0, NULL, &g);
	r = glob("*.dat", GLOB_APPEND, NULL, &g);
	line("glob.append2.rc", "%d", r);
	glob_dump("glob.append2", &g);
	globfree(&g);

	memset(&g, 0, sizeof g);
	r = glob("*.txt", GLOB_NOSORT, NULL, &g);
	line("glob.nosort.rc", "%d", r);
	glob_dump_sorted("glob.nosort", &g);
	globfree(&g);

	memset(&g, 0, sizeof g);
	r = glob("a.txt", GLOB_MARK, NULL, &g);
	line("glob.mark.file.rc", "%d", r);
	glob_dump("glob.mark.file", &g);
	globfree(&g);

	memset(&g, 0, sizeof g);
	g.gl_offs = 2;
	r = glob("*.txt", GLOB_DOOFFS, NULL, &g);
	line("glob.doofs.rc", "%d", r);
	line("glob.doofs.null", "%d:%d", g.gl_pathv[0] == NULL,
	    g.gl_pathv[1] == NULL);
	glob_dump("glob.doofs", &g);
	globfree(&g);

	memset(&g, 0, sizeof g);
	r = glob("no*match", GLOB_NOCHECK | GLOB_NOSORT, NULL, &g);
	line("glob.nocheck2.rc", "%d", r);
	glob_dump("glob.nocheck2", &g);
	globfree(&g);

	memset(&g, 0, sizeof g);
	r = glob("sub/", GLOB_MARK, NULL, &g);
	line("glob.trailslash.rc", "%d", r);
	glob_dump("glob.trailslash", &g);
	globfree(&g);

	memset(&g, 0, sizeof g);
	r = glob("a[b", 0, NULL, &g);
	line("glob.unterm.rc", "%d", r);
	glob_dump("glob.unterm", &g);
	globfree(&g);

	memset(&g, 0, sizeof g);
	r = glob("**", 0, NULL, &g);
	line("glob.dstar.rc", "%d", r);
	glob_dump_sorted("glob.dstar", &g);
	globfree(&g);

	memset(&g, 0, sizeof g);
	g.gl_opendir = alt_opendir;
	g.gl_readdir = alt_readdir;
	g.gl_closedir = alt_closedir;
	g.gl_stat = alt_stat;
	g.gl_lstat = alt_stat;
	r = glob("alt-*", GLOB_ALTDIRFUNC, NULL, &g);
	line("glob.alt.rc", "%d", r);
	glob_dump("glob.alt", &g);
	globfree(&g);

	/* GLOB_APPEND on a never-initialised glob_t: macOS treats it as a
	 * first call; pin what happens instead of assuming. */
	{
		glob_t g2;

		memset(&g2, 0, sizeof g2);
		r = glob("a.txt", GLOB_APPEND | GLOB_NOSORT, NULL, &g2);
		line("glob.append.fresh.rc", "%d", r);
		line("glob.append.fresh.pc", "%zu", g2.gl_pathc);
		globfree(&g2);
	}

	unlink("sub/x.txt");
	unlink("sub/y.dat");
	rmdir("sub");
	unlink("a.txt");
	unlink("b.txt");
	unlink("c.dat");
	unlink(".hidden");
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
rx_err(const char *tag, const char *pat, int cflags)
{
	regex_t re;
	int r;
	char err[128];

	memset(&re, 0, sizeof re);
	errno = 0;
	r = regcomp(&re, pat, cflags);
	{
		char nm[128];

		snprintf(nm, sizeof nm, "%s.code", tag);
		line(nm, "%d:%d", r, errno);
		if (r != 0) {
			memset(err, 0, sizeof err);
			regerror(r, &re, err, sizeof err);
			snprintf(nm, sizeof nm, "%s.msg", tag);
			line(nm, "%s", err);
		} else
			regfree(&re);
	}
}

static void
rx_section(void)
{
	regex_t re;
	int r;
	char err[128];

	/* back-references */
	r = regcomp(&re, "\\(a\\+\\)\\(b\\+\\)\\2\\1", 0);
	line("rx.br2.comp", "%d", r);
	rx_exec("rx.br2.yes", &re, "xabba y", 0, 3);
	rx_exec("rx.br2.no", &re, "xabab y", 0, 3);
	regfree(&re);

	/* the same backrefs with real ERE repetition */
	r = regcomp(&re, "(a+)(b+)\\2\\1", REG_EXTENDED);
	line("rx.br2e.comp", "%d", r);
	rx_exec("rx.br2e.yes", &re, "xabbay", 0, 3);
	rx_exec("rx.br2e.no", &re, "xababy", 0, 3);
	regfree(&re);

	r = regcomp(&re, "\\(a\\)\\1", 0);
	line("rx.br1.comp", "%d", r);
	rx_exec("rx.br1.yes", &re, "zaaz", 0, 2);
	rx_exec("rx.br1.no", &re, "zaz", 0, 2);
	regfree(&re);

	/* back-reference to a group that did not participate */
	r = regcomp(&re, "\\(a\\)\\|b\\1", 0);
	line("rx.brun.comp", "%d", r);
	rx_exec("rx.brun.a", &re, "a", 0, 2);
	rx_exec("rx.brun.b", &re, "b", 0, 2);
	regfree(&re);

	/* ERE: \( is a literal backslash-paren, \1 is undefined */
	rx_err("rx.ere.paren", "\\(a\\)", REG_EXTENDED);
	rx_err("rx.ere.br", "a\\1", REG_EXTENDED);
	rx_err("rx.bre.br9", "\\(a\\)\\9", 0);
	rx_err("rx.bre.esc", "a\\", 0);

	/* regcomp error battery */
	rx_err("rx.e.brack", "[abc", REG_EXTENDED);
	rx_err("rx.e.brack2", "[]", REG_EXTENDED);
	rx_err("rx.e.paren", "(abc", REG_EXTENDED);
	rx_err("rx.e.paren2", "abc)", REG_EXTENDED);
	rx_err("rx.e.brace", "a{", REG_EXTENDED);
	rx_err("rx.e.brace2", "a{2,1}", REG_EXTENDED);
	rx_err("rx.e.badbr", "a{999999999999}", REG_EXTENDED);
	rx_err("rx.e.rpt", "*a", REG_EXTENDED);
	rx_err("rx.e.rpt2", "a**", REG_EXTENDED);
	rx_err("rx.e.range", "[z-a]", REG_EXTENDED);
	rx_err("rx.e.ctype", "[[:nosuch:]]", REG_EXTENDED);
	rx_err("rx.e.collate", "[[.nosuch.]]", REG_EXTENDED);
	rx_err("rx.e.q", "a\\qb", REG_EXTENDED);

	/* regerror with no error and with an invalid code */
	r = regerror(0, NULL, err, sizeof err);
	line("rx.err0", "%d:%s", r, err);
	r = regerror(0, NULL, NULL, 0);
	line("rx.err0.len", "%d", r);

	/* REG_STARTEND over a buffer with an embedded NUL */
	{
		const char data[] = "ab\0cd";
		regmatch_t m[1];

		r = regcomp(&re, "c.", REG_EXTENDED);
		line("rx.nul.comp", "%d", r);
		m[0].rm_so = 0;
		m[0].rm_eo = sizeof data - 1;
		r = regexec(&re, data, 1, m, REG_STARTEND);
		line("rx.nul.rc", "%d", r);
		line("rx.nul.m0", "%d,%d", (int)m[0].rm_so, (int)m[0].rm_eo);
		regfree(&re);
	}

	/* REG_NOTBOL / REG_NOTEOL */
	r = regcomp(&re, "^a", REG_EXTENDED);
	line("rx.bol.comp", "%d", r);
	rx_exec("rx.bol", &re, "a", 0, 1);
	rx_exec("rx.bol.not", &re, "a", REG_NOTBOL, 1);
	regfree(&re);
	r = regcomp(&re, "a$", REG_EXTENDED);
	line("rx.eol.comp", "%d", r);
	rx_exec("rx.eol", &re, "a", 0, 1);
	rx_exec("rx.eol.not", &re, "a", REG_NOTEOL, 1);
	rx_exec("rx.eol.nl", &re, "a\n", 0, 1);
	rx_exec("rx.eol.nl.newline", &re, "a\n", REG_NEWLINE, 1);
	regfree(&re);

	/* REG_NEWLINE affects dot and negated classes */
	r = regcomp(&re, "a.b", REG_EXTENDED);
	line("rx.dot.comp", "%d", r);
	rx_exec("rx.dot", &re, "a\nb", 0, 1);
	rx_exec("rx.dot.newline", &re, "a\nb", REG_NEWLINE, 1);
	rx_exec("rx.dot.match", &re, "axb", 0, 1);
	regfree(&re);

	/* word boundaries (BSD extension) */
	rx_err("rx.wb.comp", "[[:<:]]a[[:>:]]", REG_EXTENDED);
	r = regcomp(&re, "[[:<:]]a[[:>:]]", REG_EXTENDED);
	if (r == 0) {
		rx_exec("rx.wb.yes", &re, "a b", 0, 1);
		rx_exec("rx.wb.no", &re, "ab", 0, 1);
		regfree(&re);
	}

	/* empty pattern and empty string */
	r = regcomp(&re, "", REG_EXTENDED);
	line("rx.empty.comp", "%d", r);
	rx_exec("rx.empty", &re, "abc", 0, 1);
	regfree(&re);

	/* nmatch 0 with a pmatch array present */
	r = regcomp(&re, "b+", REG_EXTENDED);
	line("rx.nm0.comp", "%d", r);
	{
		regmatch_t m[1];

		m[0].rm_so = -2;
		r = regexec(&re, "abbc", 0, m, 0);
		line("rx.nm0.rc", "%d:%d", r, (int)m[0].rm_so);
	}
	regfree(&re);

	/* UTF-8 multibyte matching */
	/* LC_CTYPE only: no locale files for the other categories. */
	setlocale(LC_CTYPE, "C.UTF-8");
	r = regcomp(&re, "^.\xc3\xa9$", REG_EXTENDED);
	line("rx.u8.comp", "%d", r);
	rx_exec("rx.u8.1", &re, "\xc3\xa9", 0, 1);
	rx_exec("rx.u8.2", &re, "x\xc3\xa9", 0, 1);
	regfree(&re);
	r = regcomp(&re, ".", REG_EXTENDED);
	line("rx.u8.dot.comp", "%d", r);
	rx_exec("rx.u8.dot", &re, "\xc3\xa9", 0, 1);
	regfree(&re);
	r = regcomp(&re, "[\xc3\xa9]", REG_EXTENDED);
	line("rx.u8.br.comp", "%d", r);
	rx_exec("rx.u8.br", &re, "\xc3\xa9", 0, 1);
	regfree(&re);
	/* invalid byte in the subject: REG_ILLSEQ */
	r = regcomp(&re, ".", REG_EXTENDED);
	line("rx.u8.bad.comp", "%d", r);
	rx_exec("rx.u8.bad", &re, "\xe9", 0, 1);
	regfree(&re);
	setlocale(LC_ALL, "C");
}

int
main(int argc, char **argv)
{
	fn_section();
	glob_section();
	rx_section();
	return c102_finish(argc, argv, "C102-RX");
}
