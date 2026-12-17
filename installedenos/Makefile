# EdenOS — derived from ravynOS (2021-2026, ravynOS Project).
# EdenOS modifications: Copyright (C) 2026 Siddharth Upadhyay.
# Licensed under this file's existing license terms.

all: installedenos
clean:
build: installedenos

installedenos:
	${SUDO} mkdir -p ${TOPDIR}/dist
	${SUDO} tar cvJ -C ${BUILDROOT} --gid 0 --uid 0 -f ${TOPDIR}/dist/ravynOS.txz .
	${SUDO} tar -C / -xvf ${TOPDIR}/dist/ravynOS.txz

.include <rvn.common.mk>
