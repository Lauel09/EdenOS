/* D0 diagnostic: category loading / locale data availability in the guest. */
#include <locale.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <errno.h>
#include <unistd.h>
#include <sys/stat.h>

int
main(void)
{
	struct lconv *lc;
	struct stat st;
	const char *p;
	char buf[64];

	errno = 0;
	p = setlocale(LC_ALL, "en_US.UTF-8");
	printf("D0P-ALL=%s errno=%d\n", p ? p : "(null)", errno);
	printf("D0P-NUMCAT=%s MONCAT=%s COLLCAT=%s CTYPECAT=%s\n",
	    setlocale(LC_NUMERIC, NULL), setlocale(LC_MONETARY, NULL),
	    setlocale(LC_COLLATE, NULL), setlocale(LC_CTYPE, NULL));
	errno = 0;
	p = setlocale(LC_NUMERIC, "en_US.UTF-8");
	printf("D0P-SETNUM=%s errno=%d\n", p ? p : "(null)", errno);
	lc = localeconv();
	printf("D0P-DECIMAL=%s THOUSANDS=%s GROUP=%s\n",
	    lc->decimal_point, lc->thousands_sep, lc->grouping);
	printf("D0P-ACCESS=%d\n", access("/usr/share/locale/en_US.UTF-8/LC_NUMERIC", F_OK));
	if (stat("/usr/share/locale/en_US.UTF-8/LC_NUMERIC", &st) == 0)
		printf("D0P-STAT=%ld\n", (long)st.st_size);
	else
		printf("D0P-STAT=none errno=%d\n", errno);
	snprintf(buf, sizeof(buf), "/usr/share/locale/en_US.UTF-8/LC_COLLATE");
	printf("D0P-COLLSTAT=%d\n", stat(buf, &st) == 0 ? (int)st.st_size : -1);
	return (0);
}
