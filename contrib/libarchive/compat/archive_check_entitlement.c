/*-
 * ravynOS B3: replacement for Apple's archive_check_entitlement.c.
 *
 * Apple's implementation reads the com.apple.libarchive.{formats,filters}
 * entitlements from the process via Security/SecTask.h, which ravynOS does
 * not provide.  Apple's own code allows every format/filter when the process
 * has no entitlement table (see `if (!currentSet) value = true;`), so a
 * ravynOS process -- which has no entitlements -- behaves exactly like this
 * trivial implementation.  This avoids linking Security.framework while
 * preserving Apple's observable behavior.
 */
#include "archive_check_entitlement.h"

bool
archive_allow_entitlement_format(const char *format)
{
	(void)format;
	return true;
}

bool
archive_allow_entitlement_filter(const char *filter)
{
	(void)filter;
	return true;
}

void
archive_entitlement_cleanup(void)
{
}
