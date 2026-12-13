MK_WERROR = no
FRAMEWORK = ATSUI
FMWK_VERSION = A
SRCS = ATSUI.c
HEADERS = ATSUI.h
RESOURCES = Info.plist
SLF = /System/Library/Frameworks
INSTALL_NAME_DIR = ${SLF}/ApplicationServices.framework/Versions/A/Frameworks/ATSUI.framework/Versions/A
LDFLAGS = -lSystem -Wl,-compatibility_version,1.0.0 -Wl,-current_version,1.0.0

fmwk-install-hook:
.for dir in ${RAVYN_SDKROOT} ${SYSROOT_DIR}
	mkdir -p ${dir}/System/Library/Frameworks/ApplicationServices.framework/Versions/A/Frameworks
	rm -rf ${dir}/System/Library/Frameworks/ApplicationServices.framework/Versions/A/Frameworks/ATSUI.framework
	cp -Rf ${.OBJDIR}/ATSUI.framework ${dir}/System/Library/Frameworks/ApplicationServices.framework/Versions/A/Frameworks/
.endfor

.include <rvn.framework.mk>
