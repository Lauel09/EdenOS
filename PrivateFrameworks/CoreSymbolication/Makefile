# SPDX-License-Identifier: MPL-2.0
# PrivateFrameworks/CoreSymbolication/Makefile
# Dual-arch (arm64 + amd64) build for CoreSymbolication.framework using
# in-tree LLVM symbolize/DWARF static libraries + zero-alloc Mach-O fast path.

ARCH ?= both

ROOT  := $(abspath $(dir $(lastword $(MAKEFILE_LIST)))/../..)
BUILD ?= $(if $(EDEN_BUILD_DIR),$(EDEN_BUILD_DIR),$(if $(BUILD_ROOT),$(BUILD_ROOT),$(abspath $(ROOT)/../build)))
TC    := $(BUILD)/Developer/Platforms/EdenOS.platform/Developer/Toolchains/Default.xctoolchain
ifeq ($(wildcard $(TC)/usr/bin/clang++),)
TC    := $(BUILD)/Developer/Platforms/ravynOS.platform/Developer/Toolchains/Default.xctoolchain
endif

CCACHE := $(shell command -v ccache 2>/dev/null)
CXX    := $(if $(CCACHE),$(CCACHE) ,)$(TC)/usr/bin/clang++
LD     := $(TC)/usr/bin/ld64

INSTALL_NAME := /System/Library/PrivateFrameworks/CoreSymbolication.framework/Versions/A/CoreSymbolication
CURR_VER     := 64572.106.1
COMPAT_VER   := 1.0.0

SRCS := \
	src/macho_fastpath.cpp \
	src/llvm_dwarf_backend.cpp \
	src/CoreSymbolication.cpp

LLVM_LIBS := \
	libLLVMSymbolize.a \
	libLLVMDebugInfoDWARF.a \
	libLLVMDebugInfoPDB.a \
	libLLVMDebugInfoMSF.a \
	libLLVMDebugInfoBTF.a \
	libLLVMDebugInfoCodeView.a \
	libLLVMObject.a \
	libLLVMIRReader.a \
	libLLVMAsmParser.a \
	libLLVMBitReader.a \
	libLLVMBitstreamReader.a \
	libLLVMCore.a \
	libLLVMRemarks.a \
	libLLVMMCParser.a \
	libLLVMMC.a \
	libLLVMTextAPI.a \
	libLLVMBinaryFormat.a \
	libLLVMTargetParser.a \
	libLLVMCAS.a \
	libLLVMCASUtil.a \
	libLLVMSupport.a \
	libLLVMDemangle.a

.PHONY: all arm64 amd64 clean

all:
ifeq ($(ARCH),both)
	@$(MAKE) --no-print-directory build-arch TARGET_ARCH=arm64
	@$(MAKE) --no-print-directory build-arch TARGET_ARCH=amd64
else
	@$(MAKE) --no-print-directory build-arch TARGET_ARCH=$(if $(filter x86_64,$(ARCH)),amd64,$(ARCH))
endif

arm64:
	@$(MAKE) --no-print-directory build-arch TARGET_ARCH=arm64

amd64:
	@$(MAKE) --no-print-directory build-arch TARGET_ARCH=amd64

ifeq ($(TARGET_ARCH),arm64)
ARCH_TAG     := arm64
else ifneq ($(filter $(TARGET_ARCH),amd64 x86_64),)
ARCH_TAG     := amd64
else ifneq ($(TARGET_ARCH),)
$(error Unsupported TARGET_ARCH=$(TARGET_ARCH); use arm64, amd64, or x86_64)
endif

SYSROOT_DIR  ?= $(if $(EDEN_SYSROOT),$(EDEN_SYSROOT),$(BUILD)/sysroot-$(ARCH_TAG))
SDK_ARM64    := $(BUILD)/Developer/Platforms/EdenOS.platform/Developer/SDKs/ravynOS-arm64.sdk

