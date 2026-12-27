# syslogd (Apple syslog-377): the com.apple.system.logger Mach service and
# the /var/run/syslog socket.  D10: Apple's source, started by launchd from
# com.apple.syslogd.plist.
SUBDIR =
PROG = syslogd
MAN =
MK_WERROR = no
MK_PIE = no

ASLCOMMON = ${.CURDIR}/../../syslog/aslcommon
LIBSYS = ${.CURDIR}/../../../Libraries/Libsystem
OPENBSM = ${.CURDIR}/../../../Libraries/openbsm
SLF = /System/Library/Frameworks
.PATH: ${.OBJDIR} ${ASLCOMMON}

SRCS = syslogd.c asl_action.c bsd_in.c bsd_out.c daemon.c dbserver.c \
	klog_in.c remote.c udp_in.c asl_common.c asl_memory.c asl_ipcServer.c

CFLAGS = --sysroot=${EDEN_SDKROOT} -mmacos-version-min=${MACOS_VERSION_MIN} \
	-DPRIVATE -D__APPLE__ -fblocks -DDISPATCH_USE_DTRACE=0 \
	-DTARGET_OS_BRIDGE=0 -DTARGET_OS_SIMULATOR=0 \
	-Wno-nullability-completeness -Wno-int-conversion \
	-I${.OBJDIR} -I${.CURDIR} -I${ASLCOMMON} -I${OPENBSM} -I${OPENBSM}/sys \
	-I${LIBSYS}/libsystem_asl -I${LIBSYS}/private -I${LIBSYS}/libdispatch/private \
	-I${LIBSYS}/libsystem_notify -I${LIBSYS}/liblaunch -I${LIBSYS}/../MiscLibs \
	-I${LIBSYS}/libsystem_info/membership.subproj \
	-I${ROOT_SOURCE_DIR}/Kernel/xnu/libkern -I${EDEN_SDKROOT}/usr/local/include \
	-I${ROOT_SOURCE_DIR}/Kernel/xnu/libsyscall/wrappers/libproc \
	-I${EDEN_SDKROOT}${SLF}/System.framework/Versions/B/PrivateHeaders
MIG_FLAGS = ${CFLAGS} -D__MigTypeCheck
# arm64 (lane A3c ino64/1050 contract, Frameworks/CoreFoundation/Makefile):
# the headers this TU chain resolves first leave __DARWIN_ONLY_* undefined,
# so references get $INODE64/$1050 suffixes the arm64 libSystem does not
# export (plain symbols only). x86_64 exports the suffixed symbols.
.if "${TARGET_ARCH}" == "arm64" || "${TARGET_ARCH}" == "aarch64"
CFLAGS += -D__DARWIN_ONLY_64_BIT_INO_T=1 -D__DARWIN_ONLY_VERS_1050=1
.endif
LDFLAGS = --sysroot=${EDEN_SDKROOT} -mmacos-version-min=${MACOS_VERSION_MIN} \
	-fuse-ld=${LD}
LDADD = -lbsm

asl_ipcServer.c: ${ASLCOMMON}/asl_ipc.defs
	${MIG} ${MIG_FLAGS} -user /dev/null -header asl_ipc.h \
		-sheader asl_ipcServer.h -server asl_ipcServer.c \
		${ASLCOMMON}/asl_ipc.defs
asl_ipc.h asl_ipcServer.h: asl_ipcServer.c

${SRCS:N*Server.c:S/.c$/.o/}: asl_ipc.h asl_ipcServer.h

all: to-sysroot

to-sysroot: ${PROG}
	mkdir -p ${SYSROOT_DIR}/usr/sbin ${SYSROOT_DIR}/System/Library/LaunchDaemons \
		${SYSROOT_DIR}/private/etc ${SYSROOT_DIR}/private/etc/asl
	cp -f ${PROG} ${SYSROOT_DIR}/usr/sbin/
	cp -f ${.CURDIR}/com.apple.syslogd.plist ${SYSROOT_DIR}/System/Library/LaunchDaemons/
	cp -f ${.CURDIR}/asl.conf.osx ${SYSROOT_DIR}/private/etc/asl.conf
	cp -f ${.CURDIR}/syslog.conf ${SYSROOT_DIR}/private/etc/syslog.conf

.include <bsd.prog.mk>
