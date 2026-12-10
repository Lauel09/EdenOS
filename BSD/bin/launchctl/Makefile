SUBDIR =
.include <bsd.own.mk>

PROG= launchctl
MAN= launchctl.1
MK_WERROR= no

# Standalone builds (SUBDIR=BSD/bin/launchctl) do not get the exported flags
# from BSD/bin/Makefile; repeating them there is harmless.
CFLAGS+= --sysroot=${RAVYN_SDKROOT} -mmacos-version-min=${MACOS_VERSION_MIN} \
	-Wno-nullability-completeness
LDFLAGS+= --sysroot=${RAVYN_SDKROOT} -mmacos-version-min=${MACOS_VERSION_MIN} \
	-fuse-ld=${LD}

LAUNCHD_SRC= ${.CURDIR}/../../old-launchd

.PATH: ${LAUNCHD_SRC}/support
.PATH: ${LAUNCHD_SRC}/man

# D9b: build Apple's launchctl, not the JSON one this directory used to hold.
# Local headers come from Apple's liblaunch and src trees; the rest of the
# userland interfaces come from the staged SDK.
CFLAGS+= -I${LAUNCHD_SRC}/support -I${LAUNCHD_SRC}/liblaunch -I${LAUNCHD_SRC}/src
CFLAGS+= -I${.CURDIR}/../../include/apple
CFLAGS+= -I${RAVYN_SDKROOT}/System/Library/Frameworks/System.framework/PrivateHeaders
CFLAGS+= -I${.CURDIR}/../../usr.sbin/mDNSResponder/mDNSShared
CFLAGS+= -I${.CURDIR}/../../lib/libedit/src
CFLAGS+= -fblocks -D__APPLE__ -DPRIVATE -D_DARWIN_USE_64_BIT_INODE=1
CFLAGS+= -F${RAVYN_SDKROOT}/System/Library/Frameworks

# Apple's launchctl links libSystem plus CoreFoundation and IOKit.  libedit is
# a weak import (launchctl checks `if (!readline)`), and dns_sd.h is included
# but no symbol from it is referenced.
LDFLAGS+= -F${RAVYN_SDKROOT}/System/Library/Frameworks
# ld64 refuses a direct link to liblaunch.dylib (it is umbrella-only), so use
# the same flat-namespace form as BSD/sbin/launchd/Makefile: libSystem.B
# re-exports the real liblaunch at runtime, where _launch_msg/_vproc_* live.
# libedit is a strong reference here: launchctl's main() exits with failure if
# the readline symbol is NULL, and this dyld does not load a weak dylib whose
# only reference is weak.  libedit.dylib is always staged for /bin/sh anyway.
LDFLAGS+= -framework CoreFoundation -framework IOKit
LDFLAGS+= -lSystem -Wl,-flat_namespace -undefined dynamic_lookup -ledit
# runtime.c's opaque-time conversion uses __uint128_t division; the compiler
# emits ___udivti3, which libSystem does not export.  Apple's own programs get
# it from libclang_rt, built by the Libraries stage before BSD.
LDADD+= ${RAVYN_SDKROOT}/usr/lib/libclang_rt.osx.a

SRCS= launchctl.c

all: to-sysroot
to-sysroot: ${PROG}
	mkdir -p ${SYSROOT_DIR}/bin
	cp -f ${PROG} ${SYSROOT_DIR}/bin/

.include <bsd.prog.mk>
