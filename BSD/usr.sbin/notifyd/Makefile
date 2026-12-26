# notifyd (Apple Libnotify-241): the com.apple.system.notification_center
# Mach service.  D10: built from Apple's source and started by launchd from
# com.apple.notifyd.plist.
SUBDIR =
PROG = notifyd
MAN =
MK_WERROR = no
MK_PIE = no

LIBNOTIFY = ${.CURDIR}/../../../Libraries/Libsystem/libsystem_notify
OPENBSM = ${.CURDIR}/../../../Libraries/openbsm
SLF = /System/Library/Frameworks
.PATH: ${.OBJDIR}

SRCS = notifyd.c notify_proc.c pathwatch.c service.c timer.c \
	notify_ipcServer.c notifyServer.c

CFLAGS = --sysroot=${EDEN_SDKROOT} -mmacos-version-min=${MACOS_VERSION_MIN} \
	-DPRIVATE -D__APPLE__ -fblocks -DDISPATCH_USE_DTRACE=0 \
	-DTARGET_OS_BRIDGE=0 -DTARGET_OS_SIMULATOR=0 \
	-Wno-nullability-completeness -Wno-int-conversion \
	-I${.OBJDIR} -I${.CURDIR} -I${LIBNOTIFY} -I${OPENBSM} -I${OPENBSM}/sys \
	-I${LIBNOTIFY}/../private -I${LIBNOTIFY}/../libdispatch/private \
	-I${EDEN_SDKROOT}${SLF}/System.framework/Versions/B/PrivateHeaders
MIG_FLAGS = ${CFLAGS} -D__MigTypeCheck
LDFLAGS = --sysroot=${EDEN_SDKROOT} -mmacos-version-min=${MACOS_VERSION_MIN} \
	-fuse-ld=${LD} -L${EDEN_SDKROOT}/usr/lib/system
LDADD = -lbsm

notify_ipcServer.c: ${LIBNOTIFY}/notify_ipc.defs
	${MIG} ${MIG_FLAGS} -novouchers -user /dev/null -header notify_ipc.h \
		-sheader notify_ipcServer.h -server notify_ipcServer.c \
		${LIBNOTIFY}/notify_ipc.defs
notify_ipc.h notify_ipcServer.h: notify_ipcServer.c

notifyServer.c: ${EDEN_SDKROOT}/usr/include/mach/notify.defs
	${MIG} ${MIG_FLAGS} -user /dev/null -header /dev/null \
		-sheader notifyServer.h -server notifyServer.c \
		${EDEN_SDKROOT}/usr/include/mach/notify.defs
notifyServer.h: notifyServer.c

notifyd.o notify_proc.o service.o pathwatch.o timer.o: notify_ipc.h \
	notify_ipcServer.h notifyServer.h

all: to-sysroot

to-sysroot: ${PROG}
	mkdir -p ${SYSROOT_DIR}/usr/sbin ${SYSROOT_DIR}/System/Library/LaunchDaemons \
		${SYSROOT_DIR}/private/etc
	cp -f ${PROG} ${SYSROOT_DIR}/usr/sbin/
	cp -f ${.CURDIR}/com.apple.notifyd.plist ${SYSROOT_DIR}/System/Library/LaunchDaemons/
	cp -f ${.CURDIR}/notify.conf.MacOSX ${SYSROOT_DIR}/private/etc/notify.conf

.include <bsd.prog.mk>
