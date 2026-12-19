# SPDX-License-Identifier: MPL-2.0
# Builds libeden_vkmetal.dylib (Vulkan 1.x + Khronos glslang backend for Metal.framework)

TC       ?= /Users/ariya/eden-os/build/Developer/Platforms/EdenOS.platform/Developer/Toolchains/Default.xctoolchain/usr/bin
ARCH     ?= arm64
VK_ROOT  ?= /Users/ariya/eden-os/build/vk-$(ARCH)/install
VK_HDRS  ?= /Users/ariya/eden-os/build/third_party/SwiftShader/include

ifeq ($(ARCH),arm64)
  TRIPLE  ?= aarch64-apple-darwin19
  SDK     ?= /Users/ariya/eden-os/build/Developer/Platforms/EdenOS.platform/Developer/SDKs/ravynOS-arm64.sdk
  SYSROOT ?= /Users/ariya/eden-os/build/sysroot-arm64
else
  TRIPLE  ?= x86_64-apple-darwin19
  SDK     ?= /Users/ariya/eden-os/EdenOS/out/amd64-sdk
  SYSROOT ?= /Users/ariya/eden-os/build/sysroot-amd64
endif

BUILD_DIR ?= /Users/ariya/eden-os/build/vk-$(ARCH)/vkmetal-build
TARGET    := $(BUILD_DIR)/libeden_vkmetal.dylib

CXXFLAGS := --target=$(TRIPLE) -mmacos-version-min=10.15 -isysroot $(SDK) \
            -std=c++17 -O2 -fPIC -Wall -Wextra -Wno-unused-parameter \
            -I$(CURDIR) -I$(VK_HDRS) -I$(VK_ROOT)/include

LDFLAGS  := --target=$(TRIPLE) -mmacos-version-min=10.15 -isysroot $(SDK) \
            -dynamiclib -install_name /usr/lib/libeden_vkmetal.dylib \
            -L$(SYSROOT)/usr/lib -L$(VK_ROOT)/lib \
            -Wl,-exported_symbol,_eden_vkm_\*

LIBS     := $(VK_ROOT)/lib/libglslang.a \
            $(VK_ROOT)/lib/libglslang-default-resource-limits.a \
            $(VK_ROOT)/lib/libSPIRV.a \
            $(VK_ROOT)/lib/libMachineIndependent.a \
            $(VK_ROOT)/lib/libGenericCodeGen.a \
            $(VK_ROOT)/lib/libOSDependent.a \
            -lc++ -lSystem

.PHONY: all stage clean

all: $(TARGET)

$(TARGET): vk_backend.cpp msl_to_spirv.cpp eden_vkmetal.h
	@mkdir -p $(BUILD_DIR)
	$(TC)/clang++ $(CXXFLAGS) -c vk_backend.cpp -o $(BUILD_DIR)/vk_backend.o
	$(TC)/clang++ $(CXXFLAGS) -c msl_to_spirv.cpp -o $(BUILD_DIR)/msl_to_spirv.o
	$(TC)/clang++ $(LDFLAGS) $(BUILD_DIR)/vk_backend.o $(BUILD_DIR)/msl_to_spirv.o $(LIBS) -o $(TARGET)

stage: $(TARGET)
	@mkdir -p $(SYSROOT)/usr/lib $(SYSROOT)/usr/include
	cp -f $(TARGET) $(SYSROOT)/usr/lib/libeden_vkmetal.dylib
	cp -f eden_vkmetal.h $(SYSROOT)/usr/include/eden_vkmetal.h
	cp -f eden_vkmetal.h $(SDK)/usr/include/eden_vkmetal.h

clean:
	rm -rf $(BUILD_DIR)
