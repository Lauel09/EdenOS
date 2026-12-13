# ncurses uses autotools, which on macOS defaults its C preprocessor to
# /lib/cpp -- a path that does not exist under the CLT-only host toolchain
# (clang -E is the preprocessor there).  libedit in this fork is built
# without -lncurses (termcap functions come from libSystem), so ncurses is
# not needed for the single-user shell milestone on Darwin.  Keep it on Linux
# where /lib/cpp exists and the autotools flow works.
.if "${.MAKE.OS}" == "Darwin"
# libarchive links /usr/lib/libbz2 and liblzma from SYSROOT_DIR, so both must
# be staged first (s8 merge: it linked a stale xz 5.8 liblzma, compat 14).
SUBDIR = bzip2 gzip liblzma libarchive libedit libmd libutil libxo
SUBDIR_DEPEND_libarchive = bzip2 liblzma
.else
SUBDIR = bzip2 gzip ncurses libedit libutil liblzma libxo
.endif

.include <bsd.subdir.mk>

