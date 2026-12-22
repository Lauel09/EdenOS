/* SPDX-License-Identifier: MPL-2.0 */
/*
 * C230 extension 2: more fresh libsystem_c/asl corners and the family
 * registration for C230-survey.c.  Each family index is pinned by the
 * host golden; every value printed must be identical on the host Mac
 * and in the guest.
 */

/* ---------------- strftime 8 ---------------- */

static void
x230_sftime8(int i)
{
	struct tm tm;
	char buf[128];
	size_t n;

	memset(&tm, 0, sizeof tm);
	tm.tm_year = 120; tm.tm_mon = 1; tm.tm_mday = 29;
	tm.tm_hour = 13; tm.tm_min = 5; tm.tm_sec = 9;
	tm.tm_wday = 6; tm.tm_yday = 59; tm.tm_isdst = 0;
	tm.tm_gmtoff = 0;
	tm.tm_zone = "UTC";
	switch (i) {
	case 0: n = strftime(buf, sizeof buf, "%Y-%m-%d %H:%M:%S", &tm); break;
	case 1: n = strftime(buf, sizeof buf, "%s", &tm); break;
	case 2: n = strftime(buf, sizeof buf, "%z|%Z", &tm); break;
	case 3: n = strftime(buf, sizeof buf, "%G-%V-%u", &tm); break;
	case 4: n = strftime(buf, sizeof buf, "%C|%y|%e|%k|%l", &tm); break;
	case 5: n = strftime(buf, sizeof buf, "%P|%p|%r|%T", &tm); break;
	case 6: n = strftime(buf, sizeof buf, "%n|%t", &tm); break;
	case 7: n = strftime(buf, sizeof buf, "%F|%R", &tm); break;
	case 8: n = strftime(buf, 4, "%Y-%m-%d", &tm); break;
	case 9: n = strftime(buf, sizeof buf, "%Q", &tm); break;
	default: r("nocase"); return;
	}
	r("n=%zu s=%s", n, escb(buf, n));
}

/* ---------------- passwd/group 7 (predicates only: host DS differs) ---------------- */

static void
x230_pwdgrp7(int i)
{
	struct passwd *pw;
	struct group *gr;
	char buf[1024];
	int groups[32], ng, k;
	struct passwd pwr;
	struct passwd *res;

	switch (i) {
	case 0:
		pw = getpwuid(getuid());
		r("nn=%d uid=%d dir=%d", pw != NULL, pw && pw->pw_uid == getuid(),
		    pw && pw->pw_dir && pw->pw_dir[0]);
		return;
	case 1:
		gr = getgrgid(getgid());
		r("nn=%d gid=%d name=%d", gr != NULL, gr && gr->gr_gid == getgid(),
		    gr && gr->gr_name && gr->gr_name[0]);
		return;
	case 2:
		pw = getpwnam("root");
		r("nn=%d uid0=%d name=%d", pw != NULL, pw && pw->pw_uid == 0,
		    pw && pw->pw_name && strcmp(pw->pw_name, "root") == 0);
		return;
	case 3:
		gr = getgrgid(0);
		r("nn=%d gid0=%d", gr != NULL, gr && gr->gr_gid == 0);
		return;
	case 4:
		setpwent();
		pw = getpwent();
		r("first=%d", pw != NULL);
		endpwent();
		return;
	case 5:
		k = 0;
		setpwent();
		while (k < 5 && (pw = getpwent()) != NULL) {
			if (pw->pw_name && pw->pw_name[0])
				k++;
		}
		endpwent();
		r("has_entries=%d count_le5=%d", k > 0, k <= 5);
		return;
	case 6:
		memset(&pwr, 0, sizeof pwr);
		memset(buf, 0, sizeof buf);
		res = NULL;
		k = getpwnam_r("root", &pwr, buf, sizeof buf, &res);
		r("ret=%d res=%d uid0=%d", k, res != NULL, res && res->pw_uid == 0);
		return;
	case 7:
		ng = getgroups(0, NULL);
		k = (ng >= 0 && ng <= 32) ? getgroups(ng, groups) : -1;
		r("ng_nonneg=%d second=%d", ng >= 0, k == ng);
		return;
	case 8:
		memset(groups, 0, sizeof groups);
		ng = 32;
		k = getgrouplist("root", 0, groups, &ng);
		r("ret_nonneg=%d ng_pos=%d has0=%d", k >= 0, ng > 0,
		    ng > 0 && groups[0] == 0);
		return;
	case 9:
		r("pw_null=%d gr_null=%d", getpwnam("no-such-user-c230") == NULL,
		    getgrnam("no-such-group-c230") == NULL);
		return;
	case 10: {
		int has = 0, j;

		pw = getpwuid(getuid());
		ng = getgroups(32, groups);
		if (pw && ng > 0)
			for (j = 0; j < ng; j++)
				if (groups[j] == (int)pw->pw_gid)
					has = 1;
		r("primary_in_groups=%d", has);
		return;
	}
	default: r("nocase"); return;
	}
}

/* ---------------- environment 4 ---------------- */

