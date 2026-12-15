# ping -- ICMP/IPv6 ECHO_REQUEST. Imported from FreeBSD sbin/ping
# (BSD-2-Clause, per-file headers intact); see Docs/compat/B91.md.
MK_WERROR = no
SUBDIR =
PROG = ping
SRCS = main.c ping.c ping6.c utils.c
MAN =
CSTD = c99

CFLAGS = --sysroot=${RAVYN_SDKROOT} -mmacos-version-min=${MACOS_VERSION_MIN} \
         -DINET -DINET6 -I${.CURDIR}/compat \
         -Wno-nullability-completeness -Wno-error
LDFLAGS = --sysroot=${RAVYN_SDKROOT} -mmacos-version-min=${MACOS_VERSION_MIN} \
          -fuse-ld=${LD}
LDADD = -lm

all: to-sysroot

to-sysroot: ${PROG}
	mkdir -p ${SYSROOT_DIR}/sbin
	cp -f ${PROG} ${SYSROOT_DIR}/sbin/ping
	cp -f ${PROG} ${SYSROOT_DIR}/sbin/ping6
	chmod 755 ${SYSROOT_DIR}/sbin/ping ${SYSROOT_DIR}/sbin/ping6

.include <bsd.prog.mk>
