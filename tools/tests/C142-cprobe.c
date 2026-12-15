/* SPDX-License-Identifier: MPL-2.0 */
/*
 * C142-cprobe: the locale/ctype internals host binaries import
 * (__maskrune/__tolower/__toupper), the stdio error table and bcmp.
 * Table behavior is pinned as FNV-1a signatures plus per-family counts so
 * one wrong rune shows up as a specific diff, not a wall of lines.
 */
#include "C142-probe.h"

#include <_ctype.h>
#include <arpa/inet.h>
#include <fcntl.h>
#include <limits.h>
#include <locale.h>
#include <sys/stat.h>
#include <unistd.h>

extern int __maskrune(__darwin_ct_rune_t, unsigned long);
extern __darwin_ct_rune_t __tolower(__darwin_ct_rune_t);
extern __darwin_ct_rune_t __toupper(__darwin_ct_rune_t);
extern const char *const sys_errlist[];
extern const int sys_nerr;

/* Signature of __maskrune(c, mask) for every c from -2 through 256. */
static unsigned long long
mask_sig(unsigned long mask)
{
	int v[259 * 2];
	int n = 0, c;

	for (c = -2; c <= 256; c++) {
		v[n++] = c;
		v[n++] = __maskrune(c, mask);
	}
	return fnv64(v, sizeof(int) * (size_t)n);
}

static unsigned long long
map_sig(int upper)
{
	int v[259];
	int c;

	for (c = -2; c <= 256; c++)
		v[c + 2] = upper ? __toupper(c) : __tolower(c);
	return fnv64(v, sizeof v);
}

static void
ctype(void)
{
	unsigned long long all = 1469598103934665603ULL;
	int m, c, cnt;

	line("ctype.msig", "%llx", mask_sig(~0UL));
	line("ctype.msig_alpha", "%llx", mask_sig(_CTYPE_A));
	for (m = 0; m < 14; m++) {
		cnt = 0;
		for (c = 0; c <= 255; c++)
			if (__maskrune(c, 1UL << m))
				cnt++;
		line_n("ctype.bit%d", m, "%d", cnt);
		all = (all ^ (unsigned long long)(cnt * 16 + m)) * 1099511628211ULL;
	}
	line("ctype.bits_all", "%llx", all);
	line("ctype.lower_sig", "%llx", map_sig(0));
	line("ctype.upper_sig", "%llx", map_sig(1));
	cnt = 0;
	for (c = 0; c <= 255; c++)
		if (__tolower(c) != (int)(unsigned char)c || __toupper(c) != (int)(unsigned char)c)
			cnt++;
	line("ctype.map_changed", "%d", cnt);
	line("ctype.edge", "%d,%d,%d,%d",
	    __maskrune(-1, _CTYPE_A | _CTYPE_D | _CTYPE_S),
	    __maskrune(0x80, _CTYPE_A | _CTYPE_D | _CTYPE_S),
	    __maskrune(0x100, _CTYPE_A | _CTYPE_D | _CTYPE_S),
	    __maskrune(0x10ffff, _CTYPE_A | _CTYPE_D | _CTYPE_S));
	{
		int mm[11] = {0};

		for (c = 0; c <= 255; c++) {
			mm[0] += isalpha(c) != !!__maskrune(c, _CTYPE_A);
			mm[1] += isdigit(c) != !!__maskrune(c, _CTYPE_D);
			mm[2] += isspace(c) != !!__maskrune(c, _CTYPE_S);
			mm[3] += ispunct(c) != !!__maskrune(c, _CTYPE_P);
			mm[4] += isupper(c) != !!__maskrune(c, _CTYPE_U);
			mm[5] += islower(c) != !!__maskrune(c, _CTYPE_L);
			mm[6] += isprint(c) != !!__maskrune(c, _CTYPE_R);
			mm[7] += isgraph(c) != !!__maskrune(c, _CTYPE_G);
			mm[8] += iscntrl(c) != !!__maskrune(c, _CTYPE_C);
			mm[9] += isblank(c) != !!__maskrune(c, _CTYPE_B);
			mm[10] += isxdigit(c) != !!__maskrune(c, _CTYPE_X);
		}
		line("ctype.mismatch", "%d,%d,%d,%d,%d,%d,%d,%d,%d,%d,%d",
		    mm[0], mm[1], mm[2], mm[3], mm[4], mm[5], mm[6], mm[7],
		    mm[8], mm[9], mm[10]);
	}
	line("ctype.locale", "%s", setlocale(LC_CTYPE, "C") ? "C" : "null");
	line("ctype.msig_after", "%llx", mask_sig(~0UL));
}

static void
errlist(void)
{
	unsigned long long h = 1469598103934665603ULL;
	int e, same = 0;
	char u1[64], u2[64];

	for (e = 0; e < sys_nerr; e++) {
		h = fnv64_str(h, sys_errlist[e]);
		if (sys_errlist[e] == strerror(e))
			same++;
	}
	snprintf(u1, sizeof u1, "%s", strerror(9999));
	snprintf(u2, sizeof u2, "%s", strerror(-1));
	line("errlist.n", "%d", sys_nerr);
	line("errlist.sig", "%llx", h);
	line("errlist.same_ptr", "%d", same);
	line("errlist.samples", "%s|%s|%s",
	    sys_errlist[0], sys_errlist[1], sys_errlist[sys_nerr - 1]);
	line("errlist.unknown", "%s|%s", u1, u2);
}

