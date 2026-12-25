# fontconfig, built statically (libfontconfig.a) and staged into the SDK
# sysroot so AppKit can link it.  FreeType symbols come from Onyx2D.framework
# (which embeds FreeType); libxml2 is the shared /usr/lib/libxml2.2.dylib
# built by Libraries/libxml2.
#
# The Makefile.freebsd-old file is the previous (FreeBSD-era) build recipe.

SUBDIR =

FT_INC = ${ROOT_SOURCE_DIR}/Frameworks/Onyx2D/freetype/include
FT_LIB = ${.OBJDIR:H:H}/Onyx2D/freetype

# The target compiler is a native arm64 clang invoked with --target=x86_64.
# Configuring with --host alone leaves old autoconf's cross_compiling=maybe
# and runs the x86_64 conftest (which hangs under Rosetta); pass the real
# arm64 build triple on amd64, and leave the native arm64 invocation alone.
.if "${CpuArch}" == "x86_64" || "${TARGET_ARCH}" == "x86_64" || "${TARGET_ARCH}" == "amd64"
FC_CONFIG_ARGS := --build=aarch64-apple-darwin --host=x86_64-apple-darwin
.else
FC_CONFIG_ARGS := --host=${CpuArch}-apple-darwin
.endif

# Native host compiler for build-time helpers, never the x86_64 payload.
.if exists(/usr/bin/clang)
FC_CC_FOR_BUILD := /usr/bin/clang
.else
FC_CC_FOR_BUILD := ${HOST_CC}
.endif

all: ${.OBJDIR}/Makefile build

${.OBJDIR}/Makefile: ${.CURDIR}/configure
# git checkouts leave autotools inputs with arbitrary mtimes; keep make from
# trying to re-run aclocal/automake/autoconf.
	touch ${.CURDIR}/aclocal.m4; sleep 1; touch ${.CURDIR}/configure; \
	    touch ${.CURDIR}/Makefile.in ${.CURDIR}/*/Makefile.in ${.CURDIR}/config.h.in; \
	    sleep 1; touch ${.CURDIR}/fc-case/fccase.h ${.CURDIR}/fc-lang/fclang.h
	rm -f ${.OBJDIR}/config.cache ${.OBJDIR}/config.status ${.OBJDIR}/config.log
	cd ${.OBJDIR} && \
	CC="${CC}" CPP="${CC} -E" CPPFLAGS="--sysroot=${EDEN_SDKROOT} -mmacos-version-min=${MACOS_VERSION_MIN}" CXX=${CXX} AR=${AR} RANLIB=${RANLIB} NM=${NM} \
	CC_FOR_BUILD="${FC_CC_FOR_BUILD}" BUILD_CC="${FC_CC_FOR_BUILD}" \
	LDFLAGS="-fuse-ld=${LD} --sysroot=${EDEN_SDKROOT} -mmacos-version-min=${MACOS_VERSION_MIN}" \
	CFLAGS="--sysroot=${EDEN_SDKROOT} -mmacos-version-min=${MACOS_VERSION_MIN} -O2" \
	FREETYPE_CFLAGS="-I${FT_INC}" \
	FREETYPE_LIBS="-L${FT_LIB} -lfreetype" \
	LIBXML2_CFLAGS="-I${EDEN_SDKROOT}/usr/include/libxml2" \
	LIBXML2_LIBS="-L${SYSROOT_DIR}/usr/lib -lxml2" \
	PYTHON=python3 \
	${.CURDIR}/configure --prefix=/usr --sysconfdir=/etc \
	    --localstatedir=/var ${FC_CONFIG_ARGS} \
	    --enable-static --disable-shared --with-pic \
	    --enable-libxml2 --disable-docs --disable-nls --disable-rpath \
	    --disable-cache-build \
	    --with-templatedir=/System/Library/Frameworks/CoreText.framework/Resources \
	    --with-xmldir=/System/Library/Frameworks/CoreText.framework/Resources \
	    --with-default-fonts=/System/Library/Fonts,/Library/Fonts \
	    --with-sysroot=${EDEN_SDKROOT}

build: ${.OBJDIR}/Makefile
# Only the library: the fc-* tools and fcarch are not needed (and the latter
# is a build-time program that cannot run on the cross host).
	MAKEFLAGS="" ${GMAKE} -C ${.OBJDIR}/fc-case fccase.h; MAKEFLAGS="" ${GMAKE} -C ${.OBJDIR}/fc-lang fclang.h
	MAKEFLAGS="" ${GMAKE} -C ${.OBJDIR}/src fcalias.h fcaliastail.h fcftalias.h fcftaliastail.h fcobjshash.gperf fcobjshash.h
	MAKEFLAGS="" ${GMAKE} -C ${.OBJDIR}/src libfontconfig.la
	mkdir -p ${EDEN_SDKROOT}/usr/lib ${EDEN_SDKROOT}/usr/include/fontconfig
	cp -f ${.OBJDIR}/src/.libs/libfontconfig.a ${EDEN_SDKROOT}/usr/lib/
# Onyx2D exports FreeType but not the two BDF/Type1 helpers fontconfig uses;
# fold those small objects from the static FreeType into libfontconfig.a.
	rm -rf ${.OBJDIR}/ftextra && mkdir -p ${.OBJDIR}/ftextra
	cd ${.OBJDIR}/ftextra && ${AR} x ${FT_LIB}/libfreetype.a ftbdf.c.o fttype1.c.o && \
	    ${AR} r ${EDEN_SDKROOT}/usr/lib/libfontconfig.a ftbdf.c.o fttype1.c.o && \
	    ${RANLIB} ${EDEN_SDKROOT}/usr/lib/libfontconfig.a
	cp -f ${.CURDIR}/fontconfig/fontconfig.h ${.CURDIR}/fontconfig/fcfreetype.h \
	    ${EDEN_SDKROOT}/usr/include/fontconfig/

clean:
	rm -rf ${.OBJDIR}/src ${.OBJDIR}/Makefile ${.OBJDIR}/config.*

install:

.include <bsd.subdir.mk>
