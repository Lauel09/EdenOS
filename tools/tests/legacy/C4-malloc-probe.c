/*
 * C4-malloc-probe.c — parity probe for the remaining Apple libmalloc
 * malloc_type_* entry points.  No pointers or ASLR-dependent values are
 * printed: all results are booleans, sizes and errno values.
 */
#include <dlfcn.h>
#include <errno.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

typedef int (*pm_t)(void **, size_t, size_t, unsigned long long);
typedef void *(*zm_t)(void *, size_t, unsigned long long);
typedef void *(*zr_t)(void *, void *, size_t, unsigned long long);

int
main(void)
{
	pm_t pm = (pm_t)dlsym(RTLD_DEFAULT, "malloc_type_posix_memalign");
	zm_t zm = (zm_t)dlsym(RTLD_DEFAULT, "malloc_type_zone_malloc");
	zr_t zr = (zr_t)dlsym(RTLD_DEFAULT, "malloc_type_zone_realloc");
	void *(*default_zone)(void) = (void *(*)(void))dlsym(RTLD_DEFAULT, "malloc_default_zone");
	void *zone = default_zone ? default_zone() : NULL;
	void *p = NULL;
	int rc;

	setvbuf(stdout, NULL, _IONBF, 0);
	printf("C4-MALLOC-BEG\n");
	printf("syms=%d%d%d\n", !!pm, !!zm, !!zr);
	rc = pm ? pm(&p, 16, 32, 0) : 999;
	printf("posix_memalign/rc=%d aligned=%d nonnull=%d\n", rc,
	    (p != NULL && ((uintptr_t)p % 16) == 0), p != NULL);
	if (p != NULL) {
		memset(p, 0x5a, 32);
		printf("posix_memalign/wrote=%d\n", ((unsigned char *)p)[31] == 0x5a);
	}
	void *q = zm ? zm(zone, 32, 0) : NULL;
	printf("zone_malloc/nonnull=%d\n", q != NULL);
	if (q != NULL) {
		memset(q, 0x5a, 32);
		printf("zone_malloc/wrote=%d\n", ((unsigned char *)q)[31] == 0x5a);
	}
	void *r = zr ? zr(zone, q, 64, 0) : NULL;
	printf("zone_realloc/nonnull=%d preserved=%d\n", r != NULL,
	    (r != NULL && ((unsigned char *)r)[31] == 0x5a));
	free(r);
	free(p);
	printf("C4-MALLOC-END\n");
	return 0;
}