static void
bcmp_checks(void)
{
	int v[4];

	v[0] = bcmp("abcdef", "abcdef", 6);
	v[1] = bcmp("abc", "abd", 3);
	v[2] = bcmp("abd", "abc", 3);
	v[3] = bcmp("abc", "abd", 2);
	line("bcmp.raw", "%d,%d,%d,%d", v[0], v[1], v[2], v[3]);
	line("bcmp.zero_len", "%d", bcmp("a", "b", 0));
	line("bcmp.nul_tail", "%d", bcmp("ab\0x", "ab\0y", 4));
	line("bcmp.sign_eq", "%d",
	    (v[1] > 0) == (memcmp("abc", "abd", 3) > 0) &&
	    (v[2] < 0) == (memcmp("abd", "abc", 3) < 0));
}

static void
inet_checks(void)
{
	char b[16];
	int n;

	line("inet.network", "%lx,%lx,%lx,%lx,%lx",
	    (unsigned long)inet_network("127.0.0.1"),
	    (unsigned long)inet_network("0x7f000001"),
	    (unsigned long)inet_network("10.1"),
	    (unsigned long)inet_network("255.255.255.255"),
	    (unsigned long)inet_network("1.2.3.4.5"));
	line("inet.makeaddr", "%x,%x",
	    inet_makeaddr(127, 1).s_addr, inet_makeaddr(10, 0x0102).s_addr);
	memset(b, 0xAA, sizeof b);
	n = inet_net_pton(AF_INET, "10.1.2", b, sizeof b);
	line("inet.pton1", "%d %02x%02x%02x%02x", n,
	    (unsigned char)b[0], (unsigned char)b[1], (unsigned char)b[2], (unsigned char)b[3]);
	memset(b, 0xAA, sizeof b);
	n = inet_net_pton(AF_INET, "10.1.2/24", b, sizeof b);
	line("inet.pton2", "%d %02x%02x%02x%02x", n,
	    (unsigned char)b[0], (unsigned char)b[1], (unsigned char)b[2], (unsigned char)b[3]);
	memset(b, 0xAA, sizeof b);
	errno = 0;
	n = inet_net_pton(AF_INET, "10.1.2.3/33", b, sizeof b);
	line("inet.pton3", "%d errno=%d", n, errno);
	memset(b, 0xAA, sizeof b);
	errno = 0;
	n = inet_net_pton(AF_INET, "0x1.2", b, sizeof b);
	line("inet.pton4", "%d errno=%d %02x%02x", n, errno,
	    (unsigned char)b[0], (unsigned char)b[1]);
}

static void
fs_checks(void)
{
	char tdir[] = "/tmp/c142-fs.XXXXXX";
	char tmpl[] = "t.XXXXXX";
	char stmpl[] = "s.XXXXXXtxt";
	char cwd[PATH_MAX];
	struct stat st;
	char *d;
	int rc, fd;

	if (!getcwd(cwd, sizeof cwd))
		cwd[0] = 0;
	d = mkdtemp(tdir);
	line("fs.mkdtemp", "%d len=%zu", d != NULL, strlen(tdir));
	if (!d)
		return;
	if (chdir(tdir) != 0) {
		line("fs.chdir", "fail errno=%d", errno);
		return;
	}
	umask(022);
	errno = 0;
	rc = mkpath_np("a/b/c", 0755);
	line("fs.mkpath", "rc=%d errno=%d", rc, errno);
	{
		struct stat sa, sb, sc;
		int ra = stat("a", &sa), rb = stat("a/b", &sb), rc2 = stat("a/b/c", &sc);

		line("fs.mkpath.mode", "%d:%o,%d:%o,%d:%o",
		    ra == 0, ra == 0 ? (int)(sa.st_mode & 0777) : 0,
		    rb == 0, rb == 0 ? (int)(sb.st_mode & 0777) : 0,
		    rc2 == 0, rc2 == 0 ? (int)(sc.st_mode & 0777) : 0);
	}
	line("fs.mkpath.again", "%d", mkpath_np("a/b/c", 0755));
	line("fs.mkpath.empty", "%d", mkpath_np("", 0755));
	line("fs.mkdtempat", "%d len=%zu dir=%d",
	    mkdtempat_np(AT_FDCWD, tmpl) != NULL, strlen(tmpl),
	    stat(tmpl, &st) == 0 && S_ISDIR(st.st_mode));
	errno = 0;
	fd = mkstempsat_np(AT_FDCWD, stmpl, 3);
	line("fs.mkstemps", "%d file=%d mode=%o len=%zu suffix=%d", fd >= 0,
	    fd >= 0 && fstat(fd, &st) == 0,
	    fd >= 0 && fstat(fd, &st) == 0 ? (int)(st.st_mode & 0777) : 0,
	    strlen(stmpl), strcmp(stmpl + strlen(stmpl) - 3, "txt") == 0);
	if (fd >= 0) {
		close(fd);
		unlink(stmpl);
	}
	rmdir(tmpl);
	rmdir("a/b/c");
	rmdir("a/b");
	rmdir("a");
	if (cwd[0])
		chdir(cwd);
	rmdir(tdir);
}

int
main(int argc, char **argv)
{
	ctype();
	errlist();
	bcmp_checks();
	inet_checks();
	fs_checks();
	return c142_finish(argc, argv, "C142-cprobe");
}
