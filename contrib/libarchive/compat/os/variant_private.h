/*-
 * ravynOS B3: <os/variant_private.h> compatibility shim.
 *
 * Apple's libarchive uses os_variant_has_internal_content() to gate internal
 * test hooks (CALL_TEST_HOOK).  ravynOS has no internal OS variants, so report
 * false; the hooks are test-only and become no-ops.  This lets Apple's
 * archive_hooks.c compile with no changes to Apple-derived code.
 */
#ifndef B3_COMPAT_OS_VARIANT_PRIVATE_H
#define B3_COMPAT_OS_VARIANT_PRIVATE_H

#include <stdbool.h>

static inline bool
os_variant_has_internal_content(const char *identifier)
{
	(void)identifier;
	return false;
}

#endif /* B3_COMPAT_OS_VARIANT_PRIVATE_H */
