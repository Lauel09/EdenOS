LIB = removefile
SUBDIR =
SRCS = 	./removefile_random.c \
	./removefile_rename_unlink.c \
	./removefile_sunlink.c \
	./removefile_tree_walker.c \
	./removefile_at.c \
	./removefile.c
MK_WERROR = no

CFLAGS = --sysroot=${EDEN_SDKROOT} -mmacos-version-min=${MACOS_VERSION_MIN} \
        -D"VERSION_INFO_PREFIX=__attribute__((visibility(\"hidden\")))" \
        -DNO_QUARANTINE # until quarantine.h implemented
CFLAGS += -I${.CURDIR}/../liblaunch -I${EDEN_SDKROOT}/usr/include \
        -I${EDEN_SDKROOT}/usr/local/include/kernel

# same version as copyfile
LDFLAGS = -Wl,-syslibroot,${EDEN_SDKROOT}/usr/lib -L${EDEN_SDKROOT}/usr/lib \
        -L${EDEN_SDKROOT}/usr/lib/system -Wl,-current_version,48 \
        -Wl,-install_name,/usr/lib/system/libremovefile.dylib -umbrella System \
        -Wl,-compatibility_version,1 -mmacos-version-min=${MACOS_VERSION_MIN} \
        -lsystem_kernel -lsystem_c -lsystem_malloc -ldyld -fuse-ld=${LD}

all: ${.OBJDIR}/lib${LIB}.dylib

${.OBJDIR}/lib${LIB}.dylib: lib${LIB}.a
	${CC} -shared -Wl,-dylib -o ${.TARGET} ${OBJS} ${LDFLAGS}
	mkdir -p ${SYSROOT_DIR}/usr/lib/system ${EDEN_SDKROOT}/usr/lib/system
	cp -f ${.TARGET} ${EDEN_SDKROOT}/usr/lib/system/
	rm -f ${EDEN_SDKROOT}/usr/lib/system/libremovefile.tbd
	cp -f ${.TARGET} ${SYSROOT_DIR}/usr/lib/system/
	cp -f ${.CURDIR}/removefile.h ${EDEN_SDKROOT}/usr/include/
	cd ${.CURDIR} && env PLATFORM=MacOSX DSTROOT=${EDEN_SDKROOT} \
          bash ${.CURDIR}/xcodescripts/install_files.sh

.include <bsd.lib.mk>
