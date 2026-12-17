# EdenOS — derived from ravynOS (2021-2026, ravynOS Project).
# EdenOS modifications: Copyright (C) 2026 Siddharth Upadhyay.
# Licensed under this file's existing license terms.

.include <src.opts.mk>

PROG=	edendesk
SRCS=	edendesk.c
NOMAN=

all:

to-sysroot: ${PROG}
	mkdir -p ${SYSROOT_DIR}/usr/local/bin
	cp -f ${PROG} ${SYSROOT_DIR}/usr/local/bin/
	mkdir -p ${SYSROOT_DIR}/System/Library/LaunchDaemons
	cp -f ${.CURDIR}/org.eden.desktop.plist ${SYSROOT_DIR}/System/Library/LaunchDaemons/

.include <bsd.prog.mk>
