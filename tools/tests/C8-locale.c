/* C8: host/guest locale behaviour probe.
 *
 * Build unchanged for the Apple host and for the ravynOS guest; the gate
 * compares the two outputs byte for byte.  The fixed struct tm makes
 * strftime("%c") independent of wall-clock time and TZ. */
#include <locale.h>
#include <stdio.h>
#include <string.h>
#include <time.h>

static void
pstr(const char *key, const char *val)
{
	printf("C8L-%s=%s\n", key, val != NULL ? val : "(null)");
}

static void
pnum(const char *key, int val)
{
	printf("C8L-%s=%d\n", key, val);
}

static void
pgroup(const char *key, const char *g)
{
	int i;

	printf("C8L-%s=", key);
	if (g == NULL || *g == '\0') {
		printf("0\n");
		return;
	}
	for (i = 0; g[i] != '\0'; i++)
		printf("%s%d", i ? ";" : "", (int)(unsigned char)g[i]);
	printf("\n");
}

int
main(void)
{
	static const char *words[10] = {
		"apple", "Banana", "cherry", "Date", "elderberry",
		"Fig", "grape", "Honeydew", "kiwi", "Lemon"
	};
	struct tm tm;
	struct lconv *lc;
	char buf[256];
	const char *res;
	int i, j;

	res = setlocale(LC_ALL, "en_US.UTF-8");
	pstr("SETLOCALE", res);

	memset(&tm, 0, sizeof(tm));
	tm.tm_sec = 54;
	tm.tm_min = 33;
	tm.tm_hour = 18;
	tm.tm_mday = 24;
	tm.tm_mon = 10;		/* November */
	tm.tm_year = 126;	/* 2026 */
	tm.tm_wday = 2;		/* Tuesday */
	tm.tm_yday = 327;
	tm.tm_isdst = 0;
	if (strftime(buf, sizeof(buf), "%c", &tm) == 0)
		strcpy(buf, "(strftime failed)");
	pstr("STRFTIME", buf);

	lc = localeconv();
	pstr("DECIMAL_POINT", lc->decimal_point);
	pstr("THOUSANDS_SEP", lc->thousands_sep);
	pgroup("GROUPING", lc->grouping);
	pstr("INT_CURR_SYMBOL", lc->int_curr_symbol);
	pstr("CURRENCY_SYMBOL", lc->currency_symbol);
	pstr("MON_DECIMAL_POINT", lc->mon_decimal_point);
	pstr("MON_THOUSANDS_SEP", lc->mon_thousands_sep);
	pgroup("MON_GROUPING", lc->mon_grouping);
	pstr("POSITIVE_SIGN", lc->positive_sign);
	pstr("NEGATIVE_SIGN", lc->negative_sign);
	pnum("INT_FRAC_DIGITS", lc->int_frac_digits);
	pnum("FRAC_DIGITS", lc->frac_digits);
	pnum("P_CS_PRECEDES", lc->p_cs_precedes);
	pnum("P_SEP_BY_SPACE", lc->p_sep_by_space);
	pnum("N_CS_PRECEDES", lc->n_cs_precedes);
	pnum("N_SEP_BY_SPACE", lc->n_sep_by_space);
	pnum("P_SIGN_POSN", lc->p_sign_posn);
	pnum("N_SIGN_POSN", lc->n_sign_posn);

	/* Stable insertion sort with strcoll: a byte sort is not enough for
	 * Apple's en_US collation rules. */
	for (i = 1; i < 10; i++) {
		const char *v = words[i];
		j = i - 1;
		while (j >= 0 && strcoll(words[j], v) > 0) {
			words[j + 1] = words[j];
			j--;
		}
		words[j + 1] = v;
	}
	printf("C8L-COLL=");
	for (i = 0; i < 10; i++)
		printf("%s%s", i ? " " : "", words[i]);
	printf("\n");
	return (0);
}
