/*
 * D7: libmalloc export-gap batch 11 (host probe D7-probe11.c).
 *   malloc_get_thread_options() -> 0 initially
 *   malloc_set_thread_options(0) -> void
 *   malloc_type_aligned_alloc(16,16,NULL) -> non-NULL aligned storage
 * Apple: libmalloc (APSL 2.0); the typed allocator uses the C11 aligned_alloc
 * primitive with an unused malloc_type_t tag (no corecrypto).
 */
#include <stdint.h>
#include <stdlib.h>

static uint64_t d7_thread_options;

uint64_t
malloc_get_thread_options(void)
{
	return d7_thread_options;
}

void
malloc_set_thread_options(uint64_t options)
{
	d7_thread_options = options;
}

void *
malloc_type_aligned_alloc(size_t alignment, size_t size, void *type)
{
	(void)type;
	return aligned_alloc(alignment, size);
}
