/*-
 * X1 port note: Apple's tr source uses the private Libsystem symbol
 * __collate_lookup_l() for POSIX equivalence classes ([=x=]).  That symbol is
 * not exported by the ravynOS SDK's libsystem.  In the C/POSIX locale used by
 * the guest, every character is equivalent only to itself, which is exactly
 * what the FreeBSD fallback in str.c produces via strxfrm().  Provide that
 * behaviour locally rather than bending the Apple-derived tr source.
 * Apple: text_cmds/tr/str.c; host probe: C-locale equivalence classes.
 */

#include <xlocale.h>

void
__collate_lookup_l(const __darwin_wchar_t *wc, int *len, int *primary,
    int *secondary, locale_t locale)
{
	(void)locale;
	*len = 1;
	*primary = (int)wc[0];
	*secondary = -1;
}
