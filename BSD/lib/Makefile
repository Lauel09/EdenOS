.if "${.MAKE.OS}" == "Darwin"
# libarchive links /usr/lib/libbz2 and liblzma from SYSROOT_DIR, so both must
# be staged first (s8 merge: it linked a stale xz 5.8 liblzma, compat 14).
# libedit links ncurses (whose Makefile points autotools at clang -E).
SUBDIR = bzip2 gzip liblzma libarchive ncurses libedit libmd libutil libxo libxar \
	../../PrivateFrameworks/PackageKit
SUBDIR_DEPEND_libarchive = bzip2 liblzma
SUBDIR_DEPEND_libedit = ncurses
SUBDIR_DEPEND_libxar = bzip2 liblzma
SUBDIR_DEPEND_../../PrivateFrameworks/PackageKit = libarchive liblzma libxar
.else
SUBDIR = bzip2 gzip ncurses libedit libutil liblzma libxo
.endif

# Libraries with their own GNU makefiles or scripts that the userland tools
# link. bmake honours only one .BEGIN script, so each step guards itself.
.BEGIN:
	[ -f ${SYSROOT_DIR}/usr/lib/libfuse.dylib ] || env -i PATH="$${PATH}" HOME="$${HOME}" TMPDIR="$${TMPDIR:-/tmp}" \
	    gmake -C ${ROOT_SOURCE_DIR}/Libraries/libfuse install \
	    TARGET_ARCH=${TARGET_ARCH:S/aarch64/arm64/:S/x86_64/amd64/} ROOT_SOURCE_DIR=${ROOT_SOURCE_DIR} ROOT_BINARY_DIR=${ROOT_BINARY_DIR} SYSROOT=${SYSROOT_DIR} EDEN_SDKROOT=${EDEN_SDKROOT}
	[ -f ${SYSROOT_DIR}/System/Library/PrivateFrameworks/ktrace.framework/Versions/A/ktrace ] || env -i PATH="$${PATH}" HOME="$${HOME}" TMPDIR="$${TMPDIR:-/tmp}" \
	    gmake -C ${ROOT_SOURCE_DIR}/PrivateFrameworks/ktrace ARCH=${TARGET_ARCH:S/aarch64/arm64/:S/x86_64/amd64/} BUILD=${ROOT_BINARY_DIR} SYSROOT_DIR=${SYSROOT_DIR} EDEN_SDKROOT=${EDEN_SDKROOT}
	[ -f ${SYSROOT_DIR}/System/Library/PrivateFrameworks/CoreSymbolication.framework/Versions/A/CoreSymbolication ] || env -i PATH="$${PATH}" HOME="$${HOME}" TMPDIR="$${TMPDIR:-/tmp}" \
	    gmake -C ${ROOT_SOURCE_DIR}/PrivateFrameworks/CoreSymbolication ARCH=${TARGET_ARCH:S/aarch64/arm64/:S/x86_64/amd64/} BUILD=${ROOT_BINARY_DIR} SYSROOT_DIR=${SYSROOT_DIR} EDEN_SDKROOT=${EDEN_SDKROOT}
	[ -f ${SYSROOT_DIR}/usr/lib/libedentelemetry.dylib ] || env -i PATH="$${PATH}" HOME="$${HOME}" TMPDIR="$${TMPDIR:-/tmp}" \
	    gmake -C ${ROOT_SOURCE_DIR}/Libraries/libedentelemetry ARCH=${TARGET_ARCH:S/aarch64/arm64/:S/x86_64/amd64/} BUILD=${ROOT_BINARY_DIR} SYSROOT_DIR=${SYSROOT_DIR} EDEN_SDKROOT=${EDEN_SDKROOT}

.include <bsd.subdir.mk>
