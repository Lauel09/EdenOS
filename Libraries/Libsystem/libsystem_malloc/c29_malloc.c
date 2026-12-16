/*
 * C29: libsystem_malloc export gaps vs host SDK .tbd (arm64-macos).
 *
 * Host-probe facts (tools/tests/C29-probe.c, macOS 26.3.1 arm64) and
 * Apple libmalloc (src/malloc.c, APSL 2.0):
 *   malloc_zone_malloc_with_options rejects non-power-of-two align
 *   and size%align!=0 with NULL; align 0 and NULL zone use defaults;
 *   MALLOC_ZONE_MALLOC_OPTION_CLEAR (1) zeroes.  Typed variants
 *   ignore the type tag for the returned storage (same fallback as
 *   Y7mallocType.c).  malloc_zero_on_free_disable is void.
 *   malloc_engaged_secure_allocator reports 1 on macOS 26.3.1 arm64
 *   in every environment probed (C214 host probe, 12/12 runs).
 *   malloc_memorypressure_mask_* are unsigned long data symbols
 *   observed as 0xf0000037 on the host.
 *
 * SPDX-License-Identifier: MPL-2.0
 */
#include <stddef.h>
#include <stdint.h>
#include <string.h>

struct _malloc_zone_t;
typedef struct _malloc_zone_t malloc_zone_t;

extern void *malloc_zone_malloc(malloc_zone_t *, size_t);
extern void *malloc_zone_calloc(malloc_zone_t *, size_t, size_t);
extern void *malloc_zone_memalign(malloc_zone_t *, size_t, size_t);
extern void malloc_zone_free(malloc_zone_t *, void *);
extern malloc_zone_t *malloc_zone_from_ptr(const void *);
extern malloc_zone_t *malloc_default_zone(void);

typedef unsigned long long malloc_type_id_t;
typedef uint64_t malloc_zone_malloc_options_t;

#define C29_OPTION_CLEAR 1ULL
#define C29_DEFAULT_ALIGN ((size_t)sizeof(void *))

unsigned long malloc_memorypressure_mask_default_4libdispatch = 0xf0000037UL;
unsigned long malloc_memorypressure_mask_msl_4libdispatch = 0xf0000037UL;

static int
c29_align_valid(size_t align, size_t size)
{
	if (align == 0 || align == C29_DEFAULT_ALIGN)
		return 1;
	if ((align & (align - 1)) != 0)
		return 0;
	if ((size & (align - 1)) != 0)
		return 0;
	return 1;
}

static void *
c29_zone_malloc_with_options(malloc_zone_t *zone, size_t align, size_t size,
    malloc_zone_malloc_options_t options)
{
	void *ptr;

	if (!c29_align_valid(align, size))
		return NULL;
	if (zone == NULL)
		zone = malloc_default_zone();
	if (align > C29_DEFAULT_ALIGN) {
		ptr = malloc_zone_memalign(zone, align, size);
		if (ptr != NULL && (options & C29_OPTION_CLEAR) != 0)
			memset(ptr, 0, size);
		return ptr;
	}
	if ((options & C29_OPTION_CLEAR) != 0)
		return malloc_zone_calloc(zone, 1, size);
	return malloc_zone_malloc(zone, size);
}

void *
malloc_zone_malloc_with_options(malloc_zone_t *zone, size_t align,
    size_t size, malloc_zone_malloc_options_t options)
{
	return c29_zone_malloc_with_options(zone, align, size, options);
}

void *
malloc_zone_malloc_with_options_np(malloc_zone_t *zone, size_t align,
    size_t size, malloc_zone_malloc_options_t options)
{
	return c29_zone_malloc_with_options(zone, align, size, options);
}

void *
malloc_type_zone_malloc_with_options(malloc_zone_t *zone, size_t align,
    size_t size, malloc_type_id_t type_id,
    malloc_zone_malloc_options_t options)
{
	(void)type_id;
	return c29_zone_malloc_with_options(zone, align, size, options);
}

void *
malloc_type_zone_malloc_with_options_internal(malloc_zone_t *zone,
    size_t align, size_t size, malloc_type_id_t type_id,
    malloc_zone_malloc_options_t options)
{
	(void)type_id;
	return c29_zone_malloc_with_options(zone, align, size, options);
}

void *
malloc_type_zone_calloc(malloc_zone_t *zone, size_t count, size_t size,
    malloc_type_id_t type_id)
{
	(void)type_id;
	if (zone == NULL)
		zone = malloc_default_zone();
	return malloc_zone_calloc(zone, count, size);
}

void *
malloc_type_zone_memalign(malloc_zone_t *zone, size_t alignment,
    size_t size, malloc_type_id_t type_id)
{
	(void)type_id;
	if (zone == NULL)
		zone = malloc_default_zone();
	return malloc_zone_memalign(zone, alignment, size);
}

void *
malloc_type_zone_valloc(malloc_zone_t *zone, size_t size,
    malloc_type_id_t type_id)
{
	extern void *malloc_zone_valloc(malloc_zone_t *, size_t);
	(void)type_id;
	if (zone == NULL)
		zone = malloc_default_zone();
	return malloc_zone_valloc(zone, size);
}

void
malloc_type_zone_free(malloc_zone_t *zone, void *ptr,
    malloc_type_id_t type_id)
{
	(void)type_id;
	if (ptr == NULL)
		return;
	if (zone == NULL)
		zone = malloc_zone_from_ptr(ptr);
	malloc_zone_free(zone, ptr);
}

void
malloc_type_free(void *ptr, malloc_type_id_t type_id)
{
	(void)type_id;
	if (ptr == NULL)
		return;
	malloc_zone_free(malloc_zone_from_ptr(ptr), ptr);
}

/* The host traps (EXC_BREAKPOINT) inside this function for both the
 * default and a created zone under either calling convention we
 * probed; its contract is INFO_NEEDED.  Eden zones have no wrapper
 * layer, so the identity result is the faithful guest answer. */
extern void __eden_unimpl_report(const char *, const char *);

malloc_zone_t *
malloc_get_wrapped_zone(malloc_zone_t *zone)
{
	static int reported;

	if (!reported) {
		reported = 1;
		__eden_unimpl_report("libsystem_malloc",
		    "malloc_get_wrapped_zone");
	}
	return zone;
}

static int c29_zero_on_free_disabled;

void
malloc_zero_on_free_disable(void)
{
	c29_zero_on_free_disabled = 1;
}

int
malloc_engaged_secure_allocator(void)
{
	return 1;
}

struct c29_sanitizer_poison;
static const struct c29_sanitizer_poison *c29_sanitizer_storage;
static char c29_sanitizer_fallback_storage[8];

int
malloc_sanitizer_is_enabled(void)
{
	return 0;
}

const struct c29_sanitizer_poison *
malloc_sanitizer_get_functions(void)
{
	return c29_sanitizer_storage != NULL
	    ? c29_sanitizer_storage
	    : (const struct c29_sanitizer_poison *)c29_sanitizer_fallback_storage;
}

void
malloc_sanitizer_set_functions(const struct c29_sanitizer_poison *s)
{
	c29_sanitizer_storage = s;
}

int
malloc_variant_is_debug_4test(void)
{
	return 0;
}

int
malloc_allows_internal_security_4test(void)
{
	return 0;
}
