# SPDX-License-Identifier: MPL-2.0
# Dual-arch (arm64 + amd64) build & staging Makefile for VisualShowcase.app (P7-VF5)

ROOT           := $(abspath ../../..)
BUILD_ROOT     := $(abspath $(ROOT)/../build)
SYSROOT_ARM64  := $(BUILD_ROOT)/sysroot-arm64
SYSROOT_AMD64  := $(BUILD_ROOT)/sysroot-amd64
APPLE_SDK      := $(shell xcrun --sdk macosx --show-sdk-path)

APP_NAME       := VisualShowcase
APP_BUNDLE     := VisualShowcase.app
OUT_DIR        := $(ROOT)/out/visual-showcase

SRCS := main.m VSAppController.m

COMMON_CFLAGS := -O2 -fobjc-arc -Wall -Wextra -Wno-deprecated-declarations \
                 -mmacosx-version-min=11.0 -isysroot "$(APPLE_SDK)"
FRAMEWORKS    := -framework Cocoa -framework CoreFoundation -framework CoreGraphics -framework CoreText -framework QuartzCore

.PHONY: all arm64 amd64 host stage stage-arm64 stage-amd64 clean

all: arm64 amd64

host:
	@mkdir -p "$(OUT_DIR)/host/$(APP_BUNDLE)/Contents/MacOS" \
	          "$(OUT_DIR)/host/$(APP_BUNDLE)/Contents/Resources"
	/usr/bin/clang -arch $(shell uname -m) $(COMMON_CFLAGS) $(SRCS) $(FRAMEWORKS) \
		-o "$(OUT_DIR)/host/$(APP_BUNDLE)/Contents/MacOS/$(APP_NAME)"
	cp -f Info.plist "$(OUT_DIR)/host/$(APP_BUNDLE)/Contents/Info.plist"
	printf 'APPL????' > "$(OUT_DIR)/host/$(APP_BUNDLE)/Contents/PkgInfo"

arm64:
	@mkdir -p "$(OUT_DIR)/arm64/$(APP_BUNDLE)/Contents/MacOS" \
	          "$(OUT_DIR)/arm64/$(APP_BUNDLE)/Contents/Resources"
	/usr/bin/clang -arch arm64 $(COMMON_CFLAGS) $(SRCS) $(FRAMEWORKS) \
		-o "$(OUT_DIR)/arm64/$(APP_BUNDLE)/Contents/MacOS/$(APP_NAME)"
	cp -f Info.plist "$(OUT_DIR)/arm64/$(APP_BUNDLE)/Contents/Info.plist"
	printf 'APPL????' > "$(OUT_DIR)/arm64/$(APP_BUNDLE)/Contents/PkgInfo"

amd64:
	@mkdir -p "$(OUT_DIR)/amd64/$(APP_BUNDLE)/Contents/MacOS" \
	          "$(OUT_DIR)/amd64/$(APP_BUNDLE)/Contents/Resources"
	/usr/bin/clang -arch x86_64 $(COMMON_CFLAGS) $(SRCS) $(FRAMEWORKS) \
		-o "$(OUT_DIR)/amd64/$(APP_BUNDLE)/Contents/MacOS/$(APP_NAME)"
	cp -f Info.plist "$(OUT_DIR)/amd64/$(APP_BUNDLE)/Contents/Info.plist"
	printf 'APPL????' > "$(OUT_DIR)/amd64/$(APP_BUNDLE)/Contents/PkgInfo"

stage-arm64: arm64
	@mkdir -p "$(SYSROOT_ARM64)/usr/local/bin"
	rm -rf "$(SYSROOT_ARM64)/usr/local/bin/$(APP_BUNDLE)"
	cp -R "$(OUT_DIR)/arm64/$(APP_BUNDLE)" "$(SYSROOT_ARM64)/usr/local/bin/$(APP_BUNDLE)"

stage-amd64: amd64
	@mkdir -p "$(SYSROOT_AMD64)/usr/local/bin"
	rm -rf "$(SYSROOT_AMD64)/usr/local/bin/$(APP_BUNDLE)"
	cp -R "$(OUT_DIR)/amd64/$(APP_BUNDLE)" "$(SYSROOT_AMD64)/usr/local/bin/$(APP_BUNDLE)"

stage: stage-arm64 stage-amd64

clean:
	rm -rf "$(OUT_DIR)"
