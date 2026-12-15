/*
 * C50: libsystem_info export gaps vs host SDK .tbd (arm64-macos).
 *
 * Host-probe facts (tools/tests/C50-probe.c, macOS host golden
 * tools/tests/C50-probe.host.txt):
 *   _si_module_allows_caching(NULL) returns 0.
 *   _si_set_path_check(NULL) returns without trapping.
 *
 * si_module_allows_caching follows Apple Libinfo si_module.c:
 * a module allows caching when it is non-NULL and has a validity check.
 *
 * SPDX-License-Identifier: MPL-2.0
 */
#include "Libinfo/libinfo_common.h"
#include "si_module.h"

#include <errno.h>
#include <uuid/uuid.h>

int _ds_running(void);

LIBINFO_EXPORT
int
si_module_allows_caching(si_mod_t *si)
{
	return si != NULL && si->vtable->sim_is_valid != NULL;
}

/*
 * DirectoryService is not part of the Eden guest (ds_module.c is built only
 * with DS_AVAILABLE), so OpenDirectory is never running there.  The symbol
 * stays exported for binaries that query it.
 */
LIBINFO_EXPORT
int
_ds_running(void)
{
	return 0;
}

/*
 * getsgroups_np/getwgroups_np (SDK: unistd.h). Host probe
 * (tools/tests/C115-mprobe.c): -1/EOPNOTSUPP with *ngroups unchanged
 * for zero, NULL and random UUIDs, and for a NULL ngroups pointer.
 * DirectoryService is absent here just as on the probe host
 * (dscl fails eServerError there), so no UUID can resolve; a valid
 * user's groups remain INFO_NEEDED. Setters are not implemented.
 */
LIBINFO_EXPORT
int
getsgroups_np(int *ngroups, uuid_t uuid)
{
	(void)ngroups;
	(void)uuid;
	errno = EOPNOTSUPP;
	return -1;
}

LIBINFO_EXPORT
int
getwgroups_np(int *ngroups, uuid_t uuid)
{
	(void)ngroups;
	(void)uuid;
	errno = EOPNOTSUPP;
	return -1;
}
