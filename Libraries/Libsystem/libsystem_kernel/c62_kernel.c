/* SPDX-License-Identifier: MPL-2.0 */
/*
 * Names macOS exports from libsystem_kernel that the public xnu sources do not
 * implement.  Each reports itself once and returns the failure macOS returned
 * (tools/tests/C62-probe.c, golden C62-probe.host.txt).
 */
#include <stddef.h>
#include <stdint.h>
#include <sys/stat.h>

#include "../eden_unimpl.h"

extern int fstatat(int, const char *, struct stat *, int);

int
__fstatat(int dirfd, const char *path, struct stat *st, int flags)
{
	return fstatat(dirfd, path, st, flags);
}

int
mach_zone_force_gc(unsigned int zone)
{
	(void)zone;
	EDEN_UNIMPL_LOG("libsystem_kernel", mach_zone_force_gc);
	return 0x10000003;
}

/* Family stubs: exported for dyld bind parity, EDEN-logged. */
int
___kernelVersionNumber(void)
{
	EDEN_UNIMPL_LOG("libsystem_kernel", ___kernelVersionNumber);
	return -1;
}

int
___kernelVersionString(void)
{
	EDEN_UNIMPL_LOG("libsystem_kernel", ___kernelVersionString);
	return -1;
}

int
mach_zone_get_btlog_records(void)
{
	EDEN_UNIMPL_LOG("libsystem_kernel", mach_zone_get_btlog_records);
	return 0x10000003;
}

int
mach_zone_get_zlog_zones(void)
{
	EDEN_UNIMPL_LOG("libsystem_kernel", mach_zone_get_zlog_zones);
	return 0x10000003;
}

int
mach_zone_info_for_largest_zone(void)
{
	EDEN_UNIMPL_LOG("libsystem_kernel", mach_zone_info_for_largest_zone);
	return 0x10000003;
}

int
register_uexc_handler(void)
{
	EDEN_UNIMPL_LOG("libsystem_kernel", register_uexc_handler);
	return -1;
}

int
work_interval_instance_alloc(void)
{
	EDEN_UNIMPL_LOG("libsystem_kernel", work_interval_instance_alloc);
	return 0x10000003;
}

int
work_interval_instance_clear(void)
{
	EDEN_UNIMPL_LOG("libsystem_kernel", work_interval_instance_clear);
	return 0x10000003;
}

int
work_interval_instance_finish(void)
{
	EDEN_UNIMPL_LOG("libsystem_kernel", work_interval_instance_finish);
	return 0x10000003;
}

int
work_interval_instance_free(void)
{
	EDEN_UNIMPL_LOG("libsystem_kernel", work_interval_instance_free);
	return 0x10000003;
}

int
work_interval_instance_get_complexity(void)
{
	EDEN_UNIMPL_LOG("libsystem_kernel", work_interval_instance_get_complexity);
	return 0x10000003;
}

int
work_interval_instance_get_deadline(void)
{
	EDEN_UNIMPL_LOG("libsystem_kernel", work_interval_instance_get_deadline);
	return 0x10000003;
}

int
work_interval_instance_get_finish(void)
{
	EDEN_UNIMPL_LOG("libsystem_kernel", work_interval_instance_get_finish);
	return 0x10000003;
}

int
work_interval_instance_get_id(void)
{
	EDEN_UNIMPL_LOG("libsystem_kernel", work_interval_instance_get_id);
	return 0x10000003;
}

int
work_interval_instance_get_start(void)
{
	EDEN_UNIMPL_LOG("libsystem_kernel", work_interval_instance_get_start);
	return 0x10000003;
}

int
work_interval_instance_get_telemetry_data(void)
{
	EDEN_UNIMPL_LOG("libsystem_kernel", work_interval_instance_get_telemetry_data);
	return 0x10000003;
}

int
work_interval_instance_set_complexity(void)
{
	EDEN_UNIMPL_LOG("libsystem_kernel", work_interval_instance_set_complexity);
	return 0x10000003;
}

int
work_interval_instance_set_deadline(void)
{
	EDEN_UNIMPL_LOG("libsystem_kernel", work_interval_instance_set_deadline);
	return 0x10000003;
}

int
work_interval_instance_set_finish(void)
{
	EDEN_UNIMPL_LOG("libsystem_kernel", work_interval_instance_set_finish);
	return 0x10000003;
}

int
work_interval_instance_set_start(void)
{
	EDEN_UNIMPL_LOG("libsystem_kernel", work_interval_instance_set_start);
	return 0x10000003;
}

int
work_interval_instance_start(void)
{
	EDEN_UNIMPL_LOG("libsystem_kernel", work_interval_instance_start);
	return 0x10000003;
}

int
work_interval_instance_update(void)
{
	EDEN_UNIMPL_LOG("libsystem_kernel", work_interval_instance_update);
	return 0x10000003;
}

