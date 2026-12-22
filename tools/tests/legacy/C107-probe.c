/* SPDX-License-Identifier: MPL-2.0 */
/*
 * C107 probe 1: printf positional/width/precision edges, stdio buffering and
 * memstream edges, qsort/bsearch.  Differential against the macOS host
 * golden; see Docs/compat/C107.md.
 */
#include "C107-probe.h"

#include <float.h>
#include <inttypes.h>
#include <limits.h>
#include <math.h>
#include <stddef.h>
#include <stdint.h>
#include <wchar.h>

static void
pf(const char *name, const char *fmt, ...)
{
	char buf[512], nm[160];
	va_list ap;
	int n;

	va_start(ap, fmt);
	n = vsnprintf(buf, sizeof buf, fmt, ap);
	va_end(ap);
	snprintf(nm, sizeof nm, "%s.n", name);
	line(nm, "%d", n);
	snprintf(nm, sizeof nm, "%s.s", name);
	line_str(nm, buf);
}

static void
pft(const char *name, size_t sz, const char *fmt, ...)
{
	char buf[64], nm[160];
	size_t show;
	va_list ap;
	int n;

	memset(buf, 0xAA, sizeof buf);
	va_start(ap, fmt);
	n = vsnprintf(buf, sz, fmt, ap);
	va_end(ap);
	snprintf(nm, sizeof nm, "%s.n", name);
	line(nm, "%d", n);
	show = sz + 2;
	if (show > 16)
		show = 16;
	snprintf(nm, sizeof nm, "%s.b", name);
	line_hex(nm, buf, show);
}

static void
probe_printf(void)
{
	static const double dvals[] = { 0.0, -0.0, 1.5, 0.1, 1e-5, 1e5,
	    123456789.0, DBL_MIN, DBL_MAX, 5e-324, 1.0 / 0.0, -1.0 / 0.0 };
	static const char *dfmts[] = { "%e", "%E", "%f", "%F", "%g", "%G",
	    "%a", "%A", "%.3e", "%.0f", "%#g", "%.2a" };
	char nm[64];
	size_t i, j;
	int a = 7, b = 42, n1 = -1, n2 = -1;

	pf("i.min", "%d", INT_MIN);
	pf("i.max", "%d", INT_MAX);
	pf("u.max", "%u", UINT_MAX);
	pf("l.min", "%ld", LONG_MIN);
	pf("ll.max", "%lld", LLONG_MAX);
	pf("j.max", "%jd", (intmax_t)INTMAX_MAX);
	pf("z.max", "%zd", (ssize_t)SSIZE_MAX);
	pf("t.min", "%td", (ptrdiff_t)PTRDIFF_MIN);
	pf("hh.300", "%hhd", 300);
	pf("h.70000", "%hd", 70000);
	pf("x.alt0", "%#x", 0);
	pf("o.alt0", "%#o", 0);
	pf("X.alt", "%#X", 0xAB);
	pf("o.alt8", "%#o", 8);
	pf("plus", "%+d %+d", 5, -5);
	pf("space", "% d % d", 5, -5);
	pf("plus.u", "%+u", 5u);
	pf("zero.neg", "%05d", -42);
	pf("zero.neg.left", "%-05d", -42);
	pf("zero.space", "% 05d", -42);
	pf("zero.hex", "%#08x", 0x1f);
	pf("prec.0d", "[%.0d]", 0);
	pf("prec.0d.w", "[%5.0d]", 0);
	pf("prec.0d.0w", "[%05.0d]", 0);
	pf("prec.0o.alt", "[%#.0o]", 0);
	pf("prec.0x.alt", "[%#.0x]", 0);
	pf("prec.0x.alt.1", "[%#.0x]", 1);
	pf("star.w", "[%*d]", 6, 42);
	pf("star.wneg", "[%*d]", -6, 42);
	pf("star.prec", "[%.*s]", 3, "abcdef");
	pf("star.precneg", "[%.*s]", -3, "abcdef");
	pf("star.wp", "[%*.*f]", 10, 2, 3.14159);
	pf("s.prec.w", "[%10.3s]", "abcdef");
	pf("s.prec.left", "[%-10.3s]", "abcdef");
	pf("s.prec0", "[%.0s]", "abc");
	pf("c.w", "[%5c]", 'x');
	pf("c.left", "[%-3c]", 'x');
	pf("c.nul", "[%c]", 0);
	{
		char cb[8];
		int n = snprintf(cb, sizeof cb, "[%c]", 0);

		line("c.nul.n", "%d", n);
		line_hex("c.nul.hex", cb, 4);
	}
	pf("pos.swap", "%2$d %1$d", a, b);
	pf("pos.rep", "%1$s-%1$s", "x");
	pf("pos.star", "[%1$*2$d]", 7, 5);
	pf("pos.starprec", "[%2$.*1$s]", 2, "abcdef");
	{
		char pb[32];

		snprintf(pb, sizeof pb, "%2$d%1$nxy%3$n", &n1, 42, &n2);
		line("pos.n.s", "%s", pb);
		line("pos.n.vals", "%d,%d", n1, n2);
	}
	{
		signed char hh = -1;
		short h = -1;
		long l = -1;
		long long ll = -1;
		intmax_t j = -1;
		size_t z = (size_t)-1;
		ptrdiff_t t = -1;
		char tb[64];

		snprintf(tb, sizeof tb, "ab%hhn", &hh);
		line("n.hh", "%d", (int)hh);
		snprintf(tb, sizeof tb, "ab%hn", &h);
		line("n.h", "%d", (int)h);
		snprintf(tb, sizeof tb, "ab%ln", &l);
		line("n.l", "%ld", l);
		snprintf(tb, sizeof tb, "ab%lln", &ll);
		line("n.ll", "%lld", ll);
		snprintf(tb, sizeof tb, "ab%jn", &j);
		line("n.j", "%jd", j);
		snprintf(tb, sizeof tb, "ab%zn", &z);
		line("n.z", "%zu", z);
		snprintf(tb, sizeof tb, "ab%tn", &t);
		line("n.t", "%td", t);
	}
	pf("l.en", "%Le", 1.25L);
	pf("l.f", "%.2Lf", -3.5L);
	pf("group", "%'d", 1234567);
	{
		char big[64];

		memset(big, 'q', sizeof big);
		big[sizeof big - 1] = 0;
		pf("s.long", "%s", big);
	}
	for (i = 0; i < sizeof dvals / sizeof dvals[0]; i++) {
		for (j = 0; j < sizeof dfmts / sizeof dfmts[0]; j++) {
			snprintf(nm, sizeof nm, "f.%zu.%zu", i, j);
			pf(nm, dfmts[j], dvals[i]);
		}
	}
	pft("tr.n0", 0, "%d", 12345);
	pft("tr.n1", 1, "%d", 12345);
	pft("tr.n4", 4, "%d", 12345);
	pft("tr.n6", 6, "%d", 12345);
	pft("tr.s", 4, "abcdef");
	pft("tr.s0", 0, "abcdef");
	{
		char *ap = NULL;
		int n = asprintf(&ap, "%3$s-%1$d-%2$s", 1, "b", "c");

		line("asprintf.n", "%d", n);
		line_str("asprintf.s", ap ? ap : "(null)");
		free(ap);
	}
}

