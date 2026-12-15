/* SPDX-License-Identifier: MPL-2.0 */
/*
 * C116 mprobe: vis family, strtofflags/fflagstostr, setmode/getmode,
 * l64a/a64l, ecvt/fcvt/gcvt, fmtcheck, fnmatch, memset_pattern*,
 * drand48/rand/random/initstate sequences, setsgroups_np/setwgroups_np.
 */
#define _DARWIN_C_SOURCE 1
#include <errno.h>
#include <fnmatch.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <unistd.h>
#include <uuid/uuid.h>
#include <vis.h>

#include "C116-probe.h"

static void
test_vis(void)
{
	char dst[256];
	char back[256];
	const char *srcs[] = { "a b\tc\nd", "\\'\"`$*?[]()<>;|&!#~",
	    "plain", "", " \xff\x01\x7f\x80" };
	int flags[] = { 0, VIS_CSTYLE, VIS_OCTAL | VIS_CSTYLE,
	    VIS_WHITE | VIS_CSTYLE | VIS_DQ };
	const char *fl[] = { "0", "cstyle", "octal", "white" };
	int i, j, n;

	for (i = 0; i < 4; i++) {
		for (j = 0; j < 5; j++) {
			char nm[64];

			dst[0] = 0;
			n = strnvis(dst, sizeof(dst), srcs[j], flags[i]);
			snprintf(nm, sizeof(nm), "vis.%s%d", fl[i], j);
			line(nm, "%d", n);
			snprintf(nm, sizeof(nm), "vis.%s%d.str", fl[i], j);
			line_str(nm, dst);
		}
	}
	/* bytes only for this one: host return value is nondeterministic */
	memset(back, 0, sizeof(back));
	(void)strnunvis(back, sizeof(back), "a\\sb\\tc\\nd");
	line_hex("vis.unvis_ws", back, strlen(back));
	memset(back, 0, sizeof(back));
	n = strnunvis(back, sizeof(back), "\\x41\\101");
	line("vis.unvis_hex", "%d/%s", n, back);
	memset(back, 0, sizeof(back));
	n = strnunvis(back, sizeof(back), "\\q");
	line("vis.unvis_bad", "%d", n);
	line_hex("vis.unvis_bad.bytes", back, strlen(back));
	memset(back, 0, sizeof(back));
	n = strnunvis(back, sizeof(back), "\\8");
	line("vis.unvis_lit8", "%d/%s", n, back);
	memset(back, 0, sizeof(back));
	errno = 0;
	n = strnunvis(back, sizeof(back), "\\ ");
	line("vis.unvis_bsspace", "%d/%d", n, errno);
	/* VIS_DQ alone (octal) and with VIS_CSTYLE (backslash-quote) */
	memset(dst, 0, sizeof(dst));
	n = strnvis(dst, sizeof(dst), "\"a", VIS_DQ);
	line("vis.dq_alone", "%d", n);
	line_str("vis.dq_alone.str", dst);
	memset(dst, 0, sizeof(dst));
	n = strnvis(dst, sizeof(dst), "\"a", VIS_DQ | VIS_CSTYLE);
	line("vis.dq_cstyle", "%d", n);
	line_str("vis.dq_cstyle.str", dst);
	/* strnvisx / strnunvisx limited-length forms */
	memset(dst, 0, sizeof(dst));
	n = strnvisx(dst, sizeof(dst), srcs[0], strlen(srcs[0]), VIS_CSTYLE);
	line("vis.visx", "%d", n);
	line_str("vis.visx.str", dst);
	memset(back, 0, sizeof(back));
	n = strnunvisx(back, sizeof(back), "a\\tb", 4);
	line("vis.unvisx", "%d", n);
	line_hex("vis.unvisx.bytes", back, strlen(back));
	/* single-char vis/nvis/unvis */
	memset(dst, 0, sizeof(dst));
	{
		char *r = vis(dst, 'A', VIS_CSTYLE, 0);

		line("vis.vis_A", "%d/%s", r == dst, dst);
		memset(dst, 0, sizeof(dst));
		r = nvis(dst, sizeof(dst), '\n', VIS_CSTYLE, 0);
		line("vis.nvis_nl", "%d", r == dst);
		line_str("vis.nvis_nl.str", dst);
	}
	memset(back, 0, sizeof(back));
	{
		int state = 0;
		int r = unvis(back, 'A', &state, 0);

		line("vis.unvis_A", "%d/%d/%s", r, state, back);
	}
}

