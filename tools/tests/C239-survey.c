/* SPDX-License-Identifier: MPL-2.0 */
/*
 * C239: libsystem_c breadth 17.  Extends C236 with fresh corners in
 * ndbm, stdio, string, wchar, locale, glob, time and scanf.  The C236
 * corpus is included unchanged (C239-build.sh generates a copy with its
 * main renamed) and its families are registered first, so this binary
 * covers C236 plus the new families below.  Usage as C230: no args
 * prints c239.<case>=<value> lines for the libc it is linked against;
 * "--check <golden>" compares them.
 */
#include "C236-survey-inc.c"

/* ---------------- ndbm ---------------- */

static const char *
x239_datum(datum d)
{
	static char b[1200];
	size_t n = d.dptr ? (size_t)d.dsize : 0;

	if (!d.dptr)
		return "(null)";
	if (n >= sizeof b)
		n = sizeof b - 1;
	memcpy(b, d.dptr, n);
	b[n] = 0;
	return escb(b, n);
}

static int
x239_cmpstr(const void *a, const void *b)
{
	return strcmp(*(char *const *)a, *(char *const *)b);
}

static int
x239_cmprow(const void *a, const void *b)
{
	return strcmp((const char *)a, (const char *)b);
}

static datum
x239_k(const char *s)
{
	datum d;

	d.dptr = (char *)s;
	d.dsize = (int)strlen(s);
	return d;
}

static datum
x239_kd(const char *s, int n)
{
	datum d;

	d.dptr = (char *)s;
	d.dsize = n;
	return d;
}

static void
x239_ndbm(int i)
{
	DBM *d, *d2;
	datum k, got;
	char names[8][32], big[900];
	int j, rc;

	if (!mkcase())
		return;
	switch (i) {
	case 0:
		d = dbm_open("t0", O_RDWR | O_CREAT, 0644);
		if (!d) {
			r("open=NULL errno=%d", errno);
			return;
		}
		r("insert=%d", dbm_store(d, x239_k("alpha"), x239_k("one"),
		    DBM_INSERT));
		got = dbm_fetch(d, x239_k("alpha"));
		r(" got=%s", x239_datum(got));
		r(" dsize=%d", got.dptr ? got.dsize : -1);
		dbm_close(d);
		return;
	case 1:
		d = dbm_open("t1", O_RDWR | O_CREAT, 0644);
		if (!d) {
			r("open=NULL errno=%d", errno);
			return;
		}
		errno = 0;
		got = dbm_fetch(d, x239_k("nope"));
		r("null=%d errno=%d dsize=%d", got.dptr == NULL, errno,
		    got.dsize);
		dbm_close(d);
		return;
	case 2:
		d = dbm_open("t2", O_RDWR | O_CREAT, 0644);
		if (!d) {
			r("open=NULL errno=%d", errno);
			return;
		}
		dbm_store(d, x239_k("k"), x239_k("old"), DBM_INSERT);
		errno = 0;
		rc = dbm_store(d, x239_k("k"), x239_k("new"), DBM_INSERT);
		r("dup_insert=%d errno=%d val=%s", rc, errno,
		    x239_datum(dbm_fetch(d, x239_k("k"))));
		dbm_close(d);
		return;
	case 3:
		d = dbm_open("t3", O_RDWR | O_CREAT, 0644);
		if (!d) {
			r("open=NULL errno=%d", errno);
			return;
		}
		dbm_store(d, x239_k("k"), x239_k("old"), DBM_INSERT);
		rc = dbm_store(d, x239_k("k"), x239_k("new"), DBM_REPLACE);
		r("replace=%d val=%s", rc,
		    x239_datum(dbm_fetch(d, x239_k("k"))));
		dbm_close(d);
		return;
	case 4:
		d = dbm_open("t4", O_RDWR | O_CREAT, 0644);
		if (!d) {
			r("open=NULL errno=%d", errno);
			return;
		}
		dbm_store(d, x239_k("k"), x239_k("v"), DBM_INSERT);
		r("del=%d", dbm_delete(d, x239_k("k")));
		r(" gone=%d", dbm_fetch(d, x239_k("k")).dptr == NULL);
		errno = 0;
		r(" del_again=%d errno=%d", dbm_delete(d, x239_k("k")),
		    errno);
		dbm_close(d);
		return;
	case 5: {
		char keys[5][16];
		char *sorted[5];
		char got[5][16];
		int m;

		d = dbm_open("t5", O_RDWR | O_CREAT, 0644);
		if (!d) {
			r("open=NULL errno=%d", errno);
			return;
		}
		for (j = 0; j < 5; j++) {
			snprintf(keys[j], sizeof keys[j], "key%d", 4 - j);
			dbm_store(d, x239_k(keys[j]), x239_k("v"),
			    DBM_INSERT);
		}
		m = 0;
		for (k = dbm_firstkey(d); k.dptr != NULL;
		    k = dbm_nextkey(d)) {
			if (m >= 5)
				continue;
			j = k.dsize < 15 ? k.dsize : 15;
			memcpy(got[m], k.dptr, (size_t)j);
			got[m][j] = 0;
			sorted[m] = got[m];
			m++;
		}
		r("iter_n=%d", m);
		qsort(sorted, (size_t)m, sizeof sorted[0], x239_cmpstr);
		for (j = 0; j < m; j++)
			r(" %s", sorted[j]);
		dbm_close(d);
		return;
	}
	case 6:
		d = dbm_open("t6", O_RDWR | O_CREAT, 0644);
		if (!d) {
			r("open=NULL errno=%d", errno);
			return;
		}
		dbm_store(d, x239_k("a"), x239_k("1"), DBM_INSERT);
		dbm_store(d, x239_k("b"), x239_k("2"), DBM_INSERT);
		dbm_delete(d, x239_k("a"));
		dbm_delete(d, x239_k("b"));
		r("empty_first=%d", dbm_firstkey(d).dptr == NULL);
		dbm_close(d);
		return;
	case 7:
		for (j = 0; j < (int)sizeof big; j++)
			big[j] = (char)('a' + j % 26);
		big[100] = 0;
		d = dbm_open("t7", O_RDWR | O_CREAT, 0644);
		if (!d) {
			r("open=NULL errno=%d", errno);
			return;
		}
		r("ins=%d", dbm_store(d, x239_k("big"),
		    x239_kd(big, (int)sizeof big), DBM_INSERT));
		got = dbm_fetch(d, x239_k("big"));
		r(" dsize=%d c0=%c c99=%d c100=%d c899=%c", got.dsize,
		    got.dptr ? got.dptr[0] : '?',
		    got.dptr ? got.dptr[99] == big[99] : -1,
		    got.dptr ? got.dptr[100] : -1,
		    got.dptr ? got.dptr[899] : '?');
		dbm_close(d);
		return;
	case 8: {
		DIR *dp;
		struct dirent *e;
		int m = 0;

		d = dbm_open("t8", O_RDWR | O_CREAT, 0644);
		if (!d) {
			r("open=NULL errno=%d", errno);
			return;
		}
		dbm_store(d, x239_k("p"), x239_k("q"), DBM_INSERT);
		dbm_close(d);
		dp = opendir(".");
		if (dp) {
			while ((e = readdir(dp)) != NULL) {
				if (strcmp(e->d_name, ".") == 0 ||
				    strcmp(e->d_name, "..") == 0)
					continue;
				if (m < 8) {
					snprintf(names[m], sizeof names[m],
					    "%s", e->d_name);
					m++;
				}
			}
			closedir(dp);
		}
		qsort(names, (size_t)m, sizeof names[0], x239_cmprow);
		r("files=%d", m);
		for (j = 0; j < m; j++)
			r(" %s", names[j]);
		return;
	}
	case 9:
		d = dbm_open("t9", O_RDWR | O_CREAT, 0644);
		if (!d) {
			r("open=NULL errno=%d", errno);
			return;
		}
		dbm_store(d, x239_k("k"), x239_k("v"), DBM_INSERT);
		dbm_close(d);
		d2 = dbm_open("t9", O_RDONLY, 0);
		if (!d2) {
			r("ro_open=NULL errno=%d", errno);
			return;
		}
		r("ro_fetch=%s", x239_datum(dbm_fetch(d2, x239_k("k"))));
		errno = 0;
		rc = dbm_store(d2, x239_k("k2"), x239_k("v2"), DBM_INSERT);
		r(" ro_store=%d errno=%d", rc, errno);
		dbm_close(d2);
		return;
	case 10:
		d = dbm_open("t10", O_RDWR | O_CREAT, 0644);
		if (!d) {
			r("open=NULL errno=%d", errno);
			return;
		}
		r("err=%d dirfd=%d", dbm_error(d), dbm_dirfno(d) >= 0);
		r(" clear=%d err=%d", dbm_clearerr(d), dbm_error(d));
		dbm_close(d);
		return;
	default: {
		static char zero[8];
		datum ek;

		ek.dptr = zero;
		ek.dsize = 0;
		d = dbm_open("t11", O_RDWR | O_CREAT, 0644);
		if (!d) {
			r("open=NULL errno=%d", errno);
			return;
		}
		r("ins=%d", dbm_store(d, ek, x239_k("z"), DBM_INSERT));
		got = dbm_fetch(d, ek);
		r(" got=%s dsize=%d", x239_datum(got), got.dsize);
		dbm_close(d);
		return;
	}
	}
}

