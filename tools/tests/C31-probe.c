/* SPDX-License-Identifier: MPL-2.0 */
/*
 * C31-probe.c - host/guest differential corpus for libc formatting and
 * conversion behavior (CANON Phase 1, lane C31).
 *
 * Built ONCE with the macOS SDK (arm64) and run unchanged on the macOS host
 * and in the ravynOS guest, so the guest run also tests binary compatibility
 * of the libSystem ABI an unmodified macOS binary uses.
 *
 * Usage: C31probe [--section csv] [--check golden.txt]
 *   default       print every check line (C31 ... / C31v ...)
 *   --section     run only sections whose name is a substring of the csv
 *   --check       compare every C31 (must-match) line with the committed host
 *                 golden and print C31-DIFF lines plus C31-RESULT PASS|FAIL
 *
 * C31 lines must match the host exactly; C31v lines record facts that may
 * legitimately differ between implementations (they are documented, not
 * compared).
 */
#define _DARWIN_C_SOURCE 1
#include <dirent.h>
#include <errno.h>
#include <fcntl.h>
#include <float.h>
#include <fnmatch.h>
#include <glob.h>
#include <iconv.h>
#include <inttypes.h>
#include <limits.h>
#include <locale.h>
#include <mach/mach.h>
#include <mach/mach_vm.h>
#include <mach/vm_region.h>
#include <math.h>
#include <regex.h>
#include <stdarg.h>
#include <stddef.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <sys/types.h>
#include <sys/wait.h>
#include <unistd.h>
#include <wchar.h>

static int check_mode;
static const char *g_only;
static int n_must, n_var, n_diff, n_xfail, n_xpass;

#define MAXLINES 600
static char *gold[MAXLINES];
static char gold_id[MAXLINES][64];
static int gold_used[MAXLINES];
static int ngold;

static const char *qs(const char *s)
{
	static char bufs[8][512];
	static int next;
	char *b = bufs[next++ & 7];
	size_t o = 0;

	b[o++] = '"';
	for (; *s && o < 480; s++) {
		unsigned char c = (unsigned char)*s;
		switch (c) {
		case '\\': b[o++] = '\\'; b[o++] = '\\'; break;
		case '"':  b[o++] = '\\'; b[o++] = '"'; break;
		case '\n': b[o++] = '\\'; b[o++] = 'n'; break;
		case '\t': b[o++] = '\\'; b[o++] = 't'; break;
		case '\r': b[o++] = '\\'; b[o++] = 'r'; break;
		default:
			if (c < 0x20 || c == 0x7f)
				o += (size_t)sprintf(b + o, "\\x%02x", c);
			else
				b[o++] = (char)c;
		}
	}
	b[o++] = '"';
	b[o] = 0;
	return b;
}

static const char *hx(const unsigned char *p, size_t n)
{
	static char bufs[8][256];
	static int next;
	char *b = bufs[next++ & 7];
	size_t o = 0, i;

	for (i = 0; i < n && o + 3 < sizeof bufs[0]; i++)
		o += (size_t)sprintf(b + o, "%02x", p[i]);
	b[o] = 0;
	return b;
}

static int want(const char *sec)
{
	return g_only == NULL || strstr(g_only, sec) != NULL;
}

/*
 * kind 0 = must match the host golden, 1 = variant (recorded, never
 * compared), 2 = expected difference: compared but a mismatch is a known
 * tracked issue (C31x in the golden), and a match is reported as XPASS so
 * the check can be promoted back to must.
 */
static void emit(int kind, const char *body)
{
	static const char *const pre[3] = { "C31", "C31v", "C31x" };
	char full[600];

	snprintf(full, sizeof full, "%s %s", pre[kind], body);
	if (!check_mode) {
		puts(full);
		if (kind == 1) n_var++;
		else if (kind == 2) n_xfail++;
		else n_must++;
		return;
	}
	if (kind == 1) { n_var++; return; }
	if (kind == 0) n_must++;
	char id[64];
	if (sscanf(body, "%63s", id) != 1) id[0] = 0;
	int found = -1, i;
	for (i = 0; i < ngold; i++)
		if (!gold_used[i] && strcmp(gold_id[i], id) == 0) { found = i; break; }
	if (found < 0) {
		n_diff++;
		printf("C31-DIFF id=%s missing-host\n", id);
		return;
	}
	gold_used[found] = 1;
	if (strcmp(gold[found], full) != 0) {
		if (kind == 2) {
			n_xfail++;
			printf("C31-XFAIL id=%s known-diff\n", id);
			return;
		}
		n_diff++;
		printf("C31-DIFF id=%s host=%s guest=%s\n", id, gold[found], full);
	} else if (kind == 2) {
		n_xpass++;
		printf("C31-XPASS id=%s promote-to-must\n", id);
	}
}

static void line(const char *fmt, ...)
{
	char b[512];
	va_list ap;

	va_start(ap, fmt);
	vsnprintf(b, sizeof b, fmt, ap);
	va_end(ap);
	emit(0, b);
}

static void vline(const char *fmt, ...)
{
	char b[512];
	va_list ap;

	va_start(ap, fmt);
	vsnprintf(b, sizeof b, fmt, ap);
	va_end(ap);
	emit(1, b);
}

static void xline(const char *fmt, ...)
{
	char b[512];
	va_list ap;

	va_start(ap, fmt);
	vsnprintf(b, sizeof b, fmt, ap);
	va_end(ap);
	emit(2, b);
}

