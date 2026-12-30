# SPDX-License-Identifier: MPL-2.0
# Contributor name: Siddharth Upadhyay
# Contributor email: siddharthu333@gmail.com
# Year: 2026
#
# Dual-arch (arm64 + amd64) Swift build & staging Makefile for Console.app

ROOT        := $(abspath ../..)
BUILD_ROOT  := $(abspath $(ROOT)/../build)
HOST_OS     := $(shell uname -s)
APPLE_SDK   ?= $(shell xcrun --sdk macosx --show-sdk-path 2>/dev/null)
SWIFTC      ?= $(shell xcrun --find swiftc 2>/dev/null || command -v swiftc)

APP_NAME    := Console
APP_BUNDLE  := Console.app
OUT_DIR     := $(ROOT)/out/console
SRCS        := $(wildcard Sources/Console/*.swift)

ARCH        ?= arm64
ifeq ($(ARCH),amd64)
SWIFT_ARCH  := x86_64
AMD64_FLAGS := -Xcc -march=penryn -Xcc -mno-avx -Xcc -mno-avx2 -Xcc -mno-fma -Xllvm -mattr=-avx,-avx2,-fma
else
SWIFT_ARCH  := $(ARCH)
AMD64_FLAGS :=
endif

SYSROOT_DIR := $(BUILD_ROOT)/sysroot-$(ARCH)
APP_OUT     := $(OUT_DIR)/$(ARCH)/$(APP_BUNDLE)
STAGE_DIR   := $(SYSROOT_DIR)/System/Applications/Utilities

.PHONY: all arm64 amd64 build-arch stage-arch stage-arm64 stage-amd64 stage clean

all: arm64 amd64

build-arch:
	@mkdir -p "$(APP_OUT)/Contents/MacOS" \
	          "$(APP_OUT)/Contents/Resources/Icons"
	$(SWIFTC) -O \
		-module-name Console \
		-target $(SWIFT_ARCH)-apple-macos14.0 \
		-sdk "$(APPLE_SDK)" \
		$(AMD64_FLAGS) \
		$(SRCS) \
		-framework AppKit -framework Foundation -framework CoreGraphics \
		-o "$(APP_OUT)/Contents/MacOS/$(APP_NAME)"
	cp -f Resources/Info.plist "$(APP_OUT)/Contents/Info.plist"
	printf 'APPL????' > "$(APP_OUT)/Contents/PkgInfo"
	cp -f Resources/Icons/*.pdf "$(APP_OUT)/Contents/Resources/Icons/"
	cp -f Resources/AppIcon.icns "$(APP_OUT)/Contents/Resources/AppIcon.icns"
	codesign --force --deep --sign - "$(APP_OUT)" >/dev/null 2>&1 || true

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
