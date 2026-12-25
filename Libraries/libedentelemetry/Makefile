# SPDX-License-Identifier: MPL-2.0
# Libraries/libedentelemetry/Makefile
# Dual-arch (arm64 + amd64) build for /usr/lib/libedentelemetry.dylib.

ARCH ?= both

ROOT  := $(abspath $(dir $(lastword $(MAKEFILE_LIST)))/../..)
BUILD := $(if $(EDEN_BUILD_DIR),$(EDEN_BUILD_DIR),$(abspath $(ROOT)/../build))
TC    := $(BUILD)/Developer/Platforms/EdenOS.platform/Developer/Toolchains/Default.xctoolchain
ifeq ($(wildcard $(TC)/usr/bin/clang),)
TC    := $(BUILD)/Developer/Platforms/ravynOS.platform/Developer/Toolchains/Default.xctoolchain
endif

CCACHE := $(shell command -v ccache 2>/dev/null)
CC     := $(if $(CCACHE),$(CCACHE) ,)$(TC)/usr/bin/clang
LD     := $(TC)/usr/bin/ld64

INSTALL_NAME := /usr/lib/libedentelemetry.dylib
CURR_VER     := 1.0.0
COMPAT_VER   := 1.0.0

.PHONY: all arm64 amd64 clean

all:
ifeq ($(ARCH),both)
	@$(MAKE) --no-print-directory build-arch TARGET_ARCH=arm64
	@$(MAKE) --no-print-directory build-arch TARGET_ARCH=amd64
else
	@$(MAKE) --no-print-directory build-arch TARGET_ARCH=$(if $(filter x86_64,$(ARCH)),amd64,$(ARCH))
endif

arm64:
	@$(MAKE) --no-print-directory build-arch TARGET_ARCH=arm64

amd64:
	@$(MAKE) --no-print-directory build-arch TARGET_ARCH=amd64

ifeq ($(TARGET_ARCH),arm64)
ARCH_TAG     := arm64
else ifneq ($(filter $(TARGET_ARCH),amd64 x86_64),)
ARCH_TAG     := amd64
else ifneq ($(TARGET_ARCH),)
$(error Unsupported TARGET_ARCH=$(TARGET_ARCH); use arm64, amd64, or x86_64)
endif

SYSROOT_DIR  ?= $(if $(EDEN_SYSROOT),$(EDEN_SYSROOT),$(BUILD)/sysroot-$(ARCH_TAG))
SDK_ARM64    := $(BUILD)/Developer/Platforms/EdenOS.platform/Developer/SDKs/ravynOS-arm64.sdk

ifeq ($(ARCH_TAG),arm64)
TRIPLE       := aarch64-apple-darwin19
LIPO_ARCH    := arm64
SDK_DIR      := $(if $(EDEN_SDKROOT),$(EDEN_SDKROOT),$(SDK_ARM64))
ARCH_CFLAGS  :=
else ifeq ($(ARCH_TAG),amd64)
TRIPLE       := x86_64-apple-darwin19
LIPO_ARCH    := x86_64
_DEF_SDK_AMD64 := $(if $(wildcard $(ROOT)/out/amd64-sdk/usr/lib/libSystem.B.dylib),$(ROOT)/out/amd64-sdk,$(SYSROOT_DIR))
SDK_DIR      := $(if $(EDEN_SDKROOT),$(EDEN_SDKROOT),$(_DEF_SDK_AMD64))
ARCH_CFLAGS  := -march=penryn -mno-avx -mno-avx2 -mno-fma \
	$(if $(wildcard $(SDK_DIR)/usr/include/unistd.h),,-isystem $(SDK_ARM64)/usr/include) \
	$(if $(wildcard $(SDK_DIR)/System/Library/Frameworks/IOKit.framework/Headers/IOKitLib.h),,-iframework $(SDK_ARM64)/System/Library/Frameworks)
endif

OBJ_DIR   := $(BUILD)/obj-libedentelemetry-$(ARCH_TAG)
OUT_DYLIB := $(OBJ_DIR)/libedentelemetry.dylib

