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
TOOLCHAIN = ${MAKEOBJDIRPREFIX}/Developer/Platforms/EdenOS.platform/Developer/Toolchains/Default.xctoolchain
.endif
.if defined(TARGET_ARCH) && "${TARGET_ARCH}" == "arm64"
.if !defined(EDEN_SDKROOT)
EDEN_SDKROOT = ${MAKEOBJDIRPREFIX}/Developer/Platforms/EdenOS.platform/Developer/SDKs/EdenOS.sdk
.endif
.else
.if !defined(EDEN_SDKROOT)
EDEN_SDKROOT = ${MAKEOBJDIRPREFIX}/Developer/Platforms/EdenOS.platform/Developer/SDKs/EdenOS-amd64.sdk
.endif
.if !exists(${EDEN_SDKROOT}/usr/include)
.error zsh: amd64 SDK missing at ${EDEN_SDKROOT} (refusing to fall back to arm64)
.endif
.endif
.if !defined(MACOS_VERSION_MIN)
MACOS_VERSION_MIN = 10.15
.endif

ZOBJ=		${MAKEOBJDIRPREFIX}${.CURDIR}
GMAKE?=		gmake
# arm64 cross build (lane A3): TARGET_ARCH=arm64 comes from the top-level
# plumbing; standalone builds keep the x86_64 defaults above.
.if defined(TARGET_ARCH) && ${TARGET_ARCH} == "arm64"
ZARCH=		arm64
ZHOST=		aarch64-apple-darwin19
ZBUILD=		x86_64-apple-darwin23
ZTARGET=	aarch64-apple-darwin
.else
ZARCH=		x86_64
ZHOST=		x86_64-apple-darwin19
ZBUILD=		aarch64-apple-darwin
ZTARGET=	x86_64-apple-darwin
.endif
# Prefer the CMake-generated target compiler wrapper when CC is a real caller
# supplied compiler (it unsets MACOSX_DEPLOYMENT_TARGET and adds --target).
# Otherwise generate a wrapper around an arm64-runnable clang with an explicit
# --target so the build never executes the packaged x86_64 clang default from
# a bare llvm-arm64 clang.cfg.
.if defined(CC) && !empty(CC) && "${CC}" != "${TOOLS}/clang" && exists(${CC})
ZCC=		${CC}
ZCC_IS_WRAPPER=	yes
.else
ZCC=		${ZOBJ}/tools/clang-target
ZCC_IS_WRAPPER=	no
.endif
ZSYSFLAGS=	--sysroot=${EDEN_SDKROOT} -mmacos-version-min=${MACOS_VERSION_MIN} -arch ${ZARCH}

CONFIGURE_ARGS+=	--host=${ZHOST} --build=${ZBUILD}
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
	mkdir -p ${ZOBJ}/lib ${ZOBJ}/tools
.if "${ZCC_IS_WRAPPER}" == "no"
	@_lipo=/usr/bin/lipo; [ -x "$$_lipo" ] || _lipo=lipo; \
	_clang=""; \
	for _c in "${HOST_CC}" /usr/bin/clang "${TOOLCHAIN}/usr/bin/clang-17" "${TOOLCHAIN}/usr/bin/clang"; do \
		[ -n "$$_c" ] && [ -x "$$_c" ] || continue; \
		_a=$$("$$_lipo" -archs "$$_c" 2>/dev/null || true); \
		case " $$_a " in *" arm64 "*|*" arm64e "*) _clang="$$_c"; break ;; esac; \
	done; \
	[ -n "$$_clang" ] || { echo "ERROR: zsh: no arm64-runnable clang driver found" >&2; exit 1; }; \
	printf '#!/bin/sh\nunset MACOSX_DEPLOYMENT_TARGET\nexec "%s" --target=${ZTARGET} "$$@"\n' "$$_clang" > "${ZCC}.tmp" && \
	chmod 755 "${ZCC}.tmp" && mv -f "${ZCC}.tmp" "${ZCC}"
.endif
	${ZCC} ${ZSYSFLAGS} -O2 -c ${.CURDIR}/eden/termcap.c -o ${ZOBJ}/lib/termcap.o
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
