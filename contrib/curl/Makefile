#
# Eden build glue for the Apple OSS curl import (contrib/curl).
#
# The import is curl 8.7.1 from apple-oss-distributions/curl (inner tree,
# upstream 8.7.1 + Apple patches).  This Makefile drives its CMake build
# against the ravynOS SDK so that libcurl.4.dylib and the curl tool link
# against the ravynOS Security/CoreFoundation frameworks, exactly as
# Apple's own libcurl does on macOS.
#
# Usage:
#   bmake -C contrib/curl all        # build in ${.OBJDIR}/cmake-build
#   bmake -C contrib/curl install    # install into ${SYSROOT_DIR}
#
# The build needs RAVYN_SDKROOT (SDK with the ravynOS frameworks) and,
# for install, SYSROOT_DIR.  Both are set by tools/macbuild.sh.
#

CMAKE?=	cmake
NINJA?=	ninja
NINJA_JOBS?=	4

ROOT_SOURCE_DIR=	${.CURDIR:H:H}

.if "${TARGET_ARCH}" == "arm64" || "${TARGET_ARCH}" == "aarch64"
CURL_ARCH=	arm64
.else
CURL_ARCH=	x86_64
.endif

BUILDDIR=	${.OBJDIR}/cmake-build
SECINCS=	-I${ROOT_SOURCE_DIR}/Frameworks/Security/header_symlinks/macOS \
		-I${ROOT_SOURCE_DIR}/Frameworks/Security/header_symlinks
# SecBase.h uses API_UNAVAILABLE, which only <os/availability.h> defines
# for this SDK; SecureTransport.h relies on it being included first.
SECFLAGS=	-include os/availability.h -Wno-undef-prefix \
		-Wno-elaborated-enum-base

CMAKE_ARGS=	-S${.CURDIR} -B${BUILDDIR} -G Ninja \
		-DCMAKE_SYSTEM_NAME=Darwin \
		-DCMAKE_OSX_SYSROOT=${RAVYN_SDKROOT} \
		-DCMAKE_OSX_ARCHITECTURES=${CURL_ARCH} \
		-DCMAKE_OSX_DEPLOYMENT_TARGET=${MACOS_VERSION_MIN} \
		-DCMAKE_C_COMPILER=${CC} \
		-DCMAKE_C_FLAGS="${SECINCS} ${SECFLAGS}" \
		-DCMAKE_BUILD_TYPE=Release \
		-DCMAKE_INSTALL_PREFIX=/usr \
		-DCMAKE_INSTALL_NAME_DIR=/usr/lib \
		-DCMAKE_BUILD_WITH_INSTALL_NAME_DIR=ON \
		-DCMAKE_SHARED_LINKER_FLAGS="-Wl,-current_version,9.0.0 -Wl,-compatibility_version,7.0.0" \
		-DBUILD_SHARED_LIBS=ON -DBUILD_STATIC_LIBS=OFF \
		-DBUILD_EXAMPLES=OFF -DBUILD_TESTING=OFF \
		-DBUILD_LIBCURL_DOCS=OFF -DENABLE_CURL_MANUAL=OFF \
		-DCURL_ENABLE_SSL=ON -DCURL_USE_SECTRANSP=ON \
		-DUSE_NGHTTP2=OFF -DCURL_BROTLI=OFF -DCURL_ZSTD=OFF \
		-DCURL_USE_LIBPSL=OFF -DUSE_LIBIDN2=OFF \
		-DCURL_DISABLE_LDAP=ON -DCURL_DISABLE_LDAPS=ON \
		-DCURL_ZLIB=ON \
		-DZLIB_INCLUDE_DIR=${ROOT_SOURCE_DIR}/Libraries/zlib \
		-DZLIB_LIBRARY=${RAVYN_SDKROOT}/usr/lib/libz.1.dylib

all:	${BUILDDIR}/build.ninja
	${NINJA} -C ${BUILDDIR} -j${NINJA_JOBS}

${BUILDDIR}/build.ninja:
	${CMAKE} ${CMAKE_ARGS}

install:	all
	DESTDIR=${SYSROOT_DIR} ${CMAKE} --install ${BUILDDIR} --prefix=/usr

clean:
	rm -rf ${BUILDDIR}

.PHONY: all install clean
