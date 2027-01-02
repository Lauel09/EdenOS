# SPDX-License-Identifier: MPL-2.0
# Build and stage /usr/bin/eden-ai-ctl for arm64 or amd64.

ARCH ?= arm64
BUILD_DIR := $(abspath $(CURDIR)/../../../../build)
EDEN_ROOT := $(abspath $(CURDIR)/../../..)
TC := $(BUILD_DIR)/Developer/Platforms/EdenOS.platform/Developer/Toolchains/Default.xctoolchain/usr/bin
SDK_ARM64 := $(or $(realpath $(BUILD_DIR)/Developer/Platforms/EdenOS.platform/Developer/SDKs/EdenOS-arm64.sdk/usr/include/../..),$(BUILD_DIR)/Developer/Platforms/EdenOS.platform/Developer/SDKs/ravynOS-arm64.sdk)

ifeq ($(ARCH),arm64)
  SYSROOT_DIR := $(BUILD_DIR)/sysroot-arm64
  OBJ_DIR := $(BUILD_DIR)/obj/eden-ai-ctl-arm64
  TARGET_FLAGS := --target=arm64-apple-darwin21 -mmacos-version-min=11.0 \
                  --sysroot=$(SDK_ARM64) -isysroot $(SDK_ARM64) \
                  -Wno-incompatible-sysroot -march=armv8.2-a+fp16+dotprod
  LINK_DIRS := -L$(SYSROOT_DIR)/usr/lib -Wl,-syslibroot,$(SDK_ARM64) -Wl,-L$(SYSROOT_DIR)/usr/lib -Wl,-search_paths_first
else ifeq ($(ARCH),amd64)
  SYSROOT_DIR := $(BUILD_DIR)/sysroot-amd64
  SDK_AMD64 := $(if $(EDEN_SDKROOT),$(EDEN_SDKROOT),$(BUILD_DIR)/Developer/Platforms/EdenOS.platform/Developer/SDKs/EdenOS-amd64.sdk)
  OBJ_DIR := $(BUILD_DIR)/obj/eden-ai-ctl-amd64
  TARGET_FLAGS := --target=x86_64-apple-darwin21 -mmacos-version-min=11.0 \
                  --sysroot=$(SDK_AMD64) -isysroot $(SDK_AMD64) \
                  -Wno-incompatible-sysroot -march=penryn -mno-sse4.2 -mno-popcnt \
                  -mno-avx -mno-avx2 -mno-fma -mno-f16c -mno-avx512f -mno-bmi2
  LINK_DIRS := -L$(SYSROOT_DIR)/usr/lib -L$(SDK_AMD64)/usr/lib/system \
               -Wl,-syslibroot,$(SDK_AMD64) -Wl,-L$(SYSROOT_DIR)/usr/lib -Wl,-search_paths_first
else ifeq ($(ARCH),x86_64)
  SYSROOT_DIR := $(BUILD_DIR)/sysroot-amd64
  SDK_AMD64 := $(if $(EDEN_SDKROOT),$(EDEN_SDKROOT),$(BUILD_DIR)/Developer/Platforms/EdenOS.platform/Developer/SDKs/EdenOS-amd64.sdk)
  OBJ_DIR := $(BUILD_DIR)/obj/eden-ai-ctl-amd64
  TARGET_FLAGS := --target=x86_64-apple-darwin21 -mmacos-version-min=11.0 \
                  --sysroot=$(SDK_AMD64) -isysroot $(SDK_AMD64) \
                  -Wno-incompatible-sysroot -march=penryn -mno-sse4.2 -mno-popcnt \
                  -mno-avx -mno-avx2 -mno-fma -mno-f16c -mno-avx512f -mno-bmi2
  LINK_DIRS := -L$(SYSROOT_DIR)/usr/lib -L$(SDK_AMD64)/usr/lib/system \
               -Wl,-syslibroot,$(SDK_AMD64) -Wl,-L$(SYSROOT_DIR)/usr/lib -Wl,-search_paths_first
else
  $(error Unsupported ARCH=$(ARCH); use arm64 or amd64)
endif

ifneq ($(filter $(ARCH),amd64 x86_64),)
ifeq ($(strip $(SDK_AMD64)),)
$(error eden-ai-ctl: amd64 SDK missing (refusing to fall back to arm64))
endif
ifeq ($(wildcard $(SDK_AMD64)/usr/include),)
$(error eden-ai-ctl: amd64 SDK missing or empty at '$(SDK_AMD64)' (refusing to fall back to arm64))
endif
endif

CC := $(TC)/clang
CFLAGS := $(TARGET_FLAGS) -std=c11 -O2 -Wall -Wextra -fblocks \
          -I$(EDEN_ROOT)/CoreServices/eden-modeld
LDFLAGS := $(TARGET_FLAGS) --ld-path=$(TC)/ld64 $(LINK_DIRS) -lSystem

BIN := $(OBJ_DIR)/eden-ai-ctl

.PHONY: all install clean

all: $(BIN)

$(OBJ_DIR):
	mkdir -p $(OBJ_DIR)

$(BIN): $(CURDIR)/main.c $(EDEN_ROOT)/CoreServices/eden-modeld/eden_modeld_proto.h | $(OBJ_DIR)
	$(CC) $(CFLAGS) $< $(LDFLAGS) -o $@

install: $(BIN)
	mkdir -p $(SYSROOT_DIR)/usr/bin
	cp -f $(BIN) $(SYSROOT_DIR)/usr/bin/eden-ai-ctl
	chmod 0755 $(SYSROOT_DIR)/usr/bin/eden-ai-ctl

clean:
	rm -rf $(OBJ_DIR)
