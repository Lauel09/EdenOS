# SPDX-License-Identifier: MPL-2.0
# AVFAudio.framework -- Clean-room AVSpeechSynthesisVoice, AVSpeechUtterance,
# and AVSpeechSynthesizer matching macOS AVFAudio semantics.

FRAMEWORK = AVFAudio
FMWK_VERSION = A
SLF = /System/Library/Frameworks
INSTALL_NAME_DIR = ${SLF}/${FRAMEWORK}.framework/Versions/${FMWK_VERSION}
SUBDIR =
MK_WERROR = no
MK_INSTALLLIB = no

SRCS = AVSpeechSynthesis.m
HEADERS = AVFAudio.h AVSpeechSynthesis.h
RESOURCES_FILES = Info.plist

CFLAGS += --sysroot=${EDEN_SDKROOT} -fobjc-arc -fblocks \
	-I${.CURDIR} -I${.CURDIR}/.. \
	-I${SYSROOT_DIR}/usr/include \
	-F${SYSROOT_DIR}/System/Library/Frameworks \
	-F${EDEN_SDKROOT}/System/Library/Frameworks \
	-Wall -Wextra -Wno-nullability-completeness
LDFLAGS += -Wl,-syslibroot,${SYSROOT_DIR} \
	-F${SYSROOT_DIR}/System/Library/Frameworks \
	-F${SYSROOT_DIR}/System/Library/PrivateFrameworks \
	-L${SYSROOT_DIR}/usr/lib \
	-L${SYSROOT_DIR}/usr/lib/system \
	-framework Foundation -framework CoreFoundation \
	-lobjc -lpthread -lSystem \
	-Wl,-install_name,${INSTALL_NAME_DIR}/${FRAMEWORK} \
	-Wl,-current_version,1.0.0 -Wl,-compatibility_version,1.0.0

fmwk-install-hook:
.for dir in ${SYSROOT_DIR} ${EDEN_SDKROOT}
	if [ -L "${dir}${SLF}/${FRAMEWORK}.framework" ]; then \
	  rm -f "${dir}${SLF}/${FRAMEWORK}.framework"; \
	fi
	mkdir -p ${dir}${SLF}/${FRAMEWORK}.framework/Versions/${FMWK_VERSION}/Headers \
	  ${dir}${SLF}/${FRAMEWORK}.framework/Versions/${FMWK_VERSION}/Modules \
	  ${dir}${SLF}/${FRAMEWORK}.framework/Versions/${FMWK_VERSION}/Resources
	cp -f ${.OBJDIR}/${FRAMEWORK}.framework/Versions/${FMWK_VERSION}/${FRAMEWORK} \
	  ${dir}${SLF}/${FRAMEWORK}.framework/Versions/${FMWK_VERSION}/${FRAMEWORK}
	cp -Rf ${.OBJDIR}/${FRAMEWORK}.framework/Versions/${FMWK_VERSION}/Headers/. \
	  ${dir}${SLF}/${FRAMEWORK}.framework/Versions/${FMWK_VERSION}/Headers/
	if [ -d ${.OBJDIR}/${FRAMEWORK}.framework/Versions/${FMWK_VERSION}/Modules ]; then \
	  cp -Rf ${.OBJDIR}/${FRAMEWORK}.framework/Versions/${FMWK_VERSION}/Modules/. \
	    ${dir}${SLF}/${FRAMEWORK}.framework/Versions/${FMWK_VERSION}/Modules/; \
	fi
	if [ -d ${.OBJDIR}/${FRAMEWORK}.framework/Versions/${FMWK_VERSION}/Resources ]; then \
	  cp -Rf ${.OBJDIR}/${FRAMEWORK}.framework/Versions/${FMWK_VERSION}/Resources/. \
	    ${dir}${SLF}/${FRAMEWORK}.framework/Versions/${FMWK_VERSION}/Resources/; \
	fi
	ln -sfn ${FMWK_VERSION} \
	  ${dir}${SLF}/${FRAMEWORK}.framework/Versions/Current
	ln -sfn Versions/Current/${FRAMEWORK} \
	  ${dir}${SLF}/${FRAMEWORK}.framework/${FRAMEWORK}
	ln -sfn Versions/Current/Headers \
	  ${dir}${SLF}/${FRAMEWORK}.framework/Headers
	ln -sfn Versions/Current/Modules \
	  ${dir}${SLF}/${FRAMEWORK}.framework/Modules
	ln -sfn Versions/Current/Resources \
	  ${dir}${SLF}/${FRAMEWORK}.framework/Resources
.endfor

.include <rvn.framework.mk>
