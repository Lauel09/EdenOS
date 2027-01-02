# SPDX-License-Identifier: MPL-2.0
# Builds libeden_vkmetal.dylib (upstream Darling Indium + Iridium, 0BSD, over
# Vulkan 1.3, and mslc, MIT, for Metal source text) for Metal.framework

ROOT     := $(abspath $(dir $(lastword $(MAKEFILE_LIST)))/../..)
BUILD    ?= $(if $(EDEN_BUILD_DIR),$(EDEN_BUILD_DIR),$(if $(BUILD_ROOT),$(BUILD_ROOT),$(abspath $(ROOT)/../build)))
_TC_BASE := $(BUILD)/Developer/Platforms/EdenOS.platform/Developer/Toolchains/Default.xctoolchain
ifeq ($(wildcard $(_TC_BASE)/usr/bin/clang++),)
_TC_BASE := $(BUILD)/Developer/Platforms/ravynOS.platform/Developer/Toolchains/Default.xctoolchain
endif
TC       ?= $(_TC_BASE)/usr/bin
CCACHE   ?= $(shell command -v ccache 2>/dev/null)
ifeq ($(origin CXX),default)
CXX      := $(CCACHE) $(TC)/clang++
endif
ARCH     ?= arm64

VK_ARCH  := $(if $(filter amd64 x86_64,$(ARCH)),x86_64,arm64)
_SYS_ARCH := $(if $(filter amd64 x86_64,$(ARCH)),amd64,arm64)
VK_ROOT  ?= $(BUILD)/vk-$(VK_ARCH)/install
LLVM_SRC ?= $(ROOT)/Developer/Default.xctoolchain/llvm/llvm/include
LLVM_DIR ?= $(BUILD)/llvm-$(VK_ARCH)
INDIUM   ?= $(ROOT)/contrib/indium
MSLC     ?= $(ROOT)/contrib/mslc

ifeq ($(_SYS_ARCH),arm64)
  TRIPLE    ?= aarch64-apple-darwin19
  _DEF_SDK  := $(or $(realpath $(BUILD)/Developer/Platforms/EdenOS.platform/Developer/SDKs/EdenOS-arm64.sdk/usr/include/../..),$(BUILD)/Developer/Platforms/EdenOS.platform/Developer/SDKs/ravynOS-arm64.sdk)
  SDK       ?= $(if $(EDEN_SDKROOT),$(EDEN_SDKROOT),$(_DEF_SDK))
  SYSROOT   ?= $(if $(SYSROOT_DIR),$(SYSROOT_DIR),$(BUILD)/sysroot-arm64)
  ARCH_CAPS :=
else
  TRIPLE    ?= x86_64-apple-darwin19
  _DEF_SDK  := $(BUILD)/Developer/Platforms/EdenOS.platform/Developer/SDKs/EdenOS-amd64.sdk
  SDK       ?= $(if $(EDEN_SDKROOT),$(EDEN_SDKROOT),$(_DEF_SDK))
  SYSROOT   ?= $(if $(SYSROOT_DIR),$(SYSROOT_DIR),$(BUILD)/sysroot-amd64)
  ARCH_CAPS := -mno-avx -mno-avx2 -mno-fma
endif

ifeq ($(_SYS_ARCH),amd64)
ifeq ($(strip $(SDK)),)
$(error VulkanMetal: amd64 SDK missing (refusing to fall back to arm64))
endif
ifeq ($(wildcard $(SDK)/usr/include),)
$(error VulkanMetal: amd64 SDK missing or empty at '$(SDK)' (refusing to fall back to arm64))
endif
endif

BUILD_DIR ?= $(BUILD)/vk-$(VK_ARCH)/vkmetal-build
GEN_DIR   := $(BUILD_DIR)/generated
OBJ_DIR   := $(BUILD_DIR)/obj
TARGET    := $(BUILD_DIR)/libeden_vkmetal.dylib

IRIDIUM_SRCS := \
	$(INDIUM)/src/iridium/air.cpp \
	$(INDIUM)/src/iridium/dynamic-llvm.cpp \
	$(INDIUM)/src/iridium/iridium.cpp \
	$(INDIUM)/src/iridium/spirv.cpp

