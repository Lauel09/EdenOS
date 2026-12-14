/* SPDX-License-Identifier: MPL-2.0 */
/*
 * libsystem_oslog: no os_log implementation of its own. Host macOS 26 and
 * every SDK ship no such dylib; the API lives in libsystem_trace, which this
 * dylib reexports (see Makefile). The hidden marker keeps the archive valid.
 */
__attribute__((visibility("hidden"))) void libsystem_oslog_stub_marker(void) { }
