# SPDX-License-Identifier: MPL-2.0
# CoreServices/ReportCrash/Makefile
# Dual-arch (arm64 + amd64) build for macOS-grade .ips JSON v2 ReportCrash daemon.

ROOT := $(abspath $(dir $(lastword $(MAKEFILE_LIST)))/../..)
BUILD ?= $(abspath $(ROOT)/../build)
ARCH ?= arm64

TC := $(BUILD)/Developer/Platforms/EdenOS.platform/Developer/Toolchains/Default.xctoolchain
ifeq ($(wildcard $(TC)/usr/bin/clang),)
TC := $(BUILD)/Developer/Platforms/ravynOS.platform/Developer/Toolchains/Default.xctoolchain
endif

ifeq ($(ARCH),arm64)
TARGET_TRIPLE := aarch64-apple-darwin19
SYSROOT_DIR   ?= $(BUILD)/sysroot-arm64
_DEFAULT_SDK  := $(or $(realpath $(BUILD)/Developer/Platforms/EdenOS.platform/Developer/SDKs/EdenOS-arm64.sdk/usr/include/../..),$(BUILD)/Developer/Platforms/EdenOS.platform/Developer/SDKs/ravynOS-arm64.sdk)
SDK_DIR       ?= $(if $(EDEN_SDKROOT),$(EDEN_SDKROOT),$(_DEFAULT_SDK))
ARCH_FLAGS    :=
else ifeq ($(ARCH),amd64)
TARGET_TRIPLE := x86_64-apple-darwin19
SYSROOT_DIR   ?= $(BUILD)/sysroot-amd64
_DEFAULT_SDK  := $(BUILD)/Developer/Platforms/EdenOS.platform/Developer/SDKs/EdenOS-amd64.sdk
SDK_DIR       ?= $(if $(EDEN_SDKROOT),$(EDEN_SDKROOT),$(_DEFAULT_SDK))
ifeq ($(strip $(SDK_DIR)),)
$(error ReportCrash: amd64 SDK missing (refusing to fall back to arm64))
endif
ifeq ($(wildcard $(SDK_DIR)/usr/include),)
$(error ReportCrash: amd64 SDK missing or empty at '$(SDK_DIR)' (refusing to fall back to arm64))
endif
ifeq ($(shell test -L "$(SDK_DIR)" && echo yes),yes)
$(error ReportCrash: amd64 SDK must not be a symlink: '$(SDK_DIR)')
endif
ARCH_FLAGS    := -mno-avx -mno-avx2 -mno-fma
else
$(error Unsupported ARCH=$(ARCH); use arm64 or amd64)
endif

CCACHE := $(shell command -v ccache 2>/dev/null)
CLANG := $(if $(CCACHE),$(CCACHE) ,)$(TC)/usr/bin/clang
LD_PATH := $(TC)/usr/bin/ld64
DESTDIR ?= $(SYSROOT_DIR)
OUT_BIN := ReportCrash.$(ARCH)

CFLAGS := --target=$(TARGET_TRIPLE) --sysroot=$(SDK_DIR) -mmacos-version-min=10.15 \
          $(ARCH_FLAGS) -std=c11 -O2 -Wall -Wextra -Wno-nullability-completeness \
          -I$(ROOT)/PrivateFrameworks/CoreSymbolication \
          -I$(SDK_DIR)/usr/include

LDFLAGS := --ld-path=$(LD_PATH) \
           -F$(SYSROOT_DIR)/System/Library/PrivateFrameworks \
           -F$(SYSROOT_DIR)/System/Library/Frameworks \
           -L$(SDK_DIR)/usr/lib -L$(SYSROOT_DIR)/usr/lib

LDLIBS := -framework CoreSymbolication -framework CoreFoundation -lSystem

.PHONY: all install clean

all: $(OUT_BIN)

$(OUT_BIN): ReportCrash.c ReportCrashMach.h ReportCrashFile.h
	MACOSX_DEPLOYMENT_TARGET= $(CLANG) $(CFLAGS) -o $@ ReportCrash.c $(LDFLAGS) $(LDLIBS)

install: $(OUT_BIN)
	install -d "$(DESTDIR)/System/Library/CoreServices"
	install -d "$(DESTDIR)/System/Library/LaunchDaemons"
	install -d "$(DESTDIR)/Library/Logs/DiagnosticReports"
	install -m 0755 $(OUT_BIN) "$(DESTDIR)/System/Library/CoreServices/ReportCrash"
	install -m 0644 com.apple.ReportCrash.plist "$(DESTDIR)/System/Library/LaunchDaemons/com.apple.ReportCrash.plist"

clean:
	rm -f ReportCrash ReportCrash.arm64 ReportCrash.amd64
