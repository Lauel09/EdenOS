# SPDX-License-Identifier: MPL-2.0
# PrivateFrameworks/ktrace/Makefile
# Dual-arch (arm64 + amd64) build for ktrace.framework.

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

INSTALL_NAME := /System/Library/PrivateFrameworks/ktrace.framework/Versions/A/ktrace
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
ARCH_CFLAGS  := -march=penryn -mno-avx -mno-avx2 -mno-fma $(if $(wildcard $(SDK_DIR)/usr/include/unistd.h),,-isystem $(SDK_ARM64)/usr/include)
endif

OBJ_DIR   := $(BUILD)/obj-ktrace-$(ARCH_TAG)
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
	-L$(SYSROOT_DIR)/usr/lib -L$(SDK_DIR)/usr/lib

.PHONY: build-arch
build-arch: $(OUT_DYLIB)
	@echo "=== [$(ARCH_TAG)] Staging ktrace.framework -> $(FW_DIR) ==="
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