static void
test_flags(void)
{
	const char *names[] = { "uchg", "schg", "nodump", "snapshot",
	    "noschg", "uappend", "opaque", "", "bogus", "uchg,snapshot",
	    "hidden", "compressed" };
	int i;

	for (i = 0; i < 12; i++) {
		char *ep0 = strdup(names[i]);
		char *ep = ep0;
		unsigned long set = 0xdead, clear = 0xbeef;
		char nm[64];
		char *s;

		errno = 0;
		{
			int r = strtofflags(&ep, &set, &clear);

			snprintf(nm, sizeof(nm), "flg.tf%d", i);
			line(nm, "%d/%lu/%lu/%ld/%d", r, set, clear,
			    (long)(ep - ep0), errno);
		}
		s = fflagstostr(set);
		snprintf(nm, sizeof(nm), "flg.ts%d", i);
		line_str(nm, s ? s : "");
		free(s);
		free(ep0);
	}
}

static void
test_mode(void)
{
	struct { const char *s; unsigned base; } cases[] = {
		{ "u=rw,go=r", 0 }, { "a+x", 0 }, { "a+x", 0777 },
		{ "0644", 0 }, { "a-x", 0777 }, { "u=rwx,g=rx,o=rx", 0 },
		{ "", 0644 }, { "bogus", 0 },
	};
	int i;

	for (i = 0; i < 8; i++) {
		void *h = setmode(cases[i].s);
		char nm[64];

		snprintf(nm, sizeof(nm), "mode%d", i);
		if (!h) {
			line(nm, "null");
			continue;
		}
		line(nm, "%o", (unsigned)getmode(h, cases[i].base));
		free(h);
	}
}

static void
test_a64(void)
{
	line("a64.l64a0", "%s/%ld", l64a(0), a64l(l64a(0)));
	line("a64.l64a1", "%s/%ld", l64a(123456), a64l(l64a(123456)));
	line("a64.l64a2", "%s/%ld", l64a(-1), a64l(l64a(-1)));
	line("a64.l64a3", "%s/%ld", l64a(987654321), a64l(l64a(987654321)));
}

static void
test_ecvt(void)
{
	int dp, sg;
	char *s;

	s = ecvt(123.456, 4, &dp, &sg);
	line("ecvt.a", "%s/%d/%d", s, dp, sg);
	s = ecvt(-0.25, 3, &dp, &sg);
	line("ecvt.b", "%s/%d/%d", s, dp, sg);
	s = fcvt(123.456, 2, &dp, &sg);
	line("fcvt.a", "%s/%d/%d", s, dp, sg);
	s = fcvt(0.5, 0, &dp, &sg);
	line("fcvt.b", "%s/%d/%d", s, dp, sg);
	{
		char buf[64];

		s = gcvt(123.456, 6, buf);
		line("gcvt.a", "%s/%d", s, s == buf);
		s = gcvt(1000000.0, 6, buf);
		line("gcvt.b", "%s", s);
		s = gcvt(0.00001234, 3, buf);
		line("gcvt.c", "%s", s);
	}
}

