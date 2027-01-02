# SPDX-License-Identifier: MPL-2.0
# PrivateFrameworks/NetworkStatistics/Makefile
# Dual-arch (arm64 + amd64) build for NetworkStatistics.framework.

ARCH ?= both

ROOT  := $(abspath $(dir $(lastword $(MAKEFILE_LIST)))/../..)
BUILD ?= $(if $(EDEN_BUILD_DIR),$(EDEN_BUILD_DIR),$(abspath $(ROOT)/../build))
TC    := $(BUILD)/Developer/Platforms/EdenOS.platform/Developer/Toolchains/Default.xctoolchain
ifeq ($(wildcard $(TC)/usr/bin/clang),)
TC    := $(BUILD)/Developer/Platforms/ravynOS.platform/Developer/Toolchains/Default.xctoolchain
endif

CCACHE := $(shell command -v ccache 2>/dev/null)
CC     := $(if $(CCACHE),$(CCACHE) ,)$(TC)/usr/bin/clang
LD     := $(TC)/usr/bin/ld64

INSTALL_NAME := /System/Library/PrivateFrameworks/NetworkStatistics.framework/Versions/A/NetworkStatistics
CURR_VER     := 1.0.0
COMPAT_VER   := 1.0.0

.PHONY: all arm64 amd64 clean

all:
ifeq ($(ARCH),both)
	@$(MAKE) --no-print-directory build-arch TARGET_ARCH=arm64
	@$(MAKE) --no-print-directory build-arch TARGET_ARCH=amd64
else
	@$(MAKE) --no-print-directory build-arch TARGET_ARCH=$(ARCH)
endif

arm64:
	@$(MAKE) --no-print-directory build-arch TARGET_ARCH=arm64

amd64:
	@$(MAKE) --no-print-directory build-arch TARGET_ARCH=amd64

ifeq ($(TARGET_ARCH),arm64)
TRIPLE       := aarch64-apple-darwin19
LIPO_ARCH    := arm64
SYSROOT_DIR  ?= $(BUILD)/sysroot-arm64
_DEFAULT_SDK := $(or $(realpath $(BUILD)/Developer/Platforms/EdenOS.platform/Developer/SDKs/EdenOS-arm64.sdk/usr/include/../..),$(BUILD)/Developer/Platforms/EdenOS.platform/Developer/SDKs/ravynOS-arm64.sdk)
SDK_DIR      ?= $(if $(EDEN_SDKROOT),$(EDEN_SDKROOT),$(_DEFAULT_SDK))
ARCH_CFLAGS  :=
else ifeq ($(TARGET_ARCH),amd64)
TRIPLE       := x86_64-apple-darwin19
LIPO_ARCH    := x86_64
SYSROOT_DIR  ?= $(BUILD)/sysroot-amd64
_DEFAULT_SDK := $(if $(wildcard $(BUILD)/sdk-amd64/usr/include/stdlib.h),$(BUILD)/sdk-amd64,$(if $(wildcard $(ROOT)/out/amd64-sdk/usr/lib/libSystem.B.dylib),$(ROOT)/out/amd64-sdk,$(BUILD)/Developer/Platforms/EdenOS.platform/Developer/SDKs/EdenOS.sdk))
SDK_DIR      ?= $(if $(EDEN_SDKROOT),$(EDEN_SDKROOT),$(_DEFAULT_SDK))
ARCH_CFLAGS  := -mno-avx -mno-avx2
endif

OBJ_DIR   := $(BUILD)/obj-networkstatistics-$(TARGET_ARCH)
OUT_DYLIB := $(OBJ_DIR)/NetworkStatistics
FW_DIR    := $(SYSROOT_DIR)/System/Library/PrivateFrameworks/NetworkStatistics.framework

