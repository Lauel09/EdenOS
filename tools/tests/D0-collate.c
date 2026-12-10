/* D0: collation parity probe.  The same source builds for the Apple host and
 * the ravynOS guest; output is compared byte-for-byte by D0-ext-gate.sh.
 * Sorts C8's ten ASCII words and ten accented words with strcoll(). */
#include <locale.h>
#include <stdio.h>
#include <string.h>

static const char *words[10] = {
	"apple", "Banana", "cherry", "Date", "elderberry",
	"Fig", "grape", "Honeydew", "kiwi", "Lemon"
};
static const char *accented[10] = {
	"café", "Café", "naïve", "résumé", "Ångström",
	"über", "zürich", "éclair", "øre", "straße"
};

/* The guest serial console strips the high bit of non-ASCII bytes, so print
 * each sorted word as its UTF-8 byte hex instead of raw text. */
static void
phex(const char *s)
{
	const unsigned char *p = (const unsigned char *)s;

	for (; *p; p++)
		printf("%02x", *p);
}

static void
sort_and_print(const char *label, const char **v, int n)
{
	int i, j;

	for (i = 1; i < n; i++) {
		const char *x = v[i];
		j = i - 1;
		while (j >= 0 && strcoll(v[j], x) > 0) {
			v[j + 1] = v[j];
			j--;
		}
		v[j + 1] = x;
	}
	printf("D0C-%s=", label);
	for (i = 0; i < n; i++) {
		if (i)
			printf(" ");
		phex(v[i]);
	}
	printf("\n");
}

int
main(void)
{
	if (setlocale(LC_ALL, "en_US.UTF-8") == NULL) {
		printf("D0C-SETLOCALE=(null)\n");
		return (1);
	}
	printf("D0C-SETLOCALE=%s\n", setlocale(LC_ALL, NULL));
	sort_and_print("ASCII", words, 10);
	sort_and_print("ACCENT", accented, 10);
	return (0);
}
