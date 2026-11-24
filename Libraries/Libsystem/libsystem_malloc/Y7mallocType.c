/*
 * Y7mallocType.c - Apple malloc_type_* ABI entry points.
 *
 * Apple's libmalloc exports malloc_type_malloc/calloc/realloc/valloc as the
 * typed counterparts of malloc/calloc/realloc/valloc.  The malloc_type_id_t
 * argument only tags allocations for malloc history/statistics; it does not
 * change the returned pointer or its size.  ravyn's allocator does not collect
 * per-type statistics, so the faithful observable behaviour is to ignore the
 * tag and delegate to the corresponding untyped allocation.  Apple's SDK
 * also back-deploys these as weak imports with exactly this fallback
 * (MacOSX.sdk/usr/include/malloc/_malloc.h:70-115).
 *
 * Apple: MacOSX.sdk/usr/lib/system/libcommonCrypto.tbd sibling
 *        libsystem_malloc.tbd exports _malloc_type_{malloc,calloc,realloc,valloc};
 *        MacOSX.sdk/usr/include/malloc/_malloc_type.h:30
 *        (typedef unsigned long long malloc_type_id_t).
 * host probe: tools/tests/Y7-libprobe.c.
 */
#include <malloc/malloc.h>
#include <stdlib.h>

typedef unsigned long long malloc_type_id_t;

void *
malloc_type_malloc(size_t size, malloc_type_id_t type_id)
{
	(void)type_id;
	return malloc(size);
}

void *
malloc_type_calloc(size_t count, size_t size, malloc_type_id_t type_id)
{
	(void)type_id;
	return calloc(count, size);
}

void *
malloc_type_realloc(void *ptr, size_t size, malloc_type_id_t type_id)
{
	(void)type_id;
	return realloc(ptr, size);
}

void *
malloc_type_valloc(size_t size, malloc_type_id_t type_id)
{
	(void)type_id;
	return valloc(size);
}

/*
 * C4: the next host-ranked libmalloc gaps.  SDK _malloc.h/malloc.h's
 * *_backdeploy() helpers define the semantics when the typed symbol is
 * absent: ignore the type tag and call the untyped equivalent.  Host probe
 * 2026-11-24 (tools/tests/C4-malloc-probe.c) confirms alignment, writes and
 * zone realloc preservation; a NULL zone is not valid on the host either.
 */
int
malloc_type_posix_memalign(void **memptr, size_t alignment, size_t size,
    malloc_type_id_t type_id)
{
	(void)type_id;
	return posix_memalign(memptr, alignment, size);
}

void *
malloc_type_zone_malloc(malloc_zone_t *zone, size_t size,
    malloc_type_id_t type_id)
{
	(void)type_id;
	return malloc_zone_malloc(zone, size);
}

void *
malloc_type_zone_realloc(malloc_zone_t *zone, void *ptr, size_t size,
    malloc_type_id_t type_id)
{
	(void)type_id;
	return malloc_zone_realloc(zone, ptr, size);
}