static void load_golden(const char *path)
{
	FILE *f = fopen(path, "r");
	char buf[1200];

	if (f == NULL) {
		fprintf(stderr, "C31probe: cannot open golden %s: %d\n", path, errno);
		exit(2);
	}
	while (fgets(buf, sizeof buf, f) != NULL) {
		size_t n = strlen(buf);
		while (n > 0 && (buf[n-1] == '\n' || buf[n-1] == '\r')) buf[--n] = 0;
		if (strncmp(buf, "C31 ", 4) != 0 && strncmp(buf, "C31x ", 5) != 0) continue;
		if (ngold >= MAXLINES) break;
		gold[ngold] = strdup(buf);
		if (sscanf(buf + (buf[3] == 'x' ? 5 : 4), "%63s", gold_id[ngold]) != 1) gold_id[ngold][0] = 0;
		ngold++;
	}
	fclose(f);
}

static void finish(void)
{
	int ok = (n_diff == 0), i;

	if (!check_mode) {
		printf("C31-DONE must=%d var=%d xfail=%d\n", n_must, n_var, n_xfail);
		return;
	}
	if (g_only == NULL)
		for (i = 0; i < ngold; i++)
			if (!gold_used[i]) { ok = 0; n_diff++; }
	printf("C31-RESULT %s must=%d var=%d diff=%d xfail=%d xpass=%d\n", ok ? "PASS" : "FAIL",
	       n_must, n_var, n_diff, n_xfail, n_xpass);
}

/* ------------------------------------------------------------------ info */

static void info_checks(void)
{
	line("info.abi ptr=%zu int=%zu long=%zu llong=%zu double=%zu ldouble=%zu wchar=%zu size=%zu off_t=%zu regoff=%zu",
	     sizeof(void *), sizeof(int), sizeof(long), sizeof(long long), sizeof(double),
	     sizeof(long double), sizeof(wchar_t), sizeof(size_t), sizeof(off_t),
	     sizeof(regoff_t));
	line("info.flt dbl_mant=%d dbl_min_exp=%d ldb_mant=%d ldb_max=%d ldb_min=%d",
	     DBL_MANT_DIG, DBL_MIN_EXP, LDBL_MANT_DIG, LDBL_MAX_EXP, LDBL_MIN_EXP);
	line("info.chars char_bit=%d schar_max=%d uchar_max=%d",
	     CHAR_BIT, SCHAR_MAX, UCHAR_MAX);
}

/* --------------------------------------------------------------- vmprot */

static void vmone(const char *id, void *addr)
{
	vm_address_t a;
	vm_size_t sz;
	vm_region_basic_info_data_64_t info;
	mach_msg_type_number_t cnt;
	memory_object_name_t obj;
	kern_return_t kr;

	a = (vm_address_t)addr;
	sz = 0;
	cnt = VM_REGION_BASIC_INFO_COUNT_64;
	obj = MACH_PORT_NULL;
	memset(&info, 0, sizeof info);
	kr = vm_region_64(mach_task_self(), &a, &sz, VM_REGION_BASIC_INFO_64,
	                  (vm_region_info_t)&info, &cnt, &obj);
	/* xfail: guest kernel caps the legacy vm_map message at VM_MAX_ADDRESS
	 * (2G on arm64); the host stub sends the mach_vm message instead.
	 * Reported to K5; promote to line() when the kernel matches the host. */
	xline("vmprot.%s.64 kr=%d prot=%x max=%x", id, (int)kr,
	      (unsigned)info.protection, (unsigned)info.max_protection);
	vline("vmprot.%s.inside ok=%d", id,
	     kr == KERN_SUCCESS && (vm_address_t)addr >= a && (vm_address_t)addr < a + sz);

	{
		mach_vm_address_t ma = (mach_vm_address_t)addr;
		mach_vm_size_t msz = 0;
		cnt = VM_REGION_BASIC_INFO_COUNT_64;
		obj = MACH_PORT_NULL;
		memset(&info, 0, sizeof info);
		kr = mach_vm_region(mach_task_self(), &ma, &msz, VM_REGION_BASIC_INFO_64,
		                    (vm_region_info_t)&info, &cnt, &obj);
		line("vmprot.%s.mach kr=%d prot=%x max=%x", id, (int)kr,
		     (unsigned)info.protection, (unsigned)info.max_protection);
	}
}

static void vmprot_checks(void)
{
	static const char lit[] = "C31-vmprot-literal";
	char stackbuf[8];
	void *heap = malloc(16);

	memset(stackbuf, 1, sizeof stackbuf);
	vmone("text", (void *)lit);
	vmone("stack", stackbuf);
	vmone("heap", heap);
	free(heap);
}

/* --------------------------------------------------------------- printf */

#define PCHK(id, fmt, ...) do { \
	char pb_[256]; \
	int pr_ = snprintf(pb_, sizeof pb_, fmt, ##__VA_ARGS__); \
	line("printf.%s fmt=%s ret=%d out=%s", id, qs(fmt), pr_, qs(pb_)); \
} while (0)

static int vs_helper(char *b, size_t n, const char *fmt, ...)
{
	va_list ap;
	int r;

	va_start(ap, fmt);
	r = vsnprintf(b, n, fmt, ap);
	va_end(ap);
	return r;
}

