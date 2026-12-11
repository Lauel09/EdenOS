# zsh(1): cross-built as an x86_64 Mach-O against the ravynOS SDK and installed
# into the sysroot as /bin/zsh (tools/xnu-boot.sh stages sysroot/bin).
#
# Built out of tree under ${MAKEOBJDIRPREFIX}${.CURDIR} with the toolchain and
# sysroot variables exported by the top-level Makefile (`bmake zsh`).  zsh's
# generated makefiles are GNU/POSIX make; they are run with ${GMAKE}.
#
# The sysroot has no curses/termcap library, so ravyn/termcap.c (a small
# built-in termcap: vt100, ansi, xterm family, linux, dumb) is built into
# libtermcap.a and zsh is configured with --with-term-lib=termcap.  Modules
# are linked statically (--disable-dynamic): no dlopen of .so bundles in the
# guest.  Optional modules that need extra libraries (gdbm, pcre, cap) are off.
SUBDIR =
MK_WERROR = no

.if !defined(MAKEOBJDIRPREFIX)
MAKEOBJDIRPREFIX = ${.CURDIR:H:H:H}/../build
.endif
.if !defined(SYSROOT_DIR)
SYSROOT_DIR = ${MAKEOBJDIRPREFIX}/sysroot
.endif
.if !defined(TOOLCHAIN)
TOOLCHAIN = ${MAKEOBJDIRPREFIX}/Developer/Platforms/ravynOS.platform/Developer/Toolchains/Default.xctoolchain
.endif
.if !defined(RAVYN_SDKROOT)
RAVYN_SDKROOT = ${MAKEOBJDIRPREFIX}/Developer/Platforms/ravynOS.platform/Developer/SDKs/ravynOS.sdk
.endif
.if !defined(MACOS_VERSION_MIN)
MACOS_VERSION_MIN = 10.15
.endif

ZOBJ=		${MAKEOBJDIRPREFIX}${.CURDIR}
GMAKE?=		gmake
ZCC=		${TOOLCHAIN}/usr/bin/clang
# arm64 cross build (lane A3): TARGET_ARCH=arm64 comes from the top-level
# plumbing; standalone builds keep the x86_64 defaults above.
.if defined(TARGET_ARCH) && ${TARGET_ARCH} == "arm64"
ZARCH=		arm64
ZHOST=		aarch64-apple-darwin19
.else
ZARCH=		x86_64
ZHOST=		x86_64-apple-darwin19
.endif
ZSYSFLAGS=	--sysroot=${RAVYN_SDKROOT} -mmacos-version-min=${MACOS_VERSION_MIN} -arch ${ZARCH}

CONFIGURE_ARGS+=	--host=${ZHOST} --build=x86_64-apple-darwin23
CONFIGURE_ARGS+=	--prefix=/usr --sysconfdir=/etc --bindir=/bin
CONFIGURE_ARGS+=	--with-term-lib=termcap
CONFIGURE_ARGS+=	--disable-dynamic --disable-gdbm --disable-pcre --disable-cap
CONFIGURE_ARGS+=	--enable-stack-allocation
CONFIGURE_ARGS+=	--enable-etcdir=/etc
CONFIGURE_ARGS+=	--enable-function-subdirs
CONFIGURE_ARGS+=	--enable-maildir-support
CONFIGURE_ARGS+=	--enable-multibyte
CONFIGURE_ARGS+=	--with-tcsetpgrp

# The checked-in configure/config.h.in are newer than configure.ac in
# substance but not by mtime; never try to run autoconf.
GMAKE_FLAGS=	-o ${.CURDIR}/configure -o ${.CURDIR}/config.h.in \
		-o ${.CURDIR}/stamp-h.in -o ${.CURDIR}/aclocal.m4

all: zsh

zsh:
	mkdir -p ${ZOBJ}/lib
	${ZCC} ${ZSYSFLAGS} -O2 -c ${.CURDIR}/ravyn/termcap.c -o ${ZOBJ}/lib/termcap.o
	rm -f ${ZOBJ}/lib/libtermcap.a
	${TOOLCHAIN}/usr/bin/ar rcs ${ZOBJ}/lib/libtermcap.a ${ZOBJ}/lib/termcap.o
	${TOOLCHAIN}/usr/bin/ranlib ${ZOBJ}/lib/libtermcap.a
	cd ${ZOBJ} && test -f config.status || \
	    env CC="${ZCC}" AR="${TOOLCHAIN}/usr/bin/ar" RANLIB="${TOOLCHAIN}/usr/bin/ranlib" \
	    CPP="${ZCC} -E ${ZSYSFLAGS}" \
	    CFLAGS="${ZSYSFLAGS} -O2 -Wno-nullability-completeness -Wno-incompatible-sysroot -Wno-implicit-function-declaration -Wno-int-conversion" \
	    LDFLAGS="${ZSYSFLAGS} -fuse-ld=${TOOLCHAIN}/usr/bin/ld64 -L${ZOBJ}/lib" \
	    ${.CURDIR}/configure ${CONFIGURE_ARGS}
	cd ${ZOBJ} && env -u MAKEFLAGS -u MAKELEVEL ${GMAKE} ${GMAKE_FLAGS}
	mkdir -p ${SYSROOT_DIR}/bin
	cd ${ZOBJ} && env -u MAKEFLAGS -u MAKELEVEL ${GMAKE} ${GMAKE_FLAGS} \
	    install.bin install.fns DESTDIR=${SYSROOT_DIR}
	rm -f ${SYSROOT_DIR}/bin/zsh-* ${SYSROOT_DIR}/bin/zsh.old

install: zsh

clean:
	rm -rf ${ZOBJ}

includes:
