/* SPDX-License-Identifier: MPL-2.0
 * Support dylib for the C43 dyld runtime probe: a marker symbol the probe
 * looks up after DYLD_INSERT_LIBRARIES / dlopen.
 */
int c43_insert_marker = 1;

int
c43_env_marker(void)
{
	return 42;
}
