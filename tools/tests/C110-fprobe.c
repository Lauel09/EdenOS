/* SPDX-License-Identifier: MPL-2.0 */
/*
 * C110 filesystem/path probe: fts(3) traversal in physical and logical
 * modes, fts_children/fts_set, realpath edge cases, getdate templates and
 * wordexp leftover flags.
 */
#include "C110-probe.h"

#include <errno.h>
#include <fcntl.h>
#include <fts.h>
#include <limits.h>
#include <locale.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>
#include <unistd.h>
#include <wordexp.h>
#include <sys/stat.h>
#include <sys/types.h>

static char g_dir[PATH_MAX];

static void
mkfile(const char *rel)
{
	FILE *f = fopen(rel, "w");

	if (f) {
		fputs("x", f);
		fclose(f);
	}
}

static const char *
rel(const char *p)
{
	size_t n = strlen(g_dir);

	if (p && strncmp(p, g_dir, n) == 0)
		return p + n;
	return p ? p : "(null)";
}

static const char *
infoname(int info)
{
	switch (info) {
	case FTS_D: return "D";
	case FTS_DC: return "DC";
	case FTS_DEFAULT: return "DEFAULT";
	case FTS_DNR: return "DNR";
	case FTS_DOT: return "DOT";
	case FTS_DP: return "DP";
	case FTS_ERR: return "ERR";
	case FTS_F: return "F";
	case FTS_INIT: return "INIT";
	case FTS_NS: return "NS";
	case FTS_NSOK: return "NSOK";
	case FTS_SL: return "SL";
	case FTS_SLNONE: return "SLNONE";
	default: return "?";
	}
}

static int
fts_cmp(const FTSENT **a, const FTSENT **b)
{
	return strcmp((*a)->fts_name, (*b)->fts_name);
}

static void
fts_walk(const char *name, int options)
{
	char *paths[2] = { (char *)".", NULL };
	FTS *fts = fts_open(paths, options, fts_cmp);
	FTSENT *e;
	int i = 0;

	if (!fts) {
		line(name, "open=null errno=%d", errno);
		return;
	}
	while ((e = fts_read(fts)) != NULL && i < 64) {
		char nm[80];

		snprintf(nm, sizeof nm, "%s.%d", name, i);
		if (e->fts_info == FTS_NS)
			line(nm, "%s %s lvl=%d errno=%d",
			    e->fts_path, infoname(e->fts_info), e->fts_level,
			    e->fts_errno);
		else
			line(nm, "%s %s lvl=%d mode=%07o",
			    e->fts_path, infoname(e->fts_info), e->fts_level,
			    (options & FTS_NOSTAT) ? 0u :
			    (e->fts_info == FTS_F || e->fts_info == FTS_D ||
			    e->fts_info == FTS_SL ?
			    (unsigned)(e->fts_statp->st_mode & 07777) : 0));
		i++;
	}
	line(name, "closed=%d", fts_close(fts) == 0);
}

static void
fts_children_walk(void)
{
	char *paths[2] = { (char *)".", NULL };
	FTS *fts = fts_open(paths, FTS_PHYSICAL, fts_cmp);
	FTSENT *e, *c;
	int di = 0;

	if (!fts) {
		line("fts.children", "open=null");
		return;
	}
	while ((e = fts_read(fts)) != NULL) {
		int ci = 0;

		if (e->fts_info != FTS_D)
			continue;
		c = fts_children(fts, 0);
		line_n("fts.children.dir.%d", di++, "%s", e->fts_path);
		for (; c; c = c->fts_link, ci++) {
			char nm[80];

			snprintf(nm, sizeof nm, "fts.children.entry.%d.%d", di - 1, ci);
			line(nm, "%s %s", c->fts_name, infoname(c->fts_info));
			if (strcmp(c->fts_name, "b") == 0)
				fts_set(fts, c, FTS_SKIP);
		}
		if (strcmp(e->fts_path, "./a") == 0) {
			int r = fts_set(fts, e, FTS_SKIP);

			line("fts.set.a", "r=%d", r);
		}
	}
	line("fts.children.closed", "%d", fts_close(fts) == 0);
}

static void
rp(const char *name, const char *path, int buf)
{
	char *r;
	char b[PATH_MAX];
	int e;

	errno = 0;
	r = buf ? realpath(path, b) : realpath(path, NULL);
	e = errno;
	line(name, "ret=%s errno=%d [%s]", r ? "ok" : "null", e,
	    r ? rel(r) : "");
	if (r && !buf)
		free(r);
}

static void
gd(const char *name, const char *input)
{
	struct tm *tm;
	int e;

	errno = 0;
	tm = getdate(input);
	e = getdate_err;
	if (!tm) {
		line(name, "null err=%d", e);
		return;
	}
	line(name, "%04d-%02d-%02d %02d:%02d:%02d wd=%d yd=%d dst=%d tz=%ld",
	    tm->tm_year + 1900, tm->tm_mon + 1, tm->tm_mday, tm->tm_hour,
	    tm->tm_min, tm->tm_sec, tm->tm_wday, tm->tm_yday, tm->tm_isdst,
	    tm->tm_gmtoff);
}

