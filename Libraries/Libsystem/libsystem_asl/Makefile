MK_WERROR = no
SUBDIR =
LIB = system_asl
SRCS =  asl.c \
	asl_client.c \
	asl_core.c \
	asl_fd.c \
	asl_file.c \
	asl_legacy1.c \
	asl_msg.c \
	asl_msg_list.c \
	asl_mt_shim.c \
	asl_object.c \
	asl_store.c \
	asl_string.c \
	asl_util.c \
	syslog.c \
	asl_ipcUser.c

SLF = /System/Library/Frameworks
# arm64: osfmk/arm/proc_reg.h (reached via Kernel.framework PrivateHeaders)
# requires a board-config macro.  Match the kernel lane's MACHINE_CONFIG
# (BCM2837; tools/kbuild-arm64.sh).  x86_64 build unaffected.
.if "${TARGET_ARCH}" == "arm64" || "${TARGET_ARCH}" == "aarch64"
ARCH_DEFINES = -DARM64_BOARD_CONFIG_BCM2837
.endif
CFLAGS = -DXPC_DEBUG -DMACH -D__APPLE__ -D__DARWIN_C_LEVEL=__DARWIN_C_FULL \
	${ARCH_DEFINES} \
	-D_DARWIN_C_SOURCE -D_POSIX_C_SOURCE=200809L -fblocks \
	--sysroot=${EDEN_SDKROOT} -mmacos-version-min=${MACOS_VERSION_MIN} \
	-Wno-implicit-function-declaration -Wno-error \
	-isystem${EDEN_SDKROOT}/usr/include/c++/v1 -I${.CURDIR} \
	-I${.CURDIR:H}/liblaunch -I${.CURDIR}/../../MiscLibs \
	-I${.CURDIR}/../../openbsm \
	-I${.CURDIR:H}/libsystem_info/membership.subproj \
	-I${ROOT_SOURCE_DIR}/BSD/syslog/aslcommon \
	-idirafter${ROOT_SOURCE_DIR}/Kernel/xnu/libkern \
	-I${EDEN_SDKROOT}/usr/local/include \
	-I${EDEN_SDKROOT}/usr/local/include/kernel \
	-I${EDEN_SDKROOT}${SLF}/System.framework/Versions/B/PrivateHeaders \
	-idirafter${EDEN_SDKROOT}${SLF}/Kernel.framework/Versions/A/PrivateHeaders \
	-I${.CURDIR:H}/private -I${.OBJDIR} \
	-include${EDEN_SDKROOT}/usr/include/stdatomic.h

MIG_FLAGS = -DPRIVATE -DXPC_DEBUG -DMACH -D__APPLE__ -fblocks \
    --sysroot=${EDEN_SDKROOT} -mmacos-version-min=${MACOS_VERSION_MIN}

asl_ipcUser.c: ${.CURDIR}/asl_ipc.defs
	${MIG} ${MIG_FLAGS} -header asl_ipc.h ${.CURDIR}/asl_ipc.defs
asl_ipc.h: asl_ipcUser.c

# asl.c and asl_client.c include the generated header; without this
# edge -j compiles them while mig is still generating it.
asl.o asl_client.o: asl_ipc.h

# liblaunch before libxpc: the seeded CLT libxpc.tbd claims
# _bootstrap_look_up2 but only liblaunch exports it at runtime.
LDFLAGS = -mmacos-version-min=${MACOS_VERSION_MIN} -umbrella System \
	-Wl,-syslibroot,${EDEN_SDKROOT}/usr/lib \
	-L${EDEN_SDKROOT}/usr/lib/system -L${EDEN_SDKROOT}/usr/lib \
	-lCrashReporterClient -ldyld -lsystem_kernel -lsystem_platform \
	-lsystem_pthread -lsystem_malloc -lsystem_c -lsystem_trace \
	-lsystem_notify -ldispatch -llaunch -lxpc -Wl,-upward-lsystem_info \
	-Wl,-install_name,/usr/lib/system/libsystem_asl.dylib \
	-Wl,-current_version,377.0.1 -Wl,-compatibility_version,1.0.0

all: ${.OBJDIR}/lib${LIB}.dylib

${.OBJDIR}/lib${LIB}.dylib: asl_ipcUser.c lib${LIB}.a
	${CC} -shared -dylib -fuse-ld=${LD} -o ${.TARGET} \
	  -Wl,-force_load,${.OBJDIR}/lib${LIB}.a ${LDFLAGS}
	mkdir -p ${EDEN_SDKROOT}/usr/lib/system ${SYSROOT_DIR}/usr/lib/system
	cp -f ${.TARGET} ${EDEN_SDKROOT}/usr/lib/system/
	rm -f ${EDEN_SDKROOT}/usr/lib/system/libsystem_asl.tbd
	cp -f ${.TARGET} ${SYSROOT_DIR}/usr/lib/system/

.include <bsd.lib.mk>