ifeq ($(ARCH_TAG),arm64)
TRIPLE       := aarch64-apple-darwin19
LIPO_ARCH    := arm64
SDK_DIR      ?= $(if $(EDEN_SDKROOT),$(EDEN_SDKROOT),$(SDK_ARM64))
ARCH_CFLAGS  :=
else ifeq ($(ARCH_TAG),amd64)
TRIPLE       := x86_64-apple-darwin19
LIPO_ARCH    := x86_64
_DEFAULT_SDK := $(if $(wildcard $(ROOT)/out/amd64-sdk/usr/lib/libSystem.B.dylib),$(ROOT)/out/amd64-sdk,$(SYSROOT_DIR))
SDK_DIR      ?= $(if $(EDEN_SDKROOT),$(EDEN_SDKROOT),$(_DEFAULT_SDK))
ARCH_CFLAGS  := -march=penryn -mno-avx -mno-avx2 -mno-fma \
	$(if $(wildcard $(SDK_DIR)/usr/include/c++/v1),,-isystem $(SDK_ARM64)/usr/include/c++/v1) \
	$(if $(wildcard $(SDK_DIR)/usr/include/unistd.h),,-isystem $(SDK_ARM64)/usr/include)
endif

LLVM_BUILD   := $(BUILD)/llvm-symbolize-$(ARCH_TAG)
OBJ_DIR      := $(BUILD)/obj-CoreSymbolication-$(ARCH_TAG)
OBJS         := $(patsubst src/%.cpp,$(OBJ_DIR)/%.o,$(SRCS))
FW_DIR       := $(SYSROOT_DIR)/System/Library/PrivateFrameworks/CoreSymbolication.framework
OUT_DYLIB    := $(OBJ_DIR)/CoreSymbolication

CXXFLAGS := \
	--target=$(TRIPLE) \
	--sysroot=$(SDK_DIR) \
	-mmacos-version-min=10.15 \
	-std=c++17 \
	-O2 \
	-fno-exceptions \
	-fno-rtti \
	-fblocks \
	-fvisibility=hidden \
	-fvisibility-inlines-hidden \
	-Wall -Wextra -Wno-unused-parameter -Wno-deprecated-declarations \
	$(ARCH_CFLAGS) \
	-I. \
	-Isrc \
	-I$(LLVM_BUILD)/include \
	-I$(ROOT)/Developer/Default.xctoolchain/llvm/llvm/include

LDFLAGS := \
	--target=$(TRIPLE) \
	--sysroot=$(SDK_DIR) \
	-mmacos-version-min=10.15 \
	--ld-path=$(LD) \
	-dynamiclib \
	-install_name $(INSTALL_NAME) \
	-current_version $(CURR_VER) \
	-compatibility_version $(COMPAT_VER) \
	-Wl,-exported_symbols_list,CoreSymbolication.exp \
	-Wl,-dead_strip \
	-F$(SYSROOT_DIR)/System/Library/Frameworks \
	-L$(SYSROOT_DIR)/usr/lib \
	-L$(SDK_DIR)/usr/lib

LLVM_LIB_PATHS := $(addprefix $(LLVM_BUILD)/lib/,$(LLVM_LIBS))

# Nothing else produces these, so build them before compiling against them.
LLVM_STAMP := $(LLVM_BUILD)/.eden-built
$(LLVM_STAMP):
	EDEN_BUILD_DIR=$(BUILD) sh $(ROOT)/tools/build-llvm-symbolize.sh --arch $(ARCH_TAG)
	touch $@
$(OBJS): | $(LLVM_STAMP)

