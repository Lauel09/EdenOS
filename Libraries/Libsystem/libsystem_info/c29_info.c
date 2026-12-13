/*
 * C29: libsystem_info export gaps vs host SDK .tbd (arm64-macos).
 *
 * Host-probe facts (tools/tests/C29-probe.c, macOS 26.3.1 arm64):
 *   __si_disable_opendirectory(), _mbr_close_connections() and
 *   _lookup_close_connections() are callable with no arguments
 *   and return without trapping.  The guest lookup stack has no
 *   OpenDirectory or membership connections to tear down (file
 *   module only), so these are faithful no-ops; the lookup cache
 *   remains valid, as it does on the host after the same calls.
 *
 * SPDX-License-Identifier: MPL-2.0
 */

void
_si_disable_opendirectory(void)
{
}

void
mbr_close_connections(void)
{
}

void
lookup_close_connections(void)
{
}
