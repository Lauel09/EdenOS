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

CFLAGS += -I${.CURDIR} -I${ROOT_SOURCE_DIR}/Libraries/zlib \
	-I${ROOT_SOURCE_DIR}/Libraries/PlutoSVG/plutovg/include \
	-I${ROOT_SOURCE_DIR}/Libraries/PlutoSVG/plutosvg/source \
	-fobjc-arc -fblocks -Wall -Wextra -Wno-unused-parameter
LDFLAGS += -F${SYSROOT_DIR}/System/Library/Frameworks \
	${SYSROOT_DIR}/usr/lib/libplutosvg.a \
	-framework Foundation -framework CoreFoundation -framework CoreGraphics \
	-lobjc -lz -lm -lSystem \
	-Wl,-current_version,809.0 -Wl,-compatibility_version,1.0

fmwk-install-hook:
.for dir in ${EDEN_SDKROOT}/System/Library/PrivateFrameworks/ ${SYSROOT_DIR}/System/Library/PrivateFrameworks/
	mkdir -p ${dir}
	rm -rf ${dir}${FRAMEWORK}.framework
	cp -Rf ${.OBJDIR}/${FRAMEWORK}.framework ${dir}
.endfor

# CoreUI links the static PlutoSVG.
.if !exists(${SYSROOT_DIR}/usr/lib/libplutosvg.a)
.BEGIN:
	env -i PATH="$${PATH}" HOME="$${HOME}" TMPDIR="$${TMPDIR:-/tmp}" \
	    sh ${ROOT_SOURCE_DIR}/Libraries/PlutoSVG/build-plutosvg.sh --arch ${TARGET_ARCH:S/aarch64/arm64/:S/x86_64/amd64/}
.endif

.include <rvn.framework.mk>
