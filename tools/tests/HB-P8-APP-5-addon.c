/*
 * SPDX-License-Identifier: MPL-2.0
 *
 * HB-P8-APP-5-addon.c -- Unsigned MH_BUNDLE (.node) compiled with
 * -bundle -undefined dynamic_lookup -Wl,-fixup_chains to exercise:
 *   1. LC_DYLD_CHAINED_FIXUPS rebase + bind chains
 *   2. Flat dynamic lookup into host-exported napi_* symbol
 *   3. Weak-import missing symbol resolving cleanly to NULL
 *   4. FREEDOM dyld codesign no-op (no LC_CODE_SIGNATURE)
 */

#include <stddef.h>
#include <stdint.h>
#include <string.h>

/* Host-exported symbol resolved via -undefined dynamic_lookup */
extern int napi_eden_host_add(int a, int b);

/* Intentionally absent weak-import symbol (must bind to NULL without abort) */
extern void eden_nonexistent_weak_sym(void) __attribute__((weak_import));

/* Static pointers in __DATA to guarantee chained rebase entries */
static const char kMagicTag[] = "eden-chained-fixup-ok";
static const char *g_rebased_ptr = kMagicTag;
static const char *g_rebased_offset_ptr = kMagicTag + 5;

__attribute__((visibility("default")))
int addon_entry(int *out_sum, int *out_weak_is_null, int *out_rebase_ok)
{
    int sum = napi_eden_host_add(19, 23);
    int weak_null = (eden_nonexistent_weak_sym == NULL) ? 1 : 0;
    int rebase_ok = (g_rebased_ptr != NULL &&
                     strcmp(g_rebased_ptr, "eden-chained-fixup-ok") == 0 &&
                     g_rebased_offset_ptr != NULL &&
                     strcmp(g_rebased_offset_ptr, "chained-fixup-ok") == 0) ? 1 : 0;

    if (out_sum)
        *out_sum = sum;
    if (out_weak_is_null)
        *out_weak_is_null = weak_null;
    if (out_rebase_ok)
        *out_rebase_ok = rebase_ok;

    return (sum == 42 && weak_null == 1 && rebase_ok == 1) ? 0 : 1;
}
