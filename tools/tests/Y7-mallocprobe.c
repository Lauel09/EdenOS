/* Y7-mallocprobe.c — libmalloc introspection parity (item 4).
 * Prints deterministic *invariants* (allocator-specific raw sizes are not
 * compared; Apple documents rounding, not exact byte counts). */
#include <stdio.h>
#include <stdlib.h>
#include <malloc/malloc.h>

int main(void)
{
    static const size_t sizes[] = { 1, 15, 16, 17, 31, 32, 33, 64, 100, 1000, 4096 };
    for (unsigned i = 0; i < sizeof(sizes)/sizeof(sizes[0]); i++) {
        size_t n = sizes[i];
        void *p = malloc(n);
        size_t ms = malloc_size(p);
        size_t gs = malloc_good_size(n);
        printf("malloc %5zu size_ge=%d good_ge=%d good_idem=%d zone=%d\n",
               n, ms >= n, gs >= n, malloc_good_size(gs) == gs,
               malloc_zone_from_ptr(p) != NULL);
        free(p);
    }
    malloc_zone_t *z = malloc_default_zone();
    printf("default_zone nonnull=%d name=%s\n", z != NULL,
           (z && z->zone_name) ? z->zone_name : "(null)");
    void *p = malloc_zone_malloc(z, 256);
    printf("zone_malloc size_ge=%d\n", malloc_size(p) >= 256);
    p = malloc_zone_realloc(z, p, 512);
    printf("zone_realloc size_ge=%d\n", malloc_size(p) >= 512);
    malloc_zone_free(z, p);
    printf("Y7_MALLOCPROBE_DONE\n");
    return 0;
}