static void
probe_stdio(void)
{
	char buf[64], rb[16], g[16];
	FILE *f;
	size_t k;

	memset(buf, 'Z', sizeof buf);
	f = fmemopen(buf, 8, "w");
	line("fmem.w.open", "%d", f != NULL);
	line("fmem.w.pos0", "%ld", ftell(f));
	line("fmem.w.put", "%d", fputs("abc", f) >= 0);
	line("fmem.w.ftell", "%ld", ftell(f));
	line("fmem.w.flush", "%d", fflush(f));
	line_hex("fmem.w.buf", buf, 12);
	line("fmem.w.close", "%d", fclose(f));
	line_hex("fmem.w.after", buf, 12);

	memcpy(buf, "hello", 6);
	f = fmemopen(buf, 8, "w");
	line_hex("fmem.w.trunc", buf, 8);
	fputs("xy", f);
	fclose(f);
	line_hex("fmem.w.trunc2", buf, 8);

	memcpy(buf, "ab\0zzzz", 8);
	f = fmemopen(buf, 8, "a");
	line("fmem.a.pos", "%ld", ftell(f));
	fputs("cd", f);
	fclose(f);
	line_hex("fmem.a.buf", buf, 8);

	memcpy(buf, "abcdefgh", 9);
	f = fmemopen(buf, 8, "r+");
	fseek(f, 2, SEEK_SET);
	fputc('X', f);
	line("fmem.rp.ftell", "%ld", ftell(f));
	fflush(f);
	line_hex("fmem.rp.buf", buf, 8);
	fclose(f);

	f = fmemopen(buf, 8, "r+");
	line("fmem.seek.past", "%d", fseek(f, 10, SEEK_SET));
	line("fmem.seek.past.ftell", "%ld", ftell(f));
	line("fmem.seek.past.put", "%d", fputc('Q', f));
	line("fmem.seek.past.errno", "%d", errno);
	fclose(f);

	f = fmemopen(buf, 8, "w");
	line("setvbuf.nbf", "%d", setvbuf(f, NULL, _IONBF, 0));
	line("setvbuf.lbf", "%d", setvbuf(f, NULL, _IOLBF, 0));
	line("setvbuf.fbf", "%d", setvbuf(f, NULL, _IOFBF, 0));
	fputs("ok", f);
	line("setvbuf.flush", "%d", fflush(f));
	fclose(f);

	{
		static const char rdata[6] = { 'a', 'b', '\0', 'c', 'd', 'e' };

		f = fmemopen((void *)rdata, 6, "r");
		k = fread(rb, 1, 8, f);
		line("fmem.r.read", "%zu", k);
		line_hex("fmem.r.data", rb, k);
		line("fmem.r.eof", "%d", feof(f));
		line("fmem.r.getc", "%d", fgetc(f));
		line("fmem.r.err", "%d", ferror(f));
		fclose(f);
	}

	f = fmemopen((void *)"xy", 2, "r");
	line("ungetc.1", "%d", ungetc('A', f));
	line("ungetc.get", "%d", fgetc(f));
	line("ungetc.eof", "%d", ungetc(EOF, f));
	line("ungetc.2a", "%d", ungetc('B', f));
	line("ungetc.2b", "%d", ungetc('C', f));
	line("ungetc.2get", "%d %d", fgetc(f), fgetc(f));
	fclose(f);

	f = fmemopen((void *)"ab\ncd", 5, "r");
	line("fgets.1", "%d", fgets(g, 1, f) != NULL);
	line("fgets.1.b", "%d", (unsigned char)g[0]);
	line("fgets.2", "%d", fgets(g, sizeof g, f) != NULL);
	line_str("fgets.2.s", g);
	line("fgets.3", "%d", fgets(g, sizeof g, f) != NULL);
	line_str("fgets.3.s", g);
	line("fgets.4", "%d", fgets(g, sizeof g, f) != NULL);
	fclose(f);

	f = tmpfile();
	line("tmpfile.open", "%d", f != NULL);
	if (f) {
		line("tmpfile.fileno", "%d", fileno(f) >= 0);
		fputs("hello", f);
		line("tmpfile.flush", "%d", fflush(f));
		fseek(f, 0, SEEK_SET);
		line("tmpfile.read", "%d", fread(rb, 1, 8, f));
		line_hex("tmpfile.data", rb, 5);
		fseek(f, 2, SEEK_END);
		line("tmpfile.end", "%ld", ftell(f));
		line("tmpfile.close", "%d", fclose(f));
	}
	line("fflush.all", "%d", fflush(NULL));
}