static void printf_checks(void)
{
	PCHK("d.basic", "%d", 42);
	PCHK("d.neg", "%d", -42);
	PCHK("d.width", "[%5d]", 42);
	PCHK("d.left", "[%-5d]", 42);
	PCHK("d.zero", "[%05d]", 42);
	PCHK("d.plus", "[%+d]", 42);
	PCHK("d.space", "[% d]", 42);
	PCHK("d.pluszero", "[%+05d]", 42);
	PCHK("d.prec", "%.5d", 42);
	PCHK("d.preczero0", "[%.0d]", 0);
	PCHK("d.wprec", "[%8.3d]", 42);
	PCHK("d.star", "[%*d]", 6, 42);
	PCHK("d.starneg", "[%-*d]", 6, 42);
	PCHK("d.starprec", "[%.*d]", 4, 42);
	PCHK("d.starprecneg", "[%.*d]", -4, 42);
	PCHK("u.max", "%u", 4294967295u);
	PCHK("o.basic", "%o", 8);
	PCHK("o.hash", "%#o", 8);
	PCHK("x.basic", "%x", 255);
	PCHK("x.hash", "%#x", 255);
	PCHK("X.basic", "%X", 255);
	PCHK("hh", "%hhd", 300);
	PCHK("h", "%hd", 70000);
	PCHK("l", "%ld", LONG_MIN);
	PCHK("ll", "%lld", LLONG_MIN);
	PCHK("j", "%jd", INTMAX_MIN);
	PCHK("z", "%zd", (ptrdiff_t)-1);
	PCHK("t", "%td", (ptrdiff_t)-7);
	PCHK("q", "%qd", 123456789012345LL);
	PCHK("c.basic", "%c", 'A');
	PCHK("c.width", "[%3c]", 'A');
	PCHK("s.basic", "%s", "hello");
	PCHK("s.prec", "%.3s", "hello");
	PCHK("s.width", "[%-8s]", "hi");
	{
		char *volatile np = NULL;
		PCHK("s.null", "%s", (char *)np);
		PCHK("s.nullprec", "%.3s", (char *)np);
	}
	PCHK("p.null", "%p", NULL);
	{
		int fds[2];
		if (pipe(fds) == 0) {
			pid_t pid = fork();
			if (pid == 0) {
				char cb[16], msg[64];
				int n = -1, r, len;
				close(fds[0]);
				r = snprintf(cb, sizeof cb, "abc%n", &n);
				len = snprintf(msg, sizeof msg, "ret=%d n=%d out=%s", r, n, cb);
				if (write(fds[1], msg, (size_t)len) < 0) _exit(2);
				_exit(0);
			}
			char msg[64] = "";
			ssize_t len;
			int st = 0;
			close(fds[1]);
			len = read(fds[0], msg, sizeof msg - 1);
			if (len < 0) len = 0;
			msg[len] = 0;
			close(fds[0]);
			waitpid(pid, &st, 0);
			/* xfail: Apple's %n read-only-format check needs
			 * vm_region_64 to succeed above 2G (see vmprot above). */
			xline("printf.n fmt=abc%%n exit=%d sig=%d %s",
			      WIFEXITED(st) ? WEXITSTATUS(st) : -1,
			      WIFSIGNALED(st) ? WTERMSIG(st) : 0, qs(msg));
		}
	}
	{
		int fds[2];
		if (pipe(fds) == 0) {
			pid_t pid = fork();
			if (pid == 0) {
				char cb[16];
				char *wf = strdup("abc%n");
				int n = -1;
				close(fds[0]);
				snprintf(cb, sizeof cb, wf, &n);
				_exit(0);
			}
			int st = 0;
			close(fds[1]);
			close(fds[0]);
			waitpid(pid, &st, 0);
			vline("printf.n.writable exit=%d sig=%d",
			      WIFEXITED(st) ? WEXITSTATUS(st) : -1,
			      WIFSIGNALED(st) ? WTERMSIG(st) : 0);
		}
	}
	PCHK("percent", "%%");
	PCHK("f.basic", "%f", 1.5);
	PCHK("f.prec", "%.2f", 3.14159);
	PCHK("f.widthzero", "[%08.2f]", -3.14159);
	PCHK("f.plus", "%+.1f", 2.25);
	PCHK("f.halfeven0", "%.0f", 0.5);
	PCHK("f.halfeven1", "%.0f", 1.5);
	PCHK("f.halfeven2", "%.0f", 2.5);
	PCHK("f.halfeven3", "%.0f", 3.5);
	PCHK("f.hashprec0", "%#.0f", 1.0);
	PCHK("e.basic", "%e", 12345.678);
	PCHK("e.prec", "%.3e", 0.000123456);
	PCHK("e.zero", "%e", 0.0);
	PCHK("g.basic", "%g", 0.0001);
	PCHK("g.big", "%g", 100000000.0);
	PCHK("g.round", "%g", 123456789.0);
	PCHK("g.hash", "%#g", 1.0);
	PCHK("g.zero", "%g", 0.0);
	PCHK("g.negzero", "%g", -0.0);
	PCHK("a.one", "%a", 1.0);
	PCHK("a.tenth", "%a", 0.1);
	PCHK("a.dblmin", "%a", DBL_MIN);
	PCHK("a.dblmax", "%a", DBL_MAX);
	PCHK("a.negzero", "%a", -0.0);
	PCHK("a.inf", "%a", INFINITY);
	PCHK("a.nan", "%a", NAN);
	PCHK("a.prec3", "%.3a", 0.1);
	PCHK("a.hash", "%#a", 1.0);
	PCHK("a.plus", "%+a", 0.5);
	PCHK("a.space", "% a", 0.5);
	PCHK("Lf", "%Lf", 1.5L);
	PCHK("La", "%La", 0.5L);
	{
		errno = ENOENT;
		char b[128];
		int r = snprintf(b, sizeof b, "[%m]");
		line("printf.m enoent ret=%d out=%s", r, qs(b));
		errno = 0;
		r = snprintf(b, sizeof b, "[%m]");
		line("printf.m zero ret=%d out=%s", r, qs(b));
	}
	PCHK("pos.basic", "%2$d %1$d", 11, 22);
	PCHK("pos.reuse", "%1$d %1$d %2$s", 7, "x");
	PCHK("pos.star", "[%1$*2$d]", 42, 6);
	{
		wint_t wc = L'A';
		wchar_t ws[] = L"abc";
		PCHK("lc", "%lc", wc);
		PCHK("ls", "%ls", ws);
		PCHK("ls.prec", "%.2ls", ws);
	}
	{
		char tb[8];
		memset(tb, '#', sizeof tb);
		int r = snprintf(tb, 5, "%s", "abcdef");
		line("snprintf.trunc ret=%d out=%s tail=%d", r, qs(tb), tb[4]);
		r = snprintf(tb, 7, "%s", "abcdef");
		line("snprintf.exact ret=%d out=%s", r, qs(tb));
		unsigned char zb[4];
		memset(zb, 0xaa, sizeof zb);
		r = snprintf((char *)zb, 0, "%s", "abcdef");
		line("snprintf.size0 ret=%d bytes=%s", r, hx(zb, sizeof zb));
		memset(zb, 0xaa, sizeof zb);
		r = snprintf((char *)zb, 1, "%s", "abcdef");
		line("snprintf.size1 ret=%d bytes=%s", r, hx(zb, sizeof zb));
	}
	{
		char vb[64];
		int r = vs_helper(vb, sizeof vb, "%d-%s-%c", 7, "xy", 'z');
		line("vsnprintf.basic ret=%d out=%s", r, qs(vb));
	}
}

