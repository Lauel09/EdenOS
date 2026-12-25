# SPDX-License-Identifier: MPL-2.0
# Build and stage /System/Library/CoreServices/eden-modeld and
# /System/Library/LaunchDaemons/org.edenos.modeld.plist for arm64 or amd64.

ARCH ?= arm64
ARCH_TAG := $(if $(filter x86_64,$(ARCH)),amd64,$(ARCH))
BUILD_DIR := $(if $(EDEN_BUILD_DIR),$(EDEN_BUILD_DIR),$(abspath $(CURDIR)/../../../build))
EDEN_ROOT := $(abspath $(CURDIR)/../..)
TC := $(BUILD_DIR)/Developer/Platforms/EdenOS.platform/Developer/Toolchains/Default.xctoolchain/usr/bin
SDK_ARM64 := $(BUILD_DIR)/Developer/Platforms/EdenOS.platform/Developer/SDKs/ravynOS-arm64.sdk
SDK_AMD64_DEFAULT := $(EDEN_ROOT)/out/amd64-sdk
SYSROOT_DIR ?= $(if $(EDEN_SYSROOT),$(EDEN_SYSROOT),$(BUILD_DIR)/sysroot-$(ARCH_TAG))
OBJ_DIR := $(BUILD_DIR)/obj/eden-modeld-$(ARCH_TAG)

ifeq ($(ARCH_TAG),arm64)
  SDK_DIR := $(if $(EDEN_SDKROOT),$(EDEN_SDKROOT),$(SDK_ARM64))
  TARGET_FLAGS := --target=arm64-apple-darwin21 -mmacos-version-min=11.0 \
                  --sysroot=$(SDK_DIR) -isysroot $(SDK_DIR) \
                  -Wno-incompatible-sysroot -march=armv8.2-a+fp16+dotprod
  LINK_DIRS := -L$(SYSROOT_DIR)/usr/lib -Wl,-syslibroot,$(SDK_DIR) -Wl,-L$(SYSROOT_DIR)/usr/lib -Wl,-search_paths_first
else ifeq ($(ARCH_TAG),amd64)
  SDK_DIR := $(if $(EDEN_SDKROOT),$(EDEN_SDKROOT),$(if $(wildcard $(SDK_AMD64_DEFAULT)/usr/lib/libSystem.B.dylib),$(SDK_AMD64_DEFAULT),$(SYSROOT_DIR)))
  TARGET_FLAGS := --target=x86_64-apple-darwin21 -mmacos-version-min=11.0 \
                  --sysroot=$(SDK_DIR) -isysroot $(SDK_DIR) \
                  $(if $(wildcard $(SDK_DIR)/usr/include/c++/v1),,-isystem $(SDK_ARM64)/usr/include/c++/v1) \
                  $(if $(wildcard $(SDK_DIR)/usr/include/unistd.h),,-isystem $(SDK_ARM64)/usr/include) \
                  -Wno-incompatible-sysroot -march=penryn -mno-sse4.2 -mno-popcnt \
                  -mno-avx -mno-avx2 -mno-fma -mno-f16c -mno-avx512f -mno-bmi2
  LINK_DIRS := -L$(SYSROOT_DIR)/usr/lib -L$(SYSROOT_DIR)/usr/lib/system -L$(SDK_DIR)/usr/lib/system \
               -Wl,-syslibroot,$(SDK_DIR) -Wl,-L$(SYSROOT_DIR)/usr/lib -Wl,-search_paths_first
else
  $(error Unsupported ARCH=$(ARCH); use arm64 or amd64)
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
