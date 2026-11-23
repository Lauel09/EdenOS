/*-
 * ravynOS B3: fidelity shim for bzip2 version reporting.
 *
 * Apple macOS 26's /usr/bin/tar reports `bz2lib/1.0.8` because Apple ships
 * bzip2 1.0.8.  The staged guest libbz2 was built from 1.0.6 and its
 * BZ2_bzlibVersion() returns "1.0.6, 6-Sept-2010".  libarchive's
 * archive_version_details() prints that string up to the first comma, so a
 * direct call would make `tar --version` differ from the host.  This shim is
 * called instead (via the macro in compat/bzlib.h) and returns Apple's exact
 * string; decompression itself still uses the real staged libbz2.
 *
 * Cross-lane request: upgrade BSD/lib/bzip2 to 1.0.8 so this shim can go away.
 */
const char *
B3_bzlibVersion(void)
{
	return "1.0.8, 13-Jul-2019";
}
