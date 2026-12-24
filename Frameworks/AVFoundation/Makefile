# SPDX-License-Identifier: MPL-2.0
# AVFoundation.framework -- Clean-room AVAudio*, AVAsset*, AVAssetReader,
# AVPlayer*, AVPlayerLayer, AVSampleBuffer*, AVCapture*, and AVSpeech* wired
# onto EdenOS CoreAudio, AudioToolbox, CoreVideo, CoreMedia, VideoToolbox,
# QuartzCore, and shared LGPL FFmpeg (.dylib).

FRAMEWORK = AVFoundation
FMWK_VERSION = A
SLF = /System/Library/Frameworks
INSTALL_NAME_DIR = ${SLF}/${FRAMEWORK}.framework/Versions/${FMWK_VERSION}
SUBDIR =
MK_WERROR = no
MK_INSTALLLIB = no

SRCS = AVAudio.m AVAssetPlayer.m AVAssetReader.m AVMetadataItem.m \
	AVAssetWriter.m AVPlayerLayer.m AVCaptureSession.m \
	AVSampleBufferDisplayLayer.m
HEADERS = AVFoundation.h AVMediaFormat.h AVAudioSettings.h AVAudioFormat.h \
	AVAudioBuffer.h AVAudioFile.h AVAudioPlayer.h AVAudioEngine.h \
	AVAsset.h AVAssetReader.h AVMetadataItem.h AVAssetWriter.h \
	AVPlayer.h AVPlayerLayer.h AVSampleBufferDisplayLayer.h \
	AVCaptureDevice.h AVCaptureSession.h AVSpeechSynthesis.h
RESOURCES = Info.plist

_AVF_ARCH = ${TARGET_ARCH:U${MACHINE_ARCH}:S/aarch64/arm64/:S/amd64/x86_64/}

CFLAGS += -fobjc-arc -fblocks \
	-I${.CURDIR} -I${.CURDIR}/.. \
	-I${SYSROOT_DIR}/usr/include \
	-F${SYSROOT_DIR}/System/Library/Frameworks \
	-F${EDEN_SDKROOT}/System/Library/Frameworks \
	-Wall -Wextra -Wno-four-char-constants -Wno-nullability-completeness
.if "${TARGET_ARCH:U${MACHINE_ARCH}}" == "x86_64" || "${TARGET_ARCH:U${MACHINE_ARCH}}" == "amd64"
CFLAGS += -march=penryn -mno-avx -mno-avx2 -mno-fma
.endif
LDFLAGS += -Wl,-syslibroot,${SYSROOT_DIR} \
	-F${SYSROOT_DIR}/System/Library/Frameworks \
	-F${SYSROOT_DIR}/System/Library/PrivateFrameworks \
	-L${SYSROOT_DIR}/usr/lib \
	-L${SYSROOT_DIR}/usr/lib/system \
	-framework Foundation -framework CoreFoundation -framework CoreMedia \
	-framework CoreAudio -framework AudioToolbox -framework CoreVideo \
	-framework VideoToolbox -framework QuartzCore -framework IOSurface -framework CoreGraphics \
	-Wl,-reexport_framework,AVFAudio \
	-lavformat -lavcodec -lswresample -lswscale -lavutil \
	-lobjc -lm -lpthread -lSystem \
	-Wl,-current_version,2.0.0 -Wl,-compatibility_version,1.0.0

fmwk-install-hook:
	mkdir -p ${SYSROOT_DIR}/System/Library/Frameworks
	rm -rf ${SYSROOT_DIR}/System/Library/Frameworks/${FRAMEWORK}.framework
	cp -Rf ${.OBJDIR}/${FRAMEWORK}.framework ${SYSROOT_DIR}/System/Library/Frameworks/
	@if [ -d "${EDEN_SDKROOT}" ]; then \
		sdk_real=$$(cd "${EDEN_SDKROOT}" && pwd -P); \
		_sdk_ok=0; \
		case "${_AVF_ARCH}" in \
			arm64) printf '%s\n' "$$sdk_real" | grep -qE 'amd64|x86_64' || _sdk_ok=1 ;; \
			*)     printf '%s\n' "$$sdk_real" | grep -qE 'arm64|aarch64' || _sdk_ok=1 ;; \
		esac; \
		if [ "$$_sdk_ok" = "1" ]; then \
			mkdir -p "${EDEN_SDKROOT}/System/Library/Frameworks"; \
			rm -rf "${EDEN_SDKROOT}/System/Library/Frameworks/${FRAMEWORK}.framework"; \
			cp -Rf ${.OBJDIR}/${FRAMEWORK}.framework "${EDEN_SDKROOT}/System/Library/Frameworks/"; \
		fi; \
	fi

.include <rvn.framework.mk>