/* ---------------- stdio 12 ---------------- */

static void
x239_stdio12(int i)
{
	FILE *f;
	char b[64], out[64], *mp;
	size_t ms, n;
	int c, rc;

	if (!mkcase())
		return;
	memset(b, 0, sizeof b);
	switch (i) {
	case 0: { /* getdelim / getline */
		char *line = NULL;
		size_t cap = 0;
		ssize_t k;

		f = fmemopen((void *)"a:b\ncd", 7, "r");
		k = getdelim(&line, &cap, ':', f);
		r("k=%zd line=%s", k, line ? esc(line) : "(null)");
		k = getline(&line, &cap, f);
		r(" k=%zd line=%s", k, line ? esc(line) : "(null)");
		k = getline(&line, &cap, f);
		r(" eof=%zd feof=%d", k, feof(f));
		free(line);
		fclose(f);
		return;
	}
	case 1: { /* fgetln */
		size_t len;
		char *p;
		int j;

		f = fopen("fl", "w");
		fputs("one\ntwo\nlast", f);
		fclose(f);
		f = fopen("fl", "r");
		for (j = 0; j < 3; j++) {
			p = fgetln(f, &len);
			r("%d len=%zu s=%s", j, p ? len : 0,
			    p ? escb(p, len) : "(null)");
			r(" ");
		}
		p = fgetln(f, &len);
		r("eof=%d", p == NULL);
		fclose(f);
		return;
	}
	case 2: /* open_memstream */
		mp = NULL;
		ms = 0;
		f = open_memstream(&mp, &ms);
		fputs("hello", f);
		fflush(f);
		r("a sz=%zu s=%s", ms, esc(mp));
		fseek(f, 1, SEEK_SET);
		fputc('X', f);
		fflush(f);
		r(" b sz=%zu s=%s", ms, esc(mp));
		fclose(f);
		r(" c sz=%zu s=%s", ms, esc(mp));
		free(mp);
		return;
	case 3: /* fmemopen append */
		memcpy(b, "ab", 3);
		f = fmemopen(b, 8, "a");
		fputs("cd", f);
		fflush(f);
		r("tell=%ld b=%s", ftell(f), escb(b, 6));
		fclose(f);
		return;
	case 4: { /* fmemopen read with NULs */
		char rd[8];

		memcpy(b, "a\0b\0c", 5);
		f = fmemopen(b, 5, "r");
		n = fread(rd, 1, sizeof rd, f);
		r("n=%zu s=%s eof=%d", n, escb(rd, n), feof(f));
		fclose(f);
		return;
	}
	case 5: { /* fread past EOF */
		char rd[8];

		f = fmemopen((void *)"abc", 3, "r");
		n = fread(rd, 1, 3, f);
		r("a=%zu", n);
		n = fread(rd, 1, 3, f);
		r(" b=%zu eof=%d err=%d", n, feof(f), ferror(f));
		clearerr(f);
		r(" c eof=%d err=%d", feof(f), ferror(f));
		fclose(f);
		return;
	}
	case 6: /* ungetc */
		f = fmemopen((void *)"ab", 2, "r");
		c = getc(f);
		r("a=%c", c);
		r(" ueof=%d", ungetc(EOF, f));
		r(" ux=%d", ungetc('x', f));
		r(" g=%c", getc(f));
		r(" g=%c", getc(f));
		ungetc('y', f);
		ungetc('z', f);
		r(" lifo=%c%c", getc(f), getc(f));
		fclose(f);
		return;
	case 7: /* fwide */
		f = fmemopen(b, sizeof b, "w");
		r("q=%d", fwide(f, 0));
		r(" byte=%d", fwide(f, -1));
		r(" wide=%d", fwide(f, 1));
		r(" q2=%d", fwide(f, 0));
		fclose(f);
		return;
	case 8: /* fflush on input */
		f = fmemopen((void *)"ab", 2, "r");
		getc(f);
		r("fflush=%d", fflush(f));
		fclose(f);
		return;
	case 9: /* ferror after fd closed under the stream */
		f = fopen("w", "w");
		close(fileno(f));
		errno = 0;
		n = fwrite("x", 1, 1, f);
		rc = fflush(f);
		r("n=%zu flush=%d errno=%d", n, rc, errno);
		r(" err=%d", ferror(f) != 0);
		clearerr(f);
		r(" cleared=%d", ferror(f) != 0);
		fclose(f);
		return;
	case 10: { /* fgetpos / fsetpos */
		fpos_t p;

		f = fopen("fp", "w+");
		fputs("hello", f);
		fgetpos(f, &p);
		fgetc(f);
		fsetpos(f, &p);
		c = fgetc(f);
		r("c=%d off=%ld", c, ftell(f));
		fclose(f);
		return;
	}
	case 11: { /* snprintf truncation and %n */
		int k = -1;

		rc = snprintf(b, 3, "abcdef");
		r("n=%d s=%s", rc, b);
		rc = snprintf(NULL, 0, "%d", 12345);
		r(" n0=%d", rc);
		snprintf(b, sizeof b, "ab%ncd", &k);
		r(" pn=%d s=%s", k, b);
		return;
	}
	default: { /* fdopen append */
		int fd = open("ap", O_WRONLY | O_CREAT | O_TRUNC, 0644);

		(void)!write(fd, "abc", 3);
		f = fdopen(fd, "a");
		r("tell0=%ld", ftell(f));
		fputs("de", f);
		fflush(f);
		r(" tell1=%ld", ftell(f));
		fclose(f);
		f = fopen("ap", "r");
		n = fread(out, 1, sizeof out - 1, f);
		out[n] = 0;
		r(" content=%s", out);
		fclose(f);
		return;
	}
	}
}

