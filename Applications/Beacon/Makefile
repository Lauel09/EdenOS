# SPDX-License-Identifier: MPL-2.0
# Dual-arch (arm64 + amd64) clean-clone build & staging Makefile for Beacon.app

ROOT        := $(abspath ../..)
BUILD_ROOT  := $(abspath $(ROOT)/../build)
APPLE_SDK   := $(shell xcrun --sdk macosx --show-sdk-path)
CCACHE      := $(shell command -v ccache 2>/dev/null || true)
CLANG       := $(if $(CCACHE),$(CCACHE) ,)/usr/bin/clang

APP_NAME    := Beacon
APP_BUNDLE  := Beacon.app
OUT_DIR     := $(ROOT)/out/beacon
ICONS_DIR   := $(ROOT)/Resources/HarmonyIcons

SRCS        := BCSearchEngine.m BCAppController.m

COMMON_CFLAGS := -O2 -fobjc-arc -Wall -Wextra -Werror -Wno-deprecated-declarations \
                 -I"$(ROOT)/include" \
                 -mmacosx-version-min=11.0 -isysroot "$(APPLE_SDK)"
AMD64_CFLAGS  := -march=penryn -mno-avx -mno-avx2 -mno-fma
FRAMEWORKS    := -framework Cocoa -framework CoreFoundation -framework CoreGraphics

ARCH        ?= arm64
ifeq ($(ARCH),amd64)
CLANG_ARCH  := x86_64
ARCH_CFLAGS := $(AMD64_CFLAGS)
else
CLANG_ARCH  := $(ARCH)
ARCH_CFLAGS :=
endif

APP_OUT     := $(OUT_DIR)/$(ARCH)/$(APP_BUNDLE)
STAGE_DIR   := $(BUILD_ROOT)/sysroot-$(ARCH)/System/Applications

.PHONY: all arm64 amd64 build-arch stage-arch stage-arm64 stage-amd64 stage clean

all: arm64 amd64

build-arch:
	@mkdir -p "$(APP_OUT)/Contents/MacOS" \
	          "$(APP_OUT)/Contents/Resources"
	$(CLANG) -arch $(CLANG_ARCH) $(COMMON_CFLAGS) $(ARCH_CFLAGS) $(SRCS) $(FRAMEWORKS) \
		-o "$(APP_OUT)/Contents/MacOS/$(APP_NAME)"
	cp -f Info.plist "$(APP_OUT)/Contents/Info.plist"
	printf 'APPL????' > "$(APP_OUT)/Contents/PkgInfo"
	cp -f "$(ICONS_DIR)/modern/beacon.svg" "$(APP_OUT)/Contents/Resources/beacon.svg"
	cp -f "$(ICONS_DIR)/modern/beacon.svg" "$(APP_OUT)/Contents/Resources/beacon-modern.svg"
	cp -f "$(ICONS_DIR)/classic/beacon.svg" "$(APP_OUT)/Contents/Resources/beacon-classic.svg"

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
