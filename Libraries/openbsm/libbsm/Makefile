# libbsm (OpenBSM, as Apple ships it): /usr/lib/libbsm.0.dylib.
# The SDK's <bsm/audit.h> is XNU 6153's and lacks au_evname_map_t, so
# compile against OpenBSM's own headers, as launchd already did.
SUBDIR =
MK_WERROR = no
LIB = bsm
OPENBSM = ${.CURDIR}/..
SRCS = bsm_audit.c bsm_class.c bsm_control.c bsm_domain.c bsm_errno.c \
	bsm_event.c bsm_fcntl.c bsm_flags.c bsm_io.c bsm_mask.c bsm_notify.c \
	bsm_socket_type.c bsm_token.c bsm_user.c bsm_wrappers.c

CFLAGS = --sysroot=${RAVYN_SDKROOT} -mmacos-version-min=${MACOS_VERSION_MIN} \
	-DHAVE_CONFIG_H -I${OPENBSM}/config -I${OPENBSM} -I${OPENBSM}/sys \
	-Wno-nullability-completeness -w
LDFLAGS = --sysroot=${RAVYN_SDKROOT} -mmacos-version-min=${MACOS_VERSION_MIN} \
	-Wl,-current_version,1 -Wl,-compatibility_version,1 \
	-Wl,-install_name,/usr/lib/libbsm.0.dylib

all: ${.OBJDIR}/libbsm.0.dylib

${.OBJDIR}/libbsm.0.dylib: lib${LIB}.a
	${CC} -fuse-ld=${LD} -shared -dylib -o ${.TARGET} \
	  -Wl,-force_load,${.OBJDIR}/lib${LIB}.a ${LDFLAGS}
	mkdir -p ${RAVYN_SDKROOT}/usr/lib ${SYSROOT_DIR}/usr/lib
	cp -f ${.TARGET} ${RAVYN_SDKROOT}/usr/lib/
	cp -f ${.TARGET} ${SYSROOT_DIR}/usr/lib/
	ln -sf libbsm.0.dylib ${RAVYN_SDKROOT}/usr/lib/libbsm.dylib
	rm -f ${RAVYN_SDKROOT}/usr/lib/libbsm.tbd
	ln -sf libbsm.0.dylib ${SYSROOT_DIR}/usr/lib/libbsm.dylib

.include <bsd.lib.mk>
