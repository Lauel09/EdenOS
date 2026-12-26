# SPDX-License-Identifier: MPL-2.0
# /usr/lib/libxar.1.dylib and /usr/bin/xar, built by tools/build-xar.sh
# (pkgbuild, productbuild and pkgutil link it).

all:
	[ -f ${SYSROOT_DIR}/usr/lib/libxar.1.dylib ] || env -i PATH="$${PATH}" HOME="$${HOME}" TMPDIR="$${TMPDIR:-/tmp}" \
	    BUILD_ROOT=${ROOT_BINARY_DIR} EDEN_SDKROOT=${EDEN_SDKROOT} \
	    bash ${ROOT_SOURCE_DIR}/tools/build-xar.sh --arch ${TARGET_ARCH:S/aarch64/arm64/:S/x86_64/amd64/}
	ln -sfn libxar.1.dylib ${SYSROOT_DIR}/usr/lib/libxar.dylib

install realinstall installdirs clean cleandir cleandepend cleanobj obj objlink tags:
	@:

.PHONY: all install realinstall installdirs clean cleandir cleandepend cleanobj obj objlink tags
