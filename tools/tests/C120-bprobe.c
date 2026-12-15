/* SPDX-License-Identifier: MPL-2.0 */
#define _DARWIN_C_SOURCE 1
#include <errno.h>
#include <fcntl.h>
#include <glob.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <sys/types.h>
#include <unistd.h>
#include <dirent.h>
#include <fts.h>
#include "C120-probe.h"

static int
cmp_str(const void *a, const void *b)
{
	return strcmp(*(char *const *)a, *(char *const *)b);
}

static const char *
base_of(const char *path)
{
	static char buf[256];
	size_t n;
	const char *b;

	snprintf(buf, sizeof(buf), "%s", path);
	n = strlen(buf);
	while (n > 1 && buf[n - 1] == '/')
		buf[--n] = 0;
	b = strrchr(buf, '/');
	return b ? b + 1 : buf;
}

static void
emit_sorted_prefix(const char *name, char **v, int n)
{
	char joined[1024];
	int i;

	qsort(v, (size_t)n, sizeof(char *), cmp_str);
	joined[0] = 0;
	for (i = 0; i < n; i++) {
		strcat(joined, v[i]);
		strcat(joined, ",");
	}
	line(name, "%s", joined);
}

/* Build a small tree under /tmp/c120blkXXXXXX and return its path. */
static char *
make_tree(void)
{
	static char tmpl[] = "/tmp/c120blkXXXXXX";
	char path[256];
	int fd;

	if (!mkdtemp(tmpl))
		return NULL;
	snprintf(path, sizeof(path), "%s/b.txt", tmpl);
	fd = open(path, O_CREAT | O_WRONLY, 0644);
	write(fd, "hi", 2);
	close(fd);
	snprintf(path, sizeof(path), "%s/a.txt", tmpl);
	fd = open(path, O_CREAT | O_WRONLY, 0644);
	close(fd);
	snprintf(path, sizeof(path), "%s/sub", tmpl);
	mkdir(path, 0755);
	snprintf(path, sizeof(path), "%s/sub/c.txt", tmpl);
	fd = open(path, O_CREAT | O_WRONLY, 0644);
	close(fd);
	return tmpl;
}

static void
remove_tree(const char *dir)
{
	char path[256];

	snprintf(path, sizeof(path), "%s/sub/c.txt", dir);
	unlink(path);
	snprintf(path, sizeof(path), "%s/sub", dir);
	rmdir(path);
	snprintf(path, sizeof(path), "%s/a.txt", dir);
	unlink(path);
	snprintf(path, sizeof(path), "%s/b.txt", dir);
	unlink(path);
	rmdir(dir);
}

