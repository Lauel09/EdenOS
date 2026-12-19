# SPDX-License-Identifier: MPL-2.0
# WebKit.framework -- MPL-2.0 Apple WKWebView ABI implementation
# backed by JavaScriptCore, CFNetwork/NSURLSession, CoreGraphics, CoreText, and AppKit.

FRAMEWORK = WebKit
FMWK_VERSION = A
SLF = /System/Library/Frameworks
INSTALL_NAME_DIR = ${SLF}/${FRAMEWORK}.framework/Versions/${FMWK_VERSION}
SUBDIR =
MK_WERROR = no
MK_INSTALLLIB = no

SRCS = WKTypes.m WKHTMLDOM.m WKJSBridge.m WKLayoutRender.m WKWebView.m
HEADERS = \
	WebKit.h \
	WKFoundation.h \
	WKError.h \
	WKBackForwardList.h \
	WKBackForwardListItem.h \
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
	WKWebsiteDataStore.h
RESOURCES_FILES = Info.plist

CFLAGS += --sysroot=${EDEN_SDKROOT} -fblocks \
	-I${.CURDIR} -I${.CURDIR}/.. \
	-F${SYSROOT_DIR}/System/Library/Frameworks \
	-F${EDEN_SDKROOT}/System/Library/Frameworks \
	-Wall -Wextra -Wno-unused-parameter -Wno-nullability-completeness
OBJCFLAGS += -fobjc-arc
LDFLAGS += --sysroot=${EDEN_SDKROOT} \
	-F${SYSROOT_DIR}/System/Library/Frameworks \
	-F${EDEN_SDKROOT}/System/Library/Frameworks \
	-framework JavaScriptCore \
	-framework AppKit \
	-framework CoreGraphics \
	-framework CoreText \
	-framework CFNetwork \
	-framework Foundation \
	-framework CoreFoundation \
	-lobjc -lm -lSystem \
	-Wl,-current_version,622.1.22 -Wl,-compatibility_version,1.0.0

fmwk-install-hook:
.for dir in ${EDEN_SDKROOT}/System/Library/Frameworks/ ${SYSROOT_DIR}/System/Library/Frameworks/
	mkdir -p ${dir}
	rm -rf ${dir}${FRAMEWORK}.framework
	cp -Rf ${.OBJDIR}/${FRAMEWORK}.framework ${dir}
.endfor

.include <rvn.framework.mk>