/* --------------------------------------------------------------- strtod */

static void dcase(const char *id, const char *s)
{
	char *e;
	double d;
	unsigned long long bits = 0;
	int er;

	errno = 0;
	d = strtod(s, &e);
	er = errno;
	memcpy(&bits, &d, sizeof d < sizeof bits ? sizeof d : sizeof bits);
	line("strtod.%s in=%s bits=%016llx end=%d errno=%d", id, qs(s), bits, (int)(e - s), er);
}

static void fcase(const char *id, const char *s)
{
	char *e;
	float f;
	unsigned int bits = 0;
	int er;

	errno = 0;
	f = strtof(s, &e);
	er = errno;
	memcpy(&bits, &f, sizeof f);
	line("strtof.%s in=%s bits=%08x end=%d errno=%d", id, qs(s), bits, (int)(e - s), er);
}

static void ldcase(const char *id, const char *s)
{
	union { long double ld; unsigned char b[sizeof(long double) < 16 ? 16 : sizeof(long double)]; } u;
	char *e;
	int er;

	memset(&u, 0, sizeof u);
	errno = 0;
	u.ld = strtold(s, &e);
	er = errno;
	line("strtold.%s in=%s bytes=%s end=%d errno=%d", id, qs(s),
	     hx(u.b, sizeof(long double)), (int)(e - s), er);
}

static void strtod_checks(void)
{
	static const char *cases[] = {
		"0", "1.5", "-1.5", "  +0.25xyz", "1e10", "1e-10",
		"0x1.8p1", "0x1p-1074", "0x1p1024", "1e999", "1e-999",
		"inf", "-Infinity", "NAN", "nan(0x123)", "0x", "",
		".", ".5", "5.", "1e", "1e+", "0x.p1", "0x1p",
		"0x1.fffffffffffffp1023", "4.9e-324", "2.2250738585072014e-308",
	};
	size_t i;

	for (i = 0; i < sizeof cases / sizeof cases[0]; i++) {
		char id[16];
		snprintf(id, sizeof id, "%02zu", i);
		dcase(id, cases[i]);
	}
	fcase("00", "0x1.8p1");
	fcase("01", "1e999");
	fcase("02", "1e-999");
	fcase("03", "nan");
	fcase("04", "-0");
	ldcase("00", "0x1.8p1");
	ldcase("01", "1e999");
	ldcase("02", "1e-999");
	ldcase("03", "1.5");
}

/* --------------------------------------------------------------- strtol */

static void lcase(const char *id, const char *s, int base)
{
	char *e;
	long v;
	int er;

	errno = 0;
	v = strtol(s, &e, base);
	er = errno;
	line("strtol.%s in=%s base=%d val=%ld end=%d errno=%d", id, qs(s), base, v, (int)(e - s), er);
}

static void ucase(const char *id, const char *s, int base)
{
	char *e;
	unsigned long v;
	int er;

	errno = 0;
	v = strtoul(s, &e, base);
	er = errno;
	line("strtoul.%s in=%s base=%d val=%lu end=%d errno=%d", id, qs(s), base, v, (int)(e - s), er);
}

static void llcase(const char *id, const char *s, int base)
{
	char *e;
	long long v;
	int er;

	errno = 0;
	v = strtoll(s, &e, base);
	er = errno;
	line("strtoll.%s in=%s base=%d val=%lld end=%d errno=%d", id, qs(s), base, v, (int)(e - s), er);
}

