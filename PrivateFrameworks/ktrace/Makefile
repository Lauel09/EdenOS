# SPDX-License-Identifier: MPL-2.0
# PrivateFrameworks/ktrace/Makefile
# Dual-arch (arm64 + amd64) build for ktrace.framework.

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

INSTALL_NAME := /System/Library/PrivateFrameworks/ktrace.framework/Versions/A/ktrace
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
_DEFAULT_SDK := $(BUILD)/Developer/Platforms/EdenOS.platform/Developer/SDKs/EdenOS-amd64.sdk
SDK_DIR      ?= $(if $(EDEN_SDKROOT),$(EDEN_SDKROOT),$(_DEFAULT_SDK))
ARCH_CFLAGS  := -mno-avx -mno-avx2
endif

ifeq ($(TARGET_ARCH),amd64)
ifeq ($(strip $(SDK_DIR)),)
$(error ktrace: amd64 SDK missing (refusing to fall back to arm64))
endif
ifeq ($(wildcard $(SDK_DIR)/usr/include),)
$(error ktrace: amd64 SDK missing or empty at '$(SDK_DIR)' (refusing to fall back to arm64))
endif
endif

OBJ_DIR   := $(BUILD)/obj-ktrace-$(TARGET_ARCH)
OUT_DYLIB := $(OBJ_DIR)/ktrace
FW_DIR    := $(SYSROOT_DIR)/System/Library/PrivateFrameworks/ktrace.framework

CFLAGS := \
	--target=$(TRIPLE) \
	--sysroot=$(SDK_DIR) \
	-mmacos-version-min=10.15 \
	-std=c11 -O2 -fblocks \
	-Wall -Wextra -Wno-nullability-completeness \
	$(ARCH_CFLAGS) \
	-I. -I$(SDK_DIR)/usr/include -I$(ROOT)/Kernel/xnu/libsyscall/wrappers/libproc

LDFLAGS := \
	--target=$(TRIPLE) \
	--sysroot=$(SDK_DIR) \
	-mmacos-version-min=10.15 \
	--ld-path=$(LD) \
	-dynamiclib \
	-install_name $(INSTALL_NAME) \
	-current_version $(CURR_VER) \
	-compatibility_version $(COMPAT_VER) \
	-Wl,-exported_symbols_list,ktrace.exp \
	-L$(SDK_DIR)/usr/lib -L$(SYSROOT_DIR)/usr/lib

.PHONY: build-arch
build-arch: $(OUT_DYLIB)
	@echo "=== [$(TARGET_ARCH)] Staging ktrace.framework -> $(FW_DIR) ==="
	@mkdir -p "$(FW_DIR)/Versions/A/Headers/ktrace" "$(FW_DIR)/Versions/A/Resources"
	@install -m 755 "$(OUT_DYLIB)" "$(FW_DIR)/Versions/A/ktrace"
	@install -m 644 ktrace/session.h "$(FW_DIR)/Versions/A/Headers/ktrace/session.h"
	@install -m 644 Info.plist "$(FW_DIR)/Versions/A/Resources/Info.plist"
	@ln -sfn A "$(FW_DIR)/Versions/Current"
	@ln -sfn Versions/Current/ktrace "$(FW_DIR)/ktrace"
	@ln -sfn Versions/Current/Headers "$(FW_DIR)/Headers"
	@ln -sfn Versions/Current/Resources "$(FW_DIR)/Resources"
	@la=$$(lipo -archs "$(FW_DIR)/Versions/A/ktrace"); \
		[ "$$la" = "$(LIPO_ARCH)" ] || { echo "FAIL: lipo=$$la want=$(LIPO_ARCH)" >&2; exit 1; }
	@id=$$(otool -D "$(FW_DIR)/Versions/A/ktrace" | tail -n +2 | tr -d '[:space:]'); \
		[ "$$id" = "$(INSTALL_NAME)" ] || { echo "FAIL: install_name=$$id want=$(INSTALL_NAME)" >&2; exit 1; }
	@leaks=$$(otool -L "$(FW_DIR)/Versions/A/ktrace" | tail -n +2 | grep -E "/opt/homebrew|/usr/local|/Users/|@rpath" || true); \
		[ -z "$$leaks" ] || { echo "FAIL: host leak: $$leaks" >&2; exit 1; }
	@echo "PASS [$(TARGET_ARCH)] ktrace.framework staged & hygiene verified"

$(OBJ_DIR)/ktrace_session.o: src/ktrace_session.c ktrace/session.h
	@mkdir -p "$(OBJ_DIR)"
	@CCACHE_DIR="$(BUILD)/ccache" MACOSX_DEPLOYMENT_TARGET= $(CC) $(CFLAGS) -c $< -o $@

$(OUT_DYLIB): $(OBJ_DIR)/ktrace_session.o ktrace.exp
	@MACOSX_DEPLOYMENT_TARGET= $(TC)/usr/bin/clang $(LDFLAGS) -o $@ $< -lSystem

clean:
	rm -rf "$(BUILD)/obj-ktrace-arm64" "$(BUILD)/obj-ktrace-amd64"