INDIUM_SRCS := \
	$(INDIUM)/src/indium/argument-encoder.cpp \
	$(INDIUM)/src/indium/blit-command-encoder.cpp \
	$(INDIUM)/src/indium/buffer.cpp \
	$(INDIUM)/src/indium/cache-files.cpp \
	$(INDIUM)/src/indium/command-buffer.cpp \
	$(INDIUM)/src/indium/command-encoder.cpp \
	$(INDIUM)/src/indium/command-queue.cpp \
	$(INDIUM)/src/indium/command-timestamps.cpp \
	$(INDIUM)/src/indium/compute-command-encoder.cpp \
	$(INDIUM)/src/indium/compute-pipeline.cpp \
	$(INDIUM)/src/indium/counter.cpp \
	$(INDIUM)/src/indium/depth-stencil.cpp \
	$(INDIUM)/src/indium/device.cpp \
	$(INDIUM)/src/indium/drawable.cpp \
	$(INDIUM)/src/indium/dmabuf-export.cpp \
	$(INDIUM)/src/indium/dynamic-vk.cpp \
	$(INDIUM)/src/indium/event.cpp \
	$(INDIUM)/src/indium/extended-range-kernel.cpp \
	$(INDIUM)/src/indium/function-table.cpp \
	$(INDIUM)/src/indium/hazard-tracker.cpp \
	$(INDIUM)/src/indium/heap.cpp \
	$(INDIUM)/src/indium/indium.cpp \
	$(INDIUM)/src/indium/library.cpp \
	$(INDIUM)/src/indium/memory-pool.cpp \
	$(INDIUM)/src/indium/multisample-readback-kernel.cpp \
	$(INDIUM)/src/indium/parallel-render-command-encoder.cpp \
	$(INDIUM)/src/indium/pipeline-cache.cpp \
	$(INDIUM)/src/indium/pipeline-timing.cpp \
	$(INDIUM)/src/indium/render-command-encoder.cpp \
	$(INDIUM)/src/indium/render-pipeline.cpp \
	$(INDIUM)/src/indium/resource.cpp \
	$(INDIUM)/src/indium/resource-heap.cpp \
	$(INDIUM)/src/indium/sampler.cpp \
	$(INDIUM)/src/indium/sha256.cpp \
	$(INDIUM)/src/indium/spirv-float-controls.cpp \
	$(INDIUM)/src/indium/spirv-pull-interpolation.cpp \
	$(INDIUM)/src/indium/spirv-scan.cpp \
	$(INDIUM)/src/indium/spirv-stencil-export.cpp \
	$(INDIUM)/src/indium/spirv-texture-lod.cpp \
	$(INDIUM)/src/indium/tessellation.cpp \
	$(INDIUM)/src/indium/texture.cpp \
	$(INDIUM)/src/indium/texture-upload.cpp \
	$(INDIUM)/src/indium/tile-render-pipeline.cpp \
	$(INDIUM)/src/indium/timestamp-convert-kernel.cpp \
	$(INDIUM)/src/indium/translation-cache.cpp \
	$(INDIUM)/src/indium/translation-record.cpp \
	$(INDIUM)/src/indium/translation-store.cpp \
	$(INDIUM)/src/indium/visibility-results.cpp

MSLC_SRCS := $(sort $(wildcard $(MSLC)/src/*.cpp $(MSLC)/src/*/*.cpp))

BRIDGE_SRCS := \
	$(CURDIR)/indium_bridge.cpp \
	$(CURDIR)/msl_library.cpp

IRIDIUM_OBJS := $(patsubst $(INDIUM)/src/iridium/%.cpp,$(OBJ_DIR)/iridium_%.o,$(IRIDIUM_SRCS))
INDIUM_OBJS  := $(patsubst $(INDIUM)/src/indium/%.cpp,$(OBJ_DIR)/indium_%.o,$(INDIUM_SRCS))
MSLC_OBJS    := $(patsubst $(MSLC)/src/%.cpp,$(OBJ_DIR)/mslc/%.o,$(MSLC_SRCS))
BRIDGE_OBJS  := $(OBJ_DIR)/indium_bridge.o $(OBJ_DIR)/msl_library.o
ALL_OBJS     := $(IRIDIUM_OBJS) $(INDIUM_OBJS) $(MSLC_OBJS) $(BRIDGE_OBJS)

COMMON_CXXFLAGS := --target=$(TRIPLE) -mmacos-version-min=10.15 -isysroot $(SDK) \
                   $(ARCH_CAPS) -std=c++17 -O2 -fPIC -fvisibility=hidden \
                   -DINDIUM_STATIC_LLVM -DHOST_LLVM_LIBNAME=\"\" \
                   -I$(CURDIR) \
                   -I$(INDIUM)/include \
                   -I$(INDIUM)/private-include \
                   -I$(SYSROOT)/usr/include \
                   -I$(VK_ROOT)/include

IRIDIUM_CXXFLAGS := $(COMMON_CXXFLAGS) \
                    -I$(LLVM_DIR)/include -I$(LLVM_SRC) \
                    -I$(GEN_DIR)/iridium \
                    -Wno-unused-parameter -Wno-sign-compare -Wno-deprecated-declarations

INDIUM_CXXFLAGS  := $(COMMON_CXXFLAGS) \
                    -I$(GEN_DIR)/indium \
                    -Wno-unused-parameter -Wno-sign-compare -Wno-deprecated-declarations

MSLC_CXXFLAGS    := $(COMMON_CXXFLAGS) \
                    -I$(MSLC)/include -I$(MSLC)/src \
                    -Wno-unused-parameter -Wno-sign-compare -Wno-switch

