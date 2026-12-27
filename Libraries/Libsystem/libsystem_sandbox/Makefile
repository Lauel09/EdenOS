# libsystem_sandbox: the sandbox check API (see sandbox.h for why every
# check answers "allowed" on ravynOS).
SUBDIR =
MK_WERROR = no
LIB = system_sandbox
SRCS = sandbox.c d7_rootless.c d7_sandbox_data.c c60_sandbox.c

CFLAGS = --sysroot=${EDEN_SDKROOT} -mmacos-version-min=${MACOS_VERSION_MIN} \
	-Wno-nullability-completeness
# sandbox.c wraps the source-profile init entry points to record applied state.
CFLAGS.d7_rootless.c+= -Dsandbox_init_with_parameters=d7_rootless_sandbox_init_with_parameters \
	-Dsandbox_init=d7_rootless_sandbox_init
LDFLAGS = --sysroot=${EDEN_SDKROOT} -mmacos-version-min=${MACOS_VERSION_MIN} \
	-Wl,-current_version,2680.0.50 -Wl,-compatibility_version,1 \
	-umbrella System \
	-Wl,-install_name,/usr/lib/system/libsystem_sandbox.dylib

INCS = sandbox.h
INCSDIR = ${EDEN_SDKROOT}/usr/include

all: ${.OBJDIR}/lib${LIB}.dylib

${.OBJDIR}/lib${LIB}.dylib: lib${LIB}.a copyincs
	${CC} -fuse-ld=${LD} -shared -dylib -o ${.TARGET} \
	  -Wl,-force_load,${.OBJDIR}/lib${LIB}.a ${LDFLAGS}
	mkdir -p ${EDEN_SDKROOT}/usr/lib/system ${SYSROOT_DIR}/usr/lib/system
	cp -f ${.TARGET} ${EDEN_SDKROOT}/usr/lib/system/
	rm -f ${EDEN_SDKROOT}/usr/lib/system/libsystem_sandbox.tbd
	cp -f ${.TARGET} ${SYSROOT_DIR}/usr/lib/system/

copyincs: ${INCS}
	mkdir -p ${INCSDIR}
.for inc in ${INCS}
	cp -f ${.CURDIR}/${inc} ${INCSDIR}/
.endfor

.include <bsd.lib.mk>
