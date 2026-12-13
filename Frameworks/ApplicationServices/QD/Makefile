MK_WERROR = no
FRAMEWORK = QD
FMWK_VERSION = A
SRCS = QD.c
HEADERS = QD.h
RESOURCES = Info.plist
SLF = /System/Library/Frameworks
INSTALL_NAME_DIR = ${SLF}/ApplicationServices.framework/Versions/A/Frameworks/QD.framework/Versions/A
LDFLAGS = -F${RAVYN_SDKROOT}/System/Library/Frameworks/ApplicationServices.framework/Versions/A/Frameworks -Wl,-reexport_framework,ATSUI -lSystem -Wl,-compatibility_version,1.0.0 -Wl,-current_version,1.0.0

fmwk-install-hook:
.for dir in ${RAVYN_SDKROOT} ${SYSROOT_DIR}
	mkdir -p ${dir}/System/Library/Frameworks/ApplicationServices.framework/Versions/A/Frameworks
	rm -rf ${dir}/System/Library/Frameworks/ApplicationServices.framework/Versions/A/Frameworks/QD.framework
	cp -Rf ${.OBJDIR}/QD.framework ${dir}/System/Library/Frameworks/ApplicationServices.framework/Versions/A/Frameworks/
.endfor

.include <rvn.framework.mk>
