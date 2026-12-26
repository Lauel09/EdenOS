SUBDIR =
MK_WERROR = no
LIB = system_notify
SRCS = libnotify.c notify_client.c table.c

.PATH: ${.OBJDIR}
SRCS += notify_ipcUser.c
SLF = /System/Library/Frameworks

# notify_probes.h is the disabled-probe form of notify_probes.d (no DTrace).

CFLAGS = --sysroot=${EDEN_SDKROOT} -mmacos-version-min=${MACOS_VERSION_MIN} \
	-DPRIVATE -D__APPLE__ -fblocks -DDISPATCH_USE_DTRACE=0 \
	-DTARGET_OS_BRIDGE=0 \
	-w -Wno-int-conversion -Wno-implicit-int \
	-I${.CURDIR}/../liblaunch \
	-I${.CURDIR}/../private \
	-I${.CURDIR}/../libsystem_c \
	-I${.CURDIR}/../libdispatch/private  \
	-I${.OBJDIR} \
	-I${ROOT_BINARY_DIR}/${CpuArch} \
	-I${EDEN_SDKROOT}/usr/local/include/kernel \
	-I${EDEN_SDKROOT}${SLF}/System.framework/Versions/B/PrivateHeaders

MIG_FLAGS = ${CFLAGS} -D__MigTypeCheck

# List liblaunch before libxpc: the seeded CLT libxpc.tbd also claims
# _bootstrap_look_up2, and a first-match link binds it to libxpc, which does
# not export it at runtime (liblaunch does).
LDFLAGS = -Wl,-syslibroot,${EDEN_SDKROOT}/usr/lib -umbrella System \
	-L${EDEN_SDKROOT}/usr/lib -L${EDEN_SDKROOT}/usr/lib/system \
	-Wl,-current_version,241 -Wl,-compatibility_version,1 \
	-Wl,-install_name,/usr/lib/system/libsystem_notify.dylib \
	-mmacos-version-min=${MACOS_VERSION_MIN} -llaunch -lxpc -lsystem_blocks \
	-lsystem_c -lsystem_kernel -lsystem_platform -lsystem_asl \
	-lsystem_malloc -ldispatch -ldyld

all: ${.OBJDIR}/lib${LIB}.dylib

notify_ipcUser.c: ${.CURDIR}/notify_ipc.defs
	${MIG} ${MIG_FLAGS} -novouchers -header notify_ipc.h \
		${.CURDIR}/notify_ipc.defs
	@touch notify_ipc.h notify_ipcUser.c notify_ipcServer.c 2>/dev/null || true
notify_ipc.h notify_ipcServer.c: notify_ipcUser.c

lib${LIB}.a: notify_ipcUser.c notify_ipc.h
notify_client.o: notify_ipc.h
libnotify.o: notify_ipc.h

${.OBJDIR}/lib${LIB}.dylib: lib${LIB}.a
	${CC} -fuse-ld=${LD} -shared -dylib -o ${.TARGET} \
		-Wl,-force_load,${.OBJDIR}/lib${LIB}.a ${LDFLAGS}
	mkdir -p ${EDEN_SDKROOT}/usr/lib/system ${SYSROOT_DIR}/usr/lib/system
	cp -f ${.TARGET} ${EDEN_SDKROOT}/usr/lib/system/
	rm -f ${EDEN_SDKROOT}/usr/lib/system/libsystem_notify.tbd
	cp -f ${.TARGET} ${SYSROOT_DIR}/usr/lib/system/

.include <bsd.lib.mk>