static int
x230_envhas(const char *s)
{
	char **e;
	size_t n = strlen(s);

	for (e = environ; e && *e; e++)
		if (strncmp(*e, s, n) == 0 && ((*e)[n] == 0 || (*e)[n] == '='))
			return 1;
	return 0;
}

static void
x230_env4(int i)
{
	const char *v;
	int rc;

	switch (i) {
	case 0:
		rc = setenv("X230A", "one", 1);
		v = getenv("X230A");
		r("rc=%d v=%s", rc, esc(v));
		return;
	case 1:
		setenv("X230B", "first", 1);
		rc = setenv("X230B", "second", 0);
		r("rc=%d v=%s", rc, esc(getenv("X230B")));
		return;
	case 2:
		setenv("X230C", "first", 1);
		rc = setenv("X230C", "second", 1);
		r("rc=%d v=%s", rc, esc(getenv("X230C")));
		return;
	case 3:
		setenv("X230D", "x", 1);
		rc = unsetenv("X230D");
		r("rc=%d gone=%d", rc, getenv("X230D") == NULL);
		return;
	case 4:
		rc = unsetenv("X230_NO_SUCH");
		r("rc=%d", rc);
		return;
	case 5:
		rc = putenv("X230E=v5");
		r("rc=%d v=%s", rc, esc(getenv("X230E")));
		return;
	case 6:
		putenv("X230F=v6");
		r("name_with_eq=%d", getenv("X230F=v6") == NULL);
		return;
	case 7:
		errno = 0;
		rc = setenv("", "x", 1);
		r("rc=%d einval=%d", rc, errno == EINVAL);
		return;
	case 8:
		errno = 0;
		rc = setenv("X230G=", "x", 1);
		r("rc=%d einval=%d", rc, errno == EINVAL);
		return;
	case 9:
		putenv("X230H=v9");
		r("in_environ=%d", x230_envhas("X230H=v9"));
		return;
	default: r("nocase"); return;
	}
}

/* ---------------- getopt_long 5 ---------------- */

static void
x230_gopt5(int i)
{
	static struct option lo[] = {
		{ "alpha", no_argument, NULL, 'a' },
		{ "alpine", no_argument, NULL, 'p' },
		{ "beta", required_argument, NULL, 'b' },
		{ "gamma", optional_argument, NULL, 'g' },
		{ NULL, 0, NULL, 0 }
	};
	char *av[8];
	int ac = 0, c, k = 0;

	av[ac++] = "prog";
	switch (i) {
	case 0: av[ac++] = "-a"; break;
	case 1: av[ac++] = "--alpha"; break;
	case 2: av[ac++] = "--alph"; break;
	case 3: av[ac++] = "--al"; break;
	case 4: av[ac++] = "-b"; break;
	case 5: av[ac++] = "--gamma=7"; break;
	case 6: av[ac++] = "--gamma"; break;
	case 7: av[ac++] = "--"; av[ac++] = "-x"; break;
	case 8: av[ac++] = "-q"; break;
	case 9: av[ac++] = "-ab2"; break;
	case 10: av[ac++] = "--beta"; av[ac++] = "2"; break;
	case 11: av[ac++] = "-g"; break;
	default: r("nocase"); return;
	}
	av[ac] = NULL;
	while ((c = getopt_long(ac, av, ":ab:g::", lo, NULL)) != -1) {
		r("%s[%d c=%d opt=%s]", k ? " " : "", k, c, esc(optarg));
		k++;
	}
	r(" end optind=%d", optind);
}

/* ---------------- sorting 9 ---------------- */

static int
x230_cmpi(const void *a, const void *b)
{
	int x = *(const int *)a, y = *(const int *)b;

	return x < y ? -1 : x > y ? 1 : 0;
}

static int
x230_cmpss(const void *a, const void *b)
{
	return strcmp(*(char *const *)a, *(char *const *)b);
}

static int
x230_cmpi_rev(const void *a, const void *b)
{
	return -x230_cmpi(a, b);
}

static int
x230_cmpr(void *thunk, const void *a, const void *b)
{
	int m = *(int *)thunk;

	return m * x230_cmpi(a, b);
}

static const char *
x230_joini(const int *v, int n)
{
	static char b[512];
	int j, o = 0;

	for (j = 0; j < n && o < 480; j++)
		o += snprintf(b + o, sizeof b - o, "%s%d", j ? "," : "", v[j]);
	b[o] = 0;
	return b;
}

struct x230_st { int k; char tag; };

static int
x230_cmpst(const void *a, const void *b)
{
	const struct x230_st *x = a, *y = b;

	return x->k < y->k ? -1 : x->k > y->k ? 1 : 0;
}

