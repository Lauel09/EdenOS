# SPDX-License-Identifier: MPL-2.0
# Dual-arch (arm64 + amd64) build & staging Makefile for Filer.app

ROOT          := $(abspath ../..)
BUILD_ROOT    := $(abspath $(ROOT)/../build)
SYSROOT_ARM64 := $(BUILD_ROOT)/sysroot-arm64
SYSROOT_AMD64 := $(BUILD_ROOT)/sysroot-amd64
APPLE_SDK     := $(shell xcrun --sdk macosx --show-sdk-path)

APP_NAME      := Filer
APP_BUNDLE    := Filer.app
OUT_DIR       := $(ROOT)/out/filer

SRCS := FLFileModel.m FLFileOps.m FLSidebarView.m FLInspectorPanel.m FLBrowserController.m FilerMain.m

COMMON_CFLAGS := -O2 -fobjc-arc -Wall -Wextra -Wno-deprecated-declarations -Wno-nullability-completeness \
                 -mmacosx-version-min=11.0 -isysroot "$(APPLE_SDK)"
FRAMEWORKS    := -framework Cocoa -framework CoreFoundation -framework CoreServices \
                 -framework CoreGraphics -framework QuartzCore

.PHONY: all arm64 amd64 stage stage-arm64 stage-amd64 clean

all: arm64 amd64

arm64:
	@mkdir -p "$(OUT_DIR)/arm64/$(APP_BUNDLE)/Contents/MacOS" \
	          "$(OUT_DIR)/arm64/$(APP_BUNDLE)/Contents/Resources"
	/usr/bin/clang -arch arm64 $(COMMON_CFLAGS) $(SRCS) $(FRAMEWORKS) \
		-o "$(OUT_DIR)/arm64/$(APP_BUNDLE)/Contents/MacOS/$(APP_NAME)"
	cp -f Info.plist "$(OUT_DIR)/arm64/$(APP_BUNDLE)/Contents/Info.plist"
	printf 'APPLMACS' > "$(OUT_DIR)/arm64/$(APP_BUNDLE)/Contents/PkgInfo"
	@if [ -f filer.png ]; then cp -f filer.png "$(OUT_DIR)/arm64/$(APP_BUNDLE)/Contents/Resources/filer.png"; fi

amd64:
	@mkdir -p "$(OUT_DIR)/amd64/$(APP_BUNDLE)/Contents/MacOS" \
	          "$(OUT_DIR)/amd64/$(APP_BUNDLE)/Contents/Resources"
	/usr/bin/clang -arch x86_64 $(COMMON_CFLAGS) $(SRCS) $(FRAMEWORKS) \
		-o "$(OUT_DIR)/amd64/$(APP_BUNDLE)/Contents/MacOS/$(APP_NAME)"
	cp -f Info.plist "$(OUT_DIR)/amd64/$(APP_BUNDLE)/Contents/Info.plist"
	printf 'APPLMACS' > "$(OUT_DIR)/amd64/$(APP_BUNDLE)/Contents/PkgInfo"
	@if [ -f filer.png ]; then cp -f filer.png "$(OUT_DIR)/amd64/$(APP_BUNDLE)/Contents/Resources/filer.png"; fi

stage-arm64: arm64
	@mkdir -p "$(SYSROOT_ARM64)/System/Library/CoreServices"
	rm -rf "$(SYSROOT_ARM64)/System/Library/CoreServices/$(APP_BUNDLE).staging"
	cp -R "$(OUT_DIR)/arm64/$(APP_BUNDLE)" "$(SYSROOT_ARM64)/System/Library/CoreServices/$(APP_BUNDLE).staging"
	rm -rf "$(SYSROOT_ARM64)/System/Library/CoreServices/$(APP_BUNDLE)"
	mv "$(SYSROOT_ARM64)/System/Library/CoreServices/$(APP_BUNDLE).staging" \
	   "$(SYSROOT_ARM64)/System/Library/CoreServices/$(APP_BUNDLE)"

stage-amd64: amd64
	@mkdir -p "$(SYSROOT_AMD64)/System/Library/CoreServices"
	rm -rf "$(SYSROOT_AMD64)/System/Library/CoreServices/$(APP_BUNDLE).staging"
	cp -R "$(OUT_DIR)/amd64/$(APP_BUNDLE)" "$(SYSROOT_AMD64)/System/Library/CoreServices/$(APP_BUNDLE).staging"
	rm -rf "$(SYSROOT_AMD64)/System/Library/CoreServices/$(APP_BUNDLE)"
	mv "$(SYSROOT_AMD64)/System/Library/CoreServices/$(APP_BUNDLE).staging" \
	   "$(SYSROOT_AMD64)/System/Library/CoreServices/$(APP_BUNDLE)"

stage: stage-arm64 stage-amd64

clean:
	rm -rf "$(OUT_DIR)"
