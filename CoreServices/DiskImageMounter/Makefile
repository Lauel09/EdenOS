# SPDX-License-Identifier: MPL-2.0
# Makefile for /System/Library/CoreServices/DiskImageMounter.app (arm64 + amd64)

ARCH ?= arm64
ARCH_TAG := $(if $(filter x86_64,$(ARCH)),amd64,$(ARCH))
ROOT ?= $(abspath ../..)
BUILD ?= $(if $(EDEN_BUILD_DIR),$(EDEN_BUILD_DIR),$(abspath $(ROOT)/../build))
SYSROOT_DIR ?= $(if $(EDEN_SYSROOT),$(EDEN_SYSROOT),$(BUILD)/sysroot-$(ARCH_TAG))
_sysroot_for = $(if $(EDEN_SYSROOT),$(EDEN_SYSROOT),$(BUILD)/sysroot-$(1))
SYSROOT_ARM64 ?= $(call _sysroot_for,arm64)
SYSROOT_AMD64 ?= $(call _sysroot_for,amd64)
HOST_OS := $(shell uname -s)
TC_BIN := $(BUILD)/Developer/Platforms/EdenOS.platform/Developer/Toolchains/Default.xctoolchain/usr/bin
ifeq ($(HOST_OS),Darwin)
  HOST_SDK ?= $(shell xcrun --sdk macosx --show-sdk-path)
  CC ?= clang
  ARM64_TARGET := -arch arm64 -mmacosx-version-min=11.0
  AMD64_TARGET := -arch x86_64 -march=penryn -mno-avx -mno-avx2 -mno-fma -mmacosx-version-min=11.0
  LD_HOST_FLAGS :=
  LIPO ?= lipo
  OTOOL ?= otool
else
  HOST_SDK ?= $(BUILD)/Developer/Platforms/EdenOS.platform/Developer/SDKs/EdenOS.sdk
  CC ?= $(TC_BIN)/clang
  ARM64_TARGET := --target=arm64-apple-macos11.0
  AMD64_TARGET := --target=x86_64-apple-macos11.0 -march=penryn -mno-avx -mno-avx2 -mno-fma
  LD_HOST_FLAGS := --ld-path=$(TC_BIN)/ld64
  LIPO ?= $(TC_BIN)/lipo
  OTOOL ?= $(TC_BIN)/otool
endif
OBJ_DIR ?= $(BUILD)/obj-diskimagemounter

APP_REL = System/Library/CoreServices/DiskImageMounter.app
BIN_REL = $(APP_REL)/Contents/MacOS/DiskImageMounter
PLIST_REL = $(APP_REL)/Contents/Info.plist

COMMON_CFLAGS = -O2 -Wall -Wextra -Wno-deprecated-declarations -Wno-nullability-completeness \
                -fno-objc-arc -fno-autolink -isysroot "$(HOST_SDK)"

.PHONY: all stage stage-arm64 stage-amd64 arm64 amd64 verify clean

all: arm64 amd64
stage: all
stage-arm64: arm64
stage-amd64: amd64

arm64:
	@mkdir -p "$(OBJ_DIR)/arm64" "$(SYSROOT_ARM64)/$(APP_REL)/Contents/MacOS"
	$(CC) $(ARM64_TARGET) $(COMMON_CFLAGS) -c DiskImageMounter.m -o "$(OBJ_DIR)/arm64/DiskImageMounter.o"
	$(CC) $(ARM64_TARGET) $(COMMON_CFLAGS) -std=c11 -c hfs_extract.c -o "$(OBJ_DIR)/arm64/hfs_extract.o"
	$(CC) $(ARM64_TARGET) $(COMMON_CFLAGS) -std=c11 -c macho_arch.c -o "$(OBJ_DIR)/arm64/macho_arch.o"
	$(CC) $(ARM64_TARGET) $(COMMON_CFLAGS) -std=c11 -Wno-sign-compare \
		-I"$(ROOT)/Libraries/libfuse/include" -I"$(ROOT)/Libraries/zlib" -I"$(ROOT)/contrib/lzfse/src" \
		-c dmg_fuse.c -o "$(OBJ_DIR)/arm64/dmg_fuse.o"
	$(CC) $(ARM64_TARGET) $(LD_HOST_FLAGS) -fno-autolink \
		-Wl,-syslibroot,"$(SYSROOT_ARM64)" \
		-F"$(SYSROOT_ARM64)/System/Library/Frameworks" \
		-F"$(SYSROOT_ARM64)/System/Library/Frameworks/CoreServices.framework/Versions/A/Frameworks" \
		-L"$(SYSROOT_ARM64)/usr/lib" -L"$(SYSROOT_ARM64)/usr/lib/system" \
		"$(OBJ_DIR)/arm64/DiskImageMounter.o" \
		"$(OBJ_DIR)/arm64/hfs_extract.o" \
		"$(OBJ_DIR)/arm64/macho_arch.o" \
		"$(OBJ_DIR)/arm64/dmg_fuse.o" \
		-framework AppKit -framework Foundation -framework CoreFoundation \
		-framework CoreServices -framework LaunchServices -framework DiskArbitration \
		-lfuse -llzfse -lz.1 -lbz2.1.0 -lobjc -lSystem \
		-o "$(SYSROOT_ARM64)/$(BIN_REL)"
	chmod 0755 "$(SYSROOT_ARM64)/$(BIN_REL)"
	cp -f Info.plist "$(SYSROOT_ARM64)/$(PLIST_REL)"
	chmod 0644 "$(SYSROOT_ARM64)/$(PLIST_REL)"