static void
x230_sort9(int i)
{
	int v[6] = { 3, 1, 4, 1, 5, 9 };
	struct x230_st st[5] = { { 2, 'a' }, { 1, 'b' }, { 2, 'c' }, { 1, 'd' }, { 2, 'e' } };
	char *ss[4] = { "pear", "apple", "fig", "banana" };
	int m = -1, j;
	char b[64];
	int o = 0;

	switch (i) {
	case 0:
		qsort(v, 6, sizeof v[0], x230_cmpi);
		r("v=%s", x230_joini(v, 6));
		return;
	case 1:
		qsort_r(v, 6, sizeof v[0], &m, x230_cmpr);
		r("v=%s", x230_joini(v, 6));
		return;
	case 2:
		mergesort(st, 5, sizeof st[0], x230_cmpst);
		for (j = 0; j < 5; j++)
			o += snprintf(b + o, sizeof b - o, "%c", st[j].tag);
		r("tags=%s", b);
		return;
	case 3:
		heapsort(v, 6, sizeof v[0], x230_cmpi);
		r("v=%s", x230_joini(v, 6));
		return;
	case 4:
		radixsort((const unsigned char **)ss, 4, NULL, 0);
		r("s=%s %s %s %s", ss[0], ss[1], ss[2], ss[3]);
		return;
	case 5:
		sradixsort((const unsigned char **)ss, 4, NULL, 0);
		r("s=%s %s %s %s", ss[0], ss[1], ss[2], ss[3]);
		return;
	case 6:
		qsort(v, 0, sizeof v[0], x230_cmpi);
		r("ok");
		return;
	case 7:
		qsort(v, 1, sizeof v[0], x230_cmpi);
		r("v0=%d", v[0]);
		return;
	case 8:
		qsort(v, 6, sizeof v[0], x230_cmpi_rev);
		r("v=%s", x230_joini(v, 6));
		return;
	default: r("nocase"); return;
	}
}

/* ---------------- search 5 ---------------- */

static int x230_walk_pre, x230_walk_post, x230_walk_leaf, x230_walk_end;

static void
x230_walk(const void *node, VISIT which, int depth)
{
	(void)node; (void)depth;
	if (which == preorder) x230_walk_pre++;
	else if (which == postorder) x230_walk_post++;
	else if (which == leaf) x230_walk_leaf++;
	else if (which == endorder) x230_walk_end++;
}

static void
x230_search5(int i)
{
	void *root = NULL, *p;
	int k1 = 10, k2 = 20, k3 = 30, k4 = 40;
	ENTRY e, *ep;
	char *keys[8] = { "a", "b", "c", "d" };
	size_t nel = 4;

	switch (i) {
	case 0:
		tsearch(&k1, &root, x230_cmpi);
		tsearch(&k2, &root, x230_cmpi);
		tsearch(&k3, &root, x230_cmpi);
		x230_walk_pre = x230_walk_post = x230_walk_leaf = x230_walk_end = 0;
		twalk(root, x230_walk);
		r("pre=%d post=%d leaf=%d end=%d", x230_walk_pre, x230_walk_post,
		    x230_walk_leaf, x230_walk_end);
		return;
	case 1: {
		void *q;

		p = tsearch(&k1, &root, x230_cmpi);
		q = tfind(&k1, &root, x230_cmpi);
		r("ins=%d find=%d same=%d", p != NULL, q != NULL, p == q);
		return;
	}
	case 2:
		tsearch(&k1, &root, x230_cmpi);
		p = tfind(&k2, &root, x230_cmpi);
		r("null=%d", p == NULL);
		return;
	case 3:
		tsearch(&k1, &root, x230_cmpi);
		tsearch(&k2, &root, x230_cmpi);
		p = tdelete(&k1, &root, x230_cmpi);
		r("del=%d gone=%d", p != NULL, tfind(&k1, &root, x230_cmpi) == NULL);
		return;
	case 4:
		tsearch(&k1, &root, x230_cmpi);
		tsearch(&k1, &root, x230_cmpi);
		x230_walk_pre = x230_walk_leaf = 0;
		twalk(root, x230_walk);
		r("unique_leaf=%d pre=%d", x230_walk_leaf, x230_walk_pre);
		return;
	case 5:
		(void)hcreate(16);
		e.key = "hk"; e.data = &k4;
		ep = hsearch(e, ENTER);
		e.key = "hk";
		ep = hsearch(e, FIND);
		r("enter=%d find=%d v=%d", ep != NULL, ep != NULL,
		    ep ? *(int *)ep->data : -1);
		return;
	case 6:
		(void)hcreate(16);
		e.key = "missing";
		ep = hsearch(e, FIND);
		r("null=%d", ep == NULL);
		return;
	case 7: {
		char *find = "c";

		p = lfind(&find, keys, &nel, sizeof keys[0], x230_cmpss);
		r("lfind=%d", p != NULL);
		return;
	}
	case 8: {
		char *find = "zz";

		nel = 4;
		p = lsearch(&find, keys, &nel, sizeof keys[0], x230_cmpss);
		r("nel=%zu last=%s", nel, nel ? keys[nel - 1] : "-");
		return;
	}
	default: r("nocase"); return;
	}
}

/* ---------------- fts 8 (names sorted: readdir order is not pinned) ---------------- */