static void
probe_memstream(void)
{
	char *p = NULL;
	size_t sz = 0;
	FILE *f = open_memstream(&p, &sz);

	line("ms.open", "%d %zu %d", f != NULL, sz, p == NULL);
	if (!f)
		return;
	fputs("abc", f);
	line("ms.ftell", "%ld", ftell(f));
	line("ms.pre.flush", "%zu", sz);
	line("ms.flush", "%d", fflush(f));
	line("ms.post.flush", "%zu", sz);
	line_str("ms.content", p ? p : "(null)");
	fseek(f, 1, SEEK_SET);
	fputs("XY", f);
	line("ms.ftell2", "%ld", ftell(f));
	fflush(f);
	line_str("ms.rewrite", p);
	line("ms.size2", "%zu", sz);
	fseek(f, 0, SEEK_END);
	fputc(0, f);
	fputc('Z', f);
	fflush(f);
	line("ms.size3", "%zu", sz);
	line_hex("ms.hex3", p, sz);
	fclose(f);
	line("ms.final", "%zu", sz);
	line_hex("ms.final.hex", p, sz);
	free(p);

	p = NULL;
	sz = 0;
	f = open_memstream(&p, &sz);
	fputs("0123456789", f);
	fflush(f);
	line("ms.seek.past", "%d", fseek(f, 4, SEEK_SET));
	fputs("AB", f);
	fflush(f);
	line("ms.seek.size", "%zu", sz);
	line_str("ms.seek.s", p);
	fseek(f, 20, SEEK_SET);
	line("ms.hole.put", "%d", fputc('Q', f));
	fflush(f);
	line("ms.hole.size", "%zu", sz);
	line_hex("ms.hole.hex", p, sz < 32 ? sz : 32);
	fclose(f);
	line("ms.hole.final", "%zu", sz);
	free(p);
}

static int
cmp_int(const void *a, const void *b)
{
	int x = *(const int *)a, y = *(const int *)b;

	return x < y ? -1 : x > y ? 1 : 0;
}

static int cmp_calls;

static int
cmp_count(const void *a, const void *b)
{
	cmp_calls++;
	return cmp_int(a, b);
}

struct pair { int key; char pad[13]; };

static int
cmp_pair(const void *a, const void *b)
{
	const struct pair *x = a, *y = b;

	return x->key < y->key ? -1 : x->key > y->key ? 1 : 0;
}

static int
cmp_r(void *t, const void *a, const void *b)
{
	int bias = *(const int *)t;

	return cmp_int(a, b) * bias;
}