amd64:
	@mkdir -p "$(OBJ_DIR)/amd64" "$(SYSROOT_AMD64)/$(APP_REL)/Contents/MacOS"
	$(CC) $(AMD64_TARGET) $(COMMON_CFLAGS) -c DiskImageMounter.m -o "$(OBJ_DIR)/amd64/DiskImageMounter.o"
	$(CC) $(AMD64_TARGET) $(COMMON_CFLAGS) -std=c11 -c hfs_extract.c -o "$(OBJ_DIR)/amd64/hfs_extract.o"
	$(CC) $(AMD64_TARGET) $(COMMON_CFLAGS) -std=c11 -c macho_arch.c -o "$(OBJ_DIR)/amd64/macho_arch.o"
	$(CC) $(AMD64_TARGET) $(COMMON_CFLAGS) -std=c11 -Wno-sign-compare \
		-I"$(ROOT)/Libraries/libfuse/include" -I"$(ROOT)/Libraries/zlib" -I"$(ROOT)/contrib/lzfse/src" \
		-c dmg_fuse.c -o "$(OBJ_DIR)/amd64/dmg_fuse.o"
	$(CC) $(AMD64_TARGET) $(LD_HOST_FLAGS) -fno-autolink \
		-Wl,-syslibroot,"$(SYSROOT_AMD64)" \
		-F"$(SYSROOT_AMD64)/System/Library/Frameworks" \
		-F"$(SYSROOT_AMD64)/System/Library/Frameworks/CoreServices.framework/Versions/A/Frameworks" \
		-L"$(SYSROOT_AMD64)/usr/lib" -L"$(SYSROOT_AMD64)/usr/lib/system" \
		"$(OBJ_DIR)/amd64/DiskImageMounter.o" \
		"$(OBJ_DIR)/amd64/hfs_extract.o" \
		"$(OBJ_DIR)/amd64/macho_arch.o" \
		"$(OBJ_DIR)/amd64/dmg_fuse.o" \
		-framework AppKit -framework Foundation -framework CoreFoundation \
		-framework CoreServices -framework LaunchServices -framework DiskArbitration \
		-lfuse -llzfse -lz.1 -lbz2.1.0 -lobjc -lSystem \
		-o "$(SYSROOT_AMD64)/$(BIN_REL)"
	chmod 0755 "$(SYSROOT_AMD64)/$(BIN_REL)"
	cp -f Info.plist "$(SYSROOT_AMD64)/$(PLIST_REL)"
	chmod 0644 "$(SYSROOT_AMD64)/$(PLIST_REL)"

verify:
	@echo "=== arm64 DiskImageMounter ==="
	@$(LIPO) -archs "$(SYSROOT_ARM64)/$(BIN_REL)"
	@$(OTOOL) -L "$(SYSROOT_ARM64)/$(BIN_REL)"
	@echo "=== amd64 DiskImageMounter ==="
	@$(LIPO) -archs "$(SYSROOT_AMD64)/$(BIN_REL)"
	@$(OTOOL) -L "$(SYSROOT_AMD64)/$(BIN_REL)"

clean:
	rm -rf "$(OBJ_DIR)" "$(SYSROOT_ARM64)/$(APP_REL)" "$(SYSROOT_AMD64)/$(APP_REL)"