.PHONY: build-arch
build-arch: $(OUT_DYLIB)
	@echo "=== [$(TARGET_ARCH)] Staging CoreSymbolication.framework -> $(FW_DIR) ==="
	@mkdir -p "$(FW_DIR)/Versions/A/Headers" "$(FW_DIR)/Versions/A/Resources"
	@install -m 755 "$(OUT_DYLIB)" "$(FW_DIR)/Versions/A/CoreSymbolication"
	@install -m 644 CoreSymbolication.h "$(FW_DIR)/Versions/A/Headers/CoreSymbolication.h"
	@install -m 644 Info.plist "$(FW_DIR)/Versions/A/Resources/Info.plist"
	@install -m 644 CoreSymbolication.tbd "$(FW_DIR)/Versions/A/CoreSymbolication.tbd"
	@ln -sfn A "$(FW_DIR)/Versions/Current"
	@ln -sfn Versions/Current/CoreSymbolication "$(FW_DIR)/CoreSymbolication"
	@ln -sfn Versions/Current/Headers "$(FW_DIR)/Headers"
	@ln -sfn Versions/Current/Resources "$(FW_DIR)/Resources"
	@ln -sfn Versions/Current/CoreSymbolication.tbd "$(FW_DIR)/CoreSymbolication.tbd"
	@echo "=== [$(TARGET_ARCH)] Verifying binary hygiene ==="
	@la=$$(lipo -archs "$(FW_DIR)/Versions/A/CoreSymbolication"); \
		if [ "$$la" != "$(LIPO_ARCH)" ]; then echo "FAIL: lipo=$$la want=$(LIPO_ARCH)" >&2; exit 1; fi
	@id=$$(otool -D "$(FW_DIR)/Versions/A/CoreSymbolication" | tail -n +2 | tr -d '[:space:]'); \
		if [ "$$id" != "$(INSTALL_NAME)" ]; then echo "FAIL: install_name=$$id want=$(INSTALL_NAME)" >&2; exit 1; fi
	@leaks=$$( { otool -D "$(FW_DIR)/Versions/A/CoreSymbolication" | tail -n +2; otool -L "$(FW_DIR)/Versions/A/CoreSymbolication" | tail -n +2; } | grep -E "/opt/homebrew|/usr/local|/Users/" || true ); \
		if [ -n "$$leaks" ]; then echo "FAIL: host leak: $$leaks" >&2; exit 1; fi
	@llvm_leaks=$$(nm -gU "$(FW_DIR)/Versions/A/CoreSymbolication" | grep -iE "llvm|__ZN|__ZT" || true); \
		if [ -n "$$llvm_leaks" ]; then echo "FAIL: leaked LLVM/C++ symbols: $$llvm_leaks" >&2; exit 1; fi
	@exp_cnt=$$(nm -gU "$(FW_DIR)/Versions/A/CoreSymbolication" | wc -l | tr -d ' '); \
		if [ "$$exp_cnt" -lt 50 ]; then echo "FAIL: too few exported symbols ($$exp_cnt)" >&2; exit 1; fi
	@echo "PASS [$(TARGET_ARCH)] CoreSymbolication.framework staged & hygiene verified (exports=$$exp_cnt)"

$(OBJ_DIR)/%.o: src/%.cpp CoreSymbolication.h src/cs_internal.h
	@mkdir -p "$(OBJ_DIR)"
	@CCACHE_DIR="$(BUILD)/ccache" MACOSX_DEPLOYMENT_TARGET= $(CXX) $(CXXFLAGS) -c $< -o $@

$(OUT_DYLIB): $(OBJS) CoreSymbolication.exp
	@if [ ! -f "$(LLVM_BUILD)/lib/libLLVMSymbolize.a" ]; then \
		echo "ERROR: Missing $(LLVM_BUILD)/lib/libLLVMSymbolize.a — run sh tools/build-llvm-symbolize.sh --arch $(TARGET_ARCH) first" >&2; \
		exit 1; \
	fi
	@echo "=== [$(TARGET_ARCH)] Linking CoreSymbolication ==="
	@MACOSX_DEPLOYMENT_TARGET= $(TC)/usr/bin/clang++ $(LDFLAGS) -o $@ $(OBJS) \
		$(foreach lib,$(LLVM_LIB_PATHS),$(if $(wildcard $(lib)),$(lib),)) \
		-framework CoreFoundation -lc++ -lSystem

clean:
	rm -rf "$(BUILD)/obj-CoreSymbolication-arm64" "$(BUILD)/obj-CoreSymbolication-amd64"
