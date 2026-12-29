FRAMEWORK=QuartzCore
SLF = /System/Library/Frameworks
INSTALL_NAME_DIR = ${SLF}/${FRAMEWORK}.framework/Versions/${FMWK_VERSION}
SUBDIR =
MK_WERROR = no

SRCS= \
	CAAnimation.m \
	CAAnimationGroup.m \
	CABase.m \
	CABasicAnimation.m \
	CADisplayLink.m \
	CAEDRMetadata.m \
	CAEmitterCell.m \
	CAEmitterLayer.m \
	CAFrameRateRange.m \
	CAGradientLayer.m \
	CAKeyframeAnimation.m \
	CALayer.m \
	CALayer+EdenFirefox.m \
	CALayerHost.m \
	CAMetalLayer.m \
	CAOpenGLLayer.m \
	CAReplicatorLayer.m \
	CAScrollLayer.m \
	CAShapeLayer.m \
	CASpringAnimation.m \
	CATextLayer.m \
	CALayerContext.m \
	CAMediaTimingFunction.m \
	CAPropertyAnimation.m \
	CARenderServer.m \
	CARenderer.m \
	CATransaction.m \
	CATransactionGroup.m \
	CATransform3D.m \
	CATransformLayer.m \
	CATransition.m \
	CAValueFunction.m \
	CAWindowOpenGLContext.m \
	CIAffineTransform.m \
	CIBloom.m \
	CIBoxBlur.m \
	CIColor.m \
	CIContext.m \
	CIFilter.m \
	CIImage.m \
	CILinearGradient.m \
	CIVector.m

INCS= \
	CAAction.h \
	CAAnimation.h \
	CAAnimationGroup.h \
	CABase.h \
	CABasicAnimation.h \
	CAContext.h \
	CADisplayLink.h \
	CAEDRMetadata.h \
	CAEmitterCell.h \
	CAEmitterLayer.h \
	CAFrameRateRange.h \
	CAGradientLayer.h \
	CAKeyframeAnimation.h \
	CALayer.h \
	CALayerHost.h \
	CAMetalLayer.h \
	CAOpenGLLayer.h \
	CAReplicatorLayer.h \
	CAScrollLayer.h \
	CAShapeLayer.h \
	CASpringAnimation.h \
	CATextLayer.h \
	CALayerContext.h \
	CAMediaTiming.h \
	CAMediaTimingFunction.h \
	CAPropertyAnimation.h \
	CARemoteLayerClient.h \
	CARemoteLayerServer.h \
	CARenderServer.h \
	CIBloom.h \
	CARenderer.h \
	CATransaction.h \
	CATransactionGroup.h \
	CATransform3D.h \
	CATransformLayer.h \
	CATransition.h \
	CAValueFunction.h \
	CAWindowOpenGLContext.h \
	CIAffineTransform.h \
	CIBoxBlur.h \
	CIColor.h \
	CIContext.h \
	CIFilter.h \
	CIImage.h \
	CILinearGradient.h \
	CIVector.h \
	CoreAnimation.h \
	CoreImage.h \
	CoreVideo.h \
	QuartzCore.h 

RESOURCES=Info.plist English.lproj
CFLAGS+= -I${ROOT_SOURCE_DIR}/include -I${.CURDIR:H} -I${.CURDIR:H}/Foundation/Headers \
	-I${.CURDIR:H}/AppKit/Headers -I${.CURDIR:H}/OpenGL/include \
	-I${ROOT_SOURCE_DIR}/CoreServices -fblocks \
	-Wno-implicit-function-declaration -Wno-error -Wno-deprecated-objc-isa-usage
.if "${TARGET_ARCH:Uarm64}" == "x86_64" || "${TARGET_ARCH:Uarm64}" == "amd64"
CFLAGS+= -march=penryn -mno-avx -mno-avx2 -mno-fma
.endif
# No OpenGL implementation is built yet (Frameworks/OpenGL is headers only), so
# the GL entry points QuartzCore calls are allowed undefined *by name* rather
# than with -undefined dynamic_lookup (which ld64 rejects for /System dylibs).
GL_UNDEFINED = CGLChoosePixelFormat CGLCreateContext CGLReleaseContext CGLRetainContext CGLSetCurrentContext CGLSetParameter CGLUseShaders glAlphaFunc glBindBuffer glBindTexture glBlendFunc glBufferData glClear glClearColor glColor4f glDeleteBuffers glDeleteTextures glDeleteVertexArrays glDepthFunc glDrawArrays glEnable glEnableVertexAttribArray glFlush glGenBuffers glGenTextures glGenVertexArrays glIsTexture glLoadIdentity glMatrixMode glOrtho glPopMatrix glPushMatrix glTexCoordPointer glTexImage2D glTexParameteri glTranslatef glVertexAttribPointer glVertexPointer glViewport
.for sym in ${GL_UNDEFINED}
LDFLAGS+= -Wl,-U,_${sym}
.endfor
LDFLAGS+= -L${SYSROOT_DIR}/usr/lib -L${SYSROOT_DIR}/usr/lib/system \
	-F${SYSROOT_DIR}/System/Library/Frameworks \
	-F${SYSROOT_DIR}/System/Library/PrivateFrameworks \
	-framework OpenGL -framework CoreGraphics -framework Onyx2D \
	-framework CoreText -framework CoreVideo -framework IOSurface -framework SkyLight \
	-framework Foundation -framework CoreFoundation -Wl,-reexport-lobjc -lSystem
LDFLAGS+= -Wl,-current_version,1193.18.35 -Wl,-compatibility_version,1.2

fmwk-install-hook:
	mkdir -p ${SYSROOT_DIR}/System/Library/Frameworks
	rm -rf ${SYSROOT_DIR}/System/Library/Frameworks/${FRAMEWORK}.framework
	cp -Rf ${.OBJDIR}/${FRAMEWORK}.framework ${SYSROOT_DIR}/System/Library/Frameworks/
	@_sdk_rc=0; \
	sh "${ROOT_SOURCE_DIR}/tools/lib/sdk-guard.sh" "${EDEN_SDKROOT}" "${TARGET_ARCH:Uarm64}" "QuartzCore" || _sdk_rc=$$?; \
	if [ "$$_sdk_rc" -eq 1 ]; then exit 1; fi; \
	_sdk_ok=0; \
	if [ "$$_sdk_rc" -eq 0 ]; then _sdk_ok=1; fi; \
		if [ "$$_sdk_ok" = "1" ]; then \
			mkdir -p "${EDEN_SDKROOT}/System/Library/Frameworks"; \
			rm -rf "${EDEN_SDKROOT}/System/Library/Frameworks/${FRAMEWORK}.framework"; \
			cp -Rf ${.OBJDIR}/${FRAMEWORK}.framework "${EDEN_SDKROOT}/System/Library/Frameworks/"; \
		fi;

.include <rvn.framework.mk>
