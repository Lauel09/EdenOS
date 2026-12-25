# SPDX-License-Identifier: MPL-2.0
# CoreServices/ReportCrash/Makefile
# Dual-arch (arm64 + amd64) build for macOS-grade .ips JSON v2 ReportCrash daemon.

ROOT := $(abspath $(dir $(lastword $(MAKEFILE_LIST)))/../..)
BUILD ?= $(if $(EDEN_BUILD_DIR),$(EDEN_BUILD_DIR),$(abspath $(ROOT)/../build))
ARCH ?= arm64
ARCH_TAG := $(if $(filter x86_64,$(ARCH)),amd64,$(ARCH))

TC := $(BUILD)/Developer/Platforms/EdenOS.platform/Developer/Toolchains/Default.xctoolchain
ifeq ($(wildcard $(TC)/usr/bin/clang),)
TC := $(BUILD)/Developer/Platforms/ravynOS.platform/Developer/Toolchains/Default.xctoolchain
endif

SYSROOT_DIR ?= $(if $(EDEN_SYSROOT),$(EDEN_SYSROOT),$(BUILD)/sysroot-$(ARCH_TAG))
OBJ_DIR := $(BUILD)/obj/ReportCrash-$(ARCH_TAG)

ifeq ($(ARCH_TAG),arm64)
TARGET_TRIPLE := aarch64-apple-darwin19
_DEFAULT_SDK  := $(BUILD)/Developer/Platforms/EdenOS.platform/Developer/SDKs/ravynOS-arm64.sdk
SDK_DIR       ?= $(if $(EDEN_SDKROOT),$(EDEN_SDKROOT),$(_DEFAULT_SDK))
ARCH_FLAGS    :=
else ifeq ($(ARCH_TAG),amd64)
TARGET_TRIPLE := x86_64-apple-darwin19
_DEFAULT_SDK  := $(if $(wildcard $(ROOT)/out/amd64-sdk/usr/lib/libSystem.B.dylib),$(ROOT)/out/amd64-sdk,$(BUILD)/Developer/Platforms/EdenOS.platform/Developer/SDKs/EdenOS.sdk)
SDK_DIR       ?= $(if $(EDEN_SDKROOT),$(EDEN_SDKROOT),$(_DEFAULT_SDK))
ARCH_FLAGS    := -mno-avx -mno-avx2 -mno-fma
else
$(error Unsupported ARCH=$(ARCH); use arm64 or amd64)
endif

CCACHE := $(shell command -v ccache 2>/dev/null)
CLANG := $(if $(CCACHE),$(CCACHE) ,)$(TC)/usr/bin/clang
LD_PATH := $(TC)/usr/bin/ld64
DESTDIR ?= $(SYSROOT_DIR)
OUT_BIN := $(OBJ_DIR)/ReportCrash

CFLAGS := --target=$(TARGET_TRIPLE) --sysroot=$(SDK_DIR) -mmacos-version-min=10.15 \
          $(ARCH_FLAGS) -std=c11 -O2 -Wall -Wextra -Wno-nullability-completeness \
          -I$(ROOT)/PrivateFrameworks/CoreSymbolication \
          -I$(SDK_DIR)/usr/include

LDFLAGS := --ld-path=$(LD_PATH) \
           -F$(SYSROOT_DIR)/System/Library/PrivateFrameworks \
           -F$(SYSROOT_DIR)/System/Library/Frameworks \
           -L$(SYSROOT_DIR)/usr/lib -L$(SYSROOT_DIR)/usr/lib/system -L$(SDK_DIR)/usr/lib

LDLIBS := -framework CoreSymbolication -framework CoreFoundation -lSystem

.PHONY: all install clean

all: $(OUT_BIN)

$(OBJ_DIR):
	mkdir -p "$(OBJ_DIR)"

$(OUT_BIN): ReportCrash.c ReportCrashMach.h | $(OBJ_DIR)
	MACOSX_DEPLOYMENT_TARGET= $(CLANG) $(CFLAGS) -o "$@" ReportCrash.c $(LDFLAGS) $(LDLIBS)

install: $(OUT_BIN)
	install -d "$(DESTDIR)/System/Library/CoreServices"
	install -d "$(DESTDIR)/System/Library/LaunchDaemons"
	install -d "$(DESTDIR)/Library/Logs/DiagnosticReports"
	install -m 0755 "$(OUT_BIN)" "$(DESTDIR)/System/Library/CoreServices/ReportCrash"
	install -m 0644 com.apple.ReportCrash.plist "$(DESTDIR)/System/Library/LaunchDaemons/com.apple.ReportCrash.plist"

clean:
	rm -rf "$(OBJ_DIR)" ReportCrash ReportCrash.arm64 ReportCrash.amd64