static void ullcase(const char *id, const char *s, int base)
{
	char *e;
	unsigned long long v;
	int er;

	errno = 0;
	v = strtoull(s, &e, base);
	er = errno;
	line("strtoull.%s in=%s base=%d val=%llu end=%d errno=%d", id, qs(s), base, v, (int)(e - s), er);
}

static void strtol_checks(void)
{
	lcase("00", "123", 10);
	lcase("01", "-123", 10);
	lcase("02", "+123", 10);
	lcase("03", "0x1f", 0);
	lcase("04", "010", 0);
	lcase("05", "ff", 16);
	lcase("06", "101", 2);
	lcase("07", "z", 36);
	lcase("08", "9223372036854775808", 10);
	lcase("09", "-9223372036854775809", 10);
	lcase("10", "  -42abc", 10);
	lcase("11", "", 10);
	lcase("12", "abc", 10);
	lcase("13", "0x", 0);
	lcase("14", "--5", 10);
	lcase("15", "+-5", 10);
	lcase("16", "  \t\n 7", 10);
	lcase("17", "1", 1);
	lcase("18", "1", 37);
	ucase("00", "-1", 10);
	ucase("01", "4294967296", 10);
	ucase("02", "-4294967296", 10);
	ucase("03", "18446744073709551616", 10);
	ucase("04", "0xffffffffffffffff", 16);
	llcase("00", "-9223372036854775808", 10);
	llcase("01", "9223372036854775807", 10);
	ullcase("00", "18446744073709551615", 10);
	ullcase("01", "18446744073709551616", 10);
	{
		char *e;
		intmax_t im;
		uintmax_t um;
		errno = 0;
		im = strtoimax("-9000000000x", &e, 10);
		line("strtoimax.00 val=%jd end=%d errno=%d", im, (int)(e + 0 - "-9000000000x"), errno);
		errno = 0;
		um = strtoumax("9000000000x", &e, 10);
		line("strtoumax.00 val=%ju end=%d errno=%d", um, (int)(e - "9000000000x"), errno);
	}
}

/* ---------------------------------------------------------------- qsort */

static int g_calls;

static int cmp_int(const void *a, const void *b)
{
	int x = *(const int *)a, y = *(const int *)b;

	g_calls++;
	return (x > y) - (x < y);
}

struct pair { int key; int seq; };

static int cmp_pair(const void *a, const void *b)
{
	const struct pair *x = a, *y = b;

	g_calls++;
	return (x->key > y->key) - (x->key < y->key);
}

static void seq_ints(const int *a, int n, char *b, size_t bs)
{
	size_t o = 0;
	int i;

	for (i = 0; i < n && o + 12 < bs; i++)
		o += (size_t)snprintf(b + o, bs - o, "%s%d", i ? "," : "", a[i]);
}

static int cmp_qr(void *thunk, const void *a, const void *b)
{
	int x = *(const int *)a, y = *(const int *)b;

	(*(int *)thunk)++;
	return (x > y) - (x < y);
}

static void qsort_checks(void)
{
	int a[] = { 5, 3, 9, 1, 7, 3, 8, 3 };
	char b[128];
	int i, sorted = 1;

	g_calls = 0;
	qsort(a, 8, sizeof a[0], cmp_int);
	seq_ints(a, 8, b, sizeof b);
	for (i = 1; i < 8; i++)
		if (a[i-1] > a[i]) sorted = 0;
	line("qsort.int seq=%s sorted=%d", b, sorted);
	vline("qsort.int.calls calls=%d", g_calls);

	struct pair p[] = { {2,0}, {1,1}, {2,2}, {1,3}, {2,4} };
	qsort(p, 5, sizeof p[0], cmp_pair);
	int perm[5] = {0,0,0,0,0}, stable = 1, lastkey = -1, lastseq = -1;
	char kb[64];
	size_t ko = 0;
	for (i = 0; i < 5; i++) {
		perm[p[i].seq]++;
		if (p[i].key == lastkey && p[i].seq < lastseq) stable = 0;
		lastkey = p[i].key; lastseq = p[i].seq;
		ko += (size_t)snprintf(kb + ko, sizeof kb - ko, "%s%d", i ? "," : "", p[i].key);
	}
	int permok = 1;
	for (i = 0; i < 5; i++)
		if (perm[i] != 1) permok = 0;
	line("qsort.pair keys=%s perm=%d", kb, permok);
	vline("qsort.pair.stable stable=%d", stable);
	{
		int one = 4;
		g_calls = 0;
		qsort(&one, 0, sizeof one, cmp_int);
		qsort(&one, 1, sizeof one, cmp_int);
		line("qsort.trivial calls=%d", g_calls);
	}
	{
		int s[] = { 1, 3, 5, 7, 9 };
		int key = 7, key2 = 4, key3 = 1, key4 = 9;
		void *r1 = bsearch(&key, s, 5, sizeof s[0], cmp_int);
		void *r2 = bsearch(&key2, s, 5, sizeof s[0], cmp_int);
		void *r3 = bsearch(&key3, s, 5, sizeof s[0], cmp_int);
		void *r4 = bsearch(&key4, s, 5, sizeof s[0], cmp_int);
		void *r5 = bsearch(&key, s, 0, sizeof s[0], cmp_int);
		line("bsearch found7=%d miss4=%d found1=%d found9=%d n0=%d",
		     r1 == &s[3], r2 == NULL, r3 == &s[0], r4 == &s[4], r5 == NULL);
	}
	{
		pid_t pid = fork();
		if (pid == 0) {
			int q[] = { 9, 2, 7, 1, 8 };
			int thunk = 0;
			int j, ok;
			qsort_r(q, 5, sizeof q[0], &thunk, cmp_qr);
			ok = thunk > 0;
			for (j = 1; j < 5; j++)
				if (q[j-1] > q[j]) ok = 0;
			_exit(ok ? 0 : 1);
		}
		int st = 0;
		waitpid(pid, &st, 0);
		line("qsort.qsortr.abicheck exit=%d sig=%d",
		     WIFEXITED(st) ? WEXITSTATUS(st) : -1,
		     WIFSIGNALED(st) ? WTERMSIG(st) : 0);
	}
}

