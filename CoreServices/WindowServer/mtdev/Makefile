LIB=	        mtdev
SHLIB_NAME=	libmtdev.so.1
MAJOR=          1
MINOR=          1
MICRO=          5
VERSION=        ${MAJOR}.${MINOR}.${MICRO}

.PATH:          ${.CURDIR}/src
SRCS= caps.c core.c iobuf.c match.c match_four.c
INCS=

MK_WERROR=	no
WARNS=	        1
SYSROOT=	--sysroot=${RAVYN_SDKROOT}
CFLAGS+=	-I${.CURDIR}/src -I${.CURDIR}/include -I${MAKEOBJDIR} \
		-I${.CURDIR}/../libevdev/include/linux \
		-D__RAVYNOS__ -D__u8=uint8_t -D__u16=uint16_t \
		-D__u32=uint32_t -D__s8=int8_t -D__s16=int16_t \
		-D__s32=int32_t -D__u64=uint64_t -D__s64=int64_t \
		-D_IOC_NONE=1U -D_IOC_READ=2U -D_IOC_WRITE=4U -fPIC \
		${SYSROOT}
LDFLAGS+=	-Wl,-rpath,'$$ORIGIN/../Resources' \
		--sysroot=${RAVYN_SDKROOT} \
		-L${RAVYN_SDKROOT}/usr/lib \
		-shared

.include <bsd.lib.mk>

/usr/obj/usr/src/amd64.amd64/CoreServices/WindowServer/libevdev/config.h:#define _IOC_NONE 1U
/usr/obj/usr/src/amd64.amd64/CoreServices/WindowServer/libevdev/config.h:#define _IOC_READ 2U
/usr/obj/usr/src/amd64.amd64/CoreServices/WindowServer/libevdev/config.h:#define _IOC_WRITE 4U
