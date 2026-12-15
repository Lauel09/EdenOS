/* SPDX-License-Identifier: MPL-2.0 */
/*
 * C110 utility probe: err/warn output, progname, basename/dirname, pseudo
 * random sequences, sort stability, sysconf/confstr, mkstemp, nftw,
 * asprintf/open_memstream, fgetln, fmtcheck, strtonum, uuid text.
 */
#include "C110-probe.h"

#include <err.h>
#include <errno.h>
#include <fcntl.h>
#include <ftw.h>
#include <libgen.h>
#include <limits.h>
#include <locale.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
#include <uuid/uuid.h>
#include <sys/stat.h>
#include <sys/types.h>

static int
cmp_str(const void *a, const void *b)
{
	return strcmp(a, b);
}

static int
cmp_int(const void *a, const void *b)
{
	int x = *(const int *)a, y = *(const int *)b;

	return (x > y) - (x < y);
}

struct kv { int key; int seq; };

static int
cmp_kv(const void *a, const void *b)
{
	const struct kv *x = a, *y = b;

	return (x->key > y->key) - (x->key < y->key);
}

static int
cmp_kv_seq(const void *a, const void *b)
{
	const struct kv *x = a, *y = b;

	if (x->key != y->key)
		return (x->key > y->key) - (x->key < y->key);
	return (x->seq > y->seq) - (x->seq < y->seq);
}

static int nftw_dirs, nftw_files, nftw_sl;
static char nftw_seen[16][96];
static int nftw_nseen;

static int
nftw_cb(const char *path, const struct stat *st, int flag, struct FTW *ftw)
{
	const char *base = ftw->level == 0 ? "." : path + ftw->base;

	if (flag == FTW_D)
		nftw_dirs++;
	else if (flag == FTW_F)
		nftw_files++;
	else if (flag == FTW_SL)
		nftw_sl++;
	if (nftw_nseen < 16)
		snprintf(nftw_seen[nftw_nseen++], sizeof nftw_seen[0],
		    "%s flag=%d lvl=%d", base, flag, ftw->level);
	return 0;
}

