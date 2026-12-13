MK_WERROR = no
FRAMEWORK = HIServices
FMWK_VERSION = A
SRCS = HIServices.c
HEADERS = HIServices.h
RESOURCES = Info.plist
SLF = /System/Library/Frameworks
INSTALL_NAME_DIR = ${SLF}/ApplicationServices.framework/Versions/A/Frameworks/HIServices.framework/Versions/A
LDFLAGS = -lSystem -Wl,-compatibility_version,1.0.0 -Wl,-current_version,817.0.0

fmwk-install-hook:
.for dir in ${RAVYN_SDKROOT} ${SYSROOT_DIR}
	mkdir -p ${dir}/System/Library/Frameworks/ApplicationServices.framework/Versions/A/Frameworks
	rm -rf ${dir}/System/Library/Frameworks/ApplicationServices.framework/Versions/A/Frameworks/HIServices.framework
	cp -Rf ${.OBJDIR}/HIServices.framework ${dir}/System/Library/Frameworks/ApplicationServices.framework/Versions/A/Frameworks/
.endfor

.include <rvn.framework.mk>
