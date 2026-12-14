/* SPDX-License-Identifier: MPL-2.0 */
/* libsystem_darwindirectory: SDK tbd exports 3 symbols (no version).
 * Host probe: DarwinDirectoryGetGeneration returns 1 for every probed
 * argument. RecordStoreApply* signatures are not in any SDK header and
 * host segfaults on (NULL,NULL); presence homed with EDEN_UNIMPL_LOG,
 * exact signatures INFO_NEEDED (Docs/compat/C66.md). */
#include <stdint.h>
#include "../eden_unimpl.h"

uint64_t DarwinDirectoryGetGeneration(void)
{
	return 1;
}

long DarwinDirectoryRecordStoreApply(void *store, void *apply)
{
	EDEN_UNIMPL_LOG("libsystem_darwindirectory",
	    DarwinDirectoryRecordStoreApply);
	(void)store;
	(void)apply;
	return 0;
}

long DarwinDirectoryRecordStoreApplyWithFilter(void *store, void *filter,
    void *apply)
{
	EDEN_UNIMPL_LOG("libsystem_darwindirectory",
	    DarwinDirectoryRecordStoreApplyWithFilter);
	(void)store;
	(void)filter;
	(void)apply;
	return 0;
}
