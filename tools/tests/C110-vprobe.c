/* SPDX-License-Identifier: MPL-2.0 */
/*
 * C110 stdio/utility probe: memstream and fmemopen modes, setvbuf,
 * funopen/fopencookie callbacks, fwide, fgetpos/ungec/dprintf/%m, getopt_long,
 * qsort_r/heapsort/bsearch, tsearch/twalk, scandir, posix_spawn.
 */
#include "C110-probe.h"

#include <dirent.h>
#include <errno.h>
#include <fcntl.h>
#include <getopt.h>
#include <limits.h>
#include <locale.h>
#include <search.h>
#include <spawn.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
#include <wchar.h>
#include <sys/stat.h>
#include <sys/types.h>
#include <sys/wait.h>

extern char **environ;
extern int optreset;

struct memio {
	char buf[128];
	size_t len;
	size_t pos;
	int reads, writes, seeks, closes;
};

static int
mio_read(void *c, char *b, int n)
{
	struct memio *m = c;

	m->reads++;
	if (m->pos >= m->len)
		return 0;
	if ((size_t)n > m->len - m->pos)
		n = (int)(m->len - m->pos);
	memcpy(b, m->buf + m->pos, (size_t)n);
	m->pos += (size_t)n;
	return n;
}

static int
mio_write(void *c, const char *b, int n)
{
	struct memio *m = c;

	m->writes++;
	if (m->pos + (size_t)n > sizeof m->buf)
		n = (int)(sizeof m->buf - m->pos);
	memcpy(m->buf + m->pos, b, (size_t)n);
	m->pos += (size_t)n;
	if (m->pos > m->len)
		m->len = m->pos;
	return n;
}

static fpos_t
mio_seek(void *c, fpos_t off, int whence)
{
	struct memio *m = c;

	m->seeks++;
	if (whence == SEEK_SET)
		m->pos = (size_t)off;
	else if (whence == SEEK_CUR)
		m->pos += (size_t)off;
	else
		m->pos = m->len;
	return (fpos_t)m->pos;
}

static int
mio_close(void *c)
{
	struct memio *m = c;

	m->closes++;
	return 0;
}

static int
sel_lower(const struct dirent *d)
{
	const char *s = d->d_name;

	return s[0] >= 'a' && s[0] <= 'z';
}

static int
cmp_int(const void *a, const void *b)
{
	int x = *(const int *)a, y = *(const int *)b;

	return (x > y) - (x < y);
}

static int
cmp_str(const void *a, const void *b)
{
	return strcmp(a, b);
}

static int
cmp_int_r(void *ctx, const void *a, const void *b)
{
	int x = *(const int *)a, y = *(const int *)b;
	int *calls = ctx;

	(*calls)++;
	return (x > y) - (x < y);
}

static int
cmp_str_q(const void *a, const void *b)
{
	return strcmp(a, b);
}

static int
tw_seen;

static void
tw_action(const void *node, VISIT order, int level)
{
	if (order != postorder && order != leaf)
		return;
	line_n("twalk.%d", tw_seen++, "%s lvl=%d", *(char *const *)node, level);
}

