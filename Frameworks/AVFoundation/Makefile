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
	AVSampleBufferDisplayLayer.m AVSpeechSynthesis.m
HEADERS = AVFoundation.h AVMediaFormat.h AVAudioSettings.h AVAudioFormat.h \
	AVAudioBuffer.h AVAudioFile.h AVAudioPlayer.h AVAudioEngine.h \
	AVAsset.h AVAssetReader.h AVMetadataItem.h AVAssetWriter.h \
	AVPlayer.h AVPlayerLayer.h AVSampleBufferDisplayLayer.h \
	AVCaptureDevice.h AVCaptureSession.h AVSpeechSynthesis.h
RESOURCES = Info.plist

CFLAGS += --sysroot=${EDEN_SDKROOT} -fobjc-arc -fblocks \
	-I${.CURDIR} -I${.CURDIR}/.. \
	-I${SYSROOT_DIR}/usr/include \
	-F${SYSROOT_DIR}/System/Library/Frameworks \
	-F${EDEN_SDKROOT}/System/Library/Frameworks \
	-Wall -Wextra -Wno-four-char-constants -Wno-nullability-completeness
LDFLAGS += --sysroot=${EDEN_SDKROOT} \
	-F${SYSROOT_DIR}/System/Library/Frameworks \
	-F${SYSROOT_DIR}/System/Library/PrivateFrameworks \
	-F${EDEN_SDKROOT}/System/Library/Frameworks \
	-L${SYSROOT_DIR}/usr/lib \
	-L${SYSROOT_DIR}/usr/lib/system \
	-framework Foundation -framework CoreFoundation -framework CoreMedia \
	-framework CoreAudio -framework AudioToolbox -framework CoreVideo \
	-framework VideoToolbox -framework QuartzCore -framework IOSurface -framework CoreGraphics \
	-lavformat -lavcodec -lswresample -lswscale -lavutil \
	-lobjc -lm -lpthread -lSystem \
	-Wl,-current_version,2.0.0 -Wl,-compatibility_version,1.0.0

fmwk-install-hook:
.for dir in ${EDEN_SDKROOT}/System/Library/Frameworks/ ${SYSROOT_DIR}/System/Library/Frameworks/
	mkdir -p ${dir}
	rm -rf ${dir}${FRAMEWORK}.framework
	cp -Rf ${.OBJDIR}/${FRAMEWORK}.framework ${dir}
.endfor

.include <rvn.framework.mk>
