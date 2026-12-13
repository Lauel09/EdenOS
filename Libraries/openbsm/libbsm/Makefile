# libbsm (OpenBSM, as Apple ships it): /usr/lib/libbsm.0.dylib.
# The SDK's <bsm/audit.h> is XNU 6153's and lacks au_evname_map_t, so
# compile against OpenBSM's own headers, as launchd already did.
SUBDIR =
MK_WERROR = no
LIB = bsm
OPENBSM = ${.CURDIR}/..
SRCS = bsm_audit.c bsm_class.c bsm_control.c bsm_domain.c bsm_errno.c \
	bsm_event.c bsm_fcntl.c bsm_flags.c bsm_io.c bsm_mask.c bsm_notify.c \
	bsm_socket_type.c bsm_token.c bsm_user.c bsm_wrappers.c bsm_sflags.c

# config.h leaves every USE_*_ENDIAN_H undefined, so bsm_io.c would see no
# be32toh declaration at all; the SDK <sys/endian.h> provides it on both
# arches (host probe: be32toh defined for aarch64 and x86_64 targets).
CFLAGS = --sysroot=${RAVYN_SDKROOT} -mmacos-version-min=${MACOS_VERSION_MIN} \
	-DHAVE_CONFIG_H -DUSE_SYS_ENDIAN_H=1 \
	-I${OPENBSM}/config -I${OPENBSM} -I${OPENBSM}/sys \
	-Wno-nullability-completeness -w

# arm64 (lane A3c precedent, Frameworks/CoreFoundation/Makefile): without
# __DARWIN_ONLY_64_BIT_INO_T the stat/fstat references get the $INODE64
# asm suffix, which the arm64 libsystem_c does not export (plain symbols
# only). x86_64 libsystem_c exports the suffixed symbols; unchanged there.
.if "${TARGET_ARCH}" == "arm64" || "${TARGET_ARCH}" == "aarch64"
CFLAGS += -D__DARWIN_ONLY_64_BIT_INO_T=1
.endif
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