static void
we(const char *name, const char *s, int flags, int offs, wordexp_t *prev)
{
	wordexp_t w;
	int r, i;

	memset(&w, 0, sizeof w);
	w.we_offs = (size_t)offs;
	if (prev) {
		w = *prev;
	}
	errno = 0;
	r = wordexp(s, &w, flags);
	line(name, "r=%d errno=%d c=%zu", r, errno, w.we_wordc);
	if (r == 0) {
		for (i = 0; i < offs + (int)w.we_wordc && i < offs + 8; i++) {
			char nm[96];

			snprintf(nm, sizeof nm, "%s.w.%d", name, i);
			line(nm, "[%s]", w.we_wordv[i] ?
			    w.we_wordv[i] : "(null)");
		}
	}
	if (prev)
		*prev = w;
	else
		wordfree(&w);
}

int
main(int argc, char **argv)
{
	char old[PATH_MAX];
	char tpl[PATH_MAX];
	wordexp_t reuse;

	setlocale(LC_ALL, "C");
	unsetenv("LANG");
	unsetenv("LC_ALL");
	if (getcwd(old, sizeof old) == NULL)
		return 2;
	snprintf(g_dir, sizeof g_dir, "%s/c110fXXXXXX",
	    getenv("TMPDIR") ? getenv("TMPDIR") : "/tmp");
	if (mkdtemp(g_dir) == NULL)
		return 2;
	if (chdir(g_dir) != 0)
		return 2;
	if (getcwd(g_dir, sizeof g_dir) == NULL)
		return 2;

	/* fts tree */
	mkdir("a", 0755);
	mkdir("b", 0755);
	mkdir("b/sub", 0755);
	mkfile("a/f1");
	mkfile("a/f2");
	mkfile("b/sub/g");
	mkfile("zfile");
	if (symlink("a/f1", "link") != 0)
		return 2;

	fts_walk("fts.phys", FTS_PHYSICAL);
	fts_walk("fts.logical", FTS_LOGICAL);
	fts_walk("fts.seedot", FTS_PHYSICAL | FTS_SEEDOT);
	fts_walk("fts.nostat", FTS_PHYSICAL | FTS_NOSTAT);
	fts_children_walk();

	/* realpath */
	rp("rp.file", "a/f1", 0);
	rp("rp.buf", "a/../a/./f1", 1);
	rp("rp.link", "link", 0);
	rp("rp.dir", "a", 0);
	rp("rp.dirslash", "a/", 0);
	rp("rp.dslash", "a//f1", 0);
	rp("rp.dots", "./a/./f2", 0);
	rp("rp.missing", "a/nope", 0);
	rp("rp.empty", "", 0);
	rp("rp.notdir", "zfile/..", 0);
	rp("rp.abs", "/", 0);
	rp("rp.dotdot", "a/..", 0);

	/* getdate */
	setenv("TZ", "UTC0", 1);
	tzset();
	snprintf(tpl, sizeof tpl, "%s/tpl", g_dir);
	{
		FILE *f = fopen("tpl", "w");

		fputs("%Y-%m-%d %H:%M:%S\n%A %B %d %Y %H:%M:%S\n%H:%M:%S\n", f);
		fclose(f);
	}
	setenv("DATEMSK", tpl, 1);
	gd("gd.full", "2020-01-02 03:04:05");
	gd("gd.words", "Thursday January 02 2020 03:04:05");
	gd("gd.time", "23:59:58");
	gd("gd.bad", "garbage");
	gd("gd.empty", "");
	unsetenv("DATEMSK");
	gd("gd.nomask", "2020-01-02 03:04:05");

	/* wordexp leftovers */
	setenv("C110V", "hello", 1);
	we("we.doofs", "a b", WRDE_DOOFFS, 3, NULL);
	memset(&reuse, 0, sizeof reuse);
	we("we.append1", "a", 0, 0, &reuse);
	we("we.append2", "b c", WRDE_APPEND, 0, &reuse);
	wordfree(&reuse);
	{
		wordexp_t r2;

		memset(&r2, 0, sizeof r2);
		we("we.reuse1", "a b c", 0, 0, &r2);
		we("we.reuse2", "d", WRDE_REUSE, 0, &r2);
		wordfree(&r2);
	}
	we("we.nocmd.dollar", "$(echo hi)", WRDE_NOCMD, 0, NULL);
	we("we.nocmd.tick", "`echo hi`", WRDE_NOCMD, 0, NULL);
	we("we.undef", "$C110_UNDEF", WRDE_UNDEF, 0, NULL);
	we("we.var", "$C110V/${C110V:-def}", 0, 0, NULL);
	we("we.quote", "'a b' \"c d\" e\\ f", 0, 0, NULL);
	we("we.badchar.semi", "a;b", 0, 0, NULL);
	we("we.badchar.amp", "a&b", 0, 0, NULL);
	we("we.badchar.pipe", "a|b", 0, 0, NULL);
	we("we.badchar.lt", "a<b", 0, 0, NULL);
	we("we.badchar.brace", "{a,b}", 0, 0, NULL);

	chdir(old);
	return c110_finish(argc, argv, "C110-F");
}