int
main(int argc, char **argv)
{
	char *mb = NULL;
	size_t ms = 0;
	FILE *f;
	int i;

	setlocale(LC_ALL, "C");
	unsetenv("LANG");
	unsetenv("LC_ALL");

	/* open_memstream: partial flush, seek back, overwrite, append */
	f = open_memstream(&mb, &ms);
	fputs("abc", f);
	fflush(f);
	line("memstream.partial", "size=%zu [%s]", ms, mb);
	fseek(f, 1, SEEK_SET);
	fputs("XY", f);
	fseek(f, 0, SEEK_END);
	fputs("z", f);
	fclose(f);
	line("memstream.final", "size=%zu [%s]", ms, mb);
	free(mb);

	/* fmemopen write and append modes */
	{
		char fb[16];

		memset(fb, 'Q', sizeof fb);
		f = fmemopen(fb, sizeof fb, "w");
		fputs("hello", f);
		fclose(f);
		line_hex("fmemopen.w", fb, sizeof fb);
		f = fmemopen(fb, sizeof fb, "a");
		fputs("++", f);
		fclose(f);
		line_hex("fmemopen.a", fb, 12);
		f = fmemopen(fb, sizeof fb, "r");
		line("fmemopen.r", "[%s]", fgets((char *)fb + 12, 4, f));
		fclose(f);
	}

	/* setvbuf modes on a memstream */
	f = open_memstream(&mb, &ms);
	line("setvbuf.bf", "%d", setvbuf(f, NULL, _IOFBF, 64));
	fputs("full", f);
	fflush(f);
	line("setvbuf.bf.data", "[%s]", mb);
	line("setvbuf.nbf", "%d", setvbuf(f, NULL, _IONBF, 0));
	fputs("-raw", f);
	line("setvbuf.nbf.data", "[%s] size=%zu", mb, ms);
	line("setvbuf.lbf", "%d", setvbuf(f, NULL, _IOLBF, 8));
	fputs("line\n", f);
	line("setvbuf.lbf.data", "[%s]", esc(mb));
	fclose(f);
	free(mb);

	/* funopen: Darwin's callback stream */
	{
		struct memio m;
		char rb[16];

		memset(&m, 0, sizeof m);
		memset(rb, 0, sizeof rb);
		f = funopen(&m, mio_read, mio_write, mio_seek, mio_close);
		line("funopen.open", "ok=%d", f != NULL);
		fputs("abc", f);
		fflush(f);
		line("funopen.write", "n=%zu w=%d s=%d", m.len, m.writes, m.seeks);
		line("funopen.seek", "%d", fseek(f, 0, SEEK_SET));
		line("funopen.read", "n=%zu [%s]", fread(rb, 1, 3, f), rb);
		fclose(f);
		line("funopen.close", "c=%d r=%d w=%d s=%d",
		    m.closes, m.reads, m.writes, m.seeks);
	}

	/* fwide orientation and wide streams */
	{
		wchar_t *wb = NULL;
		size_t wlen = 0;
		FILE *wf = open_wmemstream(&wb, &wlen);

		line("fwide.init", "%d", fwide(wf, 0));
		fputws(L"ab", wf);
		line("fwide.after", "%d", fwide(wf, 0));
		line("fwide.set", "%d", fwide(wf, 0));
		fclose(wf);
		line("wmemstream", "len=%zu", wlen);
		free(wb);
	}

	/* fgetpos/fsetpos and ungetc */
	{
		fpos_t pos;
		int ch;

		f = fmemopen((void *)"abcdef", 6, "r");
		fgetpos(f, &pos);
		line("fgetpos.get", "%d", fgetc(f));
		line("fgetpos.set", "%d", fsetpos(f, &pos));
		line("fgetpos.after", "%d", fgetc(f));
		line("ungetc.1", "%d", ungetc('Z', f));
		line("ungetc.2", "%d", ungetc('Y', f));
		ch = fgetc(f);
		line("ungetc.read", "%c", ch);
		fclose(f);
	}

	/* dprintf and the %m extension */
	{
		char tmpl[] = "/tmp/c110dpXXXXXX";
		int fd = mkstemp(tmpl);
		char rb[64];
		ssize_t r;

		errno = ENOENT;
		r = dprintf(fd, "d %d %m", 5);
		lseek(fd, 0, SEEK_SET);
		line("dprintf.ret", "%zd", r);
		r = read(fd, rb, sizeof rb - 1);
		if (r < 0)
			r = 0;
		rb[r] = 0;
		line("dprintf.data", "[%s]", r ? rb : "");
		close(fd);
		unlink(tmpl);
	}

	/* getopt_long: permutation, abbreviation, attached and separate args */
	{
		static const struct option lo[] = {
		    { "long", required_argument, NULL, 'L' },
		    { "other", required_argument, NULL, 'O' },
		    { "flag", no_argument, NULL, 'F' },
		    { NULL, 0, NULL, 0 },
		};
		char *av[] = { "prog", "-a", "-b", "val", "--long", "x",
		    "--other=y", "--flag", "rest", NULL };
		int ac = 9, c, oi = -1;
		char seq[128];
		int o = 0;

		optind = 1;
		optreset = 1;
		opterr = 0;
		while ((c = getopt_long(ac, av, "ab:", lo, &oi)) != -1)
			o += snprintf(seq + o, sizeof seq - (size_t)o,
			    "%c:%s:%d ", c, optarg ? optarg : "", optind);
		line("getopt_long", "[%s] optind=%d", seq, optind);
		char *av2[] = { "prog", "--lo=z", "--fl", NULL };

		optind = 1;
		optreset = 1;
		o = 0;
		while ((c = getopt_long(3, av2, "", lo, &oi)) != -1)
			o += snprintf(seq + o, sizeof seq - (size_t)o,
			    "%c:%s:%d ", c, optarg ? optarg : "", optind);
		line("getopt_long.abbrev", "[%s] optind=%d", seq, optind);
	}

	/* qsort_r with a context, heapsort, bsearch */
	{
		int v[7] = { 4, 1, 3, 2, 7, 5, 6 };
		int calls = 0;
		int key = 5;
		int *hit;

		qsort_r(v, 7, sizeof v[0], &calls, cmp_int_r);
		line("qsort_r", "calls>0=%d order=%d%d%d%d%d%d%d", calls > 0,
		    v[0], v[1], v[2], v[3], v[4], v[5], v[6]);
		heapsort(v, 7, sizeof v[0], cmp_int);
		line("heapsort", "%d%d%d%d%d%d%d", v[0], v[1], v[2], v[3], v[4],
		    v[5], v[6]);
		hit = bsearch(&key, v, 7, sizeof v[0], cmp_int);
		line("bsearch.hit", "off=%ld", hit ? (long)(hit - v) : -1L);
		key = 9;
		hit = bsearch(&key, v, 7, sizeof v[0], cmp_int);
		line("bsearch.miss", "null=%d", hit == NULL);
	}

	/* tsearch/tfind/tdelete/twalk */
	{
		void *root = NULL;
		static char *keys[] = { "5", "3", "8", "1", "9", "2" };
		char **found;

		for (i = 0; i < 6; i++)
			tsearch(keys[i], &root, cmp_str_q);
		found = tfind("8", &root, cmp_str_q);
		line("tfind.hit", "%s", found ? (char *)*found : "null");
		found = tfind("4", &root, cmp_str_q);
		line("tfind.miss", "null=%d", found == NULL);
		tdelete("3", &root, cmp_str_q);
		twalk(root, tw_action);
	}

	/* scandir with selector and alphasort */
	{
		char dir[] = "/tmp/c110sdXXXXXX";
		struct dirent **namelist = NULL;
		int n;

		if (mkdtemp(dir)) {
			char p[256];
			static const char *names[] = { "b", "a", "C", "d" };

			for (i = 0; i < 4; i++) {
				snprintf(p, sizeof p, "%s/%s", dir, names[i]);
				close(open(p, O_CREAT | O_WRONLY, 0644));
			}
			n = scandir(dir, &namelist, sel_lower, alphasort);
			line("scandir.n", "%d", n);
			for (i = 0; i < n; i++)
				line_n("scandir.%d", i, "%s", namelist[i]->d_name);
			n = scandir(dir, &namelist, NULL, NULL);
			line("scandir.nosort", "%d", n);
			for (i = 0; i < n; i++) {
				snprintf(p, sizeof p, "%s/%s", dir, namelist[i]->d_name);
				unlink(p);
				free(namelist[i]);
			}
			free(namelist);
			rmdir(dir);
		}
	}

	/* posix_spawn with a stdout file action */
	{
		char tmpl[] = "/tmp/c110spXXXXXX";
		int fd = mkstemp(tmpl);
		posix_spawn_file_actions_t fa;
		char *sp_argv[] = { "/bin/sh", "-c", "printf hi", NULL };
		pid_t pid;
		int st = 0, r;

		posix_spawn_file_actions_init(&fa);
		posix_spawn_file_actions_adddup2(&fa, fd, STDOUT_FILENO);
		r = posix_spawn(&pid, "/bin/sh", &fa, NULL, sp_argv, environ);
		line("spawn.ret", "%d", r);
		if (r == 0) {
			waitpid(pid, &st, 0);
			line("spawn.status", "%d", WIFEXITED(st) ? WEXITSTATUS(st) : -1);
		}
		posix_spawn_file_actions_destroy(&fa);
		lseek(fd, 0, SEEK_SET);
		{
			char rb[16];
			ssize_t n = read(fd, rb, sizeof rb - 1);

			if (n < 0)
				n = 0;
			rb[n] = 0;
			line("spawn.out", "[%s]", rb);
		}
		close(fd);
		unlink(tmpl);
	}

	return c110_finish(argc, argv, "C110-V");
}
