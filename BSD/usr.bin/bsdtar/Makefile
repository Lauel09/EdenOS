# B3: real Apple bsdtar (apple-oss-distributions/libarchive, BSD-2 / Apple
# copyright headers retained under contrib/libarchive/tar).  Linked to the
# /usr/lib/libarchive.2.dylib built by BSD/lib/libarchive, installed as
# /usr/bin/tar.  Recipe lives in tools/tests/B3-build.sh.

all:
	TARGET_ARCH=${TARGET_ARCH} ROOT_SOURCE_DIR=${ROOT_SOURCE_DIR} \
	ROOT_BINARY_DIR=${ROOT_BINARY_DIR} SYSROOT_DIR=${SYSROOT_DIR} \
	EDEN_SDKROOT=${EDEN_SDKROOT} TOOLCHAIN=${TOOLCHAIN} \
	bash ${.CURDIR}/../../../tools/tests/legacy/B3-build.sh tar

install realinstall installdirs clean cleandir cleandepend cleanobj \
obj objlink tags:
	@:

.PHONY: all install realinstall clean