/* ---------------- string 5 ---------------- */

static void
x239_string5(int i)
{
	char b[64], t[64];
	char *p, *q;
	const char *s;
	int rc;

	switch (i) {
	case 0: /* strnstr */
		s = "abcabc";
		r("first=%td later=%td empty=%td none=%d",
		    strnstr(s, "ab", 6) - s, strnstr(s, "bc", 6) - s,
		    strnstr(s, "", 6) - s, strnstr(s, "zz", 6) == NULL);
		return;
	case 1: /* strsignal */
		r("int=%s kill=%s zero=%s unk=%s",
		    esc(strsignal(SIGINT)), esc(strsignal(SIGKILL)),
		    esc(strsignal(0)), esc(strsignal(999)));
		return;
	case 2: /* strerror_r */
		errno = 0;
		rc = strerror_r(ENOENT, b, sizeof b);
		r("rc=%d s=%s errno=%d", rc, esc(b), errno);
		errno = 0;
		rc = strerror_r(9999, b, sizeof b);
		r(" rc=%d s=%s errno=%d", rc, esc(b), errno);
		return;
	case 3: { /* strsep */
		int n = 0;

		strcpy(t, ",,a,,b,");
		p = t;
		while ((q = strsep(&p, ",")) != NULL) {
			r("%s[%s]", n ? " " : "", q);
			n++;
		}
		r(" n=%d rest=%d", n, p == NULL);
		return;
	}
	case 4: /* strlcpy / strlcat */
		memset(b, 0, sizeof b);
		rc = (int)strlcpy(b, "abcdef", 4);
		r("lcpy=%d s=%s", rc, b);
		rc = (int)strlcat(b, "ghij", 8);
		r(" lcat=%d s=%s full=%zu", rc, b, strlcat(b, "zz", 4));
		return;
	case 5: /* index / rindex */
		s = "banana";
		r("i=%td ri=%td ni=%d nri=%d",
		    index(s, 'a') - s, rindex(s, 'a') - s,
		    index(s, 'z') == NULL, rindex(s, 'z') == NULL);
		return;
	case 6: /* basename / dirname */
		strcpy(t, "/usr/local/");
		r("b=%s", basename(t));
		strcpy(t, "/usr/local/");
		r(" d=%s", dirname(t));
		strcpy(t, "a/b");
		r(" b=%s", basename(t));
		strcpy(t, "a/b");
		r(" d=%s", dirname(t));
		return;
	case 7: /* strtok */
		strcpy(t, "  a b ");
		p = strtok(t, " ");
		q = strtok(NULL, " ");
		r("a=%s b=%s c=%d", p ? p : "(null)", q ? q : "(null)",
		    strtok(NULL, " ") == NULL);
		return;
	case 8: /* strpbrk */
		r("found=%td none=%d empty=%d",
		    strpbrk("hello", "lo") - "hello",
		    strpbrk("hello", "z") == NULL,
		    strpbrk("hello", "") == NULL);
		return;
	case 9: /* memcmp sign, unsigned bytes */
		rc = memcmp("\xff", "\x01", 1);
		r("hi=%d lo=%d zero=%d", rc > 0, memcmp("a", "b", 1) < 0,
		    memcmp("abc", "abc", 3));
		return;
	case 10: /* strcoll / strxfrm */
		r("gt=%d lt=%d", strcoll("b", "a") > 0,
		    strcoll("a", "b") < 0);
		r(" xf=%zu", strxfrm(b, "hello world", 4));
		r(" xfs=%s", b);
		return;
	case 11: { /* strdup / strndup */
		char *d = strdup("");

		r("e=%zu", d ? strlen(d) : (size_t)-1);
		free(d);
		d = strndup("abcdef", 3);
		r(" n=%s", d ? d : "(null)");
		free(d);
		d = strndup("ab", 10);
		r(" l=%zu", d ? strlen(d) : (size_t)-1);
		free(d);
		return;
	}
	default: { /* strtok_r delim change */
		char *save = NULL;

		strcpy(t, "a,b;c");
		p = strtok_r(t, ",", &save);
		q = strtok_r(NULL, ";", &save);
		r("a=%s b=%s c=%s", p ? p : "(null)", q ? q : "(null)",
		    strtok_r(NULL, ",", &save) ? "?" : "(null)");
		return;
	}
	}
}