/* ------------------------------------------------------------ fnmatch/glob */

static void fn_case(const char *id, const char *pat, const char *s, int flags)
{
	int r = fnmatch(pat, s, flags);
	line("fnmatch.%s pat=%s s=%s flags=0x%x r=%d", id, qs(pat), qs(s), flags, r);
}

static void fnmatch_checks(void)
{
	fn_case("00", "*", "abc", 0);
	fn_case("01", "a*c", "abbbc", 0);
	fn_case("02", "a?c", "abc", 0);
	fn_case("03", "[abc]", "b", 0);
	fn_case("04", "[!abc]", "b", 0);
	fn_case("05", "[a-z]", "m", 0);
	fn_case("06", "\\*", "*", 0);
	fn_case("07", "a/*", "a/b", FNM_PATHNAME);
	fn_case("08", "a/*", "a/b/c", FNM_PATHNAME);
	fn_case("09", "*", ".x", 0);
	fn_case("10", "*", ".x", FNM_PERIOD);
	fn_case("11", "\\*", "\\x", FNM_NOESCAPE);
	fn_case("12", "ABC", "abc", FNM_CASEFOLD);
	fn_case("13", "*.txt", "x.TXT", FNM_CASEFOLD);
	fn_case("14", "[[:digit:]]", "7", 0);
	fn_case("15", "a[", "a[", 0);
	fn_case("16", "a/b", "a/b", FNM_LEADING_DIR);
}

static int cmp_name(const void *a, const void *b)
{
	return strcmp(*(const char *const *)a, *(const char *const *)b);
}

static void glob_case(const char *id, const char *pat, int flags)
{
	glob_t g;
	int rc, i, n = 0;
	char nb[512], rb[512];
	const char *sp[64];
	size_t o = 0, ro = 0;

	memset(&g, 0, sizeof g);
	rc = glob(pat, flags, NULL, &g);
	nb[0] = rb[0] = 0;
	if (rc == 0) {
		for (i = 0; i < (int)g.gl_pathc; i++) {
			ro += (size_t)snprintf(rb + ro, sizeof rb - ro, "%s%s", i ? "," : "", g.gl_pathv[i]);
			if (n < 64) sp[n++] = g.gl_pathv[i];
		}
		/* GLOB_NOSORT returns readdir order, which is a filesystem
		 * fact; the set of names is the portable part. */
		qsort(sp, (size_t)n, sizeof sp[0], cmp_name);
		for (i = 0; i < n; i++)
			o += (size_t)snprintf(nb + o, sizeof nb - o, "%s%s", i ? "," : "", sp[i]);
	}
	line("glob.%s pat=%s flags=0x%x rc=%d n=%d names=%s", id, qs(pat), flags, rc,
	     rc == 0 ? (int)g.gl_pathc : -1, qs(nb));
	vline("glob.%s.order order=%s", id, qs(rb));
	if (rc == 0)
		globfree(&g);
}

static void glob_checks(void)
{
	const char *dir = "/tmp/C31probe-work";
	char cmd[256];

	snprintf(cmd, sizeof cmd, "rm -rf %s && mkdir -p %s/sub && : > %s/a.txt && : > %s/b.txt && : > %s/c.dat && : > %s/.hidden",
		 dir, dir, dir, dir, dir, dir);
	if (system(cmd) != 0) {
		line("glob.setup rc=1");
		return;
	}
	glob_case("00", "/tmp/C31probe-work/*.txt", 0);
	glob_case("01", "/tmp/C31probe-work/*", 0);
	glob_case("02", "/tmp/C31probe-work/.*", 0);
	glob_case("03", "/tmp/C31probe-work/sub", GLOB_MARK);
	glob_case("04", "/tmp/C31probe-work/nomatch*", 0);
	glob_case("05", "/tmp/C31probe-work/nomatch*", GLOB_NOCHECK);
	glob_case("06", "/tmp/C31probe-work/a.txt", 0);
	glob_case("07", "/tmp/C31probe-work/[", 0);
	glob_case("08", "/tmp/C31probe-work/{a,b}.txt", GLOB_BRACE);
	glob_case("09", "/tmp/C31probe-work/?*", 0);
	glob_case("10", "/tmp/C31probe-work/sub/", 0);
	glob_case("11", "/tmp/C31probe-work/*", GLOB_NOSORT);
	{
		DIR *d = opendir(dir);
		struct dirent *de;
		char rb[256];
		size_t o = 0;
		rb[0] = 0;
		if (d != NULL) {
			while ((de = readdir(d)) != NULL && o < sizeof rb - 64)
				o += (size_t)snprintf(rb + o, sizeof rb - o, "%s%s", o ? "," : "", de->d_name);
			closedir(d);
		}
		vline("glob.readdir order=%s", qs(rb));
	}
}

/* --------------------------------------------------------------- regex */

