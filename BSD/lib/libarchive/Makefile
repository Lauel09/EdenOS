# B3: real Apple libarchive (apple-oss-distributions/libarchive, BSD-2 /
# Apple copyright headers retained under contrib/libarchive/).  Builds
# /usr/lib/libarchive.2.dylib with the Apple install name and dylib versions
# (compat 9.0.0, current 9.2.0 -- verified with otool -L /usr/bin/tar on host).
#
# The compile/link recipe lives in tools/tests/C2-build.sh (the B3 recipe with
# the iconv/libxml2 feature-disable shims replaced by the real system dylibs),
# so it is identical under `bmake world` and the per-component helper.
# bsdtar itself (BSD/usr.bin/bsdtar) keeps the unchanged B3-build.sh tar rule:
# it links against this dylib and needs no iconv/libxml2 of its own.

all:
	TARGET_ARCH=${TARGET_ARCH} ROOT_SOURCE_DIR=${ROOT_SOURCE_DIR} \
	ROOT_BINARY_DIR=${ROOT_BINARY_DIR} SYSROOT_DIR=${SYSROOT_DIR} \
	EDEN_SDKROOT=${EDEN_SDKROOT} TOOLCHAIN=${TOOLCHAIN} \
	bash ${.CURDIR}/../../../tools/tests/legacy/C2-build.sh libarchive

# world's subdir phase calls these on every SUBDIR; the build above installs
# straight into SYSROOT_DIR, so they are no-ops here.
install realinstall installdirs clean cleandir cleandepend cleanobj \
obj objlink tags:
	@:

.PHONY: all install realinstall clean
