/* C3: the bzip2 version shim has been removed.  libarchive now calls the
 * real BZ2_bzlibVersion() from the staged libbz2 1.0.8, and the real
 * LZMA_VERSION_STRING from the 5.4.3 headers.  This file is kept only
 * because B3-build.sh still lists it in LIB_SRCS; cross-lane request filed
 * to drop that entry (no symbol is exported from this translation unit). */
static void
c3_bzversion_shim_removed(void)
{
}