CFLAGS := \
	--target=$(TRIPLE) \
	--sysroot=$(SDK_DIR) \
	-mmacos-version-min=10.15 \
	-std=c11 -O2 \
	-Wall -Wextra -Wno-nullability-completeness \
	$(ARCH_CFLAGS) \
	-Iinclude -I$(SDK_DIR)/usr/include -I$(ROOT)/Kernel/xnu/libsyscall/wrappers/libproc

LDFLAGS := \
	--target=$(TRIPLE) \
	--sysroot=$(SDK_DIR) \
	-mmacos-version-min=10.15 \
	--ld-path=$(LD) \
	-dynamiclib \
	-install_name $(INSTALL_NAME) \
	-current_version $(CURR_VER) \
	-compatibility_version $(COMPAT_VER) \
	-Wl,-exported_symbols_list,libedentelemetry.exp \
	-F$(SYSROOT_DIR)/System/Library/Frameworks \
	-L$(SYSROOT_DIR)/usr/lib -L$(SDK_DIR)/usr/lib

.PHONY: build-arch
build-arch: $(OUT_DYLIB)
	@echo "=== [$(ARCH_TAG)] Staging libedentelemetry.dylib -> $(SYSROOT_DIR)/usr/lib ==="
	@mkdir -p "$(SYSROOT_DIR)/usr/lib" "$(SYSROOT_DIR)/usr/include/edentelemetry"
	@install -m 755 "$(OUT_DYLIB)" "$(SYSROOT_DIR)/usr/lib/libedentelemetry.dylib"
	@install -m 644 include/edentelemetry/edentelemetry.h "$(SYSROOT_DIR)/usr/include/edentelemetry/edentelemetry.h"
	@if [ -z "$(EDEN_SYSROOT)" ]; then \
		mkdir -p "$(SDK_DIR)/usr/include/edentelemetry"; \
		install -m 644 include/edentelemetry/edentelemetry.h "$(SDK_DIR)/usr/include/edentelemetry/edentelemetry.h"; \
	fi
	@la=$$(lipo -archs "$(SYSROOT_DIR)/usr/lib/libedentelemetry.dylib"); \
		[ "$$la" = "$(LIPO_ARCH)" ] || { echo "FAIL: lipo=$$la want=$(LIPO_ARCH)" >&2; exit 1; }
	@id=$$(otool -D "$(SYSROOT_DIR)/usr/lib/libedentelemetry.dylib" | tail -n +2 | tr -d '[:space:]'); \
		[ "$$id" = "$(INSTALL_NAME)" ] || { echo "FAIL: install_name=$$id want=$(INSTALL_NAME)" >&2; exit 1; }
	@leaks=$$(otool -L "$(SYSROOT_DIR)/usr/lib/libedentelemetry.dylib" | tail -n +2 | grep -E "/opt/homebrew|/usr/local|/Users/|@rpath" || true); \
		[ -z "$$leaks" ] || { echo "FAIL: host leak: $$leaks" >&2; exit 1; }
	@echo "PASS [$(TARGET_ARCH)] libedentelemetry.dylib staged & hygiene verified"

$(OBJ_DIR)/edentelemetry.o: src/edentelemetry.c include/edentelemetry/edentelemetry.h
	@mkdir -p "$(OBJ_DIR)"
	@CCACHE_DIR="$(BUILD)/ccache" MACOSX_DEPLOYMENT_TARGET= $(CC) $(CFLAGS) -c $< -o $@

$(OUT_DYLIB): $(OBJ_DIR)/edentelemetry.o libedentelemetry.exp
	@MACOSX_DEPLOYMENT_TARGET= $(TC)/usr/bin/clang $(LDFLAGS) -o $@ $< \
		-framework IOKit -framework CoreFoundation -lSystem

clean:
	rm -rf "$(BUILD)/obj-libedentelemetry-arm64" "$(BUILD)/obj-libedentelemetry-amd64"
