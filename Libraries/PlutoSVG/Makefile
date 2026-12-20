# SPDX-License-Identifier: MPL-2.0
# Libraries/PlutoSVG/Makefile -- Dual-arch (arm64 + amd64) pure-C99 static build
# of upstream PlutoVG 1.3.3 (MIT) + PlutoSVG 0.0.8 (MIT).

SUBDIR =
MK_WERROR = no
MK_MANCOMPRESS = no

LIB = plutosvg

.if "${TARGET_ARCH}" == "arm64" || "${TARGET_ARCH}" == "aarch64"
PARCH = arm64
.else
PARCH = x86_64
.endif

PLUTOVG_SRCS = \
	plutovg/source/plutovg-blend.c \
	plutovg/source/plutovg-canvas.c \
	plutovg/source/plutovg-font.c \
	plutovg/source/plutovg-ft-math.c \
	plutovg/source/plutovg-ft-raster.c \
	plutovg/source/plutovg-ft-stroker.c \
	plutovg/source/plutovg-matrix.c \
	plutovg/source/plutovg-paint.c \
	plutovg/source/plutovg-path.c \
	plutovg/source/plutovg-rasterize.c \
	plutovg/source/plutovg-surface.c

PLUTOSVG_SRCS = \
	plutosvg/source/plutosvg.c

ALL_SRCS = ${PLUTOVG_SRCS} ${PLUTOSVG_SRCS}
OBJS = ${ALL_SRCS:T:R:S/$/.o/}

CFLAGS = --sysroot=${EDEN_SDKROOT} -mmacos-version-min=${MACOS_VERSION_MIN} \
	-arch ${PARCH} -std=c99 -Os -fPIC \
	-DPLUTOVG_BUILD -DPLUTOVG_BUILD_STATIC \
	-DPLUTOSVG_BUILD -DPLUTOSVG_BUILD_STATIC \
	-I${.CURDIR}/plutovg/include \
	-I${.CURDIR}/plutovg/source \
	-I${.CURDIR}/plutosvg/source \
	-Wall -Wextra -Wno-unused-parameter -Wno-sign-compare -Wno-missing-field-initializers -Wno-unused-function -Wno-incompatible-sysroot

ARFLAGS = rcs

.PATH: ${.CURDIR}/plutovg/source ${.CURDIR}/plutosvg/source

all: lib${LIB}.a
	mkdir -p ${SYSROOT_DIR}/usr/lib ${SYSROOT_DIR}/usr/include/plutosvg
	cp -f ${.OBJDIR}/lib${LIB}.a ${SYSROOT_DIR}/usr/lib/lib${LIB}.a
	cp -f ${.CURDIR}/plutovg/include/plutovg.h ${SYSROOT_DIR}/usr/include/plutosvg/
	cp -f ${.CURDIR}/plutosvg/source/plutosvg.h ${SYSROOT_DIR}/usr/include/plutosvg/

lib${LIB}.a: ${OBJS}
	${AR} ${ARFLAGS} ${.TARGET} ${OBJS}
	-@ (${RANLIB} ${.TARGET} || true) >/dev/null 2>&1

.c.o:
	${CC} ${CFLAGS} -c -o ${.TARGET} ${.IMPSRC}

clean:
	rm -f ${OBJS} lib${LIB}.a
