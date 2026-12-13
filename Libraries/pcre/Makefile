GMAKE ?= gmake
SRCDIR ?= ${.CURDIR}

.if "${TARGET_ARCH}" == "arm64" || "${TARGET_ARCH}" == "aarch64"
PCRE_ARCH = arm64
.else
PCRE_ARCH = x86_64
.endif

all:
	mkdir -p ${.OBJDIR}/build
	cd ${.OBJDIR}/build && \
	CC=${CC} CFLAGS="--sysroot=${RAVYN_SDKROOT} -mmacos-version-min=${MACOS_VERSION_MIN} -arch ${PCRE_ARCH}" \
	LDFLAGS="--sysroot=${RAVYN_SDKROOT} -mmacos-version-min=${MACOS_VERSION_MIN} -arch ${PCRE_ARCH} -L${SYSROOT_DIR}/usr/lib/system -L${SYSROOT_DIR}/usr/lib -Wl,-search_paths_first" \
	${SRCDIR}/configure --prefix=/usr --disable-cpp --enable-utf \
	    --enable-unicode-properties --disable-pcregrep-libz --disable-pcregrep-libbz2 \
	    --disable-shared
	cd ${.OBJDIR}/build && MAKEFLAGS="" ${GMAKE} -j2 libpcre.la
	${CC} --sysroot=${RAVYN_SDKROOT} -mmacos-version-min=${MACOS_VERSION_MIN} \
	    -arch ${PCRE_ARCH} -fuse-ld=${LD} -dynamiclib -o ${.OBJDIR}/libpcre.0.dylib \
	    -Wl,-force_load,${.OBJDIR}/build/.libs/libpcre.a \
	    -Wl,-current_version,1.1.0 -Wl,-compatibility_version,1.0.0 \
	    -Wl,-install_name,/usr/lib/libpcre.0.dylib \
	    -L${SYSROOT_DIR}/usr/lib/system -L${SYSROOT_DIR}/usr/lib -Wl,-search_paths_first
	mkdir -p ${SYSROOT_DIR}/usr/lib
	cp -f ${.OBJDIR}/libpcre.0.dylib ${SYSROOT_DIR}/usr/lib/libpcre.0.dylib