static void
test_fmtcheck_fnmatch(void)
{
	const char *fmt = "%d %s";
	const char *user = "%d %s";
	const char *r;

	r = fmtcheck(fmt, user);
	line("fmt.ok", "%d/%d/%d", r != NULL, r == fmt, r == user);
	r = fmtcheck(fmt, "%d");
	line("fmt.short", "%d/%d/%d", r != NULL, r == fmt, r == user);
	r = fmtcheck("%d", fmt);
	line("fmt.long", "%d/%d/%d", r != NULL, r == fmt, r == user);
	{
		struct { const char *p, *s; } cases[] = {
			{ "a*c", "abbc" }, { "a?c", "abc" },
			{ "[a-c]x", "bx" }, { "\\*", "*" },
			{ "*.c", "x.h" }, { "a[!b]c", "acc" },
		};
		int i;

		for (i = 0; i < 6; i++)
			line_n("fnm.fn%d", i, "%d",
			    fnmatch(cases[i].p, cases[i].s, 0));
	}
}

static void
test_pattern(void)
{
	unsigned char buf[32];
	unsigned int p4 = 0x11223344;
	unsigned long long p8 = 0x0102030405060708ULL;
	unsigned char p16[16];
	int i;

	for (i = 0; i < 16; i++)
		p16[i] = (unsigned char)(0xA0 + i);
	memset(buf, 0, sizeof(buf));
	memset_pattern4(buf, &p4, 13);
	line_hex("pat.p4", buf, 13);
	memset(buf, 0, sizeof(buf));
	memset_pattern8(buf, &p8, 13);
	line_hex("pat.p8", buf, 13);
	memset(buf, 0, sizeof(buf));
	memset_pattern16(buf, p16, 20);
	line_hex("pat.p16", buf, 20);
	memset(buf, 0, sizeof(buf));
	memset_pattern4(buf, &p4, 0);
	line_hex("pat.p4zero", buf, 4);
}

static void
test_rand(void)
{
	unsigned int st;
	unsigned short sd[3] = { 1, 2, 3 };
	char statebuf[64];
	long a, b;

	srand48(1);
	line("rnd.lrand48", "%ld/%ld/%ld", lrand48(), lrand48(), lrand48());
	srand48(1);
	line("rnd.mrand48", "%ld/%ld", mrand48(), (long)(drand48() * 1000));
	srand48(0);
	line("rnd.lrand48s0", "%ld", lrand48());
	(void)seed48(sd);
	line("rnd.seed48", "%ld/%ld", lrand48(), lrand48());
	st = 1;
	line("rnd.rand_r", "%u/%u", rand_r(&st), rand_r(&st));
	srandom(1);
	line("rnd.random", "%ld/%ld", random(), random());
	srand(1);
	line("rnd.rand", "%d/%d", rand(), rand());
	(void)initstate(1, statebuf, sizeof(statebuf));
	a = random();
	(void)initstate(1, statebuf, sizeof(statebuf));
	b = random();
	line("rnd.initstate", "%ld/%ld/%d", a, b, a == b);
}

static void
test_setters(void)
{
	uuid_t zu, ru;
	uuid_t *nullu = NULL;
	int ns[] = { 0, 1, 3, -1 };
	const char *lbl[] = { "n0", "n1", "n3", "nm1" };
	int i, r;

	uuid_clear(zu);
	uuid_generate_random(ru);
	for (i = 0; i < 4; i++) {
		errno = 0;
		r = setsgroups_np(ns[i], zu);
		line_l("setsg.%s", lbl[i], "%d/%d", r, errno);
		errno = 0;
		r = setwgroups_np(ns[i], ru);
		line_l("setw.%s", lbl[i], "%d/%d", r, errno);
	}
	errno = 0;
	r = setsgroups_np(1, ru);
	line("setsg.rnd", "%d/%d", r, errno);
	errno = 0;
	r = setsgroups_np(1, nullu);
	line("setsg.nulluuid", "%d/%d", r, errno);
	errno = 0;
	r = setwgroups_np(2, nullu);
	line("setw.nulluuid", "%d/%d", r, errno);
}

int
main(int argc, char **argv)
{
	test_vis();
	test_flags();
	test_mode();
	test_a64();
	test_ecvt();
	test_fmtcheck_fnmatch();
	test_pattern();
	test_rand();
	test_setters();
	return c116_finish(argc, argv, "C116MP");
}
