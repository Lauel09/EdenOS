/*
 * SPDX-License-Identifier: MPL-2.0
 *
 * HB-P8-APP-5-helper.c -- Minimal child helper binary spawned 6 times by
 * HB-P8-APP-5-probe to measure helper launch latency with dyld_shared_cache.
 */

#include <stddef.h>
#include <stdint.h>
#include <stdio.h>

extern int32_t __isPlatformVersionAtLeast(uint32_t platform,
                                          uint32_t major,
                                          uint32_t minor,
                                          uint32_t subminor);
extern const void *_dyld_get_shared_cache_range(size_t *length);

int main(void)
{
    size_t cache_len = 0;
    const void *cache_base = _dyld_get_shared_cache_range(&cache_len);
    int32_t ver_ok = __isPlatformVersionAtLeast(1, 14, 0, 0);
    if (!ver_ok)
        return 2;
    /* Return 0 even if cache_base is checked separately in parent; keep helper fast */
    (void)cache_base;
    return 0;
}
