.include <src.opts.mk>

LIB=		evdev
PACKAGE=        lib${LIB}
SHLIB=		evdev
SHLIB_MAJOR=    2
SHLIB_NAME=	libevdev.so.2

.PATH:          ${.CURDIR}/libevdev
SRCS=           libevdev-names.c \
                libevdev-uinput.c \
                libevdev.c \

INCSDIR=        ${INCLUDEDIR}/${PACKAGE}
INCS=	        libevdev/libevdev-uinput.h \
                libevdev/libevdev.h

CFLAGS+=        --sysroot=${EDEN_SDKROOT} \
                -I${SRCTOP}/sys/compat/linuxkpi/common/include \
                -I${.CURDIR}/include \
	        -I${.CURDIR} \
                -I${MAKEOBJDIR} \
                -I. \
                -DHAVE_DLFCN_H \
                -DHAVE_INTTYPES_H \
                -DHAVE_LIBM \
                -DHAVE_MEMORY_H \
                -DHAVE_STDINT_H \
                -DHAVE_STDLIB_H \
                -DHAVE_STRINGS_H \
                -DHAVE_STRING_H \
                -DHAVE_SYS_STAT_H \
                -DHAVE_SYS_TYPES_H \
                -DHAVE_UNISTD_H \
                -DSTDC_HEADERS \
                -D_GNU_SOURCE \
                -D__edenos__ -D__ravynos__ \
                -Wno-error=macro-redefined \
                -Wno-nullability-completeness
WARNS?=	2
SYSROOT=	--sysroot=${EDEN_SDKROOT}
LDFLAGS+=	-shared --sysroot=${EDEN_SDKROOT} \
		-L${EDEN_SDKROOT}/usr/lib \
		-Wl,-rpath,'$$ORIGIN/../Resources'

config.h:
	{ echo '#define _IOC_NONE IOC_VOID'; \
	  echo '#define _IOC_READ IOC_OUT'; \
	  echo '#define _IOC_WRITE IOC_IN'; \
	  echo '#define _STANDALONE'; \
	  echo '#include <linux/types.h>'; \
	  echo '#undef _STANDALONE'; } > ${.TARGET}.tmp && mv -f ${.TARGET}.tmp ${.TARGET}


${INCSDIR}: .PHONY
	mkdir -vp ${OBJTOP}/tmp/${INCSDIR}

event-names.h: ${.CURDIR}/libevdev/make-event-names.py \
	${.CURDIR}/include/linux/linux/input.h \
	${.CURDIR}/include/linux/linux/input-event-codes.h
	python3 ${.CURDIR}/libevdev/make-event-names.py \
        	${.CURDIR}/include/linux/linux/input.h \
        	${.CURDIR}/include/linux/linux/input-event-codes.h > ${.TARGET}.tmp && \
	mv -f ${.TARGET}.tmp ${.TARGET}

# No sub-directories here (an inherited SUBDIR from a parent make must not recurse).
SUBDIR=

# The environment exports MACOSX_DEPLOYMENT_TARGET; this clang rejects that
# without an explicit -mmacos-version-min ("conflicting deployment targets").
.if defined(MACOS_VERSION_MIN)
CFLAGS+=	-mmacos-version-min=${MACOS_VERSION_MIN}
LDFLAGS+=	-mmacos-version-min=${MACOS_VERSION_MIN}
.endif

.include <bsd.lib.mk>

${OBJS} ${SOBJS} ${POBJS}: ${INCSDIR} config.h event-names.h