/* ---------------- wide chars 6 ---------------- */

static void
x239_wchar6(int i)
{
	wchar_t w[16], wb[16];
	mbstate_t st;
	char b[64];
	size_t n;
	int rc;

	memset(&st, 0, sizeof st);
	memset(w, 0, sizeof w);
	switch (i) {
	case 0:
		errno = 0;
		n = mbstowcs(w, "a\xff", 8);
		r("n=%zd errno=%d w0=%x", (ssize_t)n, errno,
		    (unsigned)w[0]);
		return;
	case 1:
		n = mbstowcs(w, "abc", 2);
		r("n=%zd w0=%lc w1=%lc w2=%x", (ssize_t)n, w[0], w[1],
		    (unsigned)w[2]);
		return;
	case 2: {
		wchar_t wi[3];

		wi[0] = 0x100;
		wi[1] = 0;
		errno = 0;
		n = wcstombs(b, wi, sizeof b);
		r("n=%zd errno=%d", (ssize_t)n, errno);
		return;
	}
	case 3: {
		wchar_t wp[4];

		wp[0] = L'a'; wp[1] = L'b'; wp[2] = L'c'; wp[3] = 0;
		n = wcstombs(b, wp, 2);
		r("n=%zd b=%s", (ssize_t)n, escb(b, n));
		return;
	}
	case 4:
		rc = wctomb(b, L'A');
		r("a=%d c=%c", rc, b[0]);
		errno = 0;
		rc = wctomb(b, 0x100);
		r(" inv=%d errno=%d", rc, errno);
		return;
	case 5:
		rc = wcrtomb(b, L'A', &st);
		r("a=%d c=%c", rc, b[0]);
		rc = wcrtomb(b, 0, &st);
		r(" z=%d c=%d", rc, b[0]);
		return;
	case 6: {
		struct tm tm;
		wchar_t big[128];

		memset(&tm, 0, sizeof tm);
		tm.tm_year = 120; tm.tm_mon = 1; tm.tm_mday = 29;
		tm.tm_hour = 13; tm.tm_min = 5; tm.tm_sec = 9;
		tm.tm_wday = 6; tm.tm_yday = 59;
		memset(wb, 0, sizeof wb);
		n = wcsftime(wb, sizeof wb / sizeof wb[0], L"%c", &tm);
		r("small c=%zu", n);
		memset(big, 0, sizeof big);
		n = wcsftime(big, sizeof big / sizeof big[0], L"%c", &tm);
		r(" big=%zu %ls", n, big);
		memset(big, 0, sizeof big);
		n = wcsftime(big, sizeof big / sizeof big[0], L"%x|%X|%p", &tm);
		r(" x=%zu %ls", n, big);
		return;
	}
	case 7:
		r("gt=%d lt=%d", wcscoll(L"b", L"a") > 0,
		    wcscoll(L"a", L"B") < 0);
		n = wcsxfrm(wb, L"hello world", 4);
		r(" xf=%zu w=%ls", n, wb);
		return;
	case 8: {
		wchar_t s[] = L"a,b,,c";
		wchar_t *save = NULL, *tok;
		int m = 0;

		for (tok = wcstok(s, L",", &save); tok != NULL;
		    tok = wcstok(NULL, L",", &save)) {
			r("%s%ls", m ? "|" : "", tok);
			m++;
		}
		r(" n=%d", m);
		return;
	}
	case 9: {
		const wchar_t *s = L"hello";

		r("f=%td e=%td none=%d pbrk=%td np=%d",
		    wcsstr(s, L"ll") - s, wcsstr(s, L"") - s,
		    wcsstr(s, L"z") == NULL, wcspbrk(s, L"lo") - s,
		    wcspbrk(s, L"z") == NULL);
		return;
	}
	case 10:
		memset(wb, 0, sizeof wb);
		rc = swprintf(wb, 4, L"abcdef");
		r("trunc=%d w=%ls", rc, wb);
		rc = swprintf(wb, 16, L"%d-%ls", 42, L"xy");
		r(" full=%d w=%ls", rc, wb);
		return;
	case 11:
		wprintf(L"W[%ls][%5ls][%.2ls]", L"abc", L"xy", L"wxyz");
		fflush(stdout);
		r(" done");
		return;
	default:
		n = mbrlen("\xc3\xa9", 2, &st);
		r("a=%zd", (ssize_t)n);
		n = mbrlen("\xc3", 1, &st);
		r(" b=%zd", (ssize_t)n);
		n = mbrlen("\xa9", 1, &st);
		r(" c=%zd", (ssize_t)n);
		return;
	}
}

