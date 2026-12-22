/* SPDX-License-Identifier: MPL-2.0 */
/*
 * C101 differential probe 2: libsystem_c string/memory extensions
 * (strlcpy/strlcat, stpcpy/stpncpy, strsep, strnstr, strcasestr,
 * strtok_r, strspn/strcspn/strpbrk, strcasecmp, strcoll/strxfrm,
 * strsignal, strerror/_r, swab, bcopy, strtonum, strto* family,
 * atoi family, strdup/strndup, rindex).  Deterministic lines only.
 *   C101-strprobe                     emit all check lines
 *   C101-strprobe --check <golden> [variants]
 */
#include <errno.h>
#include <inttypes.h>
#include <limits.h>
#include <stdarg.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
#include <signal.h>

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
		    "c101s.%s", name);
		snprintf(emitted[nemitted].val, sizeof(emitted[nemitted].val),
		    "%s", tmp);
		nemitted++;
	}
}

static void
line_hex(const char *name, const void *p, size_t n)
{
	const unsigned char *b = p;
	char tmp[3 * 48 + 1];
	size_t i, cap = n < 48 ? n : 48;
	int off = 0;

	for (i = 0; i < cap; i++)
		off += snprintf(tmp + off, sizeof(tmp) - (size_t)off, "%02x", b[i]);
	tmp[off] = 0;
	line(name, "%zu:%s", n, tmp);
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

/* ---------------- strlcpy / strlcat ---------------- */

static void
strlcpy_section(void)
{
	char d[16];
	size_t r;

	memset(d, 'Z', sizeof d);
	r = strlcpy(d, "abc", sizeof d);
	line("slc.basic.ret", "%zu", r);
	line_hex("slc.basic.dst", d, 8);

	memset(d, 'Z', sizeof d);
	r = strlcpy(d, "abcdefghij", 8);
	line("slc.trunc.ret", "%zu", r);
	line_hex("slc.trunc.dst", d, 8);

	memset(d, 'Z', sizeof d);
	r = strlcpy(d, "abc", 0);
	line("slc.zero.ret", "%zu", r);
	line_hex("slc.zero.dst", d, 4);

	memset(d, 'Z', sizeof d);
	r = strlcpy(d, "abc", 1);
	line("slc.one.ret", "%zu", r);
	line_hex("slc.one.dst", d, 4);

	memset(d, 'Z', sizeof d);
	r = strlcpy(d, "", sizeof d);
	line("slc.empty.ret", "%zu", r);
	line_hex("slc.empty.dst", d, 4);

	memset(d, 'Z', sizeof d);
	memcpy(d, "ab", 2);
	r = strlcat(d, "cd", sizeof d);
	line("slca.basic.ret", "%zu", r);
	line_hex("slca.basic.dst", d, 8);

	memset(d, 'Z', sizeof d);
	memcpy(d, "abc", 3);
	r = strlcat(d, "defgh", 6);
	line("slca.trunc.ret", "%zu", r);
	line_hex("slca.trunc.dst", d, 8);

	memset(d, 'Z', sizeof d);
	memcpy(d, "abc", 3);
	r = strlcat(d, "x", 0);
	line("slca.zero.ret", "%zu", r);
	line_hex("slca.zero.dst", d, 4);

	memset(d, 'Z', sizeof d);
	memcpy(d, "abc", 4);
	r = strlcat(d, "x", 3);
	line("slca.nonul.ret", "%zu", r);
	line_hex("slca.nonul.dst", d, 6);

	memset(d, 'Z', sizeof d);
	d[0] = 0;
	r = strlcat(d, "abc", 0);
	line("slca.zero.empty.ret", "%zu", r);
	line_hex("slca.zero.empty.dst", d, 4);
}

/* ---------------- stpcpy / stpncpy / strcat family ---------------- */

static void
stpcpy_section(void)
{
	char d[16];
	char *p;

	memset(d, 'Z', sizeof d);
	p = stpcpy(d, "abc");
	line("spc.ret", "%td", p - d);
	line_hex("spc.dst", d, 8);

	memset(d, 'Z', sizeof d);
	p = stpncpy(d, "abc", 6);
	line("spnc.pad.ret", "%td", p - d);
	line_hex("spnc.pad.dst", d, 8);

	memset(d, 'Z', sizeof d);
	p = stpncpy(d, "abcdef", 3);
	line("spnc.trunc.ret", "%td", p - d);
	line_hex("spnc.trunc.dst", d, 8);

	memset(d, 'Z', sizeof d);
	p = stpncpy(d, "abc", 0);
	line("spnc.zero.ret", "%td", p - d);
	line_hex("spnc.zero.dst", d, 4);

	memset(d, 'Z', sizeof d);
	d[0] = 0;
	strcat(d, "xy");
	line_hex("scat.dst", d, 6);

	memset(d, 'Z', sizeof d);
	d[0] = 0;
	strncat(d, "abcdef", 3);
	line_hex("sncat.3.dst", d, 8);

	memset(d, 'Z', sizeof d);
	d[0] = 0;
	strncat(d, "", 5);
	line_hex("sncat.empty.dst", d, 4);

	memset(d, 'Z', sizeof d);
	strncpy(d, "abc", 6);
	line_hex("sncpy.pad.dst", d, 8);

	memset(d, 'Z', sizeof d);
	strncpy(d, "abcdef", 3);
	line_hex("sncpy.trunc.dst", d, 8);
}

/* ---------------- strsep / strtok_r / spans ---------------- */

static void
token_section(void)
{
	char s[64], s2[64];
	char *p, *tok, *save;
	int k = 0;

	memcpy(s, ",a,,b,", 7);
	p = s;
	while ((tok = strsep(&p, ",")) != NULL) {
		char nm[32];

		snprintf(nm, sizeof nm, "strsep.tok%d", k);
		line(nm, "%d:%s:%d", k, tok, p == NULL);
		k++;
	}
	line("strsep.count", "%d", k);

	memcpy(s, "a::b", 5);
	p = s;
	tok = strsep(&p, ":");
	line("strsep.mid1", "%s", tok);
	tok = strsep(&p, ":");
	line("strsep.mid2", "%s", tok);
	tok = strsep(&p, ":");
	line("strsep.mid3", "%s", tok);
	tok = strsep(&p, ":");
	line("strsep.mid4", "%d", tok == NULL);

	memcpy(s, "  one two  three ", 19);
	save = NULL;
	k = 0;
	for (tok = strtok_r(s, " ", &save); tok; tok = strtok_r(NULL, " ", &save)) {
		if (k == 0) line("strtok.tok0", "%d:%s", k, tok);
		if (k == 1) line("strtok.tok1", "%d:%s", k, tok);
		if (k == 2) line("strtok.tok2", "%d:%s", k, tok);
		k++;
	}
	line("strtok.count", "%d", k);

	memcpy(s2, "a,b;c", 6);
	save = NULL;
	k = 0;
	for (tok = strtok_r(s2, ",;", &save); tok; tok = strtok_r(NULL, ",;", &save)) {
		if (k == 0) line("strtok2.tok0", "%d:%s", k, tok);
		if (k == 1) line("strtok2.tok1", "%d:%s", k, tok);
		if (k == 2) line("strtok2.tok2", "%d:%s", k, tok);
		k++;
	}

	line("strspn.all", "%zu", strspn("aabbc", "ab"));
	line("strspn.none", "%zu", strspn("abc", ""));
	line("strspn.match", "%zu", strspn("abc", "abc"));
	line("strcspn.rej", "%zu", strcspn("aabbc", "c"));
	line("strcspn.none", "%zu", strcspn("abc", ""));
	line("strpbrk.found", "%td", strpbrk("abc", "cb") - "abc");
	line("strpbrk.none", "%d", strpbrk("abc", "xy") == NULL);
	line("strpbrk.empty", "%d", strpbrk("abc", "") == NULL);
}

/* ---------------- strnstr / strcasestr / strcasecmp ---------------- */

static void
search_section(void)
{
	line("strnstr.found", "%td", strnstr("hello world", "world", 11) - "hello world");
	line("strnstr.tooshort", "%d", strnstr("hello world", "world", 5) == NULL);
	line("strnstr.boundary", "%d", strnstr("hello world", "world", 10) == NULL);
	line("strnstr.empty", "%d", strnstr("abc", "", 3) == (char *)"abc");
	line("strnstr.zero", "%d", strnstr("abc", "a", 0) == NULL);

	line("strcasestr.found", "%td", strcasestr("Hello World", "WORLD") - "Hello World");
	line("strcasestr.miss", "%d", strcasestr("Hello", "xyz") == NULL);
	line("strcasestr.empty", "%d", strcasestr("abc", "") == (char *)"abc");

	line("strcasecmp.eq", "%d", strcasecmp("AbC", "aBc"));
	line("strcasecmp.lt", "%d", strcasecmp("abc", "ABD") < 0);
	line("strcasecmp.gt", "%d", strcasecmp("abd", "ABC") > 0);
	line("strncasecmp.eq", "%d", strncasecmp("AbCdE", "abcxyz", 3));
	line("strncasecmp.cut", "%d", strncasecmp("abX", "abY", 2));
	line("strncasecmp.zero", "%d", strncasecmp("a", "b", 0));

	line("rindex.found", "%td", rindex("aXbXc", 'X') - "aXbXc");
	line("rindex.miss", "%d", rindex("abc", 'z') == NULL);
	line("rindex.nul", "%d", rindex("abc", 0) == (char *)"abc" + 3);
}

/* ---------------- strcoll / strxfrm ---------------- */

static void
collate_section(void)
{
	char d[32];
	size_t n;

	line("strcoll.eq", "%d", strcoll("abc", "abc"));
	line("strcoll.lt", "%d", strcoll("abc", "abd"));
	line("strcoll.gt", "%d", strcoll("abd", "abc") > 0);

	memset(d, 'Z', sizeof d);
	n = strxfrm(d, "abc", sizeof d);
	line("strxfrm.ret", "%zu", n);
	line_hex("strxfrm.dst", d, 8);

	n = strxfrm(NULL, "hello", 0);
	line("strxfrm.null", "%zu", n);
}

/* ---------------- strerror / strsignal ---------------- */

static void
error_section(void)
{
	char buf[128];
	int r;

	line("strerror.einval", "%s", strerror(EINVAL));
	line("strerror.enosys", "%s", strerror(ENOSYS));
	line("strerror.zero", "%s", strerror(0));
	line("strerror.unknown", "%s", strerror(5000));
	line("strerror.neg", "%s", strerror(-1));

	memset(buf, 'Z', sizeof buf);
	r = strerror_r(EINVAL, buf, sizeof buf);
	line("strerror_r.einval", "%d:%s", r, buf);

	memset(buf, 'Z', sizeof buf);
	r = strerror_r(5000, buf, sizeof buf);
	line("strerror_r.unknown", "%d:%s", r, buf);

	memset(buf, 'Z', sizeof buf);
	errno = 0;
	r = strerror_r(EINVAL, buf, 4);
	line("strerror_r.small", "%d:%d:%s", r, errno, buf[0] ? buf : "");

	line("strsignal.segv", "%s", strsignal(SIGSEGV));
	line("strsignal.kill", "%s", strsignal(SIGKILL));
	line("strsignal.zero", "%s", strsignal(0));
	line("strsignal.unknown", "%s", strsignal(2000));
}

/* ---------------- swab / bcopy ---------------- */

static void
mem_section(void)
{
	char d[16];

	memset(d, 'Z', sizeof d);
	swab("abcdef", d, 6);
	line_hex("swab.even", d, 8);

	memset(d, 'Z', sizeof d);
	swab("abcde", d, 5);
	line_hex("swab.odd", d, 8);

	memset(d, 'Z', sizeof d);
	swab("ab", d, 0);
	line_hex("swab.zero", d, 4);

	memset(d, 'Z', sizeof d);
	bcopy("abc", d, 3);
	line_hex("bcopy.dst", d, 4);
}

/* ---------------- strtonum ---------------- */

static void
strtonum_section(void)
{
	const char *err;

	err = NULL;
	line("stn.ok", "%lld:%s", strtonum("10", 1, 20, &err), err ? err : "-");
	err = NULL;
	line("stn.max", "%lld:%s", strtonum("20", 1, 20, &err), err ? err : "-");
	err = NULL;
	line("stn.range", "%lld:%s", strtonum("21", 1, 20, &err), err ? err : "-");
	err = NULL;
	line("stn.bad", "%lld:%s", strtonum("x", 1, 20, &err), err ? err : "-");
	err = NULL;
	line("stn.empty", "%lld:%s", strtonum("", 1, 20, &err), err ? err : "-");
	err = NULL;
	line("stn.space", "%lld:%s", strtonum(" 5", 1, 20, &err), err ? err : "-");
	err = NULL;
	line("stn.plus", "%lld:%s", strtonum("+5", 1, 20, &err), err ? err : "-");
	err = NULL;
	line("stn.neg", "%lld:%s", strtonum("-5", -10, 20, &err), err ? err : "-");
	err = NULL;
	line("stn.trail", "%lld:%s", strtonum("5x", 1, 20, &err), err ? err : "-");
	err = NULL;
	line("stn.minmax", "%lld:%s", strtonum("5", 10, 1, &err), err ? err : "-");
}

/* ---------------- strtol family ---------------- */

static void
strtol_section(void)
{
	char *end;
	long l;
	unsigned long ul;
	long long ll;
	unsigned long long ull;
	intmax_t im;
	uintmax_t um;

	errno = 0;
	end = NULL;
	l = strtol("123", &end, 10);
	line("stol.dec", "%ld:%d:%d", l, *end, errno);
	errno = 0;
	l = strtol("  -42xyz", &end, 10);
	line("stol.neg", "%ld:%s:%d", l, end, errno);
	errno = 0;
	l = strtol("0x1f", &end, 0);
	line("stol.hex0", "%ld:%d:%d", l, *end, errno);
	errno = 0;
	l = strtol("077", &end, 0);
	line("stol.oct0", "%ld:%d:%d", l, *end, errno);
	errno = 0;
	l = strtol("z", &end, 36);
	line("stol.b36", "%ld:%d:%d", l, *end, errno);
	errno = 0;
	l = strtol("2", &end, 2);
	line("stol.b2.bad", "%ld:%s:%d", l, end, errno);
	errno = 0;
	l = strtol("99999999999999999999999", &end, 10);
	line("stol.over", "%ld:%d:%d", l, l == LONG_MAX, errno);
	errno = 0;
	l = strtol("-99999999999999999999999", &end, 10);
	line("stol.under", "%ld:%d:%d", l, l == LONG_MIN, errno);
	errno = 0;
	l = strtol("", &end, 10);
	line("stol.empty", "%ld:%d:%d", l, *end, errno);
	errno = 0;
	l = strtol("+", &end, 10);
	line("stol.plus", "%ld:%d:%d", l, *end, errno);

	errno = 0;
	ul = strtoul("-1", &end, 10);
	line("stoul.neg1", "%lu:%d", ul, errno);
	errno = 0;
	ul = strtoul("18446744073709551616", &end, 10);
	line("stoul.over", "%lu:%d:%d", ul, ul == ULONG_MAX, errno);

	errno = 0;
	ll = strtoll("-9223372036854775809", &end, 10);
	line("stoll.under", "%lld:%d:%d", ll, ll == LLONG_MIN, errno);
	errno = 0;
	ull = strtoull("18446744073709551616", &end, 10);
	line("stoull.over", "%llu:%d:%d", ull, ull == ULLONG_MAX, errno);

	errno = 0;
	im = strtoimax("-5x", &end, 10);
	line("stoimax", "%jd:%s:%d", im, end, errno);
	errno = 0;
	um = strtoumax("5x", &end, 10);
	line("stoumax", "%ju:%s:%d", um, end, errno);

	line("atoi", "%d", atoi("  -123abc"));
	line("atol", "%ld", atol("+77"));
	line("atoll", "%lld", atoll("9223372036854775807"));
	line("atoi.bad", "%d", atoi("xyz"));
}

/* ---------------- strdup / strndup ---------------- */

static void
dup_section(void)
{
	char *p;

	p = strdup("hello");
	line("strdup", "%s:%zu", p, strlen(p));
	free(p);

	p = strndup("hello", 3);
	line("strndup.3", "%s:%zu", p, strlen(p));
	free(p);

	p = strndup("hi", 10);
	line("strndup.big", "%s:%zu", p, strlen(p));
	free(p);

	p = strndup("hi", 0);
	line("strndup.0", "%zu", strlen(p));
	free(p);
}

int
main(int argc, char **argv)
{
	int check = argc >= 3 && strcmp(argv[1], "--check") == 0;
	int n = 0, matched = 0, nvar = 0, diffs = 0, i;

	if (check)
		load_variants(argc >= 4 ? argv[3] : NULL);
	strlcpy_section();
	stpcpy_section();
	token_section();
	search_section();
	collate_section();
	error_section();
	mem_section();
	strtonum_section();
	strtol_section();
	dup_section();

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
