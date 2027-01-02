# SPDX-License-Identifier: MPL-2.0
# Build and stage UserNotifications.framework for arm64 or amd64.

ARCH ?= arm64
BUILD_ROOT ?= $(abspath $(CURDIR)/../../../build)
BUILD_DIR ?= $(BUILD_ROOT)
TC := $(BUILD_DIR)/Developer/Platforms/EdenOS.platform/Developer/Toolchains/Default.xctoolchain/usr/bin

ifeq ($(ARCH),arm64)
  SYSROOT_DIR ?= $(BUILD_DIR)/sysroot-arm64
  EDEN_SDKROOT ?= $(or $(realpath $(BUILD_DIR)/Developer/Platforms/EdenOS.platform/Developer/SDKs/EdenOS-arm64.sdk/usr/include/../..),$(BUILD_DIR)/Developer/Platforms/EdenOS.platform/Developer/SDKs/ravynOS-arm64.sdk)
  OBJ_ARCH := arm64
  OBJ_DIR := $(BUILD_DIR)/obj/UserNotifications-arm64
  TARGET_TRIPLE := aarch64-apple-darwin19
  ARCH_EXTRA_FLAGS :=
else ifneq ($(filter $(ARCH),amd64 x86_64),)
  SYSROOT_DIR ?= $(BUILD_DIR)/sysroot-amd64
  EDEN_SDKROOT ?= $(BUILD_DIR)/Developer/Platforms/EdenOS.platform/Developer/SDKs/EdenOS-amd64.sdk
  OBJ_ARCH := amd64
  OBJ_DIR := $(BUILD_DIR)/obj/UserNotifications-amd64
  TARGET_TRIPLE := x86_64-apple-darwin19
  ARCH_EXTRA_FLAGS := -march=penryn -mno-avx -mno-avx2 -mno-fma
else
  $(error Unsupported ARCH=$(ARCH); use arm64, amd64, or x86_64)
endif

ifneq ($(filter $(ARCH),amd64 x86_64),)
ifeq ($(strip $(EDEN_SDKROOT)),)
$(error UserNotifications: amd64 SDK missing (refusing to fall back to arm64))
endif
ifeq ($(wildcard $(EDEN_SDKROOT)/usr/include),)
$(error UserNotifications: amd64 SDK missing or empty at '$(EDEN_SDKROOT)' (refusing to fall back to arm64))
endif
ifeq ($(shell test -L "$(EDEN_SDKROOT)" && echo yes),yes)
$(error UserNotifications: amd64 SDK must not be a symlink: '$(EDEN_SDKROOT)')
endif
endif

CC := $(TC)/clang
LD := $(TC)/ld64
INSTALL_NAME := /System/Library/Frameworks/UserNotifications.framework/Versions/A/UserNotifications

CFLAGS := --target=$(TARGET_TRIPLE) -mmacos-version-min=10.15 $(ARCH_EXTRA_FLAGS) \
          --sysroot=$(EDEN_SDKROOT) -isysroot $(EDEN_SDKROOT) \
          -Wno-incompatible-sysroot -Wno-nullability-completeness \
          -O2 -fPIC -fblocks -Wall -Wextra \
          -I$(CURDIR) -F$(SYSROOT_DIR)/System/Library/Frameworks
LDFLAGS := --target=$(TARGET_TRIPLE) -mmacos-version-min=10.15 $(ARCH_EXTRA_FLAGS) \
           --sysroot=$(SYSROOT_DIR) --ld-path=$(LD) \
           -Wl,-syslibroot,$(SYSROOT_DIR) \
           -L$(SYSROOT_DIR)/usr/lib -L$(SYSROOT_DIR)/usr/lib/system \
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
	@_sdk_rc=0; \
	sh "$(abspath $(CURDIR)/../..)/tools/lib/sdk-guard.sh" "$(EDEN_SDKROOT)" "$(OBJ_ARCH)" "UserNotifications" || _sdk_rc=$$?; \
	if [ "$$_sdk_rc" -eq 1 ]; then exit 1; fi; \
	_sdk_ok=0; \
	if [ "$$_sdk_rc" -eq 0 ]; then _sdk_ok=1; fi; \
		if [ "$$_sdk_ok" = "1" ]; then \
			mkdir -p "$(EDEN_SDKROOT)/System/Library/Frameworks"; \
			rm -rf "$(EDEN_SDKROOT)/System/Library/Frameworks/UserNotifications.framework"; \
			cp -Rf $(OBJ_DIR)/UserNotifications.framework "$(EDEN_SDKROOT)/System/Library/Frameworks/"; \
		fi;

clean:
	rm -rf $(OBJ_DIR)