static const char *
x230_ftsjoin(char names[][PATH_MAX], int n)
{
	static char b[1024];
	int j, o = 0;

	qsort(names, (size_t)n, sizeof names[0], (int (*)(const void *, const void *))strcmp);
	for (j = 0; j < n && o < 900; j++)
		o += snprintf(b + o, sizeof b - o, "%s%s", j ? " " : "", names[j]);
	b[o] = 0;
	return b;
}

static void
x230_fts8(int i)
{
	char *av[2];
	FTS *t;
	FTSENT *e;
	char names[64][PATH_MAX];
	int n = 0, opts = 0, maxlev = -1, devs = 0, rc;
	int firstinfo = 0, firsterr = 0;
	dev_t first = 0;

	if (!mkcase()) { r("mkcase failed"); return; }
	mkdir("d1", 0755);
	mkdir("d1/d2", 0755);
	touch("d1/f1");
	touch("d1/d2/f2");
	touch("top");
	symlink("d1", "ln");
	av[0] = ".";
	av[1] = NULL;
	switch (i) {
	case 0: opts = FTS_PHYSICAL | FTS_NOCHDIR; break;
	case 1: opts = FTS_LOGICAL | FTS_NOCHDIR; break;
	case 2: opts = FTS_PHYSICAL | FTS_NOSTAT | FTS_NOCHDIR; break;
	case 3: opts = FTS_PHYSICAL | FTS_NOCHDIR; break;
	case 4: opts = FTS_PHYSICAL | FTS_XDEV | FTS_NOCHDIR; break;
	case 5: opts = FTS_PHYSICAL | FTS_NOCHDIR; av[0] = "no-such-dir-c230"; break;
	case 6: opts = FTS_PHYSICAL | FTS_NOCHDIR; break;
	case 7: opts = FTS_PHYSICAL; break;
	default: r("nocase"); return;
	}
	errno = 0;
	t = fts_open(av, opts, NULL);
	if (!t) {
		r("open_null errno_enoent=%d", errno == ENOENT);
		return;
	}
	while (n < 64 && (e = fts_read(t)) != NULL) {
		snprintf(names[n], PATH_MAX, "%s:%d", e->fts_name, e->fts_info);
		if (n == 0) { firstinfo = e->fts_info; firsterr = e->fts_errno; }
		if (e->fts_level > maxlev) maxlev = e->fts_level;
		if (e->fts_statp) {
			if (devs == 0) first = e->fts_statp->st_dev;
			else if (e->fts_statp->st_dev != first) devs = 1;
		}
		n++;
	}
	rc = (fts_read(t) == NULL) && (errno == 0 || errno == ENOENT);
	fts_close(t);
	if (i == 3)
		r("maxlev=%d n=%d", maxlev, n);
	else if (i == 4)
		r("xd_same=%d n=%d", devs == 0, n);
	else if (i == 5)
		r("n=%d info=%d errno=%d", n, firstinfo, firsterr);
	else if (i == 6)
		r("end=%d n=%d", rc, n);
	else
		r("n=%d %s", n, x230_ftsjoin(names, n));
}

/* ---------------- string breadth 4 ---------------- */

static void
x230_str4(int i)
{
	char d[8], s[8];
	const char *p;
	char *q, *save;

	switch (i) {
	case 0:
		memset(d, 'Q', sizeof d);
		r("ret=%zu d=%s", strlcpy(d, "abcdef", 4), esc(d));
		return;
	case 1:
		strcpy(d, "ab");
		r("ret=%zu d=%s", strlcat(d, "cdef", 5), esc(d));
		return;
	case 2:
		r("n=%zu n0=%zu", strnlen("abcd", 3), strnlen("ab", 5));
		return;
	case 3:
		strcpy(d, "xxx");
		q = stpcpy(d, "ab");
		r("off=%ld d=%s", (long)(q - d), esc(d));
		return;
	case 4:
		memset(d, 'Q', sizeof d);
		q = stpncpy(d, "ab", 5);
		r("off=%ld d=%s", (long)(q - d), escb(d, 5));
		return;
	case 5:
		strcpy(d, "a,,b");
		q = strtok_r(d, ",", &save);
		r("t1=%s", esc(q));
		q = strtok_r(NULL, ",", &save);
		r(" t2=%s", esc(q));
		q = strtok_r(NULL, ",", &save);
		r(" t3=%s", esc(q));
		return;
	case 6:
		p = "abcabc";
		r("i=%ld r=%ld", (long)(index(p, 'b') - p), (long)(rindex(p, 'b') - p));
		return;
	case 7: {
		char src[8];

		memcpy(src, "abcdef", 7);
		q = memccpy(d, src, 'd', sizeof src);
		r("hit=%d off=%ld", q != NULL, q ? (long)(q - d) : -1L);
		q = memccpy(d, src, 'z', sizeof src);
		r(" miss=%d", q == NULL);
		return;
	}
	case 8:
		r("null=%d", memchr("abc", 'z', 0) == NULL);
		return;
	case 9:
		r("eq=%d ne=%d", bcmp("abc", "abc", 3), bcmp("abc", "abd", 3) != 0);
		return;
	case 10:
		r("sp=%zu csp=%zu", strspn("aabbc", "ab"), strcspn("aabbc", "c"));
		return;
	case 11:
		p = "hello";
		r("off=%ld", (long)(strpbrk(p, "lz") - p));
		return;
	case 12: {
		char x[16];
		char *cur, *tok;

		strcpy(x, "a::b");
		cur = x;
		tok = strsep(&cur, ":");
		r("t1=%s", esc(tok));
		tok = strsep(&cur, ":");
		r(" t2=%s", esc(tok));
		tok = strsep(&cur, ":");
		r(" t3=%s", esc(tok));
		return;
	}
	case 13:
		strcpy(s, "abcdef");
		memmove(s + 1, s, 4);
		r("s=%s", esc(s));
		return;
	default: r("nocase"); return;
	}
}

