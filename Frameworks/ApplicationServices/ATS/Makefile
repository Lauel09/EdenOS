MK_WERROR = no
FRAMEWORK = ATS
FMWK_VERSION = A
SRCS = ATS.c
HEADERS = ATS.h
RESOURCES = Info.plist
SLF = /System/Library/Frameworks
INSTALL_NAME_DIR = ${SLF}/ApplicationServices.framework/Versions/A/Frameworks/ATS.framework/Versions/A
LDFLAGS = -lSystem -Wl,-compatibility_version,1.0.0 -Wl,-current_version,236.0.0

fmwk-install-hook:
.for dir in ${RAVYN_SDKROOT} ${SYSROOT_DIR}
	mkdir -p ${dir}/System/Library/Frameworks/ApplicationServices.framework/Versions/A/Frameworks
	rm -rf ${dir}/System/Library/Frameworks/ApplicationServices.framework/Versions/A/Frameworks/ATS.framework
	cp -Rf ${.OBJDIR}/ATS.framework ${dir}/System/Library/Frameworks/ApplicationServices.framework/Versions/A/Frameworks/
.endfor

.include <rvn.framework.mk>