CFLAGS := \
	--target=$(TRIPLE) \
	--sysroot=$(SDK_DIR) \
	-mmacos-version-min=10.15 \
	-std=c11 -O2 -fblocks \
	-Wall -Wextra -Wno-nullability-completeness \
	$(ARCH_CFLAGS) \
	-I. -I$(SDK_DIR)/usr/include \
	-I$(SDK_DIR)/System/Library/Frameworks/System.framework/Versions/B/PrivateHeaders \
	-I$(ROOT)/Kernel/xnu/libsyscall/wrappers/libproc

LDFLAGS := \
	--target=$(TRIPLE) \
	--sysroot=$(SDK_DIR) \
	-mmacos-version-min=10.15 \
	--ld-path=$(LD) \
	-dynamiclib \
	-install_name $(INSTALL_NAME) \
	-current_version $(CURR_VER) \
	-compatibility_version $(COMPAT_VER) \
	-Wl,-exported_symbols_list,NetworkStatistics.exp \
	-L$(SDK_DIR)/usr/lib -L$(SYSROOT_DIR)/usr/lib \
	-F$(SDK_DIR)/System/Library/Frameworks \
	-F$(SYSROOT_DIR)/System/Library/Frameworks

.PHONY: build-arch
build-arch: $(OUT_DYLIB)
	@echo "=== [$(TARGET_ARCH)] Staging NetworkStatistics.framework -> $(FW_DIR) ==="
	@mkdir -p "$(FW_DIR)/Versions/A/Headers" "$(FW_DIR)/Versions/A/Resources"
	@install -m 755 "$(OUT_DYLIB)" "$(FW_DIR)/Versions/A/NetworkStatistics"
	@install -m 644 NetworkStatistics.h "$(FW_DIR)/Versions/A/Headers/NetworkStatistics.h"
	@install -m 644 Info.plist "$(FW_DIR)/Versions/A/Resources/Info.plist"
	@ln -sfn A "$(FW_DIR)/Versions/Current"
	@ln -sfn Versions/Current/NetworkStatistics "$(FW_DIR)/NetworkStatistics"
	@ln -sfn Versions/Current/Headers "$(FW_DIR)/Headers"
	@ln -sfn Versions/Current/Resources "$(FW_DIR)/Resources"
	@la=$$(lipo -archs "$(FW_DIR)/Versions/A/NetworkStatistics"); \
		[ "$$la" = "$(LIPO_ARCH)" ] || { echo "FAIL: lipo=$$la want=$(LIPO_ARCH)" >&2; exit 1; }
	@id=$$(otool -D "$(FW_DIR)/Versions/A/NetworkStatistics" | tail -n +2 | tr -d '[:space:]'); \
		[ "$$id" = "$(INSTALL_NAME)" ] || { echo "FAIL: install_name=$$id want=$(INSTALL_NAME)" >&2; exit 1; }
	@leaks=$$(otool -L "$(FW_DIR)/Versions/A/NetworkStatistics" | tail -n +2 | grep -E "(opt/homebrew|usr/local|Users)/|@rpath" || true); \
		[ -z "$$leaks" ] || { echo "FAIL: host leak: $$leaks" >&2; exit 1; }
	@echo "PASS [$(TARGET_ARCH)] NetworkStatistics.framework staged & hygiene verified"

$(OBJ_DIR)/NetworkStatistics.o: NetworkStatistics.c NetworkStatistics.h
	@mkdir -p "$(OBJ_DIR)"
	@CCACHE_DIR="$(BUILD)/ccache" MACOSX_DEPLOYMENT_TARGET= $(CC) $(CFLAGS) -c $< -o $@

$(OUT_DYLIB): $(OBJ_DIR)/NetworkStatistics.o NetworkStatistics.exp
	@MACOSX_DEPLOYMENT_TARGET= $(TC)/usr/bin/clang $(LDFLAGS) -o $@ $< -framework CoreFoundation -lSystem

clean:
	rm -rf "$(BUILD)/obj-networkstatistics-arm64" "$(BUILD)/obj-networkstatistics-amd64"
