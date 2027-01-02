SUBDIR =
MK_WERROR = no

LIB = util
.PATH: ${.CURDIR}/../../usr.bin/du
SRCS =  ExtentManager.cpp \
	expand_number.c \
	getmntopts.c \
	humanize_number.c \
	pidfile.c \
	realhostname.c \
	reexec_to_match_kernel.c \
	trimdomain.c \
	tzlink.c \
	wipefs.cpp

MAN = getmntopts.3 \
      humanize_number.3 \
      pidfile.3 \
      realhostname.3 \
      realhostname_sa.3 \
      reexec_to_match_kernel.3 \
      trimdomain.3 \
      wipefs.3


CFLAGS = -ObjC --sysroot=${EDEN_SDKROOT} -mmacos-version-min=${MACOS_VERSION_MIN} \
        -I${.CURDIR} -I${ROOT_SOURCE_DIR}/Kernel/xnu/libsyscall/wrappers/spawn \
        -idirafter${ROOT_SOURCE_DIR}/Kernel/xnu/libkern \
        -include${EDEN_SDKROOT}/usr/include/os/object.h ${CFLAGS.${.TARGET}}
CXXFLAGS = -ObjC++ --sysroot=${EDEN_SDKROOT} -mmacos-version-min=${MACOS_VERSION_MIN} \
        -I${.CURDIR} -I${ROOT_SOURCE_DIR}/Kernel/xnu/libsyscall/wrappers/spawn \
        -idirafter${ROOT_SOURCE_DIR}/Kernel/xnu/libkern
LDFLAGS = --sysroot=${EDEN_SDKROOT} -mmacos-version-min=${MACOS_VERSION_MIN} \
        -fuse-ld=${LD}
LDFLAGS += -L${SYSROOT_DIR}/usr/lib/system -L${SYSROOT_DIR}/usr/lib -Wl,-search_paths_first
all: libutil.dylib

libutil.dylib: libutil.a
	${CXX} ${LDFLAGS} -dynamiclib -o ${.TARGET} \
	    -Wl,-force_load,libutil.a \
	    -Wl,-current_version,1.0.0 -Wl,-compatibility_version,1.0.0 \
	    -Wl,-install_name,/usr/lib/libutil.dylib
	cp -f ${.TARGET} ${SYSROOT_DIR}/usr/lib/libutil.dylib

CFLAGS.tzlink.o = -I${ROOT_SOURCE_DIR}/Libraries/Libsystem/liblaunch \
        -include${EDEN_SDKROOT}/usr/include/os/object.h

#SUBDIR = tzlinkd

.include <bsd.lib.mk>
.include <bsd.subdir.mk>
