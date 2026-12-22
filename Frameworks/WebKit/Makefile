# SPDX-License-Identifier: MPL-2.0
# WebKit.framework -- MPL-2.0 Apple WKWebView ABI implementation
# backed by upstream WPE WebKit 2.54.5 (BSD-2-Clause + LGPL-2.1 dynamic .dylib),
# WPEPlatform-Eden (MPL-2.0 IOSurface compositor), JavaScriptCore, AppKit, and CoreGraphics.

FRAMEWORK = WebKit
FMWK_VERSION = A
SLF = /System/Library/Frameworks
INSTALL_NAME_DIR = ${SLF}/${FRAMEWORK}.framework/Versions/${FMWK_VERSION}
SUBDIR =
MK_WERROR = no
MK_INSTALLLIB = no

SRCS = WKTypes.m WKWPEBridge.mm WKWebView.m \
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
WPE_ARCH = amd64
CLANG_ARCH = x86_64
ARCH_EXTRA_FLAGS = -march=penryn -mno-avx -mno-avx2 -mno-fma
.else
WPE_ARCH = arm64
CLANG_ARCH = arm64
ARCH_EXTRA_FLAGS =
.endif

BUILD_DIR ?= ${ROOT_BINARY_DIR}
.if empty(BUILD_DIR)
BUILD_DIR = ${.CURDIR}/../../../build
.endif
WPE_DEPS_DIR ?= ${BUILD_DIR}/wpe-deps-${WPE_ARCH}

.if "${WPE_ARCH}" == "amd64"
ARCH_EXTRA_FLAGS += -isystem ${EDEN_SDKROOT}/usr/include/c++/v1 -isystem ${EDEN_SDKROOT}/usr/include
.endif

WPE_INCLUDES = \
	-I${WPE_DEPS_DIR}/include/wpe-webkit-2.0 \
	-I${WPE_DEPS_DIR}/include/wpe-platform-2.0 \
	-I${WPE_DEPS_DIR}/include/glib-2.0 \
	-I${WPE_DEPS_DIR}/lib/glib-2.0/include \
	-I${WPE_DEPS_DIR}/include/gio-unix-2.0 \
	-I${WPE_DEPS_DIR}/include/libsoup-3.0 \
	-I${WPE_DEPS_DIR}/include

CFLAGS += -arch ${CLANG_ARCH} ${ARCH_EXTRA_FLAGS} --sysroot=${EDEN_SDKROOT} -fblocks \
	-I${.CURDIR} -I${.CURDIR}/.. \
	-F${SYSROOT_DIR}/System/Library/Frameworks \
	-F${EDEN_SDKROOT}/System/Library/Frameworks \
	-Wall -Wextra -Wno-unused-parameter -Wno-nullability-completeness
OBJCFLAGS += -fobjc-arc
OBJCXXFLAGS += -arch ${CLANG_ARCH} ${ARCH_EXTRA_FLAGS} --sysroot=${EDEN_SDKROOT} -fblocks -fobjc-arc -std=c++17 \
	-I${.CURDIR} -I${.CURDIR}/.. \
	${WPE_INCLUDES} \
	-F${SYSROOT_DIR}/System/Library/Frameworks \
	-F${EDEN_SDKROOT}/System/Library/Frameworks \
	-Wall -Wextra -Wno-unused-parameter -Wno-nullability-completeness
LDFLAGS += -arch ${CLANG_ARCH} \
	-Wl,-syslibroot,${SYSROOT_DIR} \
	-F${SYSROOT_DIR}/System/Library/Frameworks \
	-F${SYSROOT_DIR}/System/Library/PrivateFrameworks \
	-L${SYSROOT_DIR}/usr/lib \
	${SYSROOT_DIR}/usr/lib/libWPEWebKit-2.0.dylib \
	${SYSROOT_DIR}/usr/lib/libWPEPlatformEden.dylib \
	${SYSROOT_DIR}/usr/lib/libsoup-3.0.0.dylib \
	${SYSROOT_DIR}/usr/lib/libgio-2.0.0.dylib \
	${SYSROOT_DIR}/usr/lib/libgobject-2.0.0.dylib \
	${SYSROOT_DIR}/usr/lib/libglib-2.0.0.dylib \
	-framework IOSurface \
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

# Clean-clone wiring: build/restore WPE WebKit 2.54.5 + WPEPlatform-Eden if absent.
.if !exists(${SYSROOT_DIR}/usr/lib/libWPEWebKit-2.0.dylib) || !exists(${SYSROOT_DIR}/usr/lib/libWPEPlatformEden.dylib)
.BEGIN:
	env -i PATH="$${PATH}" HOME="$${HOME}" TMPDIR="$${TMPDIR:-/tmp}" \
	    sh ${ROOT_SOURCE_DIR}/tools/build-wpewebkit.sh --arch ${WPE_ARCH}
.endif

fmwk-install-hook:
	@for dir in ${SYSROOT_DIR}/System/Library/Frameworks/ ${EDEN_SDKROOT}/System/Library/Frameworks/; do \
		case "$$dir" in /Library/Developer/*|"") continue ;; esac; \
		mkdir -p "$$dir"; \
		rm -rf "$${dir}${FRAMEWORK}.framework"; \
		cp -Rf ${.OBJDIR}/${FRAMEWORK}.framework "$$dir"; \
	done

.include <rvn.framework.mk>
