# SPDX-License-Identifier: MPL-2.0
# Dual-arch (arm64 + amd64) build & staging Makefile for System Settings.app

ROOT           := $(abspath ../..)
BUILD_ROOT     := $(abspath $(ROOT)/../build)
SYSROOT_ARM64  := $(BUILD_ROOT)/sysroot-arm64
SYSROOT_AMD64  := $(BUILD_ROOT)/sysroot-amd64
HOST_OS        := $(shell uname -s)
TC_BIN         := $(BUILD_ROOT)/Developer/Platforms/EdenOS.platform/Developer/Toolchains/Default.xctoolchain/usr/bin
ifeq ($(HOST_OS),Darwin)
  APPLE_SDK    ?= $(shell xcrun --sdk macosx --show-sdk-path)
  CLANG        := /usr/bin/clang
  ARM64_FLAGS  := -arch arm64 -mmacosx-version-min=11.0
  AMD64_FLAGS  := -arch x86_64 -mmacosx-version-min=11.0
else
  APPLE_SDK    ?= $(BUILD_ROOT)/Developer/Platforms/EdenOS.platform/Developer/SDKs/EdenOS.sdk
  CLANG        := $(TC_BIN)/clang --ld-path=$(TC_BIN)/ld64
  ARM64_FLAGS  := --target=arm64-apple-macos11.0 -F"$(SYSROOT_ARM64)/System/Library/Frameworks" -L"$(SYSROOT_ARM64)/usr/lib"
  AMD64_FLAGS  := --target=x86_64-apple-macos11.0 -F"$(SYSROOT_AMD64)/System/Library/Frameworks" -L"$(SYSROOT_AMD64)/usr/lib"
endif

APP_NAME       := System Settings
APP_BUNDLE     := System Settings.app
OUT_DIR        := $(ROOT)/out/system-settings
WALLPAPERS_DIR := $(ROOT)/Resources/Wallpapers

SRCS := main.m SSTheme.m SSBackend.m SSPaneViews.m SSGridView.m SSAppController.m

COMMON_CFLAGS := -O2 -fobjc-arc -Wall -Wextra -Wno-deprecated-declarations \
                 -I"$(ROOT)/include" \
                 -isysroot "$(APPLE_SDK)"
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
	$(CLANG) $(ARM64_FLAGS) $(COMMON_CFLAGS) $(SRCS) $(FRAMEWORKS) \
		-o "$(OUT_DIR)/arm64/$(APP_BUNDLE)/Contents/MacOS/$(APP_NAME)"
	cp -f Info.plist "$(OUT_DIR)/arm64/$(APP_BUNDLE)/Contents/Info.plist"
	printf 'APPL????' > "$(OUT_DIR)/arm64/$(APP_BUNDLE)/Contents/PkgInfo"

amd64:
	@mkdir -p "$(OUT_DIR)/amd64/$(APP_BUNDLE)/Contents/MacOS" \
	          "$(OUT_DIR)/amd64/$(APP_BUNDLE)/Contents/Resources"
	$(CLANG) $(AMD64_FLAGS) $(COMMON_CFLAGS) $(SRCS) $(FRAMEWORKS) \
		-o "$(OUT_DIR)/amd64/$(APP_BUNDLE)/Contents/MacOS/$(APP_NAME)"
	cp -f Info.plist "$(OUT_DIR)/amd64/$(APP_BUNDLE)/Contents/Info.plist"
	printf 'APPL????' > "$(OUT_DIR)/amd64/$(APP_BUNDLE)/Contents/PkgInfo"

stage-arm64: arm64
	@mkdir -p "$(SYSROOT_ARM64)/System/Applications" \
	          "$(SYSROOT_ARM64)/System/Library/Desktop Pictures"
	rm -rf "$(SYSROOT_ARM64)/System/Applications/$(APP_BUNDLE)"
	cp -R "$(OUT_DIR)/arm64/$(APP_BUNDLE)" "$(SYSROOT_ARM64)/System/Applications/$(APP_BUNDLE)"
	cp -f "$(WALLPAPERS_DIR)"/*.png "$(WALLPAPERS_DIR)"/*.jpg "$(SYSROOT_ARM64)/System/Library/Desktop Pictures/"

stage-amd64: amd64
	@mkdir -p "$(SYSROOT_AMD64)/System/Applications" \
	          "$(SYSROOT_AMD64)/System/Library/Desktop Pictures"
	rm -rf "$(SYSROOT_AMD64)/System/Applications/$(APP_BUNDLE)"
	cp -R "$(OUT_DIR)/amd64/$(APP_BUNDLE)" "$(SYSROOT_AMD64)/System/Applications/$(APP_BUNDLE)"
	cp -f "$(WALLPAPERS_DIR)"/*.png "$(WALLPAPERS_DIR)"/*.jpg "$(SYSROOT_AMD64)/System/Library/Desktop Pictures/"

stage: stage-arm64 stage-amd64

clean:
	rm -rf "$(OUT_DIR)"
