# SPDX-License-Identifier: MPL-2.0
# Build and stage UserNotifications.framework for arm64 or amd64.

ARCH ?= arm64
ifeq ($(ARCH),arm64)
  ARCH_TAG := arm64
else ifneq ($(filter $(ARCH),amd64 x86_64),)
  ARCH_TAG := amd64
else
  $(error Unsupported ARCH=$(ARCH); use arm64, amd64, or x86_64)
endif

ROOT := $(abspath $(CURDIR)/../..)
BUILD_ROOT ?= $(if $(EDEN_BUILD_DIR),$(EDEN_BUILD_DIR),$(abspath $(ROOT)/../build))
BUILD_DIR ?= $(BUILD_ROOT)
_TC_BASE := $(BUILD_DIR)/Developer/Platforms/EdenOS.platform/Developer/Toolchains/Default.xctoolchain
ifeq ($(wildcard $(_TC_BASE)/usr/bin/clang),)
  _TC_BASE := $(BUILD_DIR)/Developer/Platforms/ravynOS.platform/Developer/Toolchains/Default.xctoolchain
endif
TC := $(_TC_BASE)/usr/bin
SDK_ARM64 := $(BUILD_DIR)/Developer/Platforms/EdenOS.platform/Developer/SDKs/ravynOS-arm64.sdk
SYSROOT_DIR ?= $(if $(EDEN_SYSROOT),$(EDEN_SYSROOT),$(BUILD_DIR)/sysroot-$(ARCH_TAG))
OBJ_ARCH := $(ARCH_TAG)
OBJ_DIR := $(BUILD_DIR)/obj/UserNotifications-$(ARCH_TAG)

ifeq ($(ARCH_TAG),arm64)
  SDK_DIR := $(if $(EDEN_SDKROOT),$(EDEN_SDKROOT),$(SDK_ARM64))
  TARGET_TRIPLE := aarch64-apple-darwin19
  ARCH_EXTRA_FLAGS :=
else
  _DEF_SDK_AMD64 := $(if $(wildcard $(ROOT)/out/amd64-sdk/usr/lib/libSystem.B.dylib),$(ROOT)/out/amd64-sdk,$(SYSROOT_DIR))
  SDK_DIR := $(if $(EDEN_SDKROOT),$(EDEN_SDKROOT),$(_DEF_SDK_AMD64))
  TARGET_TRIPLE := x86_64-apple-darwin19
  ARCH_EXTRA_FLAGS := -march=penryn -mno-avx -mno-avx2 -mno-fma \
                      $(if $(wildcard $(SDK_DIR)/usr/include/unistd.h),,-isystem $(SDK_ARM64)/usr/include) \
                      $(if $(wildcard $(SDK_DIR)/System/Library/Frameworks/Foundation.framework/Headers/Foundation.h),,-iframework $(SDK_ARM64)/System/Library/Frameworks)
endif

CC := $(TC)/clang
LD := $(TC)/ld64
INSTALL_NAME := /System/Library/Frameworks/UserNotifications.framework/Versions/A/UserNotifications

CFLAGS := --target=$(TARGET_TRIPLE) -mmacos-version-min=10.15 $(ARCH_EXTRA_FLAGS) \
          --sysroot=$(SDK_DIR) -isysroot $(SDK_DIR) \
          -Wno-incompatible-sysroot -Wno-nullability-completeness \
          -O2 -fPIC -fblocks -Wall -Wextra \
          -I$(CURDIR) -F$(SYSROOT_DIR)/System/Library/Frameworks
LDFLAGS := --target=$(TARGET_TRIPLE) -mmacos-version-min=10.15 $(ARCH_EXTRA_FLAGS) \
           --sysroot=$(SYSROOT_DIR) --ld-path=$(LD) \
           -Wl,-syslibroot,$(SYSROOT_DIR) \
           -L$(SYSROOT_DIR)/usr/lib -L$(SYSROOT_DIR)/usr/lib/system -L$(SDK_DIR)/usr/lib \
           -F$(SYSROOT_DIR)/System/Library/Frameworks -dynamiclib \
           -install_name $(INSTALL_NAME) \
           -Wl,-compatibility_version,1.0.0 -Wl,-current_version,1.0.0 \
           -framework Foundation -framework CoreFoundation -lobjc -lSystem

DYLIB := $(OBJ_DIR)/UserNotifications.framework/Versions/A/UserNotifications

.PHONY: all install clean

all: install

$(OBJ_DIR):
	mkdir -p $(OBJ_DIR)/UserNotifications.framework/Versions/A/Headers \
	         $(OBJ_DIR)/UserNotifications.framework/Versions/A/Resources

$(OBJ_DIR)/UserNotifications.o: $(CURDIR)/UserNotifications.m $(CURDIR)/UserNotifications.h | $(OBJ_DIR)
	$(CC) $(CFLAGS) -c $< -o $@

$(DYLIB): $(OBJ_DIR)/UserNotifications.o | $(OBJ_DIR)
	$(CC) $< $(LDFLAGS) -o $@
	cp -f $(CURDIR)/UserNotifications.h $(OBJ_DIR)/UserNotifications.framework/Versions/A/Headers/
	cp -f $(CURDIR)/Info.plist $(OBJ_DIR)/UserNotifications.framework/Versions/A/Resources/
	ln -sfn A $(OBJ_DIR)/UserNotifications.framework/Versions/Current
	ln -sfn Versions/Current/Headers $(OBJ_DIR)/UserNotifications.framework/Headers
	ln -sfn Versions/Current/Resources $(OBJ_DIR)/UserNotifications.framework/Resources
	ln -sfn Versions/Current/UserNotifications $(OBJ_DIR)/UserNotifications.framework/UserNotifications

install: $(DYLIB)
	mkdir -p "$(SYSROOT_DIR)/System/Library/Frameworks"
	rm -rf "$(SYSROOT_DIR)/System/Library/Frameworks/UserNotifications.framework"
	cp -Rf $(OBJ_DIR)/UserNotifications.framework "$(SYSROOT_DIR)/System/Library/Frameworks/"
	@if [ -z "$(EDEN_SYSROOT)" ] && [ -d "$(SDK_DIR)" ]; then \
		sdk_real=$$(cd "$(SDK_DIR)" && pwd -P); \
		if [ "$(OBJ_ARCH)" = "arm64" ] || ! printf '%s\n' "$$sdk_real" | grep -q "arm64"; then \
			mkdir -p "$(SDK_DIR)/System/Library/Frameworks"; \
			rm -rf "$(SDK_DIR)/System/Library/Frameworks/UserNotifications.framework"; \
			cp -Rf $(OBJ_DIR)/UserNotifications.framework "$(SDK_DIR)/System/Library/Frameworks/"; \
		fi; \
	fi

clean:
	rm -rf $(OBJ_DIR)