/* ---------------- locale 12 ---------------- */

static void
x239_locale12(int i)
{
	struct lconv *lc;
	locale_t loc, dup, prev;
	char b[64];

	switch (i) {
	case 0:
		loc = newlocale(0, "C", NULL);
		r("null=%d", loc == NULL);
		if (loc)
			freelocale(loc);
		return;
	case 1:
		loc = newlocale(LC_COLLATE_MASK, "C", NULL);
		if (!loc) {
			r("newlocale=NULL");
			return;
		}
		prev = uselocale(loc);
		r("prev_global=%d gt=%d", prev == LC_GLOBAL_LOCALE,
		    strcoll("b", "a") > 0);
		uselocale(LC_GLOBAL_LOCALE);
		freelocale(loc);
		return;
	case 2: {
		locale_t cur = uselocale(NULL);

		r("global=%d", cur == LC_GLOBAL_LOCALE);
		loc = newlocale(LC_ALL_MASK, "C", NULL);
		prev = uselocale(loc);
		cur = uselocale(NULL);
		r(" prev_global=%d cur_is_loc=%d", prev == LC_GLOBAL_LOCALE,
		    cur == loc);
		uselocale(prev);
		freelocale(loc);
		return;
	}
	case 3:
		lc = localeconv();
		r("fd=%d ifd=%d pcs=%d ncs=%d pss=%d nss=%d psn=%d nsn=%d",
		    lc->frac_digits, lc->int_frac_digits, lc->p_cs_precedes,
		    lc->n_cs_precedes, lc->p_sep_by_space,
		    lc->n_sep_by_space, lc->p_sign_posn, lc->n_sign_posn);
		return;
	case 4:
		r("dt=%s d=%s t=%s taf=%s am=%s pm=%s",
		    esc(nl_langinfo(D_T_FMT)), esc(nl_langinfo(D_FMT)),
		    esc(nl_langinfo(T_FMT)), esc(nl_langinfo(T_FMT_AMPM)),
		    esc(nl_langinfo(AM_STR)), esc(nl_langinfo(PM_STR)));
		return;
	case 5:
		r("codeset=%s mb=%d", esc(nl_langinfo(CODESET)),
		    (int)MB_CUR_MAX);
		return;
	case 6:
		r("mblen=%d zero=%d reset=%d", mblen("A", 1), mblen("", 0),
		    mbtowc(NULL, NULL, 0));
		r(" wctomb=%d", wctomb(NULL, 0));
		return;
	case 7: {
		const char *s = setlocale(LC_NUMERIC, NULL);
		const char *a = setlocale(LC_ALL, NULL);

		r("num=%s all=%s", s ? s : "(null)", a ? a : "(null)");
		return;
	}
	case 8:
		dup = duplocale(LC_GLOBAL_LOCALE);
		r("dup=%d", dup != NULL);
		if (dup)
			freelocale(dup);
		return;
	case 9:
		snprintf(b, sizeof b, "%'d", 1234567);
		r("grouped=%s", b);
		return;
	default:
		errno = 0;
		loc = newlocale(LC_ALL_MASK, "no-such-locale-c239", NULL);
		r("bad=%d errno=%d", loc == NULL, errno);
		if (loc)
			freelocale(loc);
		loc = newlocale(LC_ALL_MASK, "", NULL);
		r(" env=%d", loc != NULL);
		if (loc)
			freelocale(loc);
		return;
	}
}

/* ---------------- glob 11 ---------------- */

static int x239_gerr_n;
static int x239_gerr_errno;

static int
x239_gerr(const char *path, int e)
{
	(void)path;
	x239_gerr_n++;
	x239_gerr_errno = e;
	return 0;
}

