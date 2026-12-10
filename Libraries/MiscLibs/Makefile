MK_WERROR = no
SUBDIR =

NV_SRCS = bsd_nvpair.c nvlist.c msgio.c
NV_OBJS = ${NV_SRCS:%.c=%.o}

SBUF_SRCS = sbuf.c
SBUF_OBJS = ${SBUF_SRCS:%.c=%.o}

UDEV_SRCS = libudev.c
UDEV_OBJS = ${UDEV_SRCS:%.c=%.o}

EPOLL_SRCS = libepoll-shim.c libtimerfd.c
EPOLL_OBJS = ${EPOLL_SRCS:%.c=%.o}

XKBCOMMON_STUB_SRCS = libxkbcommon-stub.c
XKBCOMMON_STUB_OBJS = ${XKBCOMMON_STUB_SRCS:%.c=%.o}

CFLAGS = --sysroot=${RAVYN_SDKROOT} -I${.CURDIR} \
	 -mmacos-version-min=${MACOS_VERSION_MIN} \
	 -I${.CURDIR}/../openbsm/compat -D"__packed=__attribute__((packed))" \
	 -Wno-nullability-completeness

all: ${.OBJDIR}/libnv.a ${.OBJDIR}/libsbuf.a ${.OBJDIR}/libudev.a ${.OBJDIR}/libepoll.a ${.OBJDIR}/libxkbcommon-stub.a \
	${RAVYN_SDKROOT}/usr/include/libudev.h

${.OBJDIR}/libnv.a: ${NV_OBJS}
	${AR} rcs ${.TARGET} ${NV_OBJS}
	cp -f ${.TARGET} ${RAVYN_SDKROOT}/usr/lib/

${.OBJDIR}/libsbuf.a: ${SBUF_OBJS}
	${AR} rcs ${.TARGET} ${SBUF_OBJS}
	cp -f ${.TARGET} ${RAVYN_SDKROOT}/usr/lib/

${.OBJDIR}/libudev.a: ${UDEV_OBJS}
	${AR} rcs ${.TARGET} ${UDEV_OBJS}
	cp -f ${.TARGET} ${RAVYN_SDKROOT}/usr/lib/

${.OBJDIR}/libepoll.a: ${EPOLL_OBJS}
	${AR} rcs ${.TARGET} ${EPOLL_OBJS}
	cp -f ${.TARGET} ${RAVYN_SDKROOT}/usr/lib/

${.OBJDIR}/libxkbcommon-stub.a: ${XKBCOMMON_STUB_OBJS}
	${AR} rcs ${.TARGET} ${XKBCOMMON_STUB_OBJS}
	cp -f ${.TARGET} ${RAVYN_SDKROOT}/usr/lib/

${RAVYN_SDKROOT}/usr/include/libudev.h: ${.CURDIR}/libudev.h
	mkdir -p ${RAVYN_SDKROOT}/usr/include
	cp -f ${.CURDIR}/libudev.h ${.TARGET}

.include <bsd.lib.mk>
