/* SPDX-License-Identifier: MPL-2.0 */
/*
 * C115 misc probe: uuid_* contract, cfset/getspeed struct semantics,
 * inet_netof/lnaof/neta/nsap/addr2ascii/ascii2addr values, rpmatch,
 * localeconv_l and wcstombs_l under a C locale, legacy arc4random
 * stir entry points, err/warn coded variants (stderr captured from
 * children), devname shapes, _NSGet* relations, and
 * getsgroups_np/getwgroups_np (host: -1/EOPNOTSUPP for zero, NULL
 * and random UUIDs; see Docs/compat/C115.md).
 */
#include "C115-probe.h"

#include <arpa/inet.h>
#include <crt_externs.h>
#include <err.h>
#include <errno.h>
#include <locale.h>
#include <netinet/in.h>
#include <pwd.h>
#include <stdarg.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <sys/types.h>
#include <sys/wait.h>
#include <termios.h>
#include <unistd.h>
#include <uuid/uuid.h>
#include <wchar.h>
#include <xlocale.h>

extern int rpmatch(const char *);
extern char *devname(dev_t, mode_t);
extern char **environ;
extern void sranddev(void);
extern void arc4random_addrandom(unsigned char *, int);
extern void arc4random_stir(void);

static void
wrap_vwarnc(int code, const char *fmt, ...)
{
	va_list ap;

	va_start(ap, fmt);
	vwarnc(code, fmt, ap);
	va_end(ap);
}

static void
wrap_verrc(int eval, int code, const char *fmt, ...)
{
	va_list ap;

	va_start(ap, fmt);
	verrc(eval, code, fmt, ap);
	va_end(ap);
}

static void
wrap_vwarnx(const char *fmt, ...)
{
	va_list ap;

	va_start(ap, fmt);
	vwarnx(fmt, ap);
	va_end(ap);
}

static void
wrap_verrx(int eval, const char *fmt, ...)
{
	va_list ap;

	va_start(ap, fmt);
	verrx(eval, fmt, ap);
	va_end(ap);
}

/* Run fn in a child with stderr on a pipe; emit text + exit status. */
static void
err_case(const char *name, int mode)
{
	int fds[2];
	pid_t pid;
	char text[512];
	ssize_t n, total = 0;
	int status = 0;

	if (pipe(fds) != 0) {
		line(name, "nopipe");
		return;
	}
	pid = fork();
	if (pid == 0) {
		close(fds[0]);
		dup2(fds[1], STDERR_FILENO);
		close(fds[1]);
		switch (mode) {
		case 0:
			warnc(EPERM, "wc-%d", 3);
			break;
		case 1:
			wrap_vwarnc(EACCES, "vwc-%s", "s");
			break;
		case 2:
			warnx("wx-%d", 4);
			break;
		case 3:
			wrap_vwarnx("vwx");
			break;
		case 4:
			errc(7, EINVAL, "ec");
			break;
		case 5:
			wrap_verrc(9, EIO, "vec");
			break;
		case 6:
			errx(5, "ex-%s", "t");
			break;
		default:
			wrap_verrx(6, "vex");
			break;
		}
		_exit(42);
	}
	close(fds[1]);
	while ((n = read(fds[0], text + total, sizeof(text) - 1 - (size_t)total)) > 0)
		total += n;
	close(fds[0]);
	text[total] = 0;
	waitpid(pid, &status, 0);
	if (total > 0 && text[total - 1] == '\n')
		text[total - 1] = 0;
	{
		char tn[192];

		snprintf(tn, sizeof tn, "%s.text", name);
		line_str(tn, text);
		snprintf(tn, sizeof tn, "%s.status", name);
		line(tn, "%d/%d", WIFEXITED(status) ? WEXITSTATUS(status) : -1,
		    WIFSIGNALED(status) ? WTERMSIG(status) : 0);
	}
}