/* ---------------- wide strings 4 ---------------- */

static void
x230_wcs4(int i)
{
	wchar_t w[8], v[8];
	const wchar_t *p;
	wchar_t *q;
	wchar_t *save;

	switch (i) {
	case 0:
		q = wcsdup(L"ab");
		r("dup=%d eq=%d", q != NULL, q && wcscmp(q, L"ab") == 0);
		free(q);
		return;
	case 1:
		q = wmemchr(L"abc", L'b', 3);
		r("hit=%d off=%ld", q != NULL, q ? (long)(q - L"abc") : -1L);
		return;
	case 2:
		r("eq=%d lt=%d", wmemcmp(L"ab", L"ab", 2), wmemcmp(L"ab", L"ac", 2) < 0);
		return;
	case 3:
		memset(w, 0, sizeof w);
		wmemcpy(w, L"xy", 2);
		r("w=%ls", w);
		return;
	case 4:
		wcscpy(w, L"abcdef");
		wmemmove(w + 1, w, 4);
		r("w=%ls", w);
		return;
	case 5:
		memset(w, 0, sizeof w);
		wmemset(w, L'z', 3);
		r("w=%ls", w);
		return;
	case 6:
		p = wcsstr(L"abcabc", L"ca");
		r("off=%ld", p ? (long)(p - L"abcabc") : -1L);
		return;
	case 7:
		wcscpy(w, L"a,b");
		save = NULL;
		q = wcstok(w, L",", &save);
		r("t1=%ls", q);
		q = wcstok(NULL, L",", &save);
		r(" t2=%ls", q);
		return;
	case 8:
		memset(v, 0, sizeof v);
		wcscpy(v, L"ab");
		r("width_ab=%d width_high=%d", wcswidth(v, 2), wcwidth(0x00e9));
		return;
	case 9:
		r("alpha=%d digit=%d punct=%d", iswalpha(L'a') != 0,
		    iswdigit(L'5') != 0, iswpunct(L',') != 0);
		r(" up=%lc low=%lc", (wint_t)towupper(L'a'), (wint_t)towlower(L'Z'));
		return;
	default: r("nocase"); return;
	}
}

/* ---------------- vis 4 ---------------- */

static void
x230_vis4(int i)
{
	char dst[64];
	const char *src;
	int flags = 0, n = 0;
	size_t len = 0;

	src = "a b\tc\nd\\e\x01";
	switch (i) {
	case 0: flags = VIS_WHITE; break;
	case 1: flags = VIS_TAB; break;
	case 2: flags = VIS_NL; break;
	case 3: flags = VIS_SAFE; break;
	case 4: flags = VIS_OCTAL; break;
	case 5: src = "a/b"; flags = VIS_NOSLASH; break;
	case 6: flags = VIS_CSTYLE; len = 3; break;
	case 7:
		memset(dst, 0, sizeof dst);
		(void)vis(dst, 'x', VIS_CSTYLE, 'y');
		r("s=%s", esc(dst));
		return;
	default: r("nocase"); return;
	}
	memset(dst, 0, sizeof dst);
	if (i == 6)
		n = strvisx(dst, src, len, flags);
	else
		n = strvis(dst, src, flags);
	r("n=%d s=%s", n, esc(dst));
}

/* ---------------- configuration 3 ---------------- */

static void
x230_conf3(int i)
{
	struct rlimit rl;
	int v;

	switch (i) {
	case 0:
		errno = 0;
		v = (int)pathconf(".", _PC_NAME_MAX);
		r("v_pos=%d er=%d", v > 0, errno);
		return;
	case 1:
		memset(&rl, 0, sizeof rl);
		v = getrlimit(RLIMIT_NOFILE, &rl);
		r("rc=%d cur_pos=%d", v, v == 0 && rl.rlim_cur > 0);
		return;
	case 2:
		r("dt_pos=%d", getdtablesize() > 0);
		return;
	case 3:
		v = getpagesize();
		r("pow2=%d", v > 0 && (v & (v - 1)) == 0);
		return;
	case 4:
		r("clk_pos=%d", sysconf(_SC_CLK_TCK) > 0);
		return;
	case 5:
		r("ngroups_pos=%d", sysconf(_SC_NGROUPS_MAX) > 0);
		return;
	case 6:
		r("version_pos=%d", sysconf(_SC_VERSION) > 0);
		return;
	case 7:
		r("phys_pos=%d", sysconf(_SC_PHYS_PAGES) > 0);
		return;
	case 8:
		errno = 0;
		v = (int)fpathconf(1, _PC_PIPE_BUF);
		r("v_pos=%d er=%d", v > 0, errno);
		return;
	case 9:
		v = (int)pathconf("/", _PC_PATH_MAX);
		r("v_pos=%d", v > 0);
		return;
	default: r("nocase"); return;
	}
}

