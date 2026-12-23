SUBDIR =
MK_WERROR = no
LIB = launch
.PATH: ${.OBJDIR}
SRCS = libbootstrap.c liblaunch.c libvproc.c \
	jobUser.c launchd_helperUser.c launchd_helperServer.c

COMMONFLAGS = --sysroot=${EDEN_SDKROOT} -g -DPRIVATE \
	-mmacos-version-min=${MACOS_VERSION_MIN} \
	-Wno-implicit-function-declaration -Wno-int-conversion \
	-I${ROOT_SOURCE_DIR}/Kernel/xnu/bsd -I${.CURDIR} \
	-I${.CURDIR}/../../openbsm -I${.CURDIR:H}/libdispatch/config \
	-I${.CURDIR:H}/libsystem_pthread \
	-I${.CURDIR:H}/libsystem_c/fbsdcompat \
	-I${ROOT_SOURCE_DIR}/BSD/sbin/launchd \
	-I${EDEN_SDKROOT}/usr/local/include \
	-I${EDEN_SDKROOT}/usr/local/include/kernel \
	-I${ROOT_SOURCE_DIR}/Kernel/xnu/libsyscall/wrappers/libproc \
	-I${.CURDIR:H} -I${.OBJDIR} -I${.CURDIR:H}/private \
	-idirafter${MAKEOBJDIRPREFIX:U${ROOT_BINARY_DIR}}${ROOT_SOURCE_DIR}/Kernel/xnu/EXPORT_HDRS/osfmk \
	-idirafter${ROOT_SOURCE_DIR}/Kernel/xnu/osfmk \
	-idirafter${MAKEOBJDIRPREFIX:U${ROOT_BINARY_DIR}}${ROOT_SOURCE_DIR}/Kernel/xnu/EXPORT_HDRS/san

CFLAGS = ${COMMONFLAGS}
#	-include${EDEN_SDKROOT}/usr/include/sys/_types/_mach_port_t.h \
	-include${EDEN_SDKROOT}/usr/include/stdatomic.h

MIG_FLAGS = ${COMMONFLAGS} -D__MigTypeCheck

LDFLAGS = -mmacos-version-min=${MACOS_VERSION_MIN} -umbrella System \
	-Wl,-current_version,1738.0.17 -Wl,-compatibility_version,1.0.0 \
	-Wl,-install_name,/usr/lib/system/liblaunch.dylib \
	-L${EDEN_SDKROOT}/usr/lib/system -L${EDEN_SDKROOT}/usr/lib \
	-lcompiler_rt -ldispatch -lsystem_c -lsystem_kernel -lsystem_malloc \
	-lsystem_asl -ldyld -lsystem_platform -lsystem_pthread

all: ${.OBJDIR}/lib${LIB}.dylib

launchd_helperUser.c: ${.CURDIR}/helper.defs
	${MIG} ${MIG_FLAGS} -header helper.h -sheader helperServer.h \
	  ${.CURDIR}/helper.defs

helper.h launchd_helperServer.c: launchd_helperUser.c

# One rule per mig run: two names on one rule run it twice at once.
jobUser.c: ${.CURDIR}/job.defs
	${MIG} ${MIG_FLAGS} -sheader jobServer.h ${.CURDIR}/job.defs
# mig leaves the OOL-ports descriptor's copy field uninitialized, and the
# kernel rejects anything but PHYSICAL/VIRTUAL copy with MACH_SEND_INVALID_TYPE
# (ipc_kmsg.c ipc_kmsg_copyin_ool_ports_descriptor).  Initialize it.
	sed -e 's|\(InP->request_fds.type = MACH_MSG_OOL_PORTS_DESCRIPTOR;\)|\1 InP->request_fds.copy = MACH_MSG_PHYSICAL_COPY;|' \
	  jobUser.c > jobUser.c.new && mv jobUser.c.new jobUser.c

job.h: jobUser.c

# These include MIG headers, which a parallel first build must generate first.
libbootstrap.o liblaunch.o libvproc.o libbootstrap.pico liblaunch.pico libvproc.pico: job.h helper.h
lib${LIB}.a: jobUser.c launchd_helperUser.c
${.OBJDIR}/lib${LIB}.dylib: lib${LIB}.a
	${CC} -fuse-ld=${LD} -shared -dylib -o ${.TARGET} \
	  -Wl,-force_load,${.OBJDIR}/lib${LIB}.a ${LDFLAGS}
	mkdir -p ${EDEN_SDKROOT}/usr/lib/system ${SYSROOT_DIR}/usr/lib/system
	cp -f ${.TARGET} ${EDEN_SDKROOT}/usr/lib/system/
	rm -f ${EDEN_SDKROOT}/usr/lib/system/liblaunch.tbd
	cp -f ${.TARGET} ${SYSROOT_DIR}/usr/lib/system/

.include <bsd.lib.mk>
