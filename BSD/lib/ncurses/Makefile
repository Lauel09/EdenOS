GMAKE ?= gmake

all: ${.OBJDIR}/build/lib/libncurses.6.dylib

${.OBJDIR}/build/lib/libncurses.6.dylib: ${.CURDIR}/Makefile
	rm -rf ${.OBJDIR}/build
	mkdir -p ${.OBJDIR}/build
	cd ${.OBJDIR}/build && \
	CC=${CC} CXX=${CXX} CPP="${CC} -E --sysroot=${EDEN_SDKROOT}" CXXCPP="${CXX} -E --sysroot=${EDEN_SDKROOT}" \
	CFLAGS="--sysroot=${EDEN_SDKROOT} -mmacos-version-min=${MACOS_VERSION_MIN}" \
	CXXFLAGS="--sysroot=${EDEN_SDKROOT} -mmacos-version-min=${MACOS_VERSION_MIN}" \
	LDFLAGS="--sysroot=${EDEN_SDKROOT} -mmacos-version-min=${MACOS_VERSION_MIN} -fuse-ld=${LD} -L${SYSROOT_DIR}/usr/lib/system -L${SYSROOT_DIR}/usr/lib -Wl,-search_paths_first" \
	${.CURDIR}/configure --prefix=/usr \
        --sysconfdir=/private/etc \
        --localstatedir=/private/var \
        --target=${CpuArch}-apple-darwin19 \
        --host=${CpuArch}-apple-darwin19 \
	--with-strip-program=${TOOLS}/strip \
        --without-ada --without-tests --enable-pc-files \
        --with-shared --with-normal --with-debug \
        --enable-rpath --without-dlsym --disable-lib-suffixes \
	--enable-termcap --enable-symlinks --enable-ext-colors --without-cxx --without-cxx-binding \
        --enable-rgb-color
	cd ${.OBJDIR}/build && MAKEFLAGS="" ${GMAKE} -j2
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
	CFLAGS="--sysroot=${EDEN_SDKROOT} -mmacos-version-min=${MACOS_VERSION_MIN}" \
	CXXFLAGS="--sysroot=${EDEN_SDKROOT} -mmacos-version-min=${MACOS_VERSION_MIN}" \
	LDFLAGS="--sysroot=${EDEN_SDKROOT} -mmacos-version-min=${MACOS_VERSION_MIN} -fuse-ld=${LD} -L${SYSROOT_DIR}/usr/lib/system -L${SYSROOT_DIR}/usr/lib -Wl,-search_paths_first -Wl,-alias_list,${.CURDIR}/ncurses60_aliases.list" \
	${.CURDIR}/configure --prefix=/usr \
        --sysconfdir=/private/etc \
        --localstatedir=/private/var \
        --target=${CpuArch}-apple-darwin19 \
        --host=${CpuArch}-apple-darwin19 \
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
