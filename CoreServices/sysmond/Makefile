# SPDX-License-Identifier: MPL-2.0
# Contributor name: Siddharth Upadhyay
# Contributor email: siddharthu333@gmail.com
# Year: 2026
# Dual-arch (arm64 + amd64) build & staging Makefile for /usr/libexec/eden-sysmond

ROOT        := $(abspath ../..)
BUILD_ROOT  := $(abspath $(ROOT)/../build)
HOST_OS     := $(shell uname -s)
TC_BIN      := $(BUILD_ROOT)/Developer/Platforms/EdenOS.platform/Developer/Toolchains/Default.xctoolchain/usr/bin
CCACHE      := $(shell command -v ccache 2>/dev/null || true)

ifeq ($(HOST_OS),Darwin)
  APPLE_SDK ?= $(shell xcrun --sdk macosx --show-sdk-path)
  CLANG     := $(if $(CCACHE),$(CCACHE) ,)/usr/bin/clang
else
  APPLE_SDK ?= $(BUILD_ROOT)/Developer/Platforms/EdenOS.platform/Developer/SDKs/EdenOS.sdk
  CLANG     := $(if $(CCACHE),$(CCACHE) ,)$(TC_BIN)/clang --ld-path=$(TC_BIN)/ld64
endif

BIN_NAME    := eden-sysmond
OUT_DIR     := $(ROOT)/out/sysmond
PLIST_SRC   := $(ROOT)/SystemLibrary/LaunchDaemons/org.edenos.sysmond.plist

ARCH        ?= arm64
ifeq ($(ARCH),amd64)
  CLANG_ARCH  := x86_64
  ARCH_CFLAGS := -march=penryn -mno-avx -mno-avx2 -mno-fma
else
  CLANG_ARCH  := $(ARCH)
  ARCH_CFLAGS :=
endif

SYSROOT_DIR := $(BUILD_ROOT)/sysroot-$(ARCH)
ifeq ($(HOST_OS),Darwin)
  TARGET_FLAGS := -arch $(CLANG_ARCH) -mmacosx-version-min=11.0
else
  TARGET_FLAGS := --target=$(CLANG_ARCH)-apple-macos11.0 -L"$(SYSROOT_DIR)/usr/lib"
endif

CFLAGS      := -O2 -std=c11 -Wall -Wextra -Werror -isysroot "$(APPLE_SDK)" $(ARCH_CFLAGS)
LDFLAGS     := -lpthread
BIN_OUT     := $(OUT_DIR)/$(ARCH)/$(BIN_NAME)

.PHONY: all arm64 amd64 build-arch stage-arch stage-arm64 stage-amd64 stage clean

all: arm64 amd64

build-arch:
	@mkdir -p "$(OUT_DIR)/$(ARCH)"
	$(CLANG) $(TARGET_FLAGS) $(CFLAGS) main.c $(LDFLAGS) -o "$(BIN_OUT)"

arm64:
	@$(MAKE) --no-print-directory build-arch ARCH=arm64

amd64:
	@$(MAKE) --no-print-directory build-arch ARCH=amd64

stage-arch: build-arch
	@mkdir -p "$(SYSROOT_DIR)/usr/libexec" "$(SYSROOT_DIR)/System/Library/LaunchDaemons"
	cp -f "$(BIN_OUT)" "$(SYSROOT_DIR)/usr/libexec/$(BIN_NAME)"
	chmod 0755 "$(SYSROOT_DIR)/usr/libexec/$(BIN_NAME)"
	cp -f "$(PLIST_SRC)" "$(SYSROOT_DIR)/System/Library/LaunchDaemons/org.edenos.sysmond.plist"
	chmod 0644 "$(SYSROOT_DIR)/System/Library/LaunchDaemons/org.edenos.sysmond.plist"

stage-arm64:
	@$(MAKE) --no-print-directory stage-arch ARCH=arm64

stage-amd64:
	@$(MAKE) --no-print-directory stage-arch ARCH=amd64

stage: stage-arm64 stage-amd64

clean:
	rm -rf "$(OUT_DIR)"
