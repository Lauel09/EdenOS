# fontconfig, built statically (libfontconfig.a) and staged into the SDK
# sysroot so AppKit can link it.  FreeType symbols come from Onyx2D.framework
# (which embeds FreeType); libxml2.a is built by ../libxml2 into the SDK.
#
# The Makefile.freebsd-old file is the previous (FreeBSD-era) build recipe.

SUBDIR =

FT_INC = ${ROOT_SOURCE_DIR}/Frameworks/Onyx2D/freetype/include
FT_LIB = ${ROOT_BINARY_DIR}${ROOT_SOURCE_DIR}/Frameworks/Onyx2D/freetype

all: ${.OBJDIR}/Makefile build

${.OBJDIR}/Makefile: ${.CURDIR}/configure
# git checkouts leave autotools inputs with arbitrary mtimes; keep make from
# trying to re-run aclocal/automake/autoconf.
	touch ${.CURDIR}/aclocal.m4; sleep 1; touch ${.CURDIR}/configure; \
	    touch ${.CURDIR}/Makefile.in ${.CURDIR}/*/Makefile.in ${.CURDIR}/config.h.in; \
	    sleep 1; touch ${.CURDIR}/fc-case/fccase.h ${.CURDIR}/fc-lang/fclang.h
	cd ${.OBJDIR} && \
	CC="${CC}" CPP="${CC} -E" CPPFLAGS="--sysroot=${RAVYN_SDKROOT} -mmacos-version-min=${MACOS_VERSION_MIN}" CXX=${CXX} AR=${AR} RANLIB=${RANLIB} NM=${NM} \
	LDFLAGS="-fuse-ld=${LD} --sysroot=${RAVYN_SDKROOT} -mmacos-version-min=${MACOS_VERSION_MIN}" \
	CFLAGS="--sysroot=${RAVYN_SDKROOT} -mmacos-version-min=${MACOS_VERSION_MIN} -O2" \
	FREETYPE_CFLAGS="-I${FT_INC}" \
	FREETYPE_LIBS="-L${FT_LIB} -lfreetype" \
	LIBXML2_CFLAGS="-I${RAVYN_SDKROOT}/usr/include/libxml2" \
	LIBXML2_LIBS="-L${RAVYN_SDKROOT}/usr/lib -lxml2" \
	PYTHON=python3 \
	${.CURDIR}/configure --prefix=/usr --sysconfdir=/etc \
	    --localstatedir=/var --host=${CpuArch}-apple-darwin \
	    --enable-static --disable-shared --with-pic \
	    --enable-libxml2 --disable-docs --disable-nls --disable-rpath \
	    --disable-cache-build \
	    --with-templatedir=/System/Library/Frameworks/CoreText.framework/Resources \
	    --with-xmldir=/System/Library/Frameworks/CoreText.framework/Resources \
	    --with-default-fonts=/System/Library/Fonts,/Library/Fonts \
	    --with-sysroot=${RAVYN_SDKROOT}

build: ${.OBJDIR}/Makefile
# Only the library: the fc-* tools and fcarch are not needed (and the latter
# is a build-time program that cannot run on the cross host).
	MAKEFLAGS="" ${GMAKE} -C ${.OBJDIR}/fc-case fccase.h; MAKEFLAGS="" ${GMAKE} -C ${.OBJDIR}/fc-lang fclang.h
	MAKEFLAGS="" ${GMAKE} -C ${.OBJDIR}/src fcalias.h fcaliastail.h fcftalias.h fcftaliastail.h fcobjshash.gperf fcobjshash.h
	MAKEFLAGS="" ${GMAKE} -C ${.OBJDIR}/src libfontconfig.la
	mkdir -p ${RAVYN_SDKROOT}/usr/lib ${RAVYN_SDKROOT}/usr/include/fontconfig
	cp -f ${.OBJDIR}/src/.libs/libfontconfig.a ${RAVYN_SDKROOT}/usr/lib/
# Onyx2D exports FreeType but not the two BDF/Type1 helpers fontconfig uses;
# fold those small objects from the static FreeType into libfontconfig.a.
	rm -rf ${.OBJDIR}/ftextra && mkdir -p ${.OBJDIR}/ftextra
	cd ${.OBJDIR}/ftextra && ${AR} x ${FT_LIB}/libfreetype.a ftbdf.c.o fttype1.c.o && \
	    ${AR} r ${RAVYN_SDKROOT}/usr/lib/libfontconfig.a ftbdf.c.o fttype1.c.o && \
	    ${RANLIB} ${RAVYN_SDKROOT}/usr/lib/libfontconfig.a
	cp -f ${.CURDIR}/fontconfig/fontconfig.h ${.CURDIR}/fontconfig/fcfreetype.h \
	    ${RAVYN_SDKROOT}/usr/include/fontconfig/

clean:
	rm -rf ${.OBJDIR}/src ${.OBJDIR}/Makefile ${.OBJDIR}/config.*

install:

.include <bsd.subdir.mk>
