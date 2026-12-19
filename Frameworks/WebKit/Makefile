# SPDX-License-Identifier: MPL-2.0
# WebKit.framework -- MPL-2.0 Apple WKWebView ABI implementation
# backed by upstream litehtml (BSD-3-Clause) + gumbo-parser (Apache-2.0),
# JavaScriptCore (quickjs-ng), CFNetwork/NSURLSession, CoreGraphics, CoreText, ImageIO, and AppKit.

FRAMEWORK = WebKit
FMWK_VERSION = A
SLF = /System/Library/Frameworks
INSTALL_NAME_DIR = ${SLF}/${FRAMEWORK}.framework/Versions/${FMWK_VERSION}
SUBDIR =
MK_WERROR = no
MK_INSTALLLIB = no

SRCS = WKTypes.m WKLiteHTMLContainer.mm WKLiteHTMLDocument.mm WKJSBridge.m WKWebView.m \
	WKContentRuleListStore.m WebPreferences.m WebView.m
HEADERS = \
	WebKit.h \
	WKFoundation.h \
	WKError.h \
	WKBackForwardList.h \
	WKBackForwardListItem.h \
	WKContentRuleListStore.h \
	WKContentWorld.h \
	WKFrameInfo.h \
	WKHTTPCookieStore.h \
	WKNavigation.h \
	WKNavigationAction.h \
	WKNavigationDelegate.h \
	WKNavigationResponse.h \
	WKPreferences.h \
	WKScriptMessage.h \
	WKScriptMessageHandler.h \
	WKSnapshotConfiguration.h \
	WKUIDelegate.h \
	WKURLSchemeHandler.h \
	WKURLSchemeTask.h \
	WKUserContentController.h \
	WKUserScript.h \
	WKWebView.h \
	WKWebViewConfiguration.h \
	WKWebpagePreferences.h \
	WKWebsiteDataStore.h \
	WebPreferences.h \
	WebView.h
RESOURCES_FILES = Info.plist

.if "${MACHINE_ARCH}" == "x86_64" || "${MACHINE_ARCH}" == "amd64" || "${TARGET_ARCH}" == "x86_64" || "${TARGET_ARCH}" == "amd64"
LITEHTML_ARCH = amd64
CLANG_ARCH = x86_64
EDEN_HDR_SDK ?= /Users/ariya/eden-os/build/Developer/Platforms/EdenOS.platform/Developer/SDKs/ravynOS-arm64.sdk
ARCH_EXTRA_FLAGS = -mno-avx -mno-avx2 -isysroot ${EDEN_HDR_SDK}
ARCH_EXTRA_CXX_FLAGS =
.else
LITEHTML_ARCH = arm64
CLANG_ARCH = arm64
ARCH_EXTRA_FLAGS =
ARCH_EXTRA_CXX_FLAGS =
.endif
LITEHTML_PREFIX ?= /Users/ariya/eden-os/build/litehtml-${LITEHTML_ARCH}

CFLAGS += -arch ${CLANG_ARCH} ${ARCH_EXTRA_FLAGS} --sysroot=${EDEN_SDKROOT} -fblocks \
	-I${.CURDIR} -I${.CURDIR}/.. \
	-F${SYSROOT_DIR}/System/Library/Frameworks \
	-F${EDEN_SDKROOT}/System/Library/Frameworks \
	-Wall -Wextra -Wno-unused-parameter -Wno-nullability-completeness
OBJCFLAGS += -fobjc-arc
OBJCXXFLAGS += -arch ${CLANG_ARCH} ${ARCH_EXTRA_CXX_FLAGS} ${ARCH_EXTRA_FLAGS} --sysroot=${EDEN_SDKROOT} -fblocks -fobjc-arc -std=c++17 \
	-I${.CURDIR} -I${.CURDIR}/.. \
	-I${LITEHTML_PREFIX}/include \
	-F${SYSROOT_DIR}/System/Library/Frameworks \
	-F${EDEN_SDKROOT}/System/Library/Frameworks \
	-Wall -Wextra -Wno-unused-parameter -Wno-nullability-completeness
LDFLAGS += -arch ${CLANG_ARCH} \
	-Wl,-syslibroot,${SYSROOT_DIR} \
	-F${SYSROOT_DIR}/System/Library/Frameworks \
	-F${SYSROOT_DIR}/System/Library/PrivateFrameworks \
	-L${SYSROOT_DIR}/usr/lib \
	${LITEHTML_PREFIX}/lib/liblitehtml.a \
	${LITEHTML_PREFIX}/lib/libgumbo.a \
	-framework JavaScriptCore \
	-framework AppKit \
	-framework CoreGraphics \
	-framework CoreText \
	-framework ImageIO \
	-framework CFNetwork \
	-framework Foundation \
	-framework CoreFoundation \
	-lc++ -lobjc -lm -lSystem \
	-Wl,-current_version,622.1.22 -Wl,-compatibility_version,1.0.0

fmwk-install-hook:
	mkdir -p ${SYSROOT_DIR}/System/Library/Frameworks/
	rm -rf ${SYSROOT_DIR}/System/Library/Frameworks/${FRAMEWORK}.framework
	cp -Rf ${.OBJDIR}/${FRAMEWORK}.framework ${SYSROOT_DIR}/System/Library/Frameworks/
.if "${LITEHTML_ARCH}" == "arm64"
	mkdir -p ${EDEN_SDKROOT}/System/Library/Frameworks/
	rm -rf ${EDEN_SDKROOT}/System/Library/Frameworks/${FRAMEWORK}.framework
	cp -Rf ${.OBJDIR}/${FRAMEWORK}.framework ${EDEN_SDKROOT}/System/Library/Frameworks/
.endif

.include <rvn.framework.mk>