static uint64_t
hash_ints(const int *a, int n)
{
	uint64_t h = 0xcbf29ce484222325ULL;
	int i;

	for (i = 0; i < n; i++) {
		unsigned u = (unsigned)a[i];
		int k;

		for (k = 0; k < 4; k++) {
			h ^= (u >> (k * 8)) & 0xff;
			h *= 0x100000001b3ULL;
		}
	}
	return h;
}

static int
sorted_ok(const int *a, int n)
{
	int i;

	for (i = 1; i < n; i++)
		if (a[i - 1] > a[i])
			return 0;
	return 1;
}

static int
multiset_ok(const int *a, const int *orig, int n)
{
	int cnt[16] = { 0 }, i;

	for (i = 0; i < n; i++) {
		cnt[a[i]]++;
		cnt[orig[i]]--;
	}
	for (i = 0; i < 16; i++)
		if (cnt[i])
			return 0;
	return 1;
}

static void
probe_sort(void)
{
	int a[256], orig[256], i, x = 12345;

	for (i = 0; i < 256; i++) {
		x = x * 1103515245 + 12345;
		a[i] = orig[i] = (x >> 8) & 0xffff;
	}
	qsort(a, 0, sizeof a[0], cmp_count);
	line("qsort.n0.calls", "%d", cmp_calls);
	cmp_calls = 0;
	qsort(a, 1, sizeof a[0], cmp_count);
	line("qsort.n1.calls", "%d", cmp_calls);
	cmp_calls = 0;
	qsort(a, 256, sizeof a[0], cmp_count);
	line("qsort.rand.sorted", "%d", sorted_ok(a, 256));
	line("qsort.rand.hash", "%016llx", (unsigned long long)hash_ints(a, 256));
	line("qsort.rand.calls.pos", "%d", cmp_calls > 0);
	memcpy(a, orig, sizeof a);
	qsort(a, 256, sizeof a[0], cmp_int);
	line("qsort.rand.hash2", "%016llx", (unsigned long long)hash_ints(a, 256));
	for (i = 0; i < 256; i++)
		a[i] = orig[i] = i;
	qsort(a, 256, sizeof a[0], cmp_int);
	line("qsort.sorted.hash", "%016llx", (unsigned long long)hash_ints(a, 256));
	for (i = 0; i < 256; i++)
		a[i] = orig[i] = 255 - i;
	qsort(a, 256, sizeof a[0], cmp_int);
	line("qsort.rev.sorted", "%d", sorted_ok(a, 256));
	line("qsort.rev.hash", "%016llx", (unsigned long long)hash_ints(a, 256));
	for (i = 0; i < 256; i++)
		a[i] = orig[i] = i % 16;
	qsort(a, 256, sizeof a[0], cmp_int);
	line("qsort.dup.sorted", "%d", sorted_ok(a, 256));
	line("qsort.dup.multiset", "%d", multiset_ok(a, orig, 256));
	{
		struct pair ps[64];

		for (i = 0; i < 64; i++) {
			memset(&ps[i], 0, sizeof ps[i]);
			ps[i].key = (i * 37) % 61;
		}
		qsort(ps, 64, sizeof ps[0], cmp_pair);
		for (i = 1; i < 64; i++)
			if (ps[i - 1].key > ps[i].key)
				break;
		line("qsort.pair.sorted", "%d", i == 64);
	}
	{
		int m = -1;

		for (i = 0; i < 256; i++)
			a[i] = i;
		qsort_r(a, 256, sizeof a[0], &m, cmp_r);
		line("qsort_r.desc", "%d %d %d", a[0], a[255], sorted_ok(a, 256));
	}
	{
		static const int keys[9] = { 0, 2, 4, 6, 8, 10, 12, 14, 16 };
		int key, found;

		for (key = 0; key <= 17; key++) {
			const int *r = bsearch(&key, keys, 9, sizeof keys[0], cmp_int);

			found = r ? (int)(r - keys) : -1;
			line_n("bsearch.k.%d", key, "%d", found);
		}
		key = 4;
		line("bsearch.empty", "%d", bsearch(&key, keys, 0, sizeof keys[0], cmp_int) == NULL);
		line("bsearch.one.hit", "%d", bsearch(&key, keys, 1, sizeof keys[0], cmp_int) == NULL);
		key = 0;
		line("bsearch.one.hit0", "%d", bsearch(&key, keys, 1, sizeof keys[0], cmp_int) == keys);
		line("bsearch.one.miss", "%d", bsearch(&key, keys + 1, 1, sizeof keys[0], cmp_int) == NULL);
	}
}

int
main(int argc, char **argv)
{
	probe_printf();
	probe_stdio();
	probe_memstream();
	probe_sort();
	return c107_finish(argc, argv, "C107");
}