/* ---------------- posix_spawn 4 ---------------- */

static void
x230_spawn4(int i)
{
	posix_spawn_file_actions_t fa;
	posix_spawnattr_t at;
	char *av[4];
	pid_t pid;
	int rc, st;
	short fl = 0;
	char dir[PATH_MAX];
	const char *sl;

	memset(&st, 0, sizeof st);
	av[0] = (char *)self_path;
	av[1] = "--spawn-child";
	av[2] = NULL;
	switch (i) {
	case 0:
	case 7:
		rc = posix_spawn(&pid, self_path, NULL, NULL, av, environ);
		break;
	case 1:
		rc = posix_spawn_file_actions_init(&fa);
		posix_spawn_file_actions_addclose(&fa, 1);
		rc = posix_spawn(&pid, self_path, &fa, NULL, av, environ);
		posix_spawn_file_actions_destroy(&fa);
		break;
	case 2:
		posix_spawn_file_actions_init(&fa);
		posix_spawn_file_actions_addopen(&fa, 1, "/dev/null", O_WRONLY, 0);
		rc = posix_spawn(&pid, self_path, &fa, NULL, av, environ);
		posix_spawn_file_actions_destroy(&fa);
		break;
	case 3:
		posix_spawn_file_actions_init(&fa);
		posix_spawn_file_actions_adddup2(&fa, 2, 1);
		rc = posix_spawn(&pid, self_path, &fa, NULL, av, environ);
		posix_spawn_file_actions_destroy(&fa);
		break;
	case 4:
		mkdir("sub", 0755);
		av[1] = "--cwd-base";
		posix_spawn_file_actions_init(&fa);
		posix_spawn_file_actions_addchdir_np(&fa, "sub");
		rc = posix_spawn(&pid, self_path, &fa, NULL, av, environ);
		posix_spawn_file_actions_destroy(&fa);
		break;
	case 5:
		posix_spawn_file_actions_init(&fa);
		posix_spawn_file_actions_addchdir_np(&fa, "no-such-dir-c230");
		rc = posix_spawn(&pid, self_path, &fa, NULL, av, environ);
		posix_spawn_file_actions_destroy(&fa);
		break;
	case 6:
		posix_spawnattr_init(&at);
		rc = posix_spawnattr_setflags(&at, POSIX_SPAWN_SETSIGDEF);
		rc = posix_spawn(&pid, self_path, NULL, &at, av, environ);
		posix_spawnattr_destroy(&at);
		break;
	case 8:
		sl = strrchr(self_path, '/');
		snprintf(dir, sizeof dir, "%.*s", sl ? (int)(sl - self_path) : 0, self_path);
		setenv("PATH", dir, 1);
		rc = posix_spawnp(&pid, "C230-survey", NULL, NULL, av, environ);
		break;
	default: r("nocase"); return;
	}
	(void)fl;
	if (rc != 0) {
		r("rc=%d", rc);
		return;
	}
	if (waitpid(pid, &st, 0) < 0) {
		r("wait failed");
		return;
	}
	if (WIFEXITED(st))
		r("exit=%d", WEXITSTATUS(st));
	else
		r("sig=%d", WIFSIGNALED(st) ? WTERMSIG(st) : -1);
}

/* ---------------- time 3 ---------------- */

