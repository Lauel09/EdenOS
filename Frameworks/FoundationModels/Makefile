# SPDX-License-Identifier: MPL-2.0
# Build and stage FoundationModels.framework (cur 1.0.49, compat 1.0.0)
# for arm64 or amd64.

ARCH ?= arm64
BUILD_DIR := $(abspath $(CURDIR)/../../../build)
EDEN_ROOT := $(abspath $(CURDIR)/../..)
TC := $(BUILD_DIR)/Developer/Platforms/EdenOS.platform/Developer/Toolchains/Default.xctoolchain/usr/bin
SDK_ARM64 := $(or $(realpath $(BUILD_DIR)/Developer/Platforms/EdenOS.platform/Developer/SDKs/EdenOS-arm64.sdk/usr/include/../..),$(BUILD_DIR)/Developer/Platforms/EdenOS.platform/Developer/SDKs/ravynOS-arm64.sdk)
EDEN_SDK_ARM64 := $(BUILD_DIR)/Developer/Platforms/EdenOS.platform/Developer/SDKs/EdenOS-arm64.sdk

ifeq ($(ARCH),arm64)
  SYSROOT_DIR := $(BUILD_DIR)/sysroot-arm64
  OBJ_DIR := $(BUILD_DIR)/obj/FoundationModels-arm64
  TARGET_FLAGS := --target=arm64-apple-darwin21 -mmacos-version-min=11.0 \
                  --sysroot=$(SDK_ARM64) -isysroot $(SDK_ARM64) \
                  -Wno-incompatible-sysroot -march=armv8.2-a+fp16+dotprod
  LINK_DIRS := -L$(SYSROOT_DIR)/usr/lib -F$(SYSROOT_DIR)/System/Library/Frameworks \
               -Wl,-syslibroot,$(SDK_ARM64) -Wl,-L$(SYSROOT_DIR)/usr/lib -Wl,-search_paths_first
  STAGE_DIRS := $(SYSROOT_DIR) $(SDK_ARM64) $(EDEN_SDK_ARM64)
else ifeq ($(ARCH),amd64)
  SYSROOT_DIR := $(BUILD_DIR)/sysroot-amd64
  SDK_AMD64 := $(if $(EDEN_SDKROOT),$(EDEN_SDKROOT),$(BUILD_DIR)/Developer/Platforms/EdenOS.platform/Developer/SDKs/EdenOS-amd64.sdk)
  OBJ_DIR := $(BUILD_DIR)/obj/FoundationModels-amd64
  TARGET_FLAGS := --target=x86_64-apple-darwin21 -mmacos-version-min=11.0 \
                  --sysroot=$(SDK_AMD64) -isysroot $(SDK_AMD64) \
                  -Wno-incompatible-sysroot -march=penryn -mno-sse4.2 -mno-popcnt \
                  -mno-avx -mno-avx2 -mno-fma -mno-f16c -mno-avx512f -mno-bmi2
  LINK_DIRS := -L$(SYSROOT_DIR)/usr/lib -L$(SDK_AMD64)/usr/lib/system -F$(SYSROOT_DIR)/System/Library/Frameworks \
               -Wl,-syslibroot,$(SDK_AMD64) -Wl,-L$(SYSROOT_DIR)/usr/lib -Wl,-search_paths_first
  STAGE_DIRS := $(SYSROOT_DIR) $(SDK_AMD64)
else ifeq ($(ARCH),x86_64)
  SYSROOT_DIR := $(BUILD_DIR)/sysroot-amd64
  SDK_AMD64 := $(if $(EDEN_SDKROOT),$(EDEN_SDKROOT),$(BUILD_DIR)/Developer/Platforms/EdenOS.platform/Developer/SDKs/EdenOS-amd64.sdk)
  OBJ_DIR := $(BUILD_DIR)/obj/FoundationModels-amd64
  TARGET_FLAGS := --target=x86_64-apple-darwin21 -mmacos-version-min=11.0 \
                  --sysroot=$(SDK_AMD64) -isysroot $(SDK_AMD64) \
                  -Wno-incompatible-sysroot -march=penryn -mno-sse4.2 -mno-popcnt \
                  -mno-avx -mno-avx2 -mno-fma -mno-f16c -mno-avx512f -mno-bmi2
  LINK_DIRS := -L$(SYSROOT_DIR)/usr/lib -L$(SDK_AMD64)/usr/lib/system -F$(SYSROOT_DIR)/System/Library/Frameworks \
               -Wl,-syslibroot,$(SDK_AMD64) -Wl,-L$(SYSROOT_DIR)/usr/lib -Wl,-search_paths_first
  STAGE_DIRS := $(SYSROOT_DIR) $(SDK_AMD64)
