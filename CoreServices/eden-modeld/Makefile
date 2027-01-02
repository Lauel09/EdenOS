# SPDX-License-Identifier: MPL-2.0
# Build and stage /System/Library/CoreServices/eden-modeld and
# /System/Library/LaunchDaemons/org.edenos.modeld.plist for arm64 or amd64.

ARCH ?= arm64
BUILD_DIR := $(abspath $(CURDIR)/../../../build)
EDEN_ROOT := $(abspath $(CURDIR)/../..)
TC := $(BUILD_DIR)/Developer/Platforms/EdenOS.platform/Developer/Toolchains/Default.xctoolchain/usr/bin
SDK_ARM64 := $(or $(realpath $(BUILD_DIR)/Developer/Platforms/EdenOS.platform/Developer/SDKs/EdenOS-arm64.sdk/usr/include/../..),$(BUILD_DIR)/Developer/Platforms/EdenOS.platform/Developer/SDKs/ravynOS-arm64.sdk)

ifeq ($(ARCH),arm64)
  SYSROOT_DIR := $(BUILD_DIR)/sysroot-arm64
  OBJ_DIR := $(BUILD_DIR)/obj/eden-modeld-arm64
  TARGET_FLAGS := --target=arm64-apple-darwin21 -mmacos-version-min=11.0 \
                  --sysroot=$(SDK_ARM64) -isysroot $(SDK_ARM64) \
                  -Wno-incompatible-sysroot -march=armv8.2-a+fp16+dotprod
  LINK_DIRS := -L$(SYSROOT_DIR)/usr/lib -Wl,-syslibroot,$(SDK_ARM64) -Wl,-L$(SYSROOT_DIR)/usr/lib -Wl,-search_paths_first
else ifeq ($(ARCH),amd64)
  SYSROOT_DIR := $(BUILD_DIR)/sysroot-amd64
  SDK_AMD64 := $(if $(EDEN_SDKROOT),$(EDEN_SDKROOT),$(BUILD_DIR)/Developer/Platforms/EdenOS.platform/Developer/SDKs/EdenOS-amd64.sdk)
  OBJ_DIR := $(BUILD_DIR)/obj/eden-modeld-amd64
  TARGET_FLAGS := --target=x86_64-apple-darwin21 -mmacos-version-min=11.0 \
                  --sysroot=$(SDK_AMD64) -isysroot $(SDK_AMD64) \
                  -Wno-incompatible-sysroot -march=penryn -mno-sse4.2 -mno-popcnt \
                  -mno-avx -mno-avx2 -mno-fma -mno-f16c -mno-avx512f -mno-bmi2
  LINK_DIRS := -L$(SYSROOT_DIR)/usr/lib -L$(SDK_AMD64)/usr/lib/system \
               -Wl,-syslibroot,$(SDK_AMD64) -Wl,-L$(SYSROOT_DIR)/usr/lib -Wl,-search_paths_first
else ifeq ($(ARCH),x86_64)
  SYSROOT_DIR := $(BUILD_DIR)/sysroot-amd64
  SDK_AMD64 := $(if $(EDEN_SDKROOT),$(EDEN_SDKROOT),$(BUILD_DIR)/Developer/Platforms/EdenOS.platform/Developer/SDKs/EdenOS-amd64.sdk)
  OBJ_DIR := $(BUILD_DIR)/obj/eden-modeld-amd64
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
$(error eden-modeld: amd64 SDK missing (refusing to fall back to arm64))
endif
ifeq ($(wildcard $(SDK_AMD64)/usr/include),)
$(error eden-modeld: amd64 SDK missing or empty at '$(SDK_AMD64)' (refusing to fall back to arm64))
endif
endif

CXX := $(TC)/clang++
CXXFLAGS := $(TARGET_FLAGS) -std=c++17 -O2 -Wall -Wextra -fblocks \
            -I$(CURDIR) -isystem $(SYSROOT_DIR)/usr/include
LDFLAGS := $(TARGET_FLAGS) --ld-path=$(TC)/ld64 $(LINK_DIRS) \
           -lllama -lggml -lggml-base -lc++ -lc++abi -lSystem -lpthread

BIN := $(OBJ_DIR)/eden-modeld
OBJS := $(OBJ_DIR)/main.o $(OBJ_DIR)/json_schema_gbnf.o
PLIST := $(EDEN_ROOT)/SystemLibrary/LaunchDaemons/org.edenos.modeld.plist

.PHONY: all install clean

all: $(BIN)

$(OBJ_DIR):
	mkdir -p $(OBJ_DIR)

$(OBJ_DIR)/main.o: $(CURDIR)/main.cpp $(CURDIR)/eden_modeld_proto.h $(CURDIR)/json_schema_gbnf.h | $(OBJ_DIR)
	$(CXX) $(CXXFLAGS) -c $< -o $@

$(OBJ_DIR)/json_schema_gbnf.o: $(CURDIR)/json_schema_gbnf.cpp $(CURDIR)/json_schema_gbnf.h | $(OBJ_DIR)
	$(CXX) $(CXXFLAGS) -c $< -o $@

$(BIN): $(OBJS)
	$(CXX) $(OBJS) $(LDFLAGS) -o $@

install: $(BIN)
	mkdir -p $(SYSROOT_DIR)/System/Library/CoreServices $(SYSROOT_DIR)/System/Library/LaunchDaemons
	cp -f $(BIN) $(SYSROOT_DIR)/System/Library/CoreServices/eden-modeld
	chmod 0755 $(SYSROOT_DIR)/System/Library/CoreServices/eden-modeld
	cp -f $(PLIST) $(SYSROOT_DIR)/System/Library/LaunchDaemons/org.edenos.modeld.plist
	chmod 0644 $(SYSROOT_DIR)/System/Library/LaunchDaemons/org.edenos.modeld.plist

clean:
	rm -rf $(OBJ_DIR)
