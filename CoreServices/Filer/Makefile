# SPDX-License-Identifier: GPL-3.0-only
# Additional permission: LICENSES/EdenOS-app-exception.txt
# Dual-arch (arm64 + amd64) clean-clone build & staging Makefile for Atlas.app
# (with Filer.app / Finder.app compatibility symlinks)

ROOT        := $(abspath ../..)
BUILD_ROOT  ?= $(abspath $(ROOT)/../build)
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

APP_NAME    := Atlas
APP_BUNDLE  := Atlas.app
OUT_DIR     ?= $(ROOT)/out/filer

SRCS := FLFileModel.m FLFileOps.m FLSidebarView.m FLInspectorPanel.m FLBrowserController.m FilerMain.m

COMMON_CFLAGS := -O2 -fobjc-arc -Wall -Wextra -Wno-deprecated-declarations -Wno-nullability-completeness \
                 -I"$(ROOT)/include" -isysroot "$(APPLE_SDK)"
AMD64_CFLAGS  := -march=penryn -mno-avx -mno-avx2 -mno-fma
FRAMEWORKS    := -framework Cocoa -framework CoreFoundation -framework CoreServices \
                 -framework CoreGraphics -framework QuartzCore

ARCH        ?= arm64
ifeq ($(ARCH),amd64)
CLANG_ARCH  := x86_64
ARCH_CFLAGS := $(AMD64_CFLAGS)
else ifeq ($(ARCH),x86_64)
CLANG_ARCH  := x86_64
ARCH_CFLAGS := $(AMD64_CFLAGS)
else
CLANG_ARCH  := $(ARCH)
ARCH_CFLAGS :=
endif

SYSROOT_ARCH := $(if $(filter x86_64,$(ARCH)),amd64,$(ARCH))
SYSROOT_DIR  ?= $(BUILD_ROOT)/sysroot-$(SYSROOT_ARCH)
ifeq ($(HOST_OS),Darwin)
  TARGET_FLAGS := -arch $(CLANG_ARCH) -mmacosx-version-min=11.0
else
  TARGET_FLAGS := --target=$(CLANG_ARCH)-apple-macos11.0 -F"$(SYSROOT_DIR)/System/Library/Frameworks" -L"$(SYSROOT_DIR)/usr/lib"
endif
APP_OUT      := $(OUT_DIR)/$(SYSROOT_ARCH)/$(APP_BUNDLE)
STAGE_DIR    := $(SYSROOT_DIR)/System/Library/CoreServices

.PHONY: all arm64 amd64 build-arch stage-arch stage-arm64 stage-amd64 stage clean

all: arm64 amd64

build-arch:
	@mkdir -p "$(APP_OUT)/Contents/MacOS" \
	          "$(APP_OUT)/Contents/Resources"
	$(CLANG) $(TARGET_FLAGS) $(COMMON_CFLAGS) $(ARCH_CFLAGS) $(SRCS) $(FRAMEWORKS) \
		-o "$(APP_OUT)/Contents/MacOS/$(APP_NAME)"
	ln -sf "$(APP_NAME)" "$(APP_OUT)/Contents/MacOS/Filer"
	cp -f Info.plist "$(APP_OUT)/Contents/Info.plist"
	printf 'APPLMACS' > "$(APP_OUT)/Contents/PkgInfo"
	@if [ -f filer.png ]; then cp -f filer.png "$(APP_OUT)/Contents/Resources/filer.png"; fi

arm64:
	@$(MAKE) --no-print-directory build-arch ARCH=arm64

amd64:
	@$(MAKE) --no-print-directory build-arch ARCH=amd64

stage-arch: build-arch
	@mkdir -p "$(STAGE_DIR)"
	rm -rf "$(STAGE_DIR)/$(APP_BUNDLE).staging"
	cp -R "$(APP_OUT)" "$(STAGE_DIR)/$(APP_BUNDLE).staging"
	rm -rf "$(STAGE_DIR)/$(APP_BUNDLE)" \
	       "$(STAGE_DIR)/Filer.app" \
	       "$(STAGE_DIR)/Finder.app"
	mv "$(STAGE_DIR)/$(APP_BUNDLE).staging" \
	   "$(STAGE_DIR)/$(APP_BUNDLE)"
	ln -s "$(APP_BUNDLE)" "$(STAGE_DIR)/Filer.app"
	ln -s "$(APP_BUNDLE)" "$(STAGE_DIR)/Finder.app"

stage-arm64:
	@$(MAKE) --no-print-directory stage-arch ARCH=arm64

stage-amd64:
	@$(MAKE) --no-print-directory stage-arch ARCH=amd64

stage: stage-arm64 stage-amd64

clean:
	rm -rf "$(OUT_DIR)"
