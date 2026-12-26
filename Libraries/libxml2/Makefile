# C2: Apple open-source libxml2 2.9.13 as /usr/lib/libxml2.2.dylib.
# The build is driven by the private-tree helper so it never runs a full
# `bmake Libraries` rebuild of the LLVM toolchain in a worktree.
MK_WERROR = no

all:
	TARGET_ARCH=${TARGET_ARCH} ROOT_SOURCE_DIR=${ROOT_SOURCE_DIR} \
	ROOT_BINARY_DIR=${ROOT_BINARY_DIR} SYSROOT_DIR=${SYSROOT_DIR} \
	EDEN_SDKROOT=${EDEN_SDKROOT} TOOLCHAIN=${TOOLCHAIN} \
	bash ${.CURDIR}/../../tools/tests/legacy/C2-build-libxml2.sh

install realinstall installdirs clean cleandir cleandepend cleanobj obj objlink tags:
	@:

.PHONY: all install realinstall installdirs clean cleandir cleandepend cleanobj obj objlink tags
