# SPDX-License-Identifier: MPL-2.0
# Contributor name: Siddharth Upadhyay
# Contributor email: siddharthu333@gmail.com
# Year: 2026
#
# Dual-arch (arm64 + amd64) build & staging Makefile for System Information.app

ROOT        := $(abspath ../..)
BUILD_ROOT  := $(abspath $(ROOT)/../build)
HOST_OS     := $(shell uname -s)
TC_BIN      := $(BUILD_ROOT)/Developer/Platforms/EdenOS.platform/Developer/Toolchains/Default.xctoolchain/usr/bin
CCACHE      := $(shell command -v ccache 2>/dev/null || true)
ifeq ($(HOST_OS),Darwin)
  APPLE_SDK   ?= $(shell xcrun --sdk macosx --show-sdk-path)
  CLANG       := $(if $(CCACHE),$(CCACHE) ,)/usr/bin/clang
else
  APPLE_SDK   ?= $(BUILD_ROOT)/Developer/Platforms/EdenOS.platform/Developer/SDKs/EdenOS.sdk
  CLANG       := $(if $(CCACHE),$(CCACHE) ,)$(TC_BIN)/clang --ld-path=$(TC_BIN)/ld64
endif

APP_NAME    := System Information
APP_BUNDLE  := System Information.app
OUT_DIR     := $(ROOT)/out/system-information
ICONS_DIR   := $(ROOT)/Resources/HarmonyIcons

SRCS        := main.m \
               SIAppDelegate.m \
               SIHardwareModel.m \
               SIIconFactory.m \
               SIMainWindowController.m

COMMON_CFLAGS := -O2 -fobjc-arc -Wall -Wextra -Werror -Wno-deprecated-declarations \
                 -I"$(ROOT)/include" \
                 -isysroot "$(APPLE_SDK)"
AMD64_CFLAGS  := -march=penryn -mno-avx -mno-avx2 -mno-fma
FRAMEWORKS    := -framework Cocoa -framework CoreAudio -framework CoreFoundation -framework CoreGraphics -framework CoreWLAN -framework IOKit -framework SystemConfiguration

ARCH        ?= arm64
ifeq ($(ARCH),amd64)
CLANG_ARCH  := x86_64
ARCH_CFLAGS := $(AMD64_CFLAGS)
else
CLANG_ARCH  := $(ARCH)
ARCH_CFLAGS :=
endif

SYSROOT_DIR := $(BUILD_ROOT)/sysroot-$(ARCH)
ifeq ($(HOST_OS),Darwin)
  TARGET_FLAGS := -arch $(CLANG_ARCH) -mmacosx-version-min=11.0
else
  TARGET_FLAGS := --target=$(CLANG_ARCH)-apple-macos11.0 -F"$(SYSROOT_DIR)/System/Library/Frameworks" -L"$(SYSROOT_DIR)/usr/lib"
endif

APP_OUT     := $(OUT_DIR)/$(ARCH)/$(APP_BUNDLE)
STAGE_DIR   := $(SYSROOT_DIR)/System/Applications/Utilities

.PHONY: all arm64 amd64 build-arch stage-arch stage-arm64 stage-amd64 stage clean

all: arm64 amd64

build-arch:
	@mkdir -p "$(APP_OUT)/Contents/MacOS" \
	          "$(APP_OUT)/Contents/Resources"
	$(CLANG) $(TARGET_FLAGS) $(COMMON_CFLAGS) $(ARCH_CFLAGS) $(SRCS) $(FRAMEWORKS) \
		-o "$(APP_OUT)/Contents/MacOS/$(APP_NAME)"
	cp -f Info.plist "$(APP_OUT)/Contents/Info.plist"
	printf 'APPL????' > "$(APP_OUT)/Contents/PkgInfo"
	cp -f "$(ICONS_DIR)/modern/system-information.svg" "$(APP_OUT)/Contents/Resources/system-information.svg"
	cp -f "$(ICONS_DIR)/modern/system-information.svg" "$(APP_OUT)/Contents/Resources/system-information-modern.svg"
	cp -f "$(ICONS_DIR)/classic/system-information.svg" "$(APP_OUT)/Contents/Resources/system-information-classic.svg"

arm64:
	@$(MAKE) --no-print-directory build-arch ARCH=arm64

amd64:
	@$(MAKE) --no-print-directory build-arch ARCH=amd64

stage-arch: build-arch
	@mkdir -p "$(STAGE_DIR)"
	rm -rf "$(STAGE_DIR)/$(APP_BUNDLE)"
	cp -R "$(APP_OUT)" "$(STAGE_DIR)/$(APP_BUNDLE)"

stage-arm64:
	@$(MAKE) --no-print-directory stage-arch ARCH=arm64

stage-amd64:
	@$(MAKE) --no-print-directory stage-arch ARCH=amd64

stage: stage-arm64 stage-amd64

clean:
	rm -rf "$(OUT_DIR)"
