# EdenOS — derived from ravynOS (2021-2026, ravynOS Project).
# EdenOS modifications: Copyright (C) 2026 Siddharth Upadhyay.
# Licensed under this file's existing license terms.

# ------------------------------------------------------------------------
#  EDENOS BUILD SYSTEM - Developer Platform
# ------------------------------------------------------------------------

PLATFORM_DIR = ${ROOT_BINARY_DIR}/Developer/Platforms/EdenOS.platform

all: ${PLATFORM_DIR} Info.plist

${PLATFORM_DIR}:
	mkdir -p ${PLATFORM_DIR}

Info.plist: ${PLATFORM_DIR} ${.CURDIR}/Info.plist
	cp -f ${.CURDIR}/Info.plist ${PLATFORM_DIR}/