int
main(int argc, char **argv)
{
	char *dir = make_tree();
	struct dirent **nl = NULL;
	int n, i, r;

	line("blk.mkdtemp_ok", "%d", dir != NULL);
	if (!dir)
		return c120_finish(argc, argv, "C120BP");

	/* scandir_b with filter + comparator blocks */
	n = scandir_b(dir, &nl,
	    ^(const struct dirent *d) { return d->d_name[0] != '.'; },
	    ^(const struct dirent **a, const struct dirent **b) {
		return strcmp((*a)->d_name, (*b)->d_name);
	    });
	line("blk.scandir_b_n", "%d", n);
	for (i = 0; i < n; i++) {
		char nm[128];
		snprintf(nm, sizeof(nm), "blk.scandir_b_name%d", i);
		line(nm, "%s typ=%d", nl[i]->d_name, nl[i]->d_type);
		free(nl[i]);
	}
	free(nl);
	nl = NULL;
	/* scandir_b NULL filter/compar: order is fs order -> sort here */
	n = scandir_b(dir, &nl, NULL, NULL);
	{
		char *names[32];
		int cnt = 0;
		for (i = 0; i < n && cnt < 32; i++) {
			names[cnt] = nl[i]->d_name;
			cnt++;
		}
		line("blk.scandir_b_null_n", "%d", n);
		emit_sorted_prefix("blk.scandir_b_null_sorted", names, cnt);
		for (i = 0; i < n; i++)
			free(nl[i]);
		free(nl);
		nl = NULL;
	}
	/* filter rejecting everything */
	n = scandir_b(dir, &nl,
	    ^(const struct dirent *d) { (void)d; return 0; }, NULL);
	line("blk.scandir_b_none_n", "%d", n);
	if (n > 0) {
		for (i = 0; i < n; i++)
			free(nl[i]);
		free(nl);
		nl = NULL;
	}
	errno = 0;
	n = scandir_b("/tmp/c120nope999dir", &nl, NULL, NULL);
	line("blk.scandir_b_bad", "%d errno=%d", n, errno);

	/* glob_b */
	{
		glob_t g;
		char pat[256];
		__block int errcalls = 0;

		memset(&g, 0, sizeof(g));
		snprintf(pat, sizeof(pat), "%s/*.txt", dir);
		r = glob_b(pat, GLOB_MARK,
		    ^(const char *p, int e) { (void)p; (void)e; errcalls++; return 0; },
		    &g);
		line("blk.glob_b_ret", "%d count=%zu errcalls=%d", r, g.gl_pathc, errcalls);
		for (size_t k = 0; k < g.gl_pathc; k++) {
			char nm[128];
			snprintf(nm, sizeof(nm), "blk.glob_b_name%zu", k);
			line(nm, "%s", base_of(g.gl_pathv[k]));
		}
		globfree(&g);
		memset(&g, 0, sizeof(g));
		snprintf(pat, sizeof(pat), "%s/*", dir);
		r = glob_b(pat, GLOB_MARK, NULL, &g);
		line("blk.glob_b_star_ret", "%d count=%zu", r, g.gl_pathc);
		for (size_t k = 0; k < g.gl_pathc; k++) {
			char nm[128];
			snprintf(nm, sizeof(nm), "blk.glob_b_star%zu", k);
			line(nm, "%s", base_of(g.gl_pathv[k]));
		}
		globfree(&g);
		memset(&g, 0, sizeof(g));
		snprintf(pat, sizeof(pat), "%s/nomatch*", dir);
		r = glob_b(pat, 0, NULL, &g);
		line("blk.glob_b_nomatch", "%d count=%zu", r, g.gl_pathc);
		globfree(&g);
		memset(&g, 0, sizeof(g));
		snprintf(pat, sizeof(pat), "%s/sub/*.txt", dir);
		r = glob_b(pat, GLOB_BRACE, NULL, &g);
		line("blk.glob_b_sub_ret", "%d count=%zu", r, g.gl_pathc);
		globfree(&g);
	}

	/* fts_open_b with sorting comparator: full traversal order pinned */
	{
		char *args[] = { dir, NULL };
		FTS *fts = fts_open_b(args, FTS_PHYSICAL,
		    ^(const FTSENT **a, const FTSENT **b) {
			return strcmp((*a)->fts_name, (*b)->fts_name);
		    });
		line("blk.fts_open_b_ok", "%d", fts != NULL);
		if (fts) {
			FTSENT *ent;
			int idx = 0;
			while ((ent = fts_read(fts)) != NULL) {
				char nm[160];
				const char *base = ent->fts_name;
				snprintf(nm, sizeof(nm), "blk.fts_ent%d", idx++);
				line(nm, "%s level=%d info=%d", ent->fts_level == 0 ? "<root>" : base, ent->fts_level,
				    ent->fts_info);
			}
			line("blk.fts_count", "%d", idx);
			line("blk.fts_close", "%d", fts_close(fts));
		}
	}
	/* fts_open_b on a missing path */
	{
		char *bad[] = { "/tmp/c120nope999dir", NULL };
		FTS *fts = fts_open_b(bad, FTS_PHYSICAL,
		    ^(const FTSENT **a, const FTSENT **b) {
			(void)a; (void)b; return 0;
		    });
		line("blk.fts_bad_open", "%d", fts != NULL);
		if (fts) {
			FTSENT *ent = fts_read(fts);
			line("blk.fts_bad_first", "%d info=%d errno=%d",
			    ent != NULL, ent ? ent->fts_info : -1, errno);
			line("blk.fts_bad_second_null", "%d", fts_read(fts) == NULL);
			fts_close(fts);
		}
	}

	/* readdir_r (deprecated): collect + sort (fs order varies) */
	{
		DIR *dp = opendir(dir);
		line("blk.opendir_ok", "%d", dp != NULL);
		if (dp) {
			struct dirent eb, *res = NULL;
			char *names[32];
			int cnt = 0, rr;
			while ((rr = readdir_r(dp, &eb, &res)) == 0 && res != NULL) {
				if (cnt < 32)
					names[cnt++] = strdup(res->d_name);
			}
			line("blk.readdir_r_eof", "%d resnull=%d", rr, res == NULL);
			emit_sorted_prefix("blk.readdir_r_sorted", names, cnt);
			for (i = 0; i < cnt; i++)
				free(names[i]);
			closedir(dp);
		}
	}
	/* fdopendir + readdir */
	{
		int dfd = open(dir, O_RDONLY);
		DIR *dp = dfd >= 0 ? fdopendir(dfd) : NULL;
		line("blk.fdopendir_ok", "%d", dp != NULL);
		if (dp) {
			char *names[32];
			int cnt = 0;
			struct dirent *de;
			while ((de = readdir(dp)) != NULL && cnt < 32)
				names[cnt++] = strdup(de->d_name);
			emit_sorted_prefix("blk.fdopendir_sorted", names, cnt);
			for (i = 0; i < cnt; i++)
				free(names[i]);
			closedir(dp);
		}
		errno = 0;
		line("blk.fdopendir_bad", "%d errno=%d", fdopendir(-1) == NULL, errno);
	}

	/* getchar_unlocked on a private stdin (temp file) */
	{
		char path[256];
		int saved = dup(0), fd, c1, c2, c3, c4;
		size_t got;
		char rb[8];

		snprintf(path, sizeof(path), "%s/stdin.txt", dir);
		fd = open(path, O_CREAT | O_WRONLY | O_TRUNC, 0644);
		write(fd, "Ab\n", 3);
		close(fd);
		fd = open(path, O_RDONLY);
		dup2(fd, 0);
		c1 = getchar_unlocked();
		c2 = getchar_unlocked();
		c3 = getchar_unlocked();
		c4 = getchar_unlocked();
		line("blk.getchar_unlocked", "%d %d %d %d", c1, c2, c3, c4);
		line("blk.getchar_unlocked_eof2", "%d", getchar_unlocked());
		/* fgets after EOF returns NULL */
		got = (fgets(rb, sizeof(rb), stdin) != NULL);
		line("blk.stdin_fgets_eof", "%zu", got);
		dup2(saved, 0);
		close(saved);
		close(fd);
	}

	remove_tree(dir);
	return c120_finish(argc, argv, "C120BP");
}