int
main(int argc, char **argv)
{
	uuid_t u, u2, a, p, g;
	char str[64];
	locale_t loc;
	int r, ng, groups[16];
	uuid_t zero, rnd;

	/* uuid_* */
	memset(u, 0, sizeof u);
	line("u.is_null_zero", "%d", uuid_is_null(u));
	uuid_copy(u2, u);
	line("u.compare_self", "%d/%d", uuid_compare(u, u2), uuid_compare(u, u));
	memset(a, 0, sizeof a);
	for (int i = 0; i < 16; i++)
		a[i] = (unsigned char)i;
	line("u.compare_lt", "%d/%d", uuid_compare(u, a) < 0, uuid_compare(a, u) > 0);
	uuid_unparse(a, str);
	line_str("u.unparse", str);
	uuid_unparse_upper(a, str);
	line_str("u.unparse_upper", str);
	memset(p, 0xEE, sizeof p);
	r = uuid_parse(str, p);
	line("u.parse_rt", "%d/%d", r, uuid_compare(a, p));
	memset(p, 0xEE, sizeof p);
	r = uuid_parse("junk", p);
	line("u.parse_bad", "%d/%d", r, p[0] == 0xEE);
	r = uuid_parse("", p);
	line("u.parse_empty", "%d", r);
	uuid_generate_random(g);
	{
		int nz = 0;

		for (int i = 0; i < 16; i++)
			nz |= g[i];
		line("u.gen_random", "%d/%d/%d", nz != 0, (g[6] >> 4) & 15,
		    (g[8] & 0xC0) == 0x80);
	}
	uuid_generate(g);
	{
		int nz = 0;

		for (int i = 0; i < 16; i++)
			nz |= g[i];
		line("u.gen", "%d", nz != 0);
	}
	uuid_generate_time(g);
	line("u.gen_time", "%d", (g[6] >> 4) & 15);

	/* cf speeds are stored verbatim on the host, bad values included */
	{
		struct termios tio;

		memset(&tio, 0, sizeof tio);
		r = cfsetispeed(&tio, 9600);
		line("c.cfsetispeed9600", "%d/%lu/%lu", r,
		    (unsigned long)cfgetispeed(&tio),
		    (unsigned long)cfgetospeed(&tio));
		r = cfsetspeed(&tio, 19200);
		line("c.cfsetspeed19200", "%d/%lu/%lu", r,
		    (unsigned long)cfgetispeed(&tio),
		    (unsigned long)cfgetospeed(&tio));
		r = cfsetospeed(&tio, 38400);
		line("c.cfsetospeed38400", "%d/%lu/%lu", r,
		    (unsigned long)cfgetispeed(&tio),
		    (unsigned long)cfgetospeed(&tio));
		r = cfsetispeed(&tio, 99999);
		line("c.cfsetispeed_bad", "%d/%lu", r,
		    (unsigned long)cfgetispeed(&tio));
		r = cfsetispeed(&tio, 0);
		line("c.cfsetispeed0", "%d/%lu", r,
		    (unsigned long)cfgetispeed(&tio));
	}

	/* inet misc conversions */
	{
		struct in_addr ia1 = { inet_addr("0.0.1.0") };
		struct in_addr ia2 = { inet_addr("127.0.0.1") };
		struct in_addr ia4 = { htonl(0x01020304) };
		char buf[64];
		unsigned char bin[8];
		unsigned int len;

		line("n.netof", "%d/%d/%d", (int)inet_netof(ia1),
		    (int)inet_netof(ia2), (int)inet_lnaof(ia2));
		line_str("n.neta", inet_neta(htonl(0x7f000001UL), buf, sizeof buf));
		line_str("n.ntoa", inet_ntoa(ia2));
		memset(buf, 0, sizeof buf);
		{
			char *ar = addr2ascii(AF_INET, &ia4, 4, buf);

			line("n.addr2ascii", "%s/%s", ar ? "ok" : "null", buf);
		}
		errno = 0;
		{
			char *bad = addr2ascii(999, &ia4, 4, buf);

			line("n.addr2ascii_badaf", "%d/%d", bad == NULL, errno);
		}
		{
			struct in_addr out;
			int nb;

			memset(&out, 0, sizeof out);
			nb = ascii2addr(AF_INET, "1.2.3.4", &out);
			line("n.ascii2addr", "%d/%08x", nb, ntohl(out.s_addr));
			errno = 0;
			nb = ascii2addr(AF_INET, "999.1.1.1", &out);
			line("n.ascii2addr_bad", "%d/%d", nb, errno);
			errno = 0;
			nb = ascii2addr(AF_INET, "bad", &out);
			line("n.ascii2addr_junk", "%d/%d", nb, errno);
		}
		len = inet_nsap_addr("0x47007F000001", bin, sizeof bin);
		line("n.nsap_addr", "%u", len);
		line_hex("n.nsap_addr.bytes", bin, len < 8 ? len : 8);
		line("n.nsap_addr_bad", "%u",
		    inet_nsap_addr("1.2.3.4", bin, sizeof bin));
		{
			unsigned char raw[6] = { 0x47, 0x00, 0x7f, 0x00, 0x00, 0x01 };
			char *nr = inet_nsap_ntoa(6, raw, buf);

			line_str("n.nsap_ntoa", nr);
		}
	}

	/* rpmatch: first character decides, junk/empty are -1 */
	line("r.rpmatch", "%d/%d/%d/%d", rpmatch("y"), rpmatch("Y"),
	    rpmatch("yes"), rpmatch("YES"));
	line("r.rpmatch_no", "%d/%d/%d", rpmatch("n"), rpmatch("N"),
	    rpmatch("no"));
	line("r.rpmatch_junk", "%d/%d/%d", rpmatch("junk"), rpmatch(""),
	    rpmatch("1"));

	/* localeconv_l under a C locale object */
	loc = newlocale(LC_ALL_MASK, "C", NULL);
	{
		struct lconv *lc = localeconv_l(loc);
		struct lconv *lg = localeconv();

		line("l.localeconv_l_null", "%d", lc == NULL);
		if (lc != NULL) {
			line_str("l.decimal", lc->decimal_point);
			line_str("l.thousands", lc->thousands_sep);
			line("l.frac_digits", "%d/%d/%d", lc->frac_digits,
			    lc->int_frac_digits, lc->grouping[0]);
			line("l.currency", "%d/%d/%s", lc->currency_symbol[0],
			    lc->mon_decimal_point[0], lc->positive_sign);
		}
		if (lc != NULL && lg != NULL) {
			line("l.eq_global_c", "%d/%d",
			    strcmp(lc->decimal_point, lg->decimal_point) == 0,
			    lc->frac_digits == lg->frac_digits);
		}
	}

	/* wcstombs_l under a C locale: U+00E9 is a single byte there */
	{
		wchar_t ws[4] = { L'a', 0xE9, L'b', 0 };
		char mbuf[16];
		size_t nr;

		memset(mbuf, 0, sizeof mbuf);
		nr = wcstombs_l(mbuf, ws, sizeof mbuf, loc);
		line("l.wcstombs_l_len", "%zu", nr);
		line_hex("l.wcstombs_l.bytes", mbuf, nr < 15 ? nr : 15);
		nr = wcstombs_l(mbuf, ws, 2, loc);
		line("l.wcstombs_l_trunc", "%zu", nr);
		line_hex("l.wcstombs_l_trunc.bytes", mbuf, 2);
	}

	/* legacy arc4random entry points are harmless reseed calls */
	arc4random_stir();
	arc4random_addrandom((unsigned char *)"seedseed", 8);
	sranddev();
	{
		unsigned char ab[32];
		unsigned int v;

		memset(ab, 0xCD, sizeof ab);
		arc4random_buf(ab, sizeof ab);
		v = arc4random_uniform(100);
		line("a.legacy_stir", "%d/%d", ab[0] != 0xCD || ab[31] != 0xCD,
		    v < 100);
	}

	/* err/warn coded variants, captured from children */
	err_case("w.warnc", 0);
	err_case("w.vwarnc", 1);
	err_case("w.warnx", 2);
	err_case("w.vwarnx", 3);
	err_case("w.errc", 4);
	err_case("w.verrc", 5);
	err_case("w.errx", 6);
	err_case("w.verrx", 7);

	/* devname shapes (the (1,3) disk name is image-specific) */
	{
		char *dn = devname(0, S_IFCHR);

		line("d.devname_console", "%d", dn != NULL &&
		    strcmp(dn, "console") == 0);
		line("d.devname_big", "%d",
		    devname(makedev(99, 9999), S_IFCHR) == NULL);
		line("d.devname_wrongtype", "%d", devname(0, S_IFDIR) == NULL);
	}

	/* _NSGet* relations (values that vary by harness are predicates) */
	line("g.argc_ge1", "%d", *_NSGetArgc() >= 1);
	{
		char **av = *_NSGetArgv();

		line("g.argv0", "%d/%d", av != NULL && av[0] != NULL,
		    av != NULL && av[0] != NULL &&
		    strstr(av[0], "C115-mprobe") != NULL);
	}
	line("g.environ_eq", "%d", *_NSGetEnviron() == environ);
	{
		const char *pn = getprogname();

		line("g.progname", "%d/%d", pn != NULL,
		    pn != NULL && strchr(pn, '/') == NULL);
	}

	/* getsgroups_np/getwgroups_np: host returns -1/EOPNOTSUPP */
	memset(zero, 0, sizeof zero);
	memset(rnd, 0, sizeof rnd);
	for (int i = 0; i < 16; i++)
		rnd[i] = (unsigned char)(i + 1);
	ng = 16;
	errno = 0;
	r = getsgroups_np(&ng, zero);
	line("s.getsgroups_zero", "%d/%d/%d", r, errno, ng);
	ng = 16;
	errno = 0;
	r = getsgroups_np(&ng, rnd);
	line("s.getsgroups_rand", "%d/%d/%d", r, errno, ng);
	ng = 16;
	errno = 0;
	r = getsgroups_np(&ng, NULL);
	line("s.getsgroups_nulluuid", "%d/%d/%d", r, errno, ng);
	errno = 0;
	r = getsgroups_np(NULL, zero);
	line("s.getsgroups_nullng", "%d/%d", r, errno);
	ng = 0;
	errno = 0;
	r = getwgroups_np(&ng, zero);
	line("s.getwgroups_zero0", "%d/%d/%d", r, errno, ng);
	ng = 16;
	errno = 0;
	r = getwgroups_np(&ng, rnd);
	line("s.getwgroups_rand", "%d/%d/%d", r, errno, ng);
	(void)groups;

	return c115_finish(argc, argv, "C115-M");
}
