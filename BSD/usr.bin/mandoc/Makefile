# B3: real mandoc 1.14.6 (ISC, LICENSE retained under contrib/mandoc), used
# by man(1).  Recipe lives in tools/tests/B3-build-mandoc.sh so it is
# identical under `bmake world` and the per-component helper.

all:
	TARGET_ARCH=${TARGET_ARCH} ROOT_SOURCE_DIR=${ROOT_SOURCE_DIR} \
	ROOT_BINARY_DIR=${ROOT_BINARY_DIR} SYSROOT_DIR=${SYSROOT_DIR} \
	EDEN_SDKROOT=${EDEN_SDKROOT} TOOLCHAIN=${TOOLCHAIN} \
	bash ${.CURDIR}/../../../tools/tests/legacy/B3-build-mandoc.sh

install realinstall installdirs clean cleandir cleandepend cleanobj \
obj objlink tags:
	@:

.PHONY: all install realinstall clean
