# SPDX-License-Identifier: MPL-2.0
# /usr/lib/libbom.dylib -- Wraps in-tree xcbuild/Libraries/libbom (BSD-3-Clause)
# + MPL-2.0 BOMPathInfo2 / Size64 / HLIndex / POSIX CRC-32 helpers.

MK_WERROR = no
MK_OBJC_RUNTIME = no
LIB = bom

XCBUILD_ROOT = ${.CURDIR}/../../Developer/Default.xctoolchain/xcbuild/Libraries
BOM_SRC = ${XCBUILD_ROOT}/libbom/Sources
BOM_INC = ${XCBUILD_ROOT}/libbom/Headers
UTIL_INC = ${XCBUILD_ROOT}/libutil/Headers

.PATH: ${BOM_SRC} ${.CURDIR}

SRCS = bom.c bom_memory.c bom_tree.c bom_paths.c

CFLAGS += --sysroot=${EDEN_SDKROOT} -mmacos-version-min=${MACOS_VERSION_MIN} \
	-fPIC -O2 \
	-I${BOM_INC} \
	-I${UTIL_INC} \
	-I${.CURDIR} \
	-Wno-unused-parameter -Wno-sign-compare

LDFLAGS += --sysroot=${EDEN_SDKROOT} -mmacos-version-min=${MACOS_VERSION_MIN} \
	-fuse-ld=${LD} -dynamiclib \
	-Wl,-install_name,/usr/lib/libbom.dylib \
	-Wl,-compatibility_version,1.0.0 \
	-Wl,-current_version,1.0.0 \
	-L${EDEN_SDKROOT}/usr/lib -lSystem

all: ${.OBJDIR}/lib${LIB}.dylib

${.OBJDIR}/lib${LIB}.dylib: ${SRCS:.c=.o}
	${CC} ${LDFLAGS} -o ${.TARGET} ${SRCS:.c=.o}
	mkdir -p ${SYSROOT_DIR}/usr/lib ${SYSROOT_DIR}/usr/include/bom ${SYSROOT_DIR}/usr/include/libutil
	cp -f ${.TARGET} ${SYSROOT_DIR}/usr/lib/libbom.dylib
	cp -f ${BOM_INC}/bom/bom.h ${BOM_INC}/bom/bom_format.h ${.CURDIR}/bom_paths.h ${SYSROOT_DIR}/usr/include/bom/
	cp -f ${UTIL_INC}/libutil/CompilerSupport.h ${SYSROOT_DIR}/usr/include/libutil/
	@if [ -n "${EDEN_SDKROOT}" ] && [ -d "${EDEN_SDKROOT}/usr/lib" ]; then \
		mkdir -p ${EDEN_SDKROOT}/usr/include/bom ${EDEN_SDKROOT}/usr/include/libutil; \
		cp -f ${.TARGET} ${EDEN_SDKROOT}/usr/lib/libbom.dylib; \
		cp -f ${BOM_INC}/bom/bom.h ${BOM_INC}/bom/bom_format.h ${.CURDIR}/bom_paths.h ${EDEN_SDKROOT}/usr/include/bom/; \
		cp -f ${UTIL_INC}/libutil/CompilerSupport.h ${EDEN_SDKROOT}/usr/include/libutil/; \
	fi

.include <bsd.obj.mk>
