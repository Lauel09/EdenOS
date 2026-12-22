/* SPDX-License-Identifier: MPL-2.0 */
#include <errno.h>
#include <string.h>
#include <vis.h>
#include "C118-probe.h"

static void
tnvis(const char *name, size_t dlen, const char *src, int flags)
{
	char b[32], nb[64];
	int r;

	memset(b, 0x41, sizeof(b));
	errno = 0;
	r = strnvis(b, dlen, src, flags);
	line(name, "%d/%d", r, errno);
	snprintf(nb, sizeof(nb), "%s.bytes", name);
	line_hex(nb, b, 8);
}

static void
tsnvis(const char *name, size_t dlen, const char *src, int flags,
    const char *extra)
{
	char b[32], nb[64];
	int r;

	memset(b, 0x41, sizeof(b));
	errno = 0;
	r = strsnvis(b, dlen, src, flags, extra);
	line(name, "%d/%d", r, errno);
	snprintf(nb, sizeof(nb), "%s.bytes", name);
	line_hex(nb, b, 8);
}

int
main(int argc, char **argv)
{
	char dst[256], back[256];
	char *p, *out;
	int r, cerr;
	size_t dl;

	/* svis / snvis single-char forms with extra list */
	p = svis(dst, '\n', VIS_CSTYLE, 0, "");
	line("svis.nl", "%ld", (long)(p - dst));
	line_str("svis.nl.str", dst);
	p = svis(dst, ' ', 0, 0, "xy ");
	line("svis.sp_extra", "%ld", (long)(p - dst));
	line_str("svis.sp_extra.str", dst);
	p = svis(dst, 0x01, VIS_OCTAL, 0, "");
	line("svis.01_octal", "%ld", (long)(p - dst));
	line_str("svis.01_octal.str", dst);
	p = svis(dst, 0x80, 0, 0, "");
	line("svis.80", "%ld", (long)(p - dst));
	line_str("svis.80.str", dst);
	p = svis(dst, 'a', VIS_CSTYLE, '\n', "a");
	line("svis.a_extra", "%ld", (long)(p - dst));
	line_str("svis.a_extra.str", dst);
	p = svis(dst, 'b', VIS_CSTYLE, 0, "b");
	line("svis.b_extra", "%ld", (long)(p - dst));
	line_str("svis.b_extra.str", dst);
	p = svis(dst, 'n', VIS_CSTYLE, 0, "n");
	line("svis.n_extra", "%ld", (long)(p - dst));
	line_str("svis.n_extra.str", dst);
	p = svis(dst, 's', VIS_CSTYLE, 0, "s");
	line("svis.s_extra", "%ld", (long)(p - dst));
	line_str("svis.s_extra.str", dst);
	p = svis(dst, '0', VIS_CSTYLE, 0, "0");
	line("svis.0_extra", "%ld", (long)(p - dst));
	line_str("svis.0_extra.str", dst);
	p = svis(dst, '1', VIS_CSTYLE, 0, "1");
	line("svis.1_extra", "%ld", (long)(p - dst));
	line_str("svis.1_extra.str", dst);
	p = svis(dst, 'e', VIS_CSTYLE, 0, "e");
	line("svis.e_extra", "%ld", (long)(p - dst));
	line_str("svis.e_extra.str", dst);
	p = svis(dst, 'x', VIS_CSTYLE, 0, "x");
	line("svis.x_extra", "%ld", (long)(p - dst));
	line_str("svis.x_extra.str", dst);
	for (dl = 0; dl <= 5; dl++) {
		char nb[40], nb2[64];
		memset(dst, 0x41, sizeof(dst));
		errno = 0;
		p = snvis(dst, dl, 0x01, 0, 0, "");
		snprintf(nb, sizeof(nb), "snvis.d%zu", dl);
		snprintf(nb2, sizeof(nb2), "%s.bytes", nb);
		line(nb, "%d/%d", p != NULL, errno);
		line_hex(nb2, dst, 8);
	}
	memset(dst, 0, sizeof(dst));
	p = snvis(dst, sizeof(dst), 'a', 0, 0, "a");
	line("snvis.a_extra", "%ld", (long)(p - dst));
	line_str("snvis.a_extra.str", dst);

	/* strsvis / strsnvis (unbounded + truncated) */
	memset(dst, 0, sizeof(dst));
	r = strsvis(dst, "a b\tc\x80", VIS_WHITE, " ");
	line("strsvis.white", "%d", r);
	line_str("strsvis.white.str", dst);
	memset(dst, 0, sizeof(dst));
	r = strsvis(dst, "ab", 0, "a");
	line("strsvis.extra_a", "%d", r);
	line_str("strsvis.extra_a.str", dst);
	tsnvis("strsnvis.d0", 0, "ab", 0, "a");
	tsnvis("strsnvis.d1", 1, "ab", 0, "a");
	tsnvis("strsnvis.d2", 2, "ab", 0, "a");
	tsnvis("strsnvis.d3", 3, "ab", 0, "a");
	tsnvis("strsnvis.d5", 5, "ab", 0, "a");
	tsnvis("strsnvis.d6", 6, "ab", 0, "a");
	tsnvis("strsnvis.d7", 7, "ab", 0, "a");

	/* strnvis truncation matrix (C116 pinned only full-size forms) */
	tnvis("strnvis.d0", 0, "a\x01", 0);
	tnvis("strnvis.d1", 1, "a\x01", 0);
	tnvis("strnvis.d2", 2, "a\x01", 0);
	tnvis("strnvis.d3", 3, "a\x01", 0);
	tnvis("strnvis.d4", 4, "a\x01", 0);
	tnvis("strnvis.d5", 5, "a\x01", 0);
	tnvis("strnvis.empty_d0", 0, "", 0);
	tnvis("strnvis.empty_d1", 1, "", 0);
	tnvis("strnvis.dq_d3", 3, "\"a", VIS_DQ);
	tnvis("strnvis.dq_d5", 5, "\"a", VIS_DQ | VIS_CSTYLE);

	/* strvisx / strsvisx / strsnvisx length-limited forms */
	memset(dst, 0, sizeof(dst));
	r = strvisx(dst, "a\x01" "b\x80", 4, 0);
	line("strvisx.len4", "%d", r);
	line_str("strvisx.len4.str", dst);
	memset(dst, 0, sizeof(dst));
	r = strvisx(dst, "a\x01" "b\x80", 2, 0);
	line("strvisx.len2", "%d", r);
	line_str("strvisx.len2.str", dst);
	memset(dst, 0, sizeof(dst));
	r = strsvisx(dst, "a b", 3, VIS_SP, "");
	line("strsvisx.sp", "%d", r);
	line_str("strsvisx.sp.str", dst);
	memset(dst, 0x41, sizeof(dst));
	errno = 0;
	r = strsnvisx(dst, 4, "a b c", 5, VIS_SP, "x");
	line("strsnvisx.d4", "%d/%d", r, errno);
	line_hex("strsnvisx.d4.bytes", dst, 8);
	memset(dst, 0, sizeof(dst));
	r = strsnvisx(dst, sizeof(dst), "a b c", 5, VIS_SP, "x");
	line("strsnvisx.full", "%d", r);
	line_str("strsnvisx.full.str", dst);

	/* strenvisx / strsenvisx conversion-error flag behaviour */
	memset(dst, 0, sizeof(dst));
	cerr = 9;
	errno = 0;
	r = strenvisx(dst, sizeof(dst), "a\x01", 2, 0, &cerr);
	line("strenvisx.cerr9", "%d/%d/%d", r, cerr, errno);
	line_str("strenvisx.cerr9.str", dst);
	memset(dst, 0, sizeof(dst));
	cerr = 9;
	errno = 0;
	r = strenvisx(dst, sizeof(dst), "a\x80", 2, 0, &cerr);
	line("strenvisx.hi_cerr9", "%d/%d/%d", r, cerr, errno);
	line_str("strenvisx.hi_cerr9.str", dst);
	memset(dst, 0, sizeof(dst));
	cerr = 0;
	r = strenvisx(dst, sizeof(dst), "a\x80", 2, 0, &cerr);
	line("strenvisx.hi_cerr0", "%d/%d", r, cerr);
	line_str("strenvisx.hi_cerr0.str", dst);
	memset(dst, 0, sizeof(dst));
	cerr = 1;
	r = strenvisx(dst, sizeof(dst), "ab", 2, 0, &cerr);
	line("strenvisx.cerr1", "%d/%d", r, cerr);
	line_str("strenvisx.cerr1.str", dst);
	memset(dst, 0x41, sizeof(dst));
	cerr = 9;
	errno = 0;
	r = strenvisx(dst, 3, "a\x01", 2, 0, &cerr);
	line("strenvisx.d3_cerr9", "%d/%d/%d", r, cerr, errno);
	line_hex("strenvisx.d3_cerr9.bytes", dst, 8);
	memset(dst, 0, sizeof(dst));
	cerr = 0;
	r = strsenvisx(dst, sizeof(dst), "ab", 2, 0, "a", &cerr);
	line("strsenvisx.extra", "%d/%d", r, cerr);
	line_str("strsenvisx.extra.str", dst);
	memset(dst, 0x41, sizeof(dst));
	cerr = 9;
	errno = 0;
	r = strsenvisx(dst, 3, "ab", 2, 0, "a", &cerr);
	line("strsenvisx.d3_cerr9", "%d/%d/%d", r, cerr, errno);
	line_hex("strsenvisx.d3_cerr9.bytes", dst, 8);

	/* strunvisx / strnunvisx (+ truncation) */
	memset(back, 0, sizeof(back));
	r = strunvisx(back, "a\\tb\\qc", 0);
	line("strunvisx.esc", "%d", r);
	line_hex("strunvisx.esc.bytes", back, 8);
	memset(back, 0x41, sizeof(back));
	r = strunvisx(back, "a\\tb", VIS_NOESCAPE);
	line("strunvisx.noesc", "%d", r);
	line_hex("strunvisx.noesc.bytes", back, 8);
	memset(back, 0x41, sizeof(back));
	r = strunvisx(back, "a\\040b", 0);
	line("strunvisx.oct", "%d", r);
	line_hex("strunvisx.oct.bytes", back, 8);
	{
		static const size_t ud[] = { 0, 1, 2, 3, 4, 5 };
		size_t i;
		for (i = 0; i < sizeof(ud) / sizeof(ud[0]); i++) {
			char nb[40], nb2[64];
			memset(back, 0x41, sizeof(back));
			errno = 0;
			r = strnunvisx(back, ud[i], "a\\tb", 0);
			snprintf(nb, sizeof(nb), "strnunvisx.d%zu", ud[i]);
			snprintf(nb2, sizeof(nb2), "%s.bytes", nb);
			line(nb, "%d/%d", r, errno);
			line_hex(nb2, back, 8);
		}
	}
	memset(back, 0x41, sizeof(back));
	errno = 0;
	r = strnunvis(back, 0, "");
	line("strnunvis.empty_d0", "%d/%d", r, errno);
	line_hex("strnunvis.empty_d0.bytes", back, 4);
	memset(back, 0x41, sizeof(back));
	errno = 0;
	r = strnunvis(back, 1, "");
	line("strnunvis.empty_d1", "%d/%d", r, errno);
	line_hex("strnunvis.empty_d1.bytes", back, 4);
	memset(back, 0x41, sizeof(back));
	errno = 0;
	r = strnunvis(back, 2, "a\\tb");
	line("strnunvis.d2", "%d/%d", r, errno);
	line_hex("strnunvis.d2.bytes", back, 8);

	/* stravis allocating form */
	out = NULL;
	errno = 0;
	r = stravis(&out, "a b\x80", VIS_SAFE);
	line("stravis.safe", "%d/%d", r, errno);
	if (out)
		line_hex("stravis.safe.bytes", out, (size_t)r);
	line_str("stravis.safe.str", out);
	free(out);
	out = NULL;
	r = stravis(&out, "x\ty", VIS_CSTYLE);
	line("stravis.cstyle", "%d", r);
	line_str("stravis.cstyle.str", out);
	free(out);
	out = NULL;
	r = stravis(&out, "", 0);
	line("stravis.empty", "%d", r);
	line("stravis.empty.nonnull", "%d", out != NULL);
	line("stravis.empty.byte0", "%d", out ? (unsigned char)out[0] : -1);
	free(out);
	out = NULL;
	errno = 0;
	r = stravis(&out, NULL, 0);
	line("stravis.nullsrc", "%d/%d", r, errno);
	line("stravis.nullsrc.nonnull", "%d", out != NULL);
	line("stravis.nullsrc.byte0", "%d", out ? (unsigned char)out[0] : -1);
	free(out);

	return c118_finish(argc, argv, "C118VP");
}
