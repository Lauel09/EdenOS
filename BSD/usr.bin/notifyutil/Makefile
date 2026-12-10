# A9: notifyutil(1) -- Apple's notifyd client, built by world rules.
# Z5 request: replace the ad-hoc Y5-build-notifyutil.sh sysroot drop with a
# real BSD leaf Makefile.  The source (notifyutil.c) is Apple open source;
# its libsystem_notify/libsystem_c headers and the libSystem flat-namespace
# binding mirror the Y5/Y5-build-notifyutil.sh recipe.
MK_TESTS = no
# Apple-derived source uses uint32_t loop indices compared to int argc;
# Apple builds it without -Werror.  Mirror that (same pattern as usr.bin/md5).
MK_WERROR = no
CFLAGS = --sysroot=${RAVYN_SDKROOT} -mmacos-version-min=${MACOS_VERSION_MIN} \
        -Wno-nullability-completeness
LDFLAGS = --sysroot=${RAVYN_SDKROOT} -mmacos-version-min=${MACOS_VERSION_MIN} \
        -fuse-ld=${LD}
.export CFLAGS LDFLAGS MK_TESTS

.include <src.opts.mk>

PROG=	notifyutil
SRCS=	notifyutil.c
MAN=	notifyutil.1

CFLAGS+= -I${ROOT_SOURCE_DIR}/Libraries/Libsystem/libsystem_notify \
         -I${ROOT_SOURCE_DIR}/Libraries/Libsystem/libsystem_c
LDFLAGS+=-Wl,-flat_namespace -undefined dynamic_lookup

all: to-sysroot

to-sysroot: ${PROG}
	mkdir -p ${SYSROOT_DIR}/usr/bin
	cp -f ${PROG} ${SYSROOT_DIR}/usr/bin/

.include <bsd.prog.mk>
