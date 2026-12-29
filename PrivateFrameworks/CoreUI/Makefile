# SPDX-License-Identifier: MPL-2.0
# CoreUI.framework -- Clean-room BOM-backed Assets.car PrivateFramework

FRAMEWORK = CoreUI
FMWK_VERSION = A
SLF = /System/Library/PrivateFrameworks
INSTALL_NAME_DIR = ${SLF}/${FRAMEWORK}.framework/Versions/${FMWK_VERSION}
SUBDIR =
MK_WERROR = no
MK_INSTALLLIB = no

SRCS = bom.c lzfse.c deepmap2.c car.c HarmonyTheme.c CoreUI.m CoreUISymbols.m
HEADERS = CoreUI.h CoreUISymbols.h HarmonyTheme.h car.h bom.h deepmap2.h lzfse.h
RESOURCES = Info.plist

CFLAGS += -I${.CURDIR} -I${.OBJDIR} -I${ROOT_SOURCE_DIR}/Libraries/zlib \
	-isystem ${ROOT_SOURCE_DIR}/contrib/lzfse/src \
	-I${ROOT_SOURCE_DIR}/Libraries/PlutoSVG/plutovg/include \
	-I${ROOT_SOURCE_DIR}/Libraries/PlutoSVG/plutosvg/source \
	-fobjc-arc -fblocks -Wall -Wextra -Wno-unused-parameter
LDFLAGS += -F${SYSROOT_DIR}/System/Library/Frameworks \
	${SYSROOT_DIR}/usr/lib/libplutosvg.a \
	-Wl,-load_hidden,${SYSROOT_DIR}/usr/lib/liblzfse.a \
	-framework Foundation -framework CoreFoundation -framework CoreGraphics \
	-lobjc -lz -lm -lSystem \
	-Wl,-current_version,809.0 -Wl,-compatibility_version,1.0

fmwk-install-hook:
.for dir in ${EDEN_SDKROOT}/System/Library/PrivateFrameworks/ ${SYSROOT_DIR}/System/Library/PrivateFrameworks/
	mkdir -p ${dir}
	rm -rf ${dir}${FRAMEWORK}.framework
	cp -Rf ${.OBJDIR}/${FRAMEWORK}.framework ${dir}
.endfor

# CoreUI links the static PlutoSVG and LZFSE.
EDEN_ARCH = ${TARGET_ARCH:S/aarch64/arm64/:S/x86_64/amd64/}
.BEGIN:
	/usr/bin/python3 ${ROOT_SOURCE_DIR}/tools/build-harmony-theme.py --fallback-only \
	    --emit-fallback-header ${.OBJDIR}/HarmonyThemeFallback.h
.if !exists(${SYSROOT_DIR}/usr/lib/libplutosvg.a) || !exists(${SYSROOT_DIR}/usr/lib/liblzfse.a)
	[ -f ${SYSROOT_DIR}/usr/lib/libplutosvg.a ] || \
	    env -i PATH="$${PATH}" HOME="$${HOME}" TMPDIR="$${TMPDIR:-/tmp}" \
	    sh ${ROOT_SOURCE_DIR}/Libraries/PlutoSVG/build-plutosvg.sh --arch ${EDEN_ARCH}
	[ -f ${SYSROOT_DIR}/usr/lib/liblzfse.a ] || \
	    env -i PATH="$${PATH}" HOME="$${HOME}" TMPDIR="$${TMPDIR:-/tmp}" \
	    /usr/bin/make -C ${ROOT_SOURCE_DIR}/contrib/lzfse TARGET_ARCH=${EDEN_ARCH} install
.endif

.include <rvn.framework.mk>