static void
x239_glob_setup(void)
{
	touch("a.txt");
	touch("b.txt");
	touch("1.txt");
	touch(".hidden");
	touch("star*");
	touch("starX");
	mkdir("dir1", 0755);
	mkdir("dir2", 0755);
	mkdir("sub", 0755);
	touch("sub/inner.txt");
	mkdir("noperm", 0755);
	touch("noperm/file");
	chmod("noperm", 0);
}

static void
x239_glob_print(glob_t *g)
{
	size_t j;
	int m = (int)g->gl_pathc;
	char rows[32][128];

	for (j = 0; j < g->gl_pathc && j < 32; j++)
		snprintf(rows[j], sizeof rows[j], "%s", g->gl_pathv[j]);
	qsort(rows, (size_t)m, sizeof rows[0], x239_cmprow);
	r("n=%d", m);
	for (j = 0; j < (size_t)m; j++)
		r(" %s", rel(rows[j]));
}

static void
x239_glob11(int i)
{
	glob_t g;
	int rc;

	if (!mkcase())
		return;
	x239_glob_setup();
	memset(&g, 0, sizeof g);
	switch (i) {
	case 0:
		rc = glob("zz*", GLOB_NOCHECK, NULL, &g);
		r("rc=%d ", rc);
		x239_glob_print(&g);
		break;
	case 1:
		rc = glob("*", GLOB_MARK, NULL, &g);
		r("rc=%d ", rc);
		x239_glob_print(&g);
		break;
	case 2:
		rc = glob("zz", GLOB_NOMAGIC, NULL, &g);
		r("plain rc=%d", rc);
		x239_glob_print(&g);
		globfree(&g);
		memset(&g, 0, sizeof g);
		rc = glob("z*", GLOB_NOMAGIC, NULL, &g);
		r(" magic rc=%d nomatch=%d", rc, rc == GLOB_NOMATCH);
		break;
	case 3:
		rc = glob("star\\*", 0, NULL, &g);
		r("esc rc=%d ", rc);
		x239_glob_print(&g);
		globfree(&g);
		memset(&g, 0, sizeof g);
		rc = glob("star\\*", GLOB_NOESCAPE, NULL, &g);
		r(" noesc rc=%d ", rc);
		x239_glob_print(&g);
		break;
	case 4:
		rc = glob("*", GLOB_NOSORT, NULL, &g);
		r("rc=%d ", rc);
		x239_glob_print(&g);
		break;
	case 5:
		rc = glob("a*", 0, NULL, &g);
		r("a rc=%d ", rc);
		rc = glob("b*", GLOB_APPEND, NULL, &g);
		r(" ab rc=%d ", rc);
		x239_glob_print(&g);
		break;
	case 6:
		g.gl_offs = 2;
		rc = glob("a*", GLOB_DOOFFS, NULL, &g);
		r("rc=%d offs=%zu p0null=%d p2=%s", rc, g.gl_offs,
		    g.gl_pathv[0] == NULL,
		    g.gl_pathv[2] ? rel(g.gl_pathv[2]) : "(null)");
		globfree(&g);
		return;
	case 7:
		x239_gerr_n = 0;
		x239_gerr_errno = 0;
		rc = glob("nosuch239/*", GLOB_ERR, x239_gerr, &g);
		r("rc=%d n=%d errno=%d ", rc, x239_gerr_n,
		    x239_gerr_errno);
		x239_glob_print(&g);
		break;
	case 8:
		rc = glob("{a,b}.txt", GLOB_BRACE, NULL, &g);
		r("rc=%d ", rc);
		x239_glob_print(&g);
		globfree(&g);
		memset(&g, 0, sizeof g);
		rc = glob("{a,{b}}.txt", GLOB_BRACE, NULL, &g);
		r(" nest rc=%d ", rc);
		x239_glob_print(&g);
		break;
	case 9:
		rc = glob("[[:digit:]]*.txt", 0, NULL, &g);
		r("rc=%d ", rc);
		x239_glob_print(&g);
		break;
	case 10:
		errno = 0;
		rc = glob("zzz*", 0, NULL, &g);
		r("rc=%d nomatch=%d n=%zu errno=%d", rc,
		    rc == GLOB_NOMATCH, g.gl_pathc, errno);
		break;
	case 12:
		if (geteuid() == 0) {
			r("SKIP euid=0");
			return;
		}
		x239_gerr_n = 0;
		x239_gerr_errno = 0;
		rc = glob("noperm/*", GLOB_ERR, x239_gerr, &g);
		r("rc=%d n=%d errno=%d ", rc, x239_gerr_n,
		    x239_gerr_errno);
		x239_glob_print(&g);
		break;
	default:
		rc = glob("~/x", GLOB_TILDE, NULL, &g);
		r("tilde rc=%d ", rc);
		x239_glob_print(&g);
		globfree(&g);
		memset(&g, 0, sizeof g);
		rc = glob("~", GLOB_TILDE, NULL, &g);
		r(" home rc=%d ", rc);
		x239_glob_print(&g);
		break;
	}
	globfree(&g);
	chmod("noperm", 0755);
}

/* ---------------- time 5 ---------------- */

static const char *
x239_ftime(const char *fmt, const struct tm *tm)
{
	static char bufs[4][64];
	static int slot;
	char *o = bufs[slot = (slot + 1) & 3];

	if (strftime(o, 64, fmt, tm) == 0)
		o[0] = 0;
	return o;
}