static void re_case_se(const char *id, const char *pat, int cflags, const char *subj,
                       int eflags, long long so, long long eo)
{
	regex_t re;
	int rc;

	memset(&re, 0, sizeof re);
	rc = regcomp(&re, pat, cflags);
	if (rc != 0) {
		line("regex.%s pat=%s cflags=0x%x comp=%d", id, qs(pat), cflags, rc);
		return;
	}
	regmatch_t m[6];
	int i, er;
	for (i = 0; i < 6; i++) { m[i].rm_so = -1; m[i].rm_eo = -1; }
	m[0].rm_so = so;
	m[0].rm_eo = eo;
	er = regexec(&re, subj, 6, m, eflags);
	char mb[256];
	size_t o = 0;
	mb[0] = 0;
	for (i = 0; i < 6; i++)
		if (m[i].rm_so >= 0)
			o += (size_t)snprintf(mb + o, sizeof mb - o, "%s%lld:%lld",
			                     o ? "," : "", (long long)m[i].rm_so, (long long)m[i].rm_eo);
	line("regex.%s pat=%s cflags=0x%x subj=%s eflags=0x%x exec=%d m=%s",
	     id, qs(pat), cflags, qs(subj), eflags, er, qs(mb));
	regfree(&re);
}

static void re_case(const char *id, const char *pat, int cflags, const char *subj, int eflags)
{
	regex_t re;
	char eb[256];
	int rc;

	memset(&re, 0, sizeof re);
	rc = regcomp(&re, pat, cflags);
	if (rc != 0) {
		regerror(rc, &re, eb, sizeof eb);
		line("regex.%s pat=%s cflags=0x%x comp=%d err=%s", id, qs(pat), cflags, rc, qs(eb));
		return;
	}
	regmatch_t m[6];
	int i, er;
	for (i = 0; i < 6; i++) { m[i].rm_so = -1; m[i].rm_eo = -1; }
	er = regexec(&re, subj, 6, m, eflags);
	char mb[256];
	size_t o = 0;
	mb[0] = 0;
	for (i = 0; i < 6; i++)
		if (m[i].rm_so >= 0)
			o += (size_t)snprintf(mb + o, sizeof mb - o, "%s%lld:%lld",
			                     o ? "," : "", (long long)m[i].rm_so, (long long)m[i].rm_eo);
	line("regex.%s pat=%s cflags=0x%x subj=%s eflags=0x%x exec=%d m=%s",
	     id, qs(pat), cflags, qs(subj), eflags, er, qs(mb));
	regfree(&re);
}

static void regex_checks(void)
{
	re_case("00", "a\\(b*\\)c", 0, "xxabbbc", 0);
	re_case("01", "(ab|cd)+", REG_EXTENDED, "zzabcdab", 0);
	re_case("02", "^a.*z$", 0, "a\nz", 0);
	re_case("03", "^a.*z$", REG_NEWLINE, "a\nz", 0);
	re_case("04", "ABC", REG_ICASE, "abc", 0);
	re_case("05", "x(y)?", REG_NOSUB, "xx", 0);
	re_case("06", "(a+)\\1", REG_EXTENDED, "aaaa", 0);
	re_case("07", "[[:digit:]]+", REG_EXTENDED, "abc123", 0);
	re_case("08", "b+", REG_EXTENDED, "aabbbaa", 0);
	re_case_se("08b", "b+", REG_EXTENDED, "aabbbaa", REG_STARTEND, 3, 6);
	re_case("09", "^a", 0, "a", REG_NOTBOL);
	re_case("10", "", 0, "x", 0);
	re_case("11", "(", 0, "x", 0);
	re_case("12", "[", 0, "x", 0);
	re_case("13", "\\", 0, "x", 0);
	re_case("14", "a{2,3}", REG_EXTENDED, "aaa", 0);
	re_case("15", ".", 0, "\n", 0);
	re_case("16", ".", REG_NEWLINE, "\n", 0);
	re_case("17", "b+", REG_EXTENDED, "aabbbaa", 0);
	re_case("18", "a$", 0, "a\n", REG_NOTEOL);
}

/* --------------------------------------------------------------- iconv */

static void iconv_case(const char *id, const char *to, const char *from,
                       const char *in, size_t inlen, size_t outsz)
{
	iconv_t cd = iconv_open(to, from);
	char out[64];
	char *ip, *op;
	size_t il, ol, r;
	int er;

	if (cd == (iconv_t)-1) {
		line("iconv.%s %s->%s open=-1 errno=%d", id, from, to, errno);
		return;
	}
	memset(out, 0, sizeof out);
	ip = (char *)in;
	il = inlen;
	op = out;
	ol = outsz;
	errno = 0;
	r = iconv(cd, &ip, &il, &op, &ol);
	er = errno;
	line("iconv.%s %s->%s rc=%zd errno=%d inleft=%zu outleft=%zu out=%s",
	     id, from, to, (ssize_t)r, er, il, ol, hx((unsigned char *)out, outsz - ol));
	iconv_close(cd);
}

