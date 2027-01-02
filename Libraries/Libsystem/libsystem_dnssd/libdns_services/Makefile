SUBDIR =
MK_WERROR = no
MK_OBJC_RUNTIME = no
LIB = dns_services
.PATH: ${ROOT_SOURCE_DIR}/BSD/usr.sbin/mDNSResponder/mDNSMacOSX \
	${ROOT_SOURCE_DIR}/BSD/usr.sbin/mDNSResponder/mDNSMacOSX/Private

SRCS = dns_services.c \
	dnssd.c \
	dnssd_object.m \
	dnssd_xpc.c

SLF = /System/Library/Frameworks
CFLAGS = -include ${.CURDIR}/dnssd_compat.h \
	-DAPPLE_OSX_mDNSResponder -D_DARWIN_C_SOURCE -g -O0 -fblocks \
	--sysroot=${EDEN_SDKROOT} -mmacos-version-min=${MACOS_VERSION_MIN} \
	-Wno-incompatible-sysroot -Wno-nullability-completeness \
	-I${ROOT_SOURCE_DIR}/BSD/usr.sbin/mDNSResponder/mDNSMacOSX/xpc_services \
	-I${ROOT_SOURCE_DIR}/BSD/usr.sbin/mDNSResponder/mDNSMacOSX \
	-I${ROOT_SOURCE_DIR}/BSD/usr.sbin/mDNSResponder/mDNSShared \
	-I${ROOT_SOURCE_DIR}/BSD/usr.sbin/mDNSResponder/mDNSCore \
	-I${ROOT_SOURCE_DIR}/Libraries/openbsm \
	-idirafter ${ROOT_SOURCE_DIR}/Kernel/xnu/libkern \
	-I${ROOT_SOURCE_DIR}/PrivateFrameworks \
	-I${EDEN_SDKROOT}/usr/local/include/kernel \
	-I${EDEN_SDKROOT}/usr/local/include \
	-I${EDEN_SDKROOT}${SLF}/System.framework/Versions/B/PrivateHeaders \
	-idirafter${EDEN_SDKROOT}${SLF}/Kernel.framework/Versions/A/Headers

LDFLAGS = --sysroot=${EDEN_SDKROOT} -mmacos-version-min=${MACOS_VERSION_MIN} -umbrella System \
	-Wl,-syslibroot,${EDEN_SDKROOT}/usr/lib \
	-L${EDEN_SDKROOT}/usr/lib/system -L${EDEN_SDKROOT}/usr/lib \
	-Wl,-install_name,/usr/lib/libdns_services.dylib \
	-Wl,-current_version,1 -Wl,-compatibility_version,1 \
	-Wl,-upward-lobjc -framework Foundation \
	-ldispatch -lxpc -lsystem_c -lsystem_platform -lsystem_kernel \
	-lsystem_malloc -lsystem_pthread -llaunch -ldyld

all: ${.OBJDIR}/lib${LIB}.dylib

${.OBJDIR}/lib${LIB}.dylib: lib${LIB}.a
	${CC} -fuse-ld=${LD} -shared -dylib -o ${.TARGET} \
	  -Wl,-force_load,${.OBJDIR}/lib${LIB}.a ${LDFLAGS}
	mkdir -p ${EDEN_SDKROOT}/usr/lib ${SYSROOT_DIR}/usr/lib
	cp -f ${.TARGET} ${EDEN_SDKROOT}/usr/lib/
	rm -f ${EDEN_SDKROOT}/usr/lib/libdns_services.tbd
	cp -f ${.TARGET} ${SYSROOT_DIR}/usr/lib/

.include <bsd.lib.mk>
