GMAKE ?= gmake

# Old autoconf treats --host without --build as cross_compiling=maybe and
# executes a compiled target test program.  Name the real arm64 build host on
# amd64 so it never runs x86_64 conftest under Rosetta; leave arm64 as is.
.if "${TARGET_ARCH}" == "x86_64" || "${TARGET_ARCH}" == "amd64"
NCURSES_BUILD_ARGS = --build=aarch64-apple-darwin
.else
NCURSES_BUILD_ARGS =
.endif

# Build-time helpers (make_hash, make_keys) and the tic terminfo compiler must
# run on the arm64 host, never as x86_64 target programs.  Use /usr/bin/clang
# for build tools and build tic in a small native host configuration.
.if exists(/usr/bin/clang)
NCURSES_HOST_CC = /usr/bin/clang
.else
NCURSES_HOST_CC = ${HOST_CC}
.endif
NCURSES_HOST_ARGS = --prefix=/usr --sysconfdir=/private/etc \
	--localstatedir=/private/var \
	--without-ada --without-tests --without-manpages --without-cxx \
	--without-cxx-binding --without-debug --with-shared --with-normal \
	--enable-pc-files --without-dlsym --disable-lib-suffixes \
	--enable-termcap --enable-symlinks --disable-widec

all: ${.OBJDIR}/build/lib/libncurses.6.dylib

${.OBJDIR}/build/lib/libncurses.6.dylib: ${.CURDIR}/Makefile
	rm -rf ${.OBJDIR}/build
	mkdir -p ${.OBJDIR}/build
	cd ${.OBJDIR}/build && \
	CC=${CC} CXX=${CXX} CPP="${CC} -E --sysroot=${EDEN_SDKROOT}" CXXCPP="${CXX} -E --sysroot=${EDEN_SDKROOT}" \
	BUILD_CC="${NCURSES_HOST_CC}" CC_FOR_BUILD="${NCURSES_HOST_CC}" \
	CFLAGS="--sysroot=${EDEN_SDKROOT} -mmacos-version-min=${MACOS_VERSION_MIN}" \
	CXXFLAGS="--sysroot=${EDEN_SDKROOT} -mmacos-version-min=${MACOS_VERSION_MIN}" \
	LDFLAGS="--sysroot=${EDEN_SDKROOT} -mmacos-version-min=${MACOS_VERSION_MIN} -fuse-ld=${LD} -L${SYSROOT_DIR}/usr/lib/system -L${SYSROOT_DIR}/usr/lib -Wl,-search_paths_first" \
	${.CURDIR}/configure --prefix=/usr \
        --sysconfdir=/private/etc \
        --localstatedir=/private/var \
        --target=${CpuArch}-apple-darwin19 \
        --host=${CpuArch}-apple-darwin19 ${NCURSES_BUILD_ARGS} \
	--with-build-cc=${NCURSES_HOST_CC} \
	--with-strip-program=${TOOLS}/strip \
        --without-ada --without-tests --enable-pc-files \
        --with-shared --with-normal --with-debug \
        --enable-rpath --without-dlsym --disable-lib-suffixes \
	--enable-termcap --enable-symlinks --enable-ext-colors --without-cxx --without-cxx-binding \
        --enable-rgb-color
	cd ${.OBJDIR}/build && for _d in include ncurses panel menu form; do \
		MAKEFLAGS="" ${GMAKE} -j2 -C "$$_d" || exit 1; \
	done
	for _h in ${.OBJDIR}/build/ncurses/make_hash ${.OBJDIR}/build/ncurses/make_keys; do \
		case " $$(${TOOLS}/lipo -archs "$$_h" 2>/dev/null || true) " in \
			*" arm64 "*|*" arm64e "*) ;; \
			*) echo "ERROR: ncurses build helper $$_h is not native arm64" >&2; exit 1 ;; \
		esac; \
	done
	rm -rf ${.OBJDIR}/build-host && mkdir -p ${.OBJDIR}/build-host
	cd ${.OBJDIR}/build-host && \
	env -u CC -u CXX -u CFLAGS -u CXXFLAGS -u CPPFLAGS -u LDFLAGS -u MACOSX_DEPLOYMENT_TARGET \
	    CC=${NCURSES_HOST_CC} ${.CURDIR}/configure ${NCURSES_HOST_ARGS} && \
	    MAKEFLAGS="" ${GMAKE} -j2 -C include && \
	    MAKEFLAGS="" ${GMAKE} -j2 -C ncurses && \
	    MAKEFLAGS="" ${GMAKE} -j2 -C progs tic
	mkdir -p ${.OBJDIR}/build/progs
	cp -f ${.OBJDIR}/build-host/progs/tic ${.OBJDIR}/build/progs/tic
	case " $$(${TOOLS}/lipo -archs ${.OBJDIR}/build/progs/tic 2>/dev/null || true) " in \
		*" arm64 "*|*" arm64e "*) ;; \
		*) echo "ERROR: ncurses tic is not native arm64" >&2; exit 1 ;; \
	esac
	mkdir -p ${EDEN_SDKROOT}/usr/lib ${SYSROOT_DIR}/usr/lib
	cp -f ${.OBJDIR}/build/lib/libncurses.6.dylib ${EDEN_SDKROOT}/usr/lib/
	cp -f ${.OBJDIR}/build/lib/libncurses.6.dylib ${SYSROOT_DIR}/usr/lib/
	ln -sf libncurses.6.dylib ${EDEN_SDKROOT}/usr/lib/libncurses.dylib
	ln -sf libncurses.6.dylib ${SYSROOT_DIR}/usr/lib/libncurses.dylib

