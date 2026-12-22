/*
 * A7 UTF-8 locale probe.  Exercises the setlocale(3)/wcwidth(3)/mbstowcs(3)
 * surface an unmodified Mac binary uses.  Ground truth: Apple open source
 * (FreeBSD-derived libc locale) + host SDK, confirmed by running this exact
 * probe on the macOS host and comparing with the guest.
 */
#include <locale.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <wchar.h>

#define P(tag, fmt, v) do { printf(tag "=" fmt "\n", (v)); fflush(stdout); } while (0)

int
main(void)
{
	const char *r;
	wchar_t w[16];
	size_t n;

	r = setlocale(LC_ALL, "en_US.UTF-8");
	P("A7LC-ENUS", "%s", r ? r : "NULL");
	r = setlocale(LC_ALL, "C.UTF-8");
	P("A7LC-CUTF8", "%s", r ? r : "NULL");
	r = setlocale(LC_CTYPE, "en_US.UTF-8");
	P("A7LC-CTYPE", "%s", r ? r : "NULL");

	P("A7WC-ASCII", "%d", wcwidth(L'A'));
	P("A7WC-LATIN1", "%d", wcwidth((wchar_t)0x00e9));
	P("A7WC-CJK", "%d", wcwidth((wchar_t)0x4e16));
	P("A7WC-HIRAGANA", "%d", wcwidth((wchar_t)0x3042));

	/* "A" + U+00E9 (é) + U+4E16 (世) */
	n = mbstowcs(w, "A\xc3\xa9\xe4\xb8\x96", 16);
	P("A7MBS-N", "%zu", n);
	P("A7MBS-W1", "%x", (unsigned)(n > 0 ? w[0] : 0));
	P("A7MBS-W2", "%x", (unsigned)(n > 1 ? w[1] : 0));
	P("A7MBS-W3", "%x", (unsigned)(n > 2 ? w[2] : 0));
	return 0;
}
