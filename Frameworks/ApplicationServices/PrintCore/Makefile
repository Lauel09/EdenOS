MK_WERROR = no
FRAMEWORK = PrintCore
FMWK_VERSION = A
SRCS = PrintCore.c
HEADERS = PrintCore.h
RESOURCES = Info.plist
SLF = /System/Library/Frameworks
INSTALL_NAME_DIR = ${SLF}/ApplicationServices.framework/Versions/A/Frameworks/PrintCore.framework/Versions/A
CFLAGS += -I${.CURDIR}/.. -F${SYSROOT_DIR}/System/Library/Frameworks -pthread
LDFLAGS = -Wl,-syslibroot,${SYSROOT_DIR} -L${SYSROOT_DIR}/usr/lib -L${SYSROOT_DIR}/usr/lib/system -F${SYSROOT_DIR}/System/Library/Frameworks -framework CoreFoundation -framework CoreGraphics -lSystem -pthread -Wl,-compatibility_version,1.0.0 -Wl,-current_version,601.0.0

fmwk-install-hook:
.for dir in ${EDEN_SDKROOT} ${SYSROOT_DIR}
	mkdir -p ${dir}/System/Library/Frameworks/ApplicationServices.framework/Versions/A/Frameworks
	rm -rf ${dir}/System/Library/Frameworks/ApplicationServices.framework/Versions/A/Frameworks/PrintCore.framework
	cp -Rf ${.OBJDIR}/PrintCore.framework ${dir}/System/Library/Frameworks/ApplicationServices.framework/Versions/A/Frameworks/
.endfor

.include <rvn.framework.mk>

LDFLAGS += --sysroot=${SYSROOT_DIR}
