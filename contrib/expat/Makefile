#
# Eden build glue for the Apple OSS expat import (contrib/expat).
#
# The import is expat 2.5.0 from apple-oss-distributions/expat (tag expat-47,
# inner expat/ tree, upstream expat 2.5.0 + Apple's generated expat_config.h).
# This Makefile builds libexpat.1.dylib the way macOS ships it:
# /usr/lib/libexpat.1.dylib, current version 8, compatibility version 7
# (host SDK libexpat.1.tbd).
#
# Usage:
#   bmake -C contrib/expat all      # build libexpat.1.dylib in ${.OBJDIR}
#

LIB=	expat
LIBVER=	1
LIBNAME= lib${LIB}.${LIBVER}.dylib

SRCS=	${.CURDIR}/lib/xmlparse.c ${.CURDIR}/lib/xmltok.c ${.CURDIR}/lib/xmlrole.c

CFLAGS+=	-I${.CURDIR} -I${.CURDIR}/lib -DHAVE_EXPAT_CONFIG_H -fPIC

.if defined(RAVYN_SDKROOT)
CFLAGS+=	--sysroot=${RAVYN_SDKROOT}
LDFLAGS+=	--sysroot=${RAVYN_SDKROOT}
.endif
.if defined(MACOS_VERSION_MIN)
CFLAGS+=	-mmacos-version-min=${MACOS_VERSION_MIN}
LDFLAGS+=	-mmacos-version-min=${MACOS_VERSION_MIN}
.endif

LDFLAGS+=	-Wl,-install_name,/usr/lib/${LIBNAME} \
		-Wl,-current_version,8 -Wl,-compatibility_version,7

all:	${LIBNAME}

${LIBNAME}:
	${CC} ${CFLAGS} -shared -dylib -o ${.OBJDIR}/${.TARGET} ${SRCS} ${LDFLAGS}
