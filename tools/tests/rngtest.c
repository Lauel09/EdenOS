/*
 * D10 entropy check, run in the guest.  arc4random() goes through
 * libsystem_c -> ccrng() (libdyld) -> getentropy(2); the zero-filling stub
 * it replaces made every buffer below all zeros and arc4random_uniform()
 * always 0.  Prints RNG-OK only when two draws are non-zero and differ and
 * arc4random_uniform() produces more than one value.
 */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
#include <sys/random.h>

static int
all_zero(const unsigned char *b, size_t n)
{
	for (size_t i = 0; i < n; i++)
		if (b[i])
			return 0;
	return 1;
}

int
main(void)
{
	unsigned char a[32], b[32], k[32];
	int seen[16] = {0}, distinct = 0;

	arc4random_buf(a, sizeof(a));
	arc4random_buf(b, sizeof(b));
	if (getentropy(k, sizeof(k)) != 0) {
		printf("RNG-FAIL getentropy\n");
		return 1;
	}
	for (int i = 0; i < 64; i++)
		seen[arc4random_uniform(16)] = 1;
	for (int i = 0; i < 16; i++)
		distinct += seen[i];

	printf("rng: a=%02x%02x%02x%02x b=%02x%02x%02x%02x k=%02x%02x%02x%02x uniform16-distinct=%d\n",
	    a[0], a[1], a[2], a[3], b[0], b[1], b[2], b[3], k[0], k[1], k[2], k[3], distinct);
	if (all_zero(a, sizeof(a)) || all_zero(b, sizeof(b)) || all_zero(k, sizeof(k)) ||
	    memcmp(a, b, sizeof(a)) == 0 || distinct < 2) {
		printf("RNG-FAIL\n");
		return 1;
	}
	printf("RNG-OK\n");
	return 0;
}
