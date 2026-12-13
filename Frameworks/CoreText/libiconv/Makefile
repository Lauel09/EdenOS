all: ${.OBJDIR}/Makefile build

${.OBJDIR}/Makefile: ${.CURDIR}/configure
	CC=${CC} CXX=${CXX} LD=${CC} AR=${AR} LIBTOOL=${LIBTOOL} RANLIB=${RANLIB} \
	LDFLAGS="-fuse-ld=${LD} --sysroot=${RAVYN_SDKROOT} -mmacos-version-min=${MACOS_VERSION_MIN}" \
	CFLAGS="--sysroot=${RAVYN_SDKROOT} -mmacos-version-min=${MACOS_VERSION_MIN}" \
	${.CURDIR}/configure --prefix=/usr --sysconfdir=/etc \
        --localstatedir=/var --host=${CpuArch}-apple-darwin \
        --disable-doc --disable-nls --disable-rpath --disable-largefile \
        --with-sysroot=${RAVYN_SDKROOT}

build: ${.OBJDIR}/Makefile
# Only the libraries: the src/ tools and tests are not CoreText products and
# their link trips over gnulib's cross-compile printf replacement on arm64
# (undefined _rpl_printf in iconv_no_i18n), while the two dylibs below are
# what the CoreText recipe consumes.
	MAKEFLAGS="" ${GMAKE} -C ${.OBJDIR}/libcharset/lib all
	cp -f ${.OBJDIR}/libcharset/include/localcharset.h ${.OBJDIR}/lib/localcharset.h
	MAKEFLAGS="" ${GMAKE} -C ${.OBJDIR}/lib all
	mkdir -p ${.OBJDIR:H}/stage
	cp -f ${.OBJDIR}/lib/.libs/libiconv.2.dylib \
		${.OBJDIR}/libcharset/lib/.libs/libcharset.1.dylib \
		${.OBJDIR:H}/stage/