static void iconv_checks(void)
{
	static const char u8[] = "A\xc3\xa9\xe2\x82\xac";
	static const char u16le[] = "\x41\x00\xe9\x00\xac\x20";
	static const char latin1[] = "caf\xe9";
	static const char u8_incomplete[] = "A\xc3";
	static const char utf16be[] = "\x00\x41\x00\x42";
	static const char surrogate[] = "\x3d\xd8\x00\xde";
	static const char lone_surrogate[] = "\x3d\xd8";

	iconv_case("00", "UTF-16LE", "UTF-8", u8, sizeof u8 - 1, 32);
	iconv_case("01", "UTF-16", "UTF-8", u8, sizeof u8 - 1, 32);
	iconv_case("02", "UTF-8", "UTF-16LE", u16le, sizeof u16le - 1, 32);
	iconv_case("03", "UTF-8", "ISO-8859-1", latin1, sizeof latin1 - 1, 32);
	iconv_case("04", "ISO-8859-1", "UTF-8", u8, sizeof u8 - 1, 32);
	iconv_case("05", "ISO-8859-1", "UTF-8", "\xff", 1, 32);
	iconv_case("06", "UTF-8", "UTF-8", u8_incomplete, sizeof u8_incomplete - 1, 32);
	iconv_case("07", "UTF-8", "UTF-8", u8, sizeof u8 - 1, 32);
	iconv_case("08", "US-ASCII", "UTF-8", "abc\xc3\xa9", 5, 32);
	iconv_case("09", "UTF-8", "UTF-16BE", utf16be, sizeof utf16be - 1, 32);
	iconv_case("10", "UTF-8", "UTF-16LE", surrogate, sizeof surrogate - 1, 32);
	iconv_case("11", "UTF-8", "UTF-16LE", lone_surrogate, sizeof lone_surrogate - 1, 32);
	{
		iconv_t cd = iconv_open("NOPE", "UTF-8");
		line("iconv.open.bad fd=%d errno=%d", cd == (iconv_t)-1, errno);
		if (cd != (iconv_t)-1) iconv_close(cd);
	}
	{
		iconv_t cd = iconv_open("UTF-16", "UTF-8");
		char out[8];
		char *op = out;
		size_t ol = sizeof out;
		errno = 0;
		size_t r = iconv(cd, NULL, NULL, &op, &ol);
		line("iconv.reset rc=%zd errno=%d outleft=%zu", (ssize_t)r, errno, ol);
		int cr = iconv_close(cd);
		line("iconv.close rc=%d", cr);
	}
}

/* -------------------------------------------------------------- locale */

static int sign_of(int v)
{
	return (v > 0) - (v < 0);
}

static void locale_checks(void)
{
	const char *name;
	struct lconv *lc;
	char xb[32];

	setlocale(LC_ALL, "C");
	name = setlocale(LC_ALL, NULL);
	line("locale.c name=%s", qs(name));
	line("locale.c coll abc_abd=%d abc_abc=%d b_a=%d A_a=%d",
	     sign_of(strcoll("abc", "abd")), sign_of(strcoll("abc", "abc")),
	     sign_of(strcoll("b", "a")), sign_of(strcoll("A", "a")));
	size_t xr = strxfrm(xb, "hello", sizeof xb);
	line("locale.c xfrm ret=%zu buf=%s", xr, qs(xb));
	xr = strxfrm(xb, "hello", 3);
	line("locale.c xfrm.trunc ret=%zu buf=%s", xr, qs(xb));
	lc = localeconv();
	line("locale.c conv decimal=%s thousands=%s grouping=%s",
	     qs(lc->decimal_point), qs(lc->thousands_sep), qs(lc->grouping));

	setlocale(LC_ALL, "C");
	name = setlocale(LC_ALL, "en_US.UTF-8");
	vline("locale.en_US avail=%d", name != NULL);
	if (name != NULL) {
		vline("locale.en_US coll a_B=%d A_a=%d", sign_of(strcoll("a", "B")),
		      sign_of(strcoll("A", "a")));
	}
	setlocale(LC_ALL, "C");
	name = setlocale(LC_ALL, "de_DE.UTF-8");
	vline("locale.de_DE avail=%d", name != NULL);
	if (name != NULL) {
		lc = localeconv();
		vline("locale.de_DE decimal=%s", qs(lc->decimal_point));
	}
	setlocale(LC_ALL, "C");
}

/* ------------------------------------------------------------- strerror */

static void strerror_checks(void)
{
	static const int errs[] = { 0, 1, 2, 13, 22, 34, 45, 60, 61, 62, 102, 9999 };
	size_t i;

	for (i = 0; i < sizeof errs / sizeof errs[0]; i++)
		line("strerror.e%d text=%s", errs[i], qs(strerror(errs[i])));
}

/* ------------------------------------------------------------------ main */

int main(int argc, char **argv)
{
	int i;

	for (i = 1; i < argc; i++) {
		if (strcmp(argv[i], "--check") == 0 && i + 1 < argc) {
			check_mode = 1;
			load_golden(argv[++i]);
		} else if (strcmp(argv[i], "--section") == 0 && i + 1 < argc) {
			g_only = argv[++i];
		} else {
			fprintf(stderr, "C31probe: bad argument %s\n", argv[i]);
			return 2;
		}
	}
	setvbuf(stdout, NULL, _IOLBF, 0);
	setlocale(LC_ALL, "C");

	if (want("info")) info_checks();
	if (want("vmprot")) vmprot_checks();
	if (want("printf")) printf_checks();
	if (want("strtod")) strtod_checks();
	if (want("strtol")) strtol_checks();
	if (want("qsort")) qsort_checks();
	if (want("locale")) locale_checks();
	if (want("strerror")) strerror_checks();
	if (want("iconv")) iconv_checks();
	if (want("fnmatch")) fnmatch_checks();
	if (want("glob")) glob_checks();
	if (want("regex")) regex_checks();
	finish();
	return 0;
}
