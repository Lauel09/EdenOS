# SPDX-License-Identifier: MPL-2.0
# EdenOS bmake glue for upstream LittleCMS 2 (MIT, contrib/lcms2).
#
# Builds liblcms2.2.dylib (/usr/lib/liblcms2.2.dylib) and liblcms2.a.

LIB=		lcms2
LIBVER=		2
LIBNAME=	lib${LIB}.${LIBVER}.dylib
STATICLIB=	lib${LIB}.a

SRCS= \
	${.CURDIR}/src/cmsalpha.c \
	${.CURDIR}/src/cmscam02.c \
	${.CURDIR}/src/cmscgats.c \
	${.CURDIR}/src/cmscnvrt.c \
	${.CURDIR}/src/cmserr.c \
	${.CURDIR}/src/cmsgamma.c \
	${.CURDIR}/src/cmsgmt.c \
	${.CURDIR}/src/cmshalf.c \
	${.CURDIR}/src/cmsintrp.c \
	${.CURDIR}/src/cmsio0.c \
	${.CURDIR}/src/cmsio1.c \
	${.CURDIR}/src/cmslut.c \
	${.CURDIR}/src/cmsmd5.c \
	${.CURDIR}/src/cmsmtrx.c \
	${.CURDIR}/src/cmsnamed.c \
	${.CURDIR}/src/cmsopt.c \
	${.CURDIR}/src/cmspack.c \
	${.CURDIR}/src/cmspcs.c \
	${.CURDIR}/src/cmsplugin.c \
	${.CURDIR}/src/cmsps2.c \
	${.CURDIR}/src/cmssamp.c \
	${.CURDIR}/src/cmssm.c \
	${.CURDIR}/src/cmstypes.c \
	${.CURDIR}/src/cmsvirt.c \
	${.CURDIR}/src/cmswtpnt.c \
	${.CURDIR}/src/cmsxform.c

CFLAGS+=	-I${.CURDIR}/include -I${.CURDIR}/src -O2 -fPIC \
		-DCMS_NO_REGISTER_KEYWORD=1

.if defined(EDEN_SDKROOT)
CFLAGS+=	--sysroot=${EDEN_SDKROOT}
LDFLAGS+=	--sysroot=${EDEN_SDKROOT}
.endif
.if defined(MACOS_VERSION_MIN)
CFLAGS+=	-mmacos-version-min=${MACOS_VERSION_MIN}
LDFLAGS+=	-mmacos-version-min=${MACOS_VERSION_MIN}
.endif

LDFLAGS+=	-Wl,-install_name,/usr/lib/${LIBNAME} \
		-Wl,-current_version,3.17.0 -Wl,-compatibility_version,3.0.0 \
		-lm -lpthread

all:	${LIBNAME} ${STATICLIB}

${LIBNAME}:
	${CC} ${CFLAGS} -shared -dylib -o ${.OBJDIR}/${.TARGET} ${SRCS} ${LDFLAGS}

${STATICLIB}:
	mkdir -p ${.OBJDIR}/static_objs
.for s in ${SRCS}
	${CC} ${CFLAGS} -fvisibility=hidden -c ${s} -o ${.OBJDIR}/static_objs/${s:T:R}.o
.endfor
	ar rcs ${.OBJDIR}/${.TARGET} ${.OBJDIR}/static_objs/*.o
	ranlib ${.OBJDIR}/${.TARGET}