static void
x230_time3(int i)
{
	struct tm tm, out;
	time_t t, t2;
	struct timespec ts, ts2;
	char b[64], b2[64];
	double d;

	switch (i) {
	case 0:
		memset(&tm, 0, sizeof tm);
		tm.tm_year = 70; tm.tm_mon = 0; tm.tm_mday = 1;
		r("t=%lld", (long long)timegm(&tm));
		return;
	case 1:
		memset(&tm, 0, sizeof tm);
		tm.tm_year = 120; tm.tm_mon = 1; tm.tm_mday = 29;
		tm.tm_hour = 12; tm.tm_isdst = -1;
		t = mktime(&tm);
		gmtime_r(&t, &out);
		r("pos=%d rt=%d", t > 0, out.tm_mday == 29 && out.tm_hour == 12);
		return;
	case 2:
		d = difftime(100, 40);
		r("d=%g", d);
		return;
	case 3:
		memset(&ts, 0, sizeof ts);
		r("ret=%d sec_pos=%d", timespec_get(&ts, TIME_UTC) == TIME_UTC,
		    ts.tv_sec > 0);
		return;
	case 4:
		memset(&ts, 0, sizeof ts);
		memset(&ts2, 0, sizeof ts2);
		clock_gettime(CLOCK_MONOTONIC, &ts);
		clock_gettime(CLOCK_MONOTONIC, &ts2);
		r("sec_pos=%d mono=%d", ts.tv_sec >= 0,
		    ts2.tv_sec > ts.tv_sec || (ts2.tv_sec == ts.tv_sec && ts2.tv_nsec >= ts.tv_nsec));
		return;
	case 5:
		t = 0;
		gmtime_r(&t, &tm);
		r("y=%d m=%d d=%d w=%d j=%d", tm.tm_year, tm.tm_mon, tm.tm_mday,
		    tm.tm_wday, tm.tm_yday);
		return;
	case 6:
		t = 86400;
		gmtime_r(&t, &tm);
		localtime_r(&t, &out);
		r("same=%d h=%d", tm.tm_hour == out.tm_hour && tm.tm_mday == out.tm_mday,
		    out.tm_hour);
		return;
	case 7:
		t = 1000000000;
		gmtime_r(&t, &tm);
		asctime_r(&tm, b);
		r("s=%s", esc(b));
		return;
	case 8:
		t = 1000000000;
		localtime_r(&t, &tm);
		ctime_r(&t, b);
		asctime_r(&tm, b2);
		r("same=%d", strcmp(b, b2) == 0);
		return;
	case 9:
		t = 1600000000;
		gmtime_r(&t, &tm);
		strftime(b, sizeof b, "%Y-%m-%dT%H:%M:%S", &tm);
		memset(&out, 0, sizeof out);
		strptime(b, "%Y-%m-%dT%H:%M:%S", &out);
		t2 = timegm(&out);
		r("roundtrip=%d", t2 == t);
		return;
	case 10:
		tzset();
		r("tz=%ld dst=%d", (long)timezone, daylight);
		return;
	default: r("nocase"); return;
	}
}

/* ---------------- math 3 ---------------- */

static void
x230_math3(int i)
{
	switch (i) {
	case 0:
		r("rnearest=%d", fegetround() == FE_TONEAREST);
		return;
	case 1:
		r("fmod=%g", fmod(-7.0, 3.0));
		return;
	case 2:
		r("trunc=%g round=%g floor=%g ceil=%g", trunc(-2.5), round(-2.5),
		    floor(-2.5), ceil(-2.5));
		return;
	case 3:
		r("lround=%ld,%ld", lround(2.5), lround(-2.5));
		return;
	case 4:
		r("llround=%lld", (long long)llround(2.5));
		return;
	case 5:
		r("nan=%d selfneq=%d", isnan(nan("")) != 0, nan("") != nan(""));
		return;
	case 6:
		r("gt=%d lt_nan=%d", isgreater(2.0, 1.0) != 0, isless(nan(""), 1.0) == 0);
		return;
	case 7:
		r("huge_inf=%d", HUGE_VAL == INFINITY);
		return;
	case 8:
		r("ilogb0=%d ilogb8=%d", ilogb(0.0), ilogb(8.0));
		return;
	case 9:
		r("nextafter_pos=%d sub=%d", nextafter(0.0, 1.0) > 0.0 && nextafter(0.0, 1.0) < DBL_MIN, nextafter(0.0, 1.0) > 0.0);
		return;
	case 10:
		r("fabs=%g sign=%d", fabs(-0.0), signbit(fabs(-0.0)) != 0);
		return;
	case 11:
		r("remainder=%g", remainder(7.0, 3.0));
		return;
	default: r("nocase"); return;
	}
}

/* ---------------- scanf 4 ---------------- */

static void
x230_scan4(int i)
{
	int a = -1, b = -1, n = -1, rc = 0;
	char s[16], c1 = 0, c2 = 0;
	double d = 0;
	long long ll = 0;
	signed char hh = 0;
	unsigned int x = 0;

	s[0] = 0;
	switch (i) {
	case 0: rc = sscanf("12 34", "%d %d", &a, &b); break;
	case 1: rc = sscanf("  -7abc", "%d%n", &a, &n); break;
	case 2: rc = sscanf("0x1f", "%x", &x); break;
	case 3: rc = sscanf("1.5e2", "%lf", &d); break;
	case 4: rc = sscanf("abc", "%[a-c]", s); break;
	case 5: rc = sscanf("xy", "%c%c", &c1, &c2); break;
	case 6: rc = sscanf("a b", "%s%*[ ]%s", s, s + 8); break;
	case 7: rc = sscanf("", "%d", &a); break;
	case 8: rc = sscanf("123456", "%3d%3d", &a, &b); break;
	case 9: rc = sscanf("A", "%hhd", &hh); break;
	case 10: rc = sscanf("123456789012", "%lld", &ll); break;
	case 11: rc = sscanf("50%", "%d%%", &a); break;
	default: r("nocase"); return;
	}
	switch (i) {
	case 0: r("rc=%d a=%d b=%d", rc, a, b); break;
	case 1: r("rc=%d a=%d n=%d", rc, a, n); break;
	case 2: r("rc=%d x=%u", rc, x); break;
	case 3: r("rc=%d d=%g", rc, d); break;
	case 4: r("rc=%d s=%s", rc, esc(s)); break;
	case 5: r("rc=%d c=%d,%d", rc, c1, c2); break;
	case 6: r("rc=%d s0=%s s1=%s", rc, esc(s), esc(s + 8)); break;
	case 7: r("rc=%d eof=%d", rc, rc == EOF); break;
	case 8: r("rc=%d a=%d b=%d", rc, a, b); break;
	case 9: r("rc=%d hh=%d", rc, hh); break;
	case 10: r("rc=%d ll=%lld", rc, ll); break;
	case 11: r("rc=%d a=%d", rc, a); break;
	}
}