else
  $(error Unsupported ARCH=$(ARCH); use arm64 or amd64)
endif

ifneq ($(filter $(ARCH),amd64 x86_64),)
ifeq ($(strip $(SDK_AMD64)),)
$(error FoundationModels: amd64 SDK missing (refusing to fall back to arm64))
endif
ifeq ($(wildcard $(SDK_AMD64)/usr/include),)
$(error FoundationModels: amd64 SDK missing or empty at '$(SDK_AMD64)' (refusing to fall back to arm64))
endif
endif

CC := $(TC)/clang
INSTALL_NAME := /System/Library/Frameworks/FoundationModels.framework/Versions/A/FoundationModels

CFLAGS := $(TARGET_FLAGS) -O2 -fPIC -fblocks -Wall -Wextra -Wno-nullability-completeness \
          -I$(CURDIR)/Headers -I$(EDEN_ROOT)/CoreServices/eden-modeld \
          -iframework $(SYSROOT_DIR)/System/Library/Frameworks
LDFLAGS := $(TARGET_FLAGS) --ld-path=$(TC)/ld64 $(LINK_DIRS) -dynamiclib \
           -install_name $(INSTALL_NAME) \
           -Wl,-compatibility_version,1.0.0 -Wl,-current_version,1.0.49 \
           -framework Foundation -framework CoreFoundation -lobjc -lSystem

DYLIB := $(OBJ_DIR)/FoundationModels.framework/Versions/A/FoundationModels

.PHONY: all install clean

all: $(DYLIB)

$(OBJ_DIR):
	mkdir -p $(OBJ_DIR)/FoundationModels.framework/Versions/A/Headers \
	         $(OBJ_DIR)/FoundationModels.framework/Versions/A/Modules \
	         $(OBJ_DIR)/FoundationModels.framework/Versions/A/Resources

$(OBJ_DIR)/FoundationModels.o: $(CURDIR)/FoundationModels.m $(CURDIR)/Headers/FoundationModels.h \
                               $(EDEN_ROOT)/CoreServices/eden-modeld/eden_modeld_proto.h | $(OBJ_DIR)
	$(CC) $(CFLAGS) -c $< -o $@

$(DYLIB): $(OBJ_DIR)/FoundationModels.o | $(OBJ_DIR)
	$(CC) $< $(LDFLAGS) -o $@
	cp -f $(CURDIR)/Headers/FoundationModels.h $(OBJ_DIR)/FoundationModels.framework/Versions/A/Headers/
	cp -f $(CURDIR)/Modules/module.modulemap $(OBJ_DIR)/FoundationModels.framework/Versions/A/Modules/
	cp -f $(CURDIR)/Info.plist $(OBJ_DIR)/FoundationModels.framework/Versions/A/Resources/
	ln -sfn A $(OBJ_DIR)/FoundationModels.framework/Versions/Current
	ln -sfn Versions/Current/Headers $(OBJ_DIR)/FoundationModels.framework/Headers
	ln -sfn Versions/Current/Modules $(OBJ_DIR)/FoundationModels.framework/Modules
	ln -sfn Versions/Current/Resources $(OBJ_DIR)/FoundationModels.framework/Resources
	ln -sfn Versions/Current/FoundationModels $(OBJ_DIR)/FoundationModels.framework/FoundationModels

install: $(DYLIB)
	for d in $(STAGE_DIRS); do \
	  if [ -d "$$d" ]; then \
	    mkdir -p "$$d/System/Library/Frameworks"; \
	    rm -rf "$$d/System/Library/Frameworks/FoundationModels.framework"; \
	    cp -Rf $(OBJ_DIR)/FoundationModels.framework "$$d/System/Library/Frameworks/"; \
	  fi; \
	done

clean:
	rm -rf $(OBJ_DIR)
