# path_helper(8): Apple source, reused verbatim from shell_cmds under the APSL
# (licence header kept in path_helper.c).  Not reimplemented.
#
# E8: /usr/libexec/path_helper is what Apple's /etc/zprofile evals in a login
# shell.  Install the binary and its /etc configuration into the sysroot, from
# where tools/xnu-boot.sh stages usr/libexec and private/etc into the image.
SUBDIR =
# Apple source is kept verbatim (APSL header above); ravyn's world-wide
# -Werror + WARNS=6 rejects its const-qualified string literals.  Imported
# source uses the same local policy as libexec/getty, not a global CFLAGS hack.
MK_WERROR = no
WFORMAT = 0

PROG=	path_helper
SRCS=	path_helper.c
MAN=

CFLAGS = --sysroot=${RAVYN_SDKROOT} -mmacos-version-min=${MACOS_VERSION_MIN} \
	-Wno-nullability-completeness
LDFLAGS = --sysroot=${RAVYN_SDKROOT} -mmacos-version-min=${MACOS_VERSION_MIN} \
	-fuse-ld=${LD}

all: to-sysroot

to-sysroot: ${PROG}
	mkdir -p ${SYSROOT_DIR}/usr/libexec ${SYSROOT_DIR}/private/etc/paths.d
	cp -f ${PROG} ${SYSROOT_DIR}/usr/libexec/${PROG}
	chmod 0555 ${SYSROOT_DIR}/usr/libexec/${PROG}
	# Host /etc/paths and /etc/paths.d/* text (28 Nov 2026); configuration.
	cp -f ${.CURDIR}/../../etc/paths ${SYSROOT_DIR}/private/etc/paths
	chmod 0444 ${SYSROOT_DIR}/private/etc/paths
	for f in ${.CURDIR}/../../etc/paths.d/*; do \
		cp -f $$f ${SYSROOT_DIR}/private/etc/paths.d/; \
		chmod 0444 ${SYSROOT_DIR}/private/etc/paths.d/$$(basename $$f); \
	done

.include <bsd.prog.mk>
