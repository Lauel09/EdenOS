# SPDX-License-Identifier: MPL-2.0

SUBDIR =
MK_WERROR = no
LIB = resolv
SRCS = base64.c dns.c dns_async.c dns_util.c dst_api.c dst_hmac_link.c \
	dst_support.c ns_date.c ns_name.c ns_netint.c ns_parse.c ns_print.c \
	ns_samedomain.c ns_sign.c ns_ttl.c ns_verify.c res_comp.c res_data.c \
	res_debug.c res_findzonecut.c res_init.c res_mkquery.c res_mkupdate.c \
	res_query.c res_send.c res_sendsigned.c res_update.c

HDRS = -I${.CURDIR} \
	-I${.CURDIR}/../libsystem_c/fbsdcompat \
	-I${.CURDIR}/../libsystem_info/lookup.subproj \
	-I${ROOT_SOURCE_DIR}/BSD/usr.sbin/mDNSResponder/mDNSShared \
	-I${ROOT_SOURCE_DIR}/BSD/usr.sbin/configd/dnsinfo

CFLAGS = --sysroot=${EDEN_SDKROOT} -mmacos-version-min=${MACOS_VERSION_MIN} \
	-D__APPLE__ -D__EDENOS__ -D__RAVYNOS__ -fno-common -Wno-int-conversion -Wno-implicit-int \
	-Wno-implicit-function-declaration -Wno-deprecated-declarations \
	${HDRS} -I${EDEN_SDKROOT}/usr/include \
	-I${EDEN_SDKROOT}/usr/include/arpa

LDFLAGS = --sysroot=${EDEN_SDKROOT} -mmacos-version-min=${MACOS_VERSION_MIN} \
	-fuse-ld=${LD} -Wl,-syslibroot,${EDEN_SDKROOT} \
	-Wl,-install_name,/usr/lib/libresolv.9.dylib \
	-Wl,-current_version,9.0.0 -Wl,-compatibility_version,1.0.0

all: ${.OBJDIR}/lib${LIB}.dylib

${.OBJDIR}/lib${LIB}.dylib: lib${LIB}.a
	${CC} -shared -dylib -o ${.TARGET} ${LDFLAGS} \
		-Wl,-force_load,${.OBJDIR}/lib${LIB}.a -lSystem
	mkdir -p ${EDEN_SDKROOT}/usr/lib ${SYSROOT_DIR}/usr/lib
	cp -f ${.TARGET} ${SYSROOT_DIR}/usr/lib/libresolv.9.dylib
	ln -sf libresolv.9.dylib ${SYSROOT_DIR}/usr/lib/libresolv.dylib
	cp -f ${.TARGET} ${EDEN_SDKROOT}/usr/lib/libresolv.9.dylib
	ln -sf libresolv.9.dylib ${EDEN_SDKROOT}/usr/lib/libresolv.dylib
	rm -f ${EDEN_SDKROOT}/usr/lib/libresolv.tbd

.include <bsd.lib.mk>