static void
x239_time5(int i)
{
	struct tm tm, out;
	time_t t;
	char b[64];
	size_t n;

	switch (i) {
	case 0:
		t = 1609459200; /* 2021-01-01 */
		gmtime_r(&t, &tm);
		n = strftime(b, sizeof b, "%G-%V-%g", &tm);
		r("n=%zu s=%s", n, b);
		return;
	case 1:
		t = 1609459200;
		gmtime_r(&t, &tm);
		r("U=%s W=%s j=%s u=%s w=%s", x239_ftime("%U", &tm),
		    x239_ftime("%W", &tm), x239_ftime("%j", &tm),
		    x239_ftime("%u", &tm), x239_ftime("%w", &tm));
		return;
	case 2:
		t = 0;
		gmtime_r(&t, &tm);
		r("t0=%s", strftime(b, sizeof b, "%s", &tm) ? b : "(0)");
		t = -1;
		gmtime_r(&t, &tm);
		r(" tm1=%s", strftime(b, sizeof b, "%s", &tm) ? b : "(0)");
		return;
	case 3:
		t = 0;
		gmtime_r(&t, &tm);
		n = strftime(b, sizeof b, "%z|%Z|%e|%k|%l|%P|%+", &tm);
		r("n=%zu s=%s", n, esc(b));
		return;
	case 4: {
		char *ep;

		memset(&tm, 0, sizeof tm);
		ep = strptime("2020-W53-5", "%G-W%V-%u", &tm);
		r("ok=%d y=%d mon=%d mday=%d wday=%d yday=%d", ep != NULL,
		    tm.tm_year,
		    tm.tm_mon, tm.tm_mday, tm.tm_wday, tm.tm_yday);
		return;
	}
	case 5:
		memset(&tm, 0, sizeof tm);
		tm.tm_year = 120;
		tm.tm_mon = -1;
		tm.tm_mday = 0;
		tm.tm_hour = -1;
		tm.tm_isdst = -1;
		t = mktime(&tm);
		r("t=%lld y=%d mon=%d mday=%d h=%d", (long long)t,
		    tm.tm_year, tm.tm_mon, tm.tm_mday, tm.tm_hour);
		return;
	case 6:
		memset(&tm, 0, sizeof tm);
		tm.tm_year = 69;
		tm.tm_mon = 11;
		tm.tm_mday = 31;
		tm.tm_hour = 23;
		tm.tm_min = 59;
		tm.tm_sec = 59;
		r("pre=%lld", (long long)timegm(&tm));
		memset(&tm, 0, sizeof tm);
		tm.tm_year = 140;
		tm.tm_mon = 0;
		tm.tm_mday = 1;
		r(" y2040=%lld", (long long)timegm(&tm));
		return;
	case 7:
		t = -1;
		ctime_r(&t, b);
		r("c=%s", esc(b));
		memset(&tm, 0, sizeof tm);
		tm.tm_wday = 7;
		tm.tm_yday = 400;
		tm.tm_year = 120;
		tm.tm_mon = 0;
		tm.tm_mday = 1;
		asctime_r(&tm, b);
		r(" a=%s", esc(b));
		return;
	case 8: {
		time_t t2;

		memset(&tm, 0, sizeof tm);
		tm.tm_year = 100;
		tm.tm_mon = 1;
		tm.tm_mday = 29;
		tm.tm_hour = 12;
		tm.tm_min = 0;
		tm.tm_sec = 0;
		t2 = timegm(&tm);
		gmtime_r(&t2, &out);
		r("t=%lld %d-%d-%d %d:%d", (long long)t2, out.tm_year,
		    out.tm_mon, out.tm_mday, out.tm_hour, out.tm_min);
		return;
	}
	case 9:
		r("neg=%.0f pos=%.0f", difftime(40, 100), difftime(100, 40));
		return;
	case 10: {
		struct timespec a, c;

		r("rc=%d", clock_gettime(CLOCK_MONOTONIC, &a));
		(void)clock_gettime(CLOCK_MONOTONIC, &c);
		r(" ns_ok=%d pos=%d nondec=%d", a.tv_nsec >= 0 &&
		    a.tv_nsec < 1000000000L, a.tv_sec > 0,
		    c.tv_sec > a.tv_sec ||
		    (c.tv_sec == a.tv_sec && c.tv_nsec >= a.tv_nsec));
		return;
	}
	default: {
		int rc;

		t = 0;
		gmtime_r(&t, &tm);
		memset(b, 'Q', sizeof b);
		rc = (int)strftime(b, 0, "%Y", &tm);
		r("n0=%d untouched=%d", rc, b[0] == 'Q');
		n = strftime(b, sizeof b, "%C %y %m %d %H %M %S", &tm);
		r(" full=%zu s=%s", n, b);
		return;
	}
	}
}

/* ---------------- scanf 6 ---------------- */

