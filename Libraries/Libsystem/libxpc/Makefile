SUBDIR =
MK_WERROR = no
# os_transaction.m is plain ObjC on libobjc; do not pull in Foundation.
MK_OBJC_RUNTIME = no
LIB = xpc
SRCS = mpack.c \
	d7_exports.c \
	c3_impl.c \
	c3_wrap.c \
	c3_stubs.c \
	c3_objc.m \
	xpc_array.c \
	xpc_connection.c \
	xpc_dictionary.c \
	xpc_misc.c \
	xpc_globals.c \
	xpc_pipe.c \
	xpc_plist.c \
	xpc_type.c \
	xpc_bplist.c \
	xpc_runtime.c \
	transports/mach.c \
	os_transaction.m

SLF = /System/Library/Frameworks
CFLAGS = -DMACH -D__APPLE__ -g -O0 -fblocks \
	--sysroot=${RAVYN_SDKROOT} -mmacos-version-min=${MACOS_VERSION_MIN} \
	-isystem${RAVYN_SDKROOT}/usr/include/c++/v1 \
	-I${.CURDIR} -I${.CURDIR:H}/liblaunch -I${.CURDIR}/../../MiscLibs \
	-I${.CURDIR}/../../openbsm -I${RAVYN_SDKROOT}/usr/local/include \
	-I${RAVYN_SDKROOT}/usr/local/include/kernel \
	-I${RAVYN_SDKROOT}${SLF}/System.framework/Versions/B/PrivateHeaders \
	-I${RAVYN_SDKROOT}${SLF}/Kernel.framework/Versions/A/PrivateHeaders \
	-include${RAVYN_SDKROOT}/usr/include/stdatomic.h

LDFLAGS = -Wl,-syslibroot,${RAVYN_SDKROOT}/usr/lib \
	-mmacos-version-min=${MACOS_VERSION_MIN}  -umbrella System \
	-L${CMAKE_CURRENT_BINARY_DIR}/../../MiscLibs -lsbuf -lnv \
	-L${RAVYN_SDKROOT}/usr/lib -Wl,-upward-lobjc \
	-L${RAVYN_SDKROOT}/usr/lib/system -ldispatch -lsystem_c \
	-lsystem_platform -lsystem_kernel -lsystem_blocks -lsystem_malloc \
	-llaunch -ldyld -lsystem_pthread \
	-Wl,-install_name,/usr/lib/system/libxpc.dylib \
	-Wl,-current_version,3089.60.7 \
	-Wl,-compatibility_version,1.0.0

all: ${.OBJDIR}/lib${LIB}.dylib

${.OBJDIR}/lib${LIB}.dylib: lib${LIB}.a
	${CC} -fuse-ld=${LD} -shared -dylib -o ${.TARGET} \
	  -Wl,-force_load,${.OBJDIR}/lib${LIB}.a ${LDFLAGS}
	mkdir -p ${RAVYN_SDKROOT}/usr/lib/system ${SYSROOT_DIR}/usr/lib/system
	mkdir -p ${RAVYN_SDKROOT}/usr/include/os
	cp -f ${.CURDIR}/os/transaction_private.h ${RAVYN_SDKROOT}/usr/include/os/
	cp -f ${.TARGET} ${RAVYN_SDKROOT}/usr/lib/system/
	rm -f ${RAVYN_SDKROOT}/usr/lib/system/libxpc.tbd
	cp -f ${.TARGET} ${SYSROOT_DIR}/usr/lib/system/

.include <bsd.lib.mk>
