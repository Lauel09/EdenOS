# SPDX-License-Identifier: MPL-2.0
# Libraries/HarfBuzz/Makefile -- Dual-arch (arm64 + amd64) amalgamated static build
# of upstream HarfBuzz 14.4.0 (MIT) for CoreText shaping & COLRv1 paint.

SUBDIR =
MK_WERROR = no
MK_MANCOMPRESS = no

.if "${TARGET_ARCH}" == "arm64" || "${TARGET_ARCH}" == "aarch64"
HB_ARCH = arm64
HB_ARCH_FLAGS =
.else
HB_ARCH = x86_64
HB_ARCH_FLAGS = -march=core2 -mno-avx -mno-avx2 -mno-fma
.endif

HB_CXXFLAGS = --sysroot=${EDEN_SDKROOT} -mmacos-version-min=${MACOS_VERSION_MIN} \
	-arch ${HB_ARCH} ${HB_ARCH_FLAGS} \
	-std=c++17 -O2 -fPIC -fno-exceptions -fno-rtti \
	-DHB_NO_GLIB -DHB_NO_FREETYPE -DHB_NO_CORETEXT -DHB_NO_ICU \
	-DHAVE_PTHREAD=1 -DHB_USE_INTERNAL_QSORT=1 \
	-I${.CURDIR}/src \
	-Wno-unused-parameter -Wno-unused-function -Wno-sign-compare \
	-Wno-incompatible-sysroot -Wno-deprecated-declarations

HB_PUBLIC_HEADERS = \
	hb.h \
	hb-aat.h \
	hb-aat-layout.h \
	hb-blob.h \
	hb-buffer.h \
	hb-common.h \
	hb-deprecated.h \
	hb-draw.h \
	hb-face.h \
	hb-font.h \
	hb-map.h \
	hb-ot.h \
	hb-ot-color.h \
	hb-ot-deprecated.h \
	hb-ot-fetch.h \
	hb-ot-font.h \
	hb-ot-layout.h \
	hb-ot-math.h \
	hb-ot-meta.h \
	hb-ot-metrics.h \
	hb-ot-name.h \
	hb-ot-shape.h \
	hb-ot-var.h \
	hb-paint.h \
	hb-script-list.h \
	hb-set.h \
	hb-shape.h \
	hb-shape-plan.h \
	hb-style.h \
	hb-subset.h \
	hb-subset-serialize.h \
	hb-unicode.h \
	hb-version.h

HB_SUBSET_SRCS = \
	graph/gsubgpos-context.cc \
	hb-depend.cc \
	hb-subset-cff-common.cc \
	hb-subset-cff1.cc \
	hb-subset-cff2.cc \
	hb-subset-input.cc \
	hb-subset-instancer-iup.cc \
	hb-subset-instancer-solver.cc \
	hb-subset-plan-layout.cc \
	hb-subset-plan-var.cc \
	hb-subset-plan.cc \
	hb-subset-serialize.cc \
	hb-subset-table-cff.cc \
	hb-subset-table-color.cc \
	hb-subset-table-layout.cc \
	hb-subset-table-other.cc \
	hb-subset-table-var.cc \
	hb-subset.cc

HB_SUBSET_OBJS = ${HB_SUBSET_SRCS:T:R:S/$/.o/}

.PATH: ${.CURDIR}/src ${.CURDIR}/src/graph

all: libharfbuzz.a libharfbuzz-subset.a
	mkdir -p ${SYSROOT_DIR}/usr/lib ${SYSROOT_DIR}/usr/include/harfbuzz ${EDEN_SDKROOT}/usr/include/harfbuzz
	cp -f ${.OBJDIR}/libharfbuzz.a ${SYSROOT_DIR}/usr/lib/libharfbuzz.a
	cp -f ${.OBJDIR}/libharfbuzz-subset.a ${SYSROOT_DIR}/usr/lib/libharfbuzz-subset.a
.for _h in ${HB_PUBLIC_HEADERS}
	cp -f ${.CURDIR}/src/${_h} ${SYSROOT_DIR}/usr/include/harfbuzz/${_h}
	cp -f ${.CURDIR}/src/${_h} ${EDEN_SDKROOT}/usr/include/harfbuzz/${_h}
.endfor

harfbuzz.o: ${.CURDIR}/src/harfbuzz.cc
	${CXX} ${HB_CXXFLAGS} -c -o ${.TARGET} ${.CURDIR}/src/harfbuzz.cc

libharfbuzz.a: harfbuzz.o
	rm -f ${.TARGET}
	${AR} rcs ${.TARGET} harfbuzz.o
	-@ (${RANLIB} ${.TARGET} || true) >/dev/null 2>&1

.cc.o:
	${CXX} ${HB_CXXFLAGS} -c -o ${.TARGET} ${.IMPSRC}

libharfbuzz-subset.a: ${HB_SUBSET_OBJS}
	rm -f ${.TARGET}
	${AR} rcs ${.TARGET} ${HB_SUBSET_OBJS}
	-@ (${RANLIB} ${.TARGET} || true) >/dev/null 2>&1

clean:
	rm -f harfbuzz.o ${HB_SUBSET_OBJS} libharfbuzz.a libharfbuzz-subset.a