static void
x239_scanf6(int i)
{
	char s[64], s2[64], c[8];
	int d = -1, d2 = -1, n = -1, rc;
	FILE *f;

	switch (i) {
	case 0:
		rc = sscanf("12 abc", "%d %s%n", &d, s, &n);
		r("rc=%d d=%d s=%s n=%d", rc, d, s, n);
		return;
	case 1:
		rc = sscanf("abc", "%*s");
		r("rc=%d", rc);
		return;
	case 2:
		rc = sscanf("123456", "%3d", &d);
		r("rc=%d d=%d", rc, d);
		return;
	case 3:
		memset(c, 0, sizeof c);
		rc = sscanf("abcdef", "%3c", c);
		r("rc=%d c=%s", rc, escb(c, 3));
		return;
	case 4:
		memset(s, 0, sizeof s);
		rc = sscanf("abc123", "%[a-z]%d", s, &d);
		r("rc=%d s=%s d=%d", rc, s, d);
		return;
	case 5:
		memset(s, 0, sizeof s);
		memset(s2, 0, sizeof s2);
		rc = sscanf("a,b", "%[^,],%s", s, s2);
		r("rc=%d s=%s s2=%s", rc, s, s2);
		return;
	case 6:
		rc = sscanf("", "%d", &d);
		r("rc=%d d=%d", rc, d);
		return;
	default:
		f = fmemopen((void *)"10 20", 5, "r");
		rc = fscanf(f, "%d %d", &d, &d2);
		r("rc=%d d=%d d2=%d", rc, d, d2);
		fclose(f);
		return;
	}
}

/* ---------------- registration ---------------- */

static void
c239_register(void)
{
	int i;

	c236_register();
	for (i = 0; i < 12; i++)
		addf("ndbm", i, x239_ndbm);
	for (i = 0; i < 13; i++)
		addf("stdio12", i, x239_stdio12);
	for (i = 0; i < 13; i++)
		addf("string5", i, x239_string5);
	for (i = 0; i < 13; i++)
		addf("wchar6", i, x239_wchar6);
	for (i = 0; i < 11; i++)
		addf("locale12", i, x239_locale12);
	for (i = 0; i < 13; i++)
		addf("glob11", i, x239_glob11);
	for (i = 0; i < 12; i++)
		addf("time5", i, x239_time5);
	for (i = 0; i < 8; i++)
		addf("scanf6", i, x239_scanf6);
}

/* ---------------- main ---------------- */

int
main(int argc, char **argv)
{
	int i, check = argc >= 3 && strcmp(argv[1], "--check") == 0;
	int n = 0, matched = 0, diffs = 0, skipped = 0;

	if (argc >= 2 && strcmp(argv[1], "--spawn-child") == 0) {
		char c = 'x';
		ssize_t k = write(1, &c, 1);

		_exit(k < 0 && errno == EBADF ? 3 : k < 0 ? 4 : 0);
	}
	if (argc >= 2 && strcmp(argv[1], "--cwd-base") == 0) {
		char cwd[PATH_MAX];
		const char *base = cwd;
		const char *q;

		if (getcwd(cwd, sizeof cwd)) {
			for (q = cwd; *q; q++)
				if (*q == '/')
					base = q + 1;
			(void)!write(1, base, strlen(base));
			(void)!write(1, "\n", 1);
		}
		_exit(0);
	}
	self_path = argv[0];
	setlocale(LC_ALL, "C");
	unsetenv("LANG");
	unsetenv("LC_ALL");
	setenv("TZ", "UTC0", 1);
	tzset();
	setenv("HOME", "/c183home", 1);
	{ struct passwd *pw; struct group *gr;
	  setpwent(); pw = getpwent(); (void)pw; endpwent();
	  setgrent(); gr = getgrent(); (void)gr; endgrent(); }
	snprintf(c183_wd, sizeof(c183_wd), "/tmp/c183.XXXXXX");
	if (!mkdtemp(c183_wd)) {
		fprintf(stderr, "C239: cannot create work dir\n");
		return 2;
	}
	c239_register();

	if (!check) {
		const char *only = getenv("C239_ONLY");

		for (i = 0; i < c183_ncases; i++) {
			char out[MAXRES];

			if (only && !strstr(c183_cases[i].name, only))
				continue;
			run_case(&c183_cases[i], out, sizeof out);
			printf("c239.%s=%s\n", c183_cases[i].name, out);
		}
		rmrf(c183_wd);
		return 0;
	}
	{
		FILE *f = fopen(argv[2], "r");
		char line[8192];

		if (!f) {
			fprintf(stderr, "C239: cannot open golden %s\n", argv[2]);
			rmrf(c183_wd);
			return 2;
		}
		while (fgets(line, sizeof line, f)) {
			char *eq = strchr(line, '=');
			const char *host;
			char out[MAXRES];
			int j, found = 0;

			line[strcspn(line, "\r\n")] = 0;
			if (line[0] == '#' || !eq)
				continue;
			*eq = 0;
			host = eq + 1;
			n++;
			for (j = 0; j < c183_ncases; j++) {
				char key[128];

				snprintf(key, sizeof key, "c239.%s",
				    c183_cases[j].name);
				if (strcmp(key, line) != 0)
					continue;
				found = 1;
				if (strncmp(host, "CRASH", 5) == 0) {
					skipped++;
					break;
				}
				run_case(&c183_cases[j], out, sizeof out);
				if (strncmp(out, "SKIP", 4) == 0) {
					skipped++;
					printf("C239-SKIP %s host=%s guest=%s\n",
					    c183_cases[j].name, host, out);
				} else if (strcmp(out, host) == 0)
					matched++;
				else {
					diffs++;
					printf("C239-DIFF %s host=%s guest=%s\n",
					    c183_cases[j].name, host, out);
				}
				break;
			}
			if (!found) {
				diffs++;
				printf("C239-DIFF %s host=%s guest=(missing)\n",
				    line, host);
			}
		}
		fclose(f);
	}
	n -= skipped;
	printf("C239-CHECK %s n=%d matched=%d diffs=%d skipped=%d\n",
	    diffs == 0 ? "PASS" : "FAIL", n, matched, diffs, skipped);
	rmrf(c183_wd);
	return diffs == 0 ? 0 : 1;
}