int
main(int argc, char **argv)
{
	char buf[256];
	char *p;
	int i;

	setlocale(LC_ALL, "C");
	unsetenv("LANG");
	unsetenv("LC_ALL");

	setprogname("c110prog");
	line("progname", "%s", getprogname());

	/* err/warn text: errno message is part of the observable output */
	{
		char tmpl[] = "/tmp/c110errXXXXXX";
		int fd = mkstemp(tmpl);
		int saved = dup(STDERR_FILENO);
		char out[256];
		ssize_t r;

		if (fd >= 0 && saved >= 0) {
			dup2(fd, STDERR_FILENO);
			errno = ENOENT;
			warnx("plain %d", 1);
			warn("with errno");
			fflush(stderr);
			dup2(saved, STDERR_FILENO);
			close(saved);
			lseek(fd, 0, SEEK_SET);
			r = read(fd, out, sizeof out - 1);
			if (r < 0)
				r = 0;
			out[r] = 0;
			close(fd);
			unlink(tmpl);
			{
				char esc[512];
				size_t o = 0;

				for (r = 0; out[r] && o < sizeof esc - 3; r++) {
					if (out[r] == '\n')
						esc[o++] = '\\', esc[o++] = 'n';
					else
						esc[o++] = out[r];
				}
				esc[o] = 0;
				line("warn", "[%s]", esc);
			}
		}
	}
	/* basename/dirname */
	{
		static const char *paths[] = { "/a/b/c", "abc", "/", "//x//y//",
		    "a/", "", "///" };
		char tmp[64];

		for (i = 0; i < 7; i++) {
			snprintf(tmp, sizeof tmp, "%s", paths[i]);
			line_n("basename.%d", i, "[%s]",
			    basename(tmp));
			snprintf(tmp, sizeof tmp, "%s", paths[i]);
			line_n("dirname.%d", i, "[%s]", dirname(tmp));
		}
	}

	/* pseudo random sequences are deterministic for a seed */
	srand(1);
	for (i = 0; i < 5; i++)
		line_n("rand.%d", i, "%d", rand());
	srandom(1);
	for (i = 0; i < 5; i++)
		line_n("random.%d", i, "%ld", random());

	/* sorting: qsort may not be stable, mergesort is */
	{
		int v[9] = { 5, 1, 5, 3, 1, 9, 3, 5, 1 };

		qsort(v, 9, sizeof v[0], cmp_int);
		for (i = 0; i < 9; i++)
			snprintf(buf + i * 2, 3, "%02d", v[i]);
		line("qsort", "%s", buf);
	}
	{
		struct kv v[6] = { {2,0}, {1,1}, {2,2}, {1,3}, {2,4}, {1,5} };

		qsort(v, 6, sizeof v[0], cmp_kv);
		for (i = 0; i < 6; i++)
			snprintf(buf + i * 3, 4, "%d%d ", v[i].key, v[i].seq);
		line("qsort.unstable", "%s", buf);
		memcpy(v, (struct kv[]){ {2,0}, {1,1}, {2,2}, {1,3}, {2,4}, {1,5} },
		    sizeof v);
		mergesort(v, 6, sizeof v[0], cmp_kv_seq);
		for (i = 0; i < 6; i++)
			snprintf(buf + i * 3, 4, "%d%d ", v[i].key, v[i].seq);
		line("mergesort", "%s", buf);
	}

	/* sysconf/confstr values visible to CLI binaries */
	{
		static const int sc[] = { _SC_ARG_MAX, _SC_CLK_TCK,
		    _SC_NGROUPS_MAX, _SC_PAGESIZE, _SC_VERSION,
		    _SC_LOGIN_NAME_MAX, _SC_TTY_NAME_MAX, _SC_HOST_NAME_MAX,
		    _SC_SYMLOOP_MAX, _SC_IOV_MAX, _SC_LINE_MAX, _SC_XOPEN_VERSION };
		FILE *f = fopen("/dev/null", "r");

		for (i = 0; i < (int)(sizeof sc / sizeof sc[0]); i++)
			line_n("sysconf.%d", sc[i], "%ld", sysconf(sc[i]));
		line("confstr.path", "n=%zu [%s]", confstr(_CS_PATH, buf, sizeof buf), buf);
		line("confstr.path0", "n=%zu", confstr(_CS_PATH, NULL, 0));
		if (f) {
			line("pathconf.name", "%ld", pathconf("/dev/null", _PC_NAME_MAX));
			line("fpathconf.name", "%ld", fpathconf(fileno(f), _PC_NAME_MAX));
			line("pathconf.chown", "%ld", pathconf("/dev/null", _PC_CHOWN_RESTRICTED));
			fclose(f);
		}
	}

	/* mkstemp family naming */
	{
		char t1[] = "/tmp/c110mkXXXXXX";
		char t2[] = "/tmp/c110mkXXXXXXs";
		char t3[] = "/tmp/c110mkXXXXXX";
		int a = mkstemp(t1), b = mkstemps(t2, 1), c = mkostemp(t3, 0);

		line("mkstemp", "ok=%d len=%zu same=%d", a >= 0, strlen(t1),
		    strncmp(t1, "/tmp/c110mk", 11) == 0);
		line("mkstemps", "ok=%d suffix=%s", b >= 0, t2 + strlen(t2) - 1);
		line("mkostemp", "ok=%d", c >= 0);
		if (a >= 0) { close(a); unlink(t1); }
		if (b >= 0) { close(b); unlink(t2); }
		if (c >= 0) { close(c); unlink(t3); }
	}

	/* nftw over a small tree */
	{
		char dir[] = "/tmp/c110nftwXXXXXX";

		if (mkdtemp(dir)) {
			char f1[256], d2[256];

			snprintf(f1, sizeof f1, "%s/file", dir);
			snprintf(d2, sizeof d2, "%s/sub", dir);
			close(open(f1, O_CREAT | O_WRONLY, 0644));
			mkdir(d2, 0755);
			{
				char ln[256];

				snprintf(ln, sizeof ln, "%s/link", dir);
				symlink("file", ln);
			}
			nftw(dir, nftw_cb, 8, FTW_PHYS);
			qsort(nftw_seen, (size_t)nftw_nseen,
			    sizeof nftw_seen[0], cmp_str);
			for (i = 0; i < nftw_nseen; i++)
				line_n("nftw.%d", i, "%s", nftw_seen[i]);
			line("nftw.counts", "d=%d f=%d sl=%d", nftw_dirs,
			    nftw_files, nftw_sl);
			unlink(f1);
			rmdir(d2);
			rmdir(dir);
		}
	}

	/* formatted allocation and memory streams */
	p = NULL;
	i = asprintf(&p, "%s-%d-%05.1f", "x", 42, 3.5);
	line("asprintf", "r=%d [%s]", i, p ? p : "null");
	free(p);
	{
		char *mb = NULL;
		size_t ms = 0;
		FILE *f = open_memstream(&mb, &ms);

		if (f) {
			fputs("hello", f);
			fputc(0, f);
			fputs("world", f);
			fclose(f);
			line("memstream", "size=%zu data=[%s]", ms, mb);
			free(mb);
		}
	}

	/* fgetln keeps the delimiter, fgetwln returns wide chars */
	{
		FILE *f = fmemopen((void *)"ab\ncd", 5, "r");
		size_t len;

		p = fgetln(f, &len);
		line("fgetln.1", "len=%zu hex=%02x%02x%02x", len,
		    (unsigned char)p[0], (unsigned char)p[1],
		    (unsigned char)p[2]);
		p = fgetln(f, &len);
		line_hex("fgetln.2", p, len);
		p = fgetln(f, &len);
		line("fgetln.eof", "null=%d", p == NULL);
		fclose(f);
	}

	/* fmtcheck: Apple-specific printf format checker */
	line("fmtcheck.same", "[%s]", fmtcheck("%d %s", "%d %s"));
	line("fmtcheck.diff", "[%s]", fmtcheck("%d %s", "%s %d"));
	line("fmtcheck.bad", "[%s]", fmtcheck("%q", "%d"));
	line("fmtcheck.null", "null=%d", fmtcheck(NULL, "%d") == NULL);

	/* strtonum */
	errno = 0;
	line("strtonum.ok", "%lld", strtonum("42", 0, 100, NULL));
	{
		const char *why = NULL;

		line("strtonum.low", "%lld", strtonum("0", 10, 100, &why));
		line("strtonum.low.why", "[%s]", why ? why : "null");
		why = NULL;
		line("strtonum.bad", "%lld", strtonum("x", 0, 100, &why));
		line("strtonum.bad.why", "[%s]", why ? why : "null");
	}

	/* uuid text conversion */
	{
		uuid_t u;
		char us[40];
		uuid_string_t us2;

		line("uuid.parse", "%d", uuid_parse("12345678-9abc-def0-1234-56789abcdef0", u));
		uuid_unparse(u, us);
		uuid_unparse_lower(u, us2);
		line("uuid.unparse", "[%s] [%s]", us, us2);
		line("uuid.parse.bad", "%d", uuid_parse("nope", u));
	}

	/* deprecated conversion routines still exported */
	{
		int dec, sign;
		char *r;

		r = ecvt(123.456, 4, &dec, &sign);
		line("ecvt", "[%s] dec=%d sign=%d", r, dec, sign);
		r = fcvt(123.456, 2, &dec, &sign);
		line("fcvt", "[%s] dec=%d sign=%d", r, dec, sign);
		r = gcvt(123.456, 6, buf);
		line("gcvt", "[%s]", r);
	}
	line("a64l", "%ld", a64l("1/"));
	line("l64a", "[%s]", l64a(63));

	return c110_finish(argc, argv, "C110-U");
}
