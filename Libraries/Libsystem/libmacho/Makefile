.PATH: ${DEVEL}/Default.xctoolchain/cctools/libmacho

SUBDIR =
MK_WERROR = no
LIB = macho
SRCS = arch.c getsecbyname.c getsegbyname.c get_end.c slot_name.c swap.c
CFLAGS += --sysroot=${EDEN_SDKROOT} -mmacos-version-min=${MACOS_VERSION_MIN} \
	-I${DEVEL}/Default.xctoolchain/dtrace_ctf/include \
	-I${.OBJDIR} -Wno-nullability-completeness \
	-DCPU_TYPE_VEO=255 -DCPU_SUBTYPE_VEO_1=1 -DCPU_SUBTYPE_VEO_2=2 \
	-DCPU_SUBTYPE_VEO_3=3 -DCPU_SUBTYPE_VEO_4=4 -DCPU_SUBTYPE_VEO_ALL=2
LDFLAGS += --sysroot=${EDEN_SDKROOT} -mmacos-version-min=${MACOS_VERSION_MIN} \
	-fuse-ld=${LD}


all: lib${LIB}.dylib

prep:
	cp -Rf ${DEVEL}/Default.xctoolchain/cctools/include/stuff ${.OBJDIR}
	cp -Rf ${DEVEL}/Default.xctoolchain/cctools/include/mach-o ${.OBJDIR}
	mkdir -p ${.OBJDIR}/mach
	cp -f ${DEVEL}/Default.xctoolchain/cctools/include/mach/machine-cctools.h ${.OBJDIR}/mach/

lib${LIB}.dylib: prep lib${LIB}.a
	${CC} -o ${.TARGET} --sysroot=${EDEN_SDKROOT} -umbrella System \
	  -mmacos-version-min=${MACOS_VERSION_MIN} -shared -dylib \
	  -Wl,-install_name,/usr/lib/system/libmacho.dylib ${LDFLAGS} \
	  -Wl,-current_version,949.0.1 -Wl,-compatibility_version,1.0.0 \
	  -Wl,-force_load,${.OBJDIR}/lib${LIB}.a -lSystem
	mkdir -p ${EDEN_SDKROOT}/usr/lib/system ${SYSROOT_DIR}/usr/lib/system
	cp -f ${.OBJDIR}/${.TARGET} ${EDEN_SDKROOT}/usr/lib/system/
	rm -f ${EDEN_SDKROOT}/usr/lib/system/libmacho.tbd
	cp -f ${.OBJDIR}/${.TARGET} ${SYSROOT_DIR}/usr/lib/system/

# s9 merge: D7 sources live beside this Makefile; bmake rejects absolute OBJS paths.
.PATH: ${.CURDIR}

.include <bsd.lib.mk>

# Objects include headers that prep copies into ${.OBJDIR}; without this
# ordering, -j builds compile them while cp -Rf is rewriting mach-o/fat.h
# (s10 merge). .ORDER, not a dependency: prep is not a file, so depending on
# it would rebuild every object on every run.
.for o in ${OBJS}
.ORDER: prep ${o}
.endfor
