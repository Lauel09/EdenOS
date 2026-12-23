FRAMEWORK= FSEvents
FMWK_VERSION = A
MK_WERROR = no
SUBDIR =

SRCS = FSEvents.c
HEADERS = FSEvents.h

CFLAGS = -I${.CURDIR} -I${.CURDIR}/../../CoreServices/fseventsd -fblocks -Wno-nullability-completeness
LDFLAGS = -F${SYSROOT_DIR}/System/Library/Frameworks \
	-L${SYSROOT_DIR}/usr/lib -L${SYSROOT_DIR}/usr/lib/system \
	-Wl,-current_version,1407.0.0 -Wl,-compatibility_version,1.0.0 \
	-framework CoreFoundation -lSystem

INSTALL_NAME_DIR = /System/Library/Frameworks/CoreServices.framework/Versions/${FMWK_VERSION}/Frameworks/${FRAMEWORK}.framework/Versions/${FMWK_VERSION}

fmwk-install-hook:
.for dir in ${EDEN_SDKROOT} ${SYSROOT_DIR}
	mkdir -p ${dir}/System/Library/Frameworks/CoreServices.framework/Versions/${FMWK_VERSION}/Frameworks
	rm -rf ${dir}/System/Library/Frameworks/CoreServices.framework/Versions/${FMWK_VERSION}/Frameworks/${FRAMEWORK}.framework
	cp -Rf ${.OBJDIR}/${FRAMEWORK}.framework ${dir}/System/Library/Frameworks/CoreServices.framework/Versions/${FMWK_VERSION}/Frameworks/
	rm -rf ${dir}/System/Library/Frameworks/${FRAMEWORK}.framework
	ln -sfn CoreServices.framework/Versions/${FMWK_VERSION}/Frameworks/${FRAMEWORK}.framework ${dir}/System/Library/Frameworks/${FRAMEWORK}.framework
.endfor
	rm -f ${.OBJDIR:H}/CoreServices/stubs/${FRAMEWORK}.version

.include <rvn.framework.mk>
