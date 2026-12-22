# SPDX-License-Identifier: MPL-2.0
# Dual-arch (arm64 + amd64) build & staging Makefile for System Settings.app

ROOT           := $(abspath ../..)
BUILD_ROOT     := $(abspath $(ROOT)/../build)
SYSROOT_ARM64  := $(BUILD_ROOT)/sysroot-arm64
SYSROOT_AMD64  := $(BUILD_ROOT)/sysroot-amd64
APPLE_SDK      := $(shell xcrun --sdk macosx --show-sdk-path)

APP_NAME       := System Settings
APP_BUNDLE     := System Settings.app
OUT_DIR        := $(ROOT)/out/system-settings
WALLPAPERS_DIR := $(ROOT)/Resources/Wallpapers

SRCS := main.m SSTheme.m SSBackend.m SSPaneViews.m SSAppController.m

COMMON_CFLAGS := -O2 -fobjc-arc -Wall -Wextra -Wno-deprecated-declarations \
                 -I"$(ROOT)/include" \
                 -mmacosx-version-min=11.0 -isysroot "$(APPLE_SDK)"
FRAMEWORKS    := -framework Cocoa -framework CoreFoundation -framework CoreGraphics \
                 -framework CoreAudio -framework SystemConfiguration -framework CoreWLAN \
                 -framework IOKit -framework Security -framework ImageIO -framework QuartzCore

.PHONY: all arm64 amd64 stage stage-arm64 stage-amd64 wallpapers clean

all: arm64 amd64

wallpapers:
	@python3 "$(WALLPAPERS_DIR)/generate_wallpapers.py" "$(WALLPAPERS_DIR)"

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
	@mkdir -p "$(SYSROOT_ARM64)/System/Applications" \
	          "$(SYSROOT_ARM64)/System/Library/Desktop Pictures"
	rm -rf "$(SYSROOT_ARM64)/System/Applications/$(APP_BUNDLE)"
	cp -R "$(OUT_DIR)/arm64/$(APP_BUNDLE)" "$(SYSROOT_ARM64)/System/Applications/$(APP_BUNDLE)"
	cp -f "$(WALLPAPERS_DIR)"/*.png "$(SYSROOT_ARM64)/System/Library/Desktop Pictures/"

stage-amd64: amd64
	@mkdir -p "$(SYSROOT_AMD64)/System/Applications" \
	          "$(SYSROOT_AMD64)/System/Library/Desktop Pictures"
	rm -rf "$(SYSROOT_AMD64)/System/Applications/$(APP_BUNDLE)"
	cp -R "$(OUT_DIR)/amd64/$(APP_BUNDLE)" "$(SYSROOT_AMD64)/System/Applications/$(APP_BUNDLE)"
	cp -f "$(WALLPAPERS_DIR)"/*.png "$(SYSROOT_AMD64)/System/Library/Desktop Pictures/"

stage: stage-arm64 stage-amd64

clean:
	rm -rf "$(OUT_DIR)"
