# SPDX-License-Identifier: MPL-2.0
FRAMEWORK = Contacts
FMWK_VERSION = A
MK_WERROR = no
SUBDIR =

SRCS = Contacts.m
HEADERS = \
	Headers/Contacts.h \
	Headers/CNError.h \
	Headers/CNContact.h \
	Headers/CNLabeledValue.h \
	Headers/CNPhoneNumber.h \
	Headers/CNPostalAddress.h \
	Headers/CNContactFetchRequest.h \
	Headers/CNContactFormatter.h \
	Headers/CNContactStore.h
RESOURCES_FILES = Info.plist

CFLAGS = -I${.CURDIR} -I${.CURDIR}/Headers -I${.CURDIR}/.. \
         -I${.CURDIR}/../Foundation/Headers \
         -F${SYSROOT_DIR}/System/Library/Frameworks \
         -I${EDEN_SDKROOT}/usr/include \
         -Wno-nullability-completeness

.if defined(TARGET_ARCH) && "${TARGET_ARCH}" == "arm64"
CFLAGS += -I${EDEN_SDKROOT}/../EdenOS.sdk/usr/include
.endif

LDFLAGS = -Wl,-syslibroot,${SYSROOT_DIR} \
          -F${SYSROOT_DIR}/System/Library/Frameworks \
          -F${SYSROOT_DIR}/System/Library/PrivateFrameworks \
          -L${SYSROOT_DIR}/usr/lib -L${SYSROOT_DIR}/usr/lib/system \
          -Wl,-install_name,/System/Library/Frameworks/Contacts.framework/Versions/A/Contacts \
          -Wl,-current_version,1.0.0 -Wl,-compatibility_version,1.0.0 \
          -framework Foundation -framework CoreFoundation \
          -lobjc -lSystem

fmwk-install-hook:
.for dir in ${SYSROOT_DIR} ${EDEN_SDKROOT}
	if [ -L "${dir}/System/Library/Frameworks/${FRAMEWORK}.framework" ]; then \
	  rm -f "${dir}/System/Library/Frameworks/${FRAMEWORK}.framework"; \
	fi
	mkdir -p ${dir}/System/Library/Frameworks/${FRAMEWORK}.framework/Versions/${FMWK_VERSION}/Headers \
	  ${dir}/System/Library/Frameworks/${FRAMEWORK}.framework/Versions/${FMWK_VERSION}/Modules \
	  ${dir}/System/Library/Frameworks/${FRAMEWORK}.framework/Versions/${FMWK_VERSION}/Resources
	cp -f ${.OBJDIR}/${FRAMEWORK}.framework/Versions/${FMWK_VERSION}/${FRAMEWORK} \
	  ${dir}/System/Library/Frameworks/${FRAMEWORK}.framework/Versions/${FMWK_VERSION}/${FRAMEWORK}
	cp -Rf ${.OBJDIR}/${FRAMEWORK}.framework/Versions/${FMWK_VERSION}/Headers/. \
	  ${dir}/System/Library/Frameworks/${FRAMEWORK}.framework/Versions/${FMWK_VERSION}/Headers/
	cp -Rf ${.OBJDIR}/${FRAMEWORK}.framework/Versions/${FMWK_VERSION}/Modules/. \
	  ${dir}/System/Library/Frameworks/${FRAMEWORK}.framework/Versions/${FMWK_VERSION}/Modules/
	cp -Rf ${.OBJDIR}/${FRAMEWORK}.framework/Versions/${FMWK_VERSION}/Resources/. \
	  ${dir}/System/Library/Frameworks/${FRAMEWORK}.framework/Versions/${FMWK_VERSION}/Resources/
	ln -sfn ${FMWK_VERSION} \
	  ${dir}/System/Library/Frameworks/${FRAMEWORK}.framework/Versions/Current
	ln -sfn Versions/Current/${FRAMEWORK} \
	  ${dir}/System/Library/Frameworks/${FRAMEWORK}.framework/${FRAMEWORK}
	ln -sfn Versions/Current/Headers \
	  ${dir}/System/Library/Frameworks/${FRAMEWORK}.framework/Headers
	ln -sfn Versions/Current/Modules \
	  ${dir}/System/Library/Frameworks/${FRAMEWORK}.framework/Modules
	ln -sfn Versions/Current/Resources \
	  ${dir}/System/Library/Frameworks/${FRAMEWORK}.framework/Resources
.endfor

.include <rvn.framework.mk>
