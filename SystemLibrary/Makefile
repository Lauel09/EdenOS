
BUILD_STAMP != cd ${.CURDIR} && git log -1|head -1|cut -c8-14|tr '[a-z]' '[A-Z]'

#SUBDIR= Colors LaunchDaemons LaunchAgents Desktop_Pictures Fonts
SUBDIR_PARALLEL=

all: SystemVersion.plist

SystemVersion.plist: ${.CURDIR}/SystemVersion.plist.in ${.CURDIR:H}/Makefile .EXEC
	sed -e 's/@BUILD_STAMP@/${BUILD_STAMP}/' \
	  -e 's/@PROD_FAMILY@/${PROD_FAMILY}/' \
	  -e 's/@PROD_VERSION@/${PROD_VERSION}/' \
	  < ${.CURDIR}/SystemVersion.plist.in > ${.OBJDIR}/${.TARGET}
	mkdir -p ${SYSROOT_DIR}/System/Library/CoreServices
	cp -f ${.OBJDIR}/${.TARGET} ${SYSROOT_DIR}/System/Library/CoreServices
	mkdir -p ${SYSROOT_DIR}/System/Library/Firmware/non-oss/intel-wifi
	cp -f ${.CURDIR}/Firmware/non-oss/intel-wifi/* ${SYSROOT_DIR}/System/Library/Firmware/non-oss/intel-wifi/
	chmod 0644 ${SYSROOT_DIR}/System/Library/Firmware/non-oss/intel-wifi/*

.include <bsd.subdir.mk>