ncurses54: ${.OBJDIR}/build54/lib/libncurses.6.dylib

${.OBJDIR}/build54/lib/libncurses.6.dylib: ${.CURDIR}/Makefile
	rm -rf ${.OBJDIR}/build54
	mkdir -p ${.OBJDIR}/build54
	cd ${.OBJDIR}/build54 && \
	CC=${CC} CXX=${CXX} CPP="${CC} -E --sysroot=${EDEN_SDKROOT}" CXXCPP="${CXX} -E --sysroot=${EDEN_SDKROOT}" \
	BUILD_CC="${NCURSES_HOST_CC}" CC_FOR_BUILD="${NCURSES_HOST_CC}" \
	CFLAGS="--sysroot=${EDEN_SDKROOT} -mmacos-version-min=${MACOS_VERSION_MIN}" \
	CXXFLAGS="--sysroot=${EDEN_SDKROOT} -mmacos-version-min=${MACOS_VERSION_MIN}" \
	LDFLAGS="--sysroot=${EDEN_SDKROOT} -mmacos-version-min=${MACOS_VERSION_MIN} -fuse-ld=${LD} -L${SYSROOT_DIR}/usr/lib/system -L${SYSROOT_DIR}/usr/lib -Wl,-search_paths_first -Wl,-alias_list,${.CURDIR}/ncurses60_aliases.list" \
	${.CURDIR}/configure --prefix=/usr \
        --sysconfdir=/private/etc \
        --localstatedir=/private/var \
        --target=${CpuArch}-apple-darwin19 \
        --host=${CpuArch}-apple-darwin19 ${NCURSES_BUILD_ARGS} \
	--with-build-cc=${NCURSES_HOST_CC} \
	--with-strip-program=${TOOLS}/strip \
        --without-ada --without-tests --enable-pc-files \
        --with-shared --with-normal --with-debug \
        --enable-rpath --without-dlsym --disable-lib-suffixes \
	--enable-termcap --enable-symlinks --enable-ext-colors --without-cxx --without-cxx-binding \
        --enable-rgb-color --disable-reentrant
	cd ${.OBJDIR}/build54 && MAKEFLAGS="" ${GMAKE} -j1 -C include
	cd ${.OBJDIR}/build54 && MAKEFLAGS="" ${GMAKE} -j4 -C ncurses
	cd ${.OBJDIR}/build54 && MAKEFLAGS="" ${GMAKE} -j4 -C panel
	${TOOLS}/install_name_tool -id /usr/lib/libncurses.5.4.dylib ${.OBJDIR}/build54/lib/libncurses.6.dylib
	codesign -f -s - ${.OBJDIR}/build54/lib/libncurses.6.dylib
	${TOOLS}/install_name_tool -id /usr/lib/libpanel.5.4.dylib \
		-change /usr/lib/libncurses.6.dylib /usr/lib/libncurses.5.4.dylib \
		${.OBJDIR}/build54/lib/libpanel.6.dylib
	codesign -f -s - ${.OBJDIR}/build54/lib/libpanel.6.dylib
	mkdir -p ${SYSROOT_DIR}/usr/lib
	rm -f ${SYSROOT_DIR}/usr/lib/libncurses.5.4.dylib \
		${SYSROOT_DIR}/usr/lib/libncurses.dylib \
		${SYSROOT_DIR}/usr/lib/libcurses.dylib \
		${SYSROOT_DIR}/usr/lib/libtermcap.dylib \
		${SYSROOT_DIR}/usr/lib/libpanel.5.4.dylib \
		${SYSROOT_DIR}/usr/lib/libpanel.dylib
	cp -f ${.OBJDIR}/build54/lib/libncurses.6.dylib ${SYSROOT_DIR}/usr/lib/libncurses.5.4.dylib
	cp -f ${.OBJDIR}/build54/lib/libpanel.6.dylib ${SYSROOT_DIR}/usr/lib/libpanel.5.4.dylib
	ln -sfn libncurses.5.4.dylib ${SYSROOT_DIR}/usr/lib/libncurses.dylib
	ln -sfn libncurses.5.4.dylib ${SYSROOT_DIR}/usr/lib/libcurses.dylib
	ln -sfn libncurses.5.4.dylib ${SYSROOT_DIR}/usr/lib/libtermcap.dylib
	ln -sfn libpanel.5.4.dylib ${SYSROOT_DIR}/usr/lib/libpanel.dylib
