/* SPDX-License-Identifier: MPL-2.0 */
/*
 * C155: collation parity probe.  Same source builds for the macOS host and
 * the ravynOS guest; C155-build.sh --golden records the host output and the
 * guest must match it line for line.
 *
 * Facts only: strcoll/wcscoll signs and raw differences, strxfrm/wcsxfrm
 * bytes, return lengths and truncation behavior.  No expected values are
 * written here; the host golden is the reference.
 */
#include <locale.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <wchar.h>

#include "C155-probe.h"

static const char *strs[] = {
	"",
	"a", "A", "b", "B",
	"0", "9", " ", "-", "!", "~",
	"apple", "Apple", "banana",
	"a-b", "ab", "a b",
	"\xC3\xA9",		/* é */
	"e", "E", "\xC3\x89",	/* É */
	"\xC3\xBC",		/* ü */
	"u",
	"caf\xC3\xA9", "cafe",
	"\xE6\x97\xA5\xE6\x9C\xAC\xE8\xAA\x9E",	/* 日本語 */
};
#define NSTRS ((int)(sizeof(strs) / sizeof(strs[0])))

/* Full pairwise matrix is printed only for these indices. */
static const int pairidx[] = { 1, 2, 11, 12, 13, 7, 8, 17, 18, 25 };
#define NPAIR ((int)(sizeof(pairidx) / sizeof(pairidx[0])))

static int
sign(int v)
{
	return v < 0 ? -1 : v > 0 ? 1 : 0;
}

static void
hexbuf(const void *p, size_t n, char *out, size_t outsz)
{
	const unsigned char *b = p;
	size_t i, off = 0;

	out[0] = 0;
	for (i = 0; i < n && off + 3 < outsz; i++)
		off += (size_t)snprintf(out + off, outsz - off, "%02x", b[i]);
}

static void
probe_xfrm(const char *tag, const char *s, int idx)
{
	char name[160], hex[3 * 512 + 1];
	char buf[512];
	size_t n;

	n = strxfrm(buf, s, sizeof(buf));
	hexbuf(buf, n < sizeof(buf) ? n : sizeof(buf) - 1, hex, sizeof(hex));
	snprintf(name, sizeof(name), "%s.xfrm.%d", tag, idx);
	line(name, "%zu %s", n, hex);

	/* truncation: len 1 must write only the terminator */
	memset(buf, 'Q', sizeof(buf));
	n = strxfrm(buf, s, 1);
	snprintf(name, sizeof(name), "%s.xfrm1.%d", tag, idx);
	line(name, "%zu %c", n, buf[0]);
	/* truncation: len 3 keeps at most 2 bytes plus terminator */
	memset(buf, 'Q', sizeof(buf));
	n = strxfrm(buf, s, 3);
	hexbuf(buf, 3, hex, sizeof(hex));
	snprintf(name, sizeof(name), "%s.xfrm3.%d", tag, idx);
	line(name, "%zu %s", n, hex);
}

static void
probe_wxfrm(const char *tag, const wchar_t *s, int idx)
{
	wchar_t buf[512];
	char name[160], hex[3 * 512 * sizeof(wchar_t) + 1];
	size_t n;

	n = wcsxfrm(buf, s, 512);
	hexbuf(buf, (n < 512 ? n : 511) * sizeof(wchar_t), hex, sizeof(hex));
	snprintf(name, sizeof(name), "%s.wxfrm.%d", tag, idx);
	line(name, "%zu %s", n, hex);
}

static void
probe_locale(const char *locname, const char *tag)
{
	wchar_t ws[NSTRS][64];
	char *setres;
	int i, j;

	setres = setlocale(LC_ALL, locname);
	line(tag, "setlocale %d [%s]", setres != NULL, setres ? esc(setres) : "null");

	if (setres == NULL)
		return;

	for (i = 0; i < NSTRS; i++) {
		size_t k = mbstowcs(ws[i], strs[i], 63);
		if (k == (size_t)-1)
			ws[i][0] = 0;
		else
			ws[i][k] = 0;
	}

	for (i = 0; i < NSTRS; i++) {
		probe_xfrm(tag, strs[i], i);
		probe_wxfrm(tag, ws[i], i);
	}

	for (i = 0; i < NPAIR; i++) {
		for (j = 0; j < NPAIR; j++) {
			const char *a = strs[pairidx[i]], *b = strs[pairidx[j]];
			int idx = i * NPAIR + j;
			char name[160];

			snprintf(name, sizeof(name), "%s.coll.%d", tag, idx);
			line(name, "%d %d", sign(strcoll(a, b)), strcoll(a, b));
			snprintf(name, sizeof(name), "%s.wcoll.%d", tag, idx);
			line(name, "%d %d", sign(wcscoll(ws[pairidx[i]], ws[pairidx[j]])),
			    wcscoll(ws[pairidx[i]], ws[pairidx[j]]));
		}
	}

	/* sign agreement: strcmp of the transforms == sign of strcoll */
	for (i = 0; i < NPAIR; i++) {
		for (j = i + 1; j < NPAIR; j++) {
			char xa[512], xb[512], name[160];
			const char *a = strs[pairidx[i]], *b = strs[pairidx[j]];

			strxfrm(xa, a, sizeof(xa));
			strxfrm(xb, b, sizeof(xb));
			snprintf(name, sizeof(name), "%s.agree.%d.%d", tag, i, j);
			line(name, "%d",
			    sign(strcmp(xa, xb)) == sign(strcoll(a, b)));
		}
	}
}

int
main(int argc, char **argv)
{
	probe_locale("C", "c");
	probe_locale("POSIX", "posix");
	probe_locale("en_US.UTF-8", "enus");
	probe_locale("C.UTF-8", "cutf8");

	return c155_finish(argc, argv, "C155");
}
