# SPDX-License-Identifier: MPL-2.0
FRAMEWORK = Quartz
FMWK_VERSION = A
MK_WERROR = no
SUBDIR =

SRCS = Quartz.c
HEADERS = Quartz.h

CFLAGS = -I${.CURDIR} -I${.CURDIR}/.. -I${EDEN_SDKROOT}/usr/include \
         -Wno-nullability-completeness

QUARTZ_REEXPORTS = -Wl,-reexport_framework,QuickLookUI \
                   -Wl,-reexport_framework,QuartzCore
.if exists(${SYSROOT_DIR}/System/Library/Frameworks/PDFKit.framework/Versions/A/PDFKit)
QUARTZ_REEXPORTS += -Wl,-reexport_framework,PDFKit
.endif

LDFLAGS = -Wl,-syslibroot,${SYSROOT_DIR} \
          -F${SYSROOT_DIR}/System/Library/Frameworks \
          -L${SYSROOT_DIR}/usr/lib -L${SYSROOT_DIR}/usr/lib/system \
          -Wl,-install_name,/System/Library/Frameworks/Quartz.framework/Versions/A/Quartz \
          -Wl,-current_version,1.0.0 -Wl,-compatibility_version,1.0.0 \
          ${QUARTZ_REEXPORTS} -lSystem

# Preserve existing Versions/A/Frameworks subframeworks (e.g. PDFKit.framework).
fmwk-install-hook:
.for dir in ${SYSROOT_DIR} ${EDEN_SDKROOT}
	mkdir -p ${dir}/System/Library/Frameworks/${FRAMEWORK}.framework/Versions/${FMWK_VERSION}/Frameworks \
	  ${dir}/System/Library/Frameworks/${FRAMEWORK}.framework/Versions/${FMWK_VERSION}/Headers \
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
	ln -sfn ../../../../QuickLookUI.framework \
	  ${dir}/System/Library/Frameworks/${FRAMEWORK}.framework/Versions/${FMWK_VERSION}/Frameworks/QuickLookUI.framework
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
	ln -sfn Versions/Current/Frameworks \
	  ${dir}/System/Library/Frameworks/${FRAMEWORK}.framework/Frameworks
.endfor

.include <rvn.framework.mk>
