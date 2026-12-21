# SPDX-License-Identifier: MPL-2.0
# PackageKit.framework -- EdenOS macOS .pkg/.mpkg installer engine PrivateFramework

FRAMEWORK = PackageKit
FMWK_VERSION = A
SLF = /System/Library/PrivateFrameworks
INSTALL_NAME_DIR = ${SLF}/${FRAMEWORK}.framework/Versions/${FMWK_VERSION}
SUBDIR =
MK_WERROR = no
MK_INSTALLLIB = no

SRCS = PKArchive.m PKPayloadStreamer.m PKSignatureVerifier.m PKDistribution.m PKReceipt.m PKInstallClient.m
HEADERS = PackageKit.h PKArchive.h PKPayloadStreamer.h PKSignatureVerifier.h PKDistribution.h PKReceipt.h PKInstallClient.h
RESOURCES = Info.plist

CFLAGS += -I${.CURDIR} \
	-I${SYSROOT_DIR}/usr/include \
	-I${ROOT_SOURCE_DIR}/Frameworks/CoreServices/LaunchServices \
	-I${ROOT_SOURCE_DIR}/Libraries/libxml2/include \
	-I${ROOT_SOURCE_DIR}/contrib/libarchive/libarchive \
	-I${ROOT_SOURCE_DIR}/Libraries/zlib \
	-F${SYSROOT_DIR}/System/Library/Frameworks \
	-fobjc-arc -fblocks -Wall -Wno-unused-parameter -Wno-deprecated-declarations
LDFLAGS += -F${SYSROOT_DIR}/System/Library/Frameworks \
	-L${SYSROOT_DIR}/usr/lib \
	-L${SYSROOT_DIR}/System/Library/Frameworks/JavaScriptCore.framework/Versions/A/Libraries \
	-framework Foundation -framework CoreFoundation -framework CoreServices -framework JavaScriptCore \
	-lJavaScriptCore -lxar -lbom -larchive -lxml2 -llzma -lz -lcrypto -lobjc -lSystem \
	-Wl,-current_version,1.0.0 -Wl,-compatibility_version,1.0.0

fmwk-install-hook:
.for dir in ${EDEN_SDKROOT}/System/Library/PrivateFrameworks/ ${SYSROOT_DIR}/System/Library/PrivateFrameworks/
	mkdir -p ${dir}
	rm -rf ${dir}${FRAMEWORK}.framework
	cp -Rf ${.OBJDIR}/${FRAMEWORK}.framework ${dir}
.endfor

.include <rvn.framework.mk>