/* ---------------- asl 10 ---------------- */

static void
x230_asl10(int i)
{
	aslmsg m, l, m2;
	int rc, n1, n2;

	m = asl_new(ASL_TYPE_MSG);
	switch (i) {
	case 0:
		r("nonnull=%d", m != NULL);
		break;
	case 1:
		if (!m) { r("null msg"); return; }
		rc = asl_set(m, "k1", "v1");
		r("set=%d get=%s", rc, esc(asl_get(m, "k1")));
		break;
	case 2:
		if (!m) { r("null msg"); return; }
		r("missing=%d", asl_get(m, "nope") == NULL);
		break;
	case 3:
		if (!m) { r("null msg"); return; }
		asl_set(m, "k1", "v1");
		asl_set(m, "k2", "v2");
		r("count=%zu", asl_count(m));
		break;
	case 4:
		if (!m) { r("null msg"); return; }
		asl_set(m, "k1", "v1");
		n1 = asl_count(m);
		rc = asl_unset(m, "k1");
		n2 = asl_count(m);
		r("unset=%d %d>%d", rc, n1, n2);
		break;
	case 5:
		if (!m) { r("null msg"); return; }
		r("key0=%d", asl_key(m, 0) != NULL);
		break;
	case 6:
		if (!m) { r("null msg"); return; }
		rc = asl_set_query(m, ASL_KEY_LEVEL, "5", ASL_QUERY_OP_NUMERIC);
		r("setq=%d", rc);
		break;
	case 7:
		if (m) asl_close(m);
		m2 = asl_new(ASL_TYPE_MSG);
		r("second=%d", m2 != NULL);
		if (m2) asl_close(m2);
		return;
	case 8:
		l = asl_new(ASL_TYPE_LIST);
		if (!l) { r("null list"); return; }
		m2 = asl_new(ASL_TYPE_MSG);
		if (m2) asl_append(l, m2);
		r("count=%zu", asl_count(l));
		if (m2) asl_close(m2);
		asl_close(l);
		return;
	default: r("nocase"); return;
	}
	if (m) asl_close(m);
}

/* ---------------- registration ---------------- */

static void
c230_register(void)
{
	int i;

	for (i = 0; i < 12; i++) addf("stdio10", i, x230_stdio10);
	for (i = 0; i < 14; i++) addf("pf9", i, x230_pf9);
	for (i = 0; i < 13; i++) addf("sc10", i, x230_sc10);
	for (i = 0; i < 12; i++) addf("mb9", i, x230_mb9);
	for (i = 0; i < 10; i++) addf("loc9", i, x230_loc9);
	for (i = 0; i < 10; i++) addf("iconv10", i, x230_iconv10);
	for (i = 0; i < 14; i++) addf("reg11", i, x230_reg11);
	for (i = 0; i < 10; i++) addf("glob9", i, x230_glob9);
	for (i = 0; i < 10; i++) addf("fnm6", i, x230_fnm6);
	for (i = 0; i < 10; i++) addf("sftime8", i, x230_sftime8);
	for (i = 0; i < 11; i++) addf("pwdgrp7", i, x230_pwdgrp7);
	for (i = 0; i < 10; i++) addf("env4", i, x230_env4);
	for (i = 0; i < 12; i++) addf("gopt5", i, x230_gopt5);
	for (i = 0; i < 9; i++) addf("sort9", i, x230_sort9);
	for (i = 0; i < 9; i++) addf("search5", i, x230_search5);
	for (i = 0; i < 8; i++) addf("fts8", i, x230_fts8);
	for (i = 0; i < 14; i++) addf("str4", i, x230_str4);
	for (i = 0; i < 10; i++) addf("wcs4", i, x230_wcs4);
	for (i = 0; i < 8; i++) addf("vis4", i, x230_vis4);
	for (i = 0; i < 10; i++) addf("conf3", i, x230_conf3);
	for (i = 0; i < 9; i++) addf("spawn4", i, x230_spawn4);
	for (i = 0; i < 11; i++) addf("time3", i, x230_time3);
	for (i = 0; i < 12; i++) addf("math3", i, x230_math3);
	for (i = 0; i < 12; i++) addf("scan4", i, x230_scan4);
	for (i = 0; i < 9; i++) addf("asl10", i, x230_asl10);
}
