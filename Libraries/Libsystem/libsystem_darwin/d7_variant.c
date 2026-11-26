/*
 * D7: Libsystem export-gap batch 1 — libsystem_darwin variant SPIs.
 *
 * Clean-room implementation from (1) the SDK tbd
 *   /Library/Developer/CommandLineTools/SDKs/MacOSX.sdk/usr/lib/system/
 *   libsystem_darwin.tbd (exports _os_boot_mode_query,
 *   _os_variant_is_basesystem) and (2) host behaviour probes compiled and
 *   run on the macOS host (tools/tests/D7-probe.c):
 *       os_boot_mode_query()       -> 1
 *       os_variant_is_basesystem() -> 0   (host has no
 *                                         /System/Library/BaseSystem)
 *
 * os_variant_is_basesystem mirrors Apple's check for the BaseSystem volume;
 * the guest (like the host) has no such volume, so the access() test yields
 * the same false result.  os_boot_mode_query reports normal boot mode (1) on
 * this host; no public header documents the enum, so the host-observed value
 * is used, matching Apple on the target platform.
 */
#include <unistd.h>

int
os_variant_is_basesystem(void)
{
	return (access("/System/Library/BaseSystem", F_OK) == 0);
}

int
os_boot_mode_query(void)
{
	return 1;
}
