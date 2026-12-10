all: ${.OBJDIR}/Makefile build

${.OBJDIR}/Makefile: ${.CURDIR}/configure
	CC=${CC} CXX=${CXX} LD=${CC} AR=${AR} RANLIB=${RANLIB} LIBTOOL=${LIBTOOL} \
	LDFLAGS="-fuse-ld=${LD} --sysroot=${RAVYN_SDKROOT} -mmacos-version-min=${MACOS_VERSION_MIN}" \
	CFLAGS="--sysroot=${RAVYN_SDKROOT} -mmacos-version-min=${MACOS_VERSION_MIN}" \
	${.CURDIR}/configure --prefix=/usr --sysconfdir=/etc \
        --localstatedir=/var --host=${CpuArch}-apple-darwin \
        --disable-doc --disable-nls --disable-rpath  \
        --with-sysroot=${RAVYN_SDKROOT}

build: ${.OBJDIR}/Makefile
	# Fresh-checkout timestamps can make the pregenerated autotools files
	# look older than their inputs, and gmake would then require
	# aclocal/autoconf/automake (not host tools here). Touch them in
	# dependency order so the shipped generated files are used as-is.
	touch ${.CURDIR}/aclocal.m4
	touch ${.CURDIR}/configure ${.CURDIR}/config.h.in
	find ${.CURDIR} -name Makefile.in -exec touch {} +
	MAKEFLAGS="" ${GMAKE} -C ${.OBJDIR}
	mkdir -p ${.OBJDIR:H}/stage
	cp -f ${.OBJDIR}/src/liblzma/.libs/liblzma.5.dylib ${.OBJDIR:H}/stage/