BRIDGE_CXXFLAGS  := $(COMMON_CXXFLAGS) -fvisibility=default \
                    -I$(MSLC)/include -I$(LLVM_DIR)/include -I$(LLVM_SRC) \
                    -Wall -Wextra -Wno-unused-parameter

LDFLAGS  := --target=$(TRIPLE) -mmacos-version-min=10.15 -isysroot $(SDK) $(ARCH_CAPS) \
            -dynamiclib -install_name /usr/lib/libeden_vkmetal.dylib \
            -L$(SYSROOT)/usr/lib -L$(VK_ROOT)/lib -L$(LLVM_DIR)/lib \
            -Wl,-dead_strip -Wl,-exported_symbol,_eden_vkm_\*

LLVM_LIBS := \
	-lLLVMPasses -lLLVMCoroutines -lLLVMipo -lLLVMVectorize \
	-lLLVMScalarOpts -lLLVMInstCombine -lLLVMAggressiveInstCombine \
	-lLLVMObjCARCOpts -lLLVMInstrumentation -lLLVMTransformUtils \
	-lLLVMAnalysis -lLLVMProfileData -lLLVMObject -lLLVMMCParser -lLLVMMC \
	-lLLVMDebugInfoDWARF -lLLVMDebugInfoCodeView -lLLVMDebugInfoMSF \
	-lLLVMBitWriter -lLLVMBitReader -lLLVMBitstreamReader -lLLVMCore \
	-lLLVMRemarks -lLLVMBinaryFormat -lLLVMTargetParser -lLLVMTarget \
	-lLLVMIRReader -lLLVMAsmParser -lLLVMIRPrinter -lLLVMLinker \
	-lLLVMSupport -lLLVMDemangle -lLLVMTextAPI -lLLVMFrontendOpenMP \
	-lLLVMCFGuard -lLLVMCodeGen -lLLVMCodeGenTypes -lLLVMSelectionDAG \
	-lLLVMGlobalISel -lLLVMAsmPrinter

# LLVMSupport looks up terminal colours through terminfo.
LIBS := $(LLVM_LIBS) -lncurses -lz -lc++ -lSystem

.PHONY: all stage clean

all: $(TARGET)

$(GEN_DIR)/iridium/iridium-id.hpp:
	@mkdir -p $(GEN_DIR)/iridium
	@printf '#pragma once\n#define INDIUM_TRANSLATOR_ID "edenos-iridium-22e1a913-llvm17.0.6"\n' > $@

$(GEN_DIR)/indium/record-id.hpp:
	@mkdir -p $(GEN_DIR)/indium
	@printf '#pragma once\n#define INDIUM_RECORD_ID "edenos-indium-record-22e1a913"\n' > $@

$(OBJ_DIR)/iridium_%.o: $(INDIUM)/src/iridium/%.cpp $(GEN_DIR)/iridium/iridium-id.hpp
	@mkdir -p $(OBJ_DIR)
	$(CXX) $(IRIDIUM_CXXFLAGS) -c $< -o $@

$(OBJ_DIR)/indium_%.o: $(INDIUM)/src/indium/%.cpp $(GEN_DIR)/indium/record-id.hpp
	@mkdir -p $(OBJ_DIR)
	$(CXX) $(INDIUM_CXXFLAGS) -c $< -o $@

$(OBJ_DIR)/mslc/%.o: $(MSLC)/src/%.cpp
	@mkdir -p $(dir $@)
	$(CXX) $(MSLC_CXXFLAGS) -c $< -o $@

$(OBJ_DIR)/indium_bridge.o: $(CURDIR)/indium_bridge.cpp $(CURDIR)/eden_vkmetal.h $(CURDIR)/msl_library.hpp
	@mkdir -p $(OBJ_DIR)
	$(CXX) $(BRIDGE_CXXFLAGS) -c $< -o $@

$(OBJ_DIR)/msl_library.o: $(CURDIR)/msl_library.cpp $(CURDIR)/msl_library.hpp
	@mkdir -p $(OBJ_DIR)
	$(CXX) $(BRIDGE_CXXFLAGS) -c $< -o $@

$(TARGET): $(ALL_OBJS)
	$(TC)/clang++ $(LDFLAGS) $(ALL_OBJS) $(LIBS) -o $@

stage: $(TARGET)
	@mkdir -p $(SYSROOT)/usr/lib $(SYSROOT)/usr/include $(SDK)/usr/include
	cp -f $(TARGET) $(SYSROOT)/usr/lib/libeden_vkmetal.dylib
	cp -f $(CURDIR)/eden_vkmetal.h $(SYSROOT)/usr/include/eden_vkmetal.h
	cp -f $(CURDIR)/eden_vkmetal.h $(SDK)/usr/include/eden_vkmetal.h

clean:
	rm -rf $(BUILD_DIR)
