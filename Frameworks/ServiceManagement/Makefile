# SPDX-License-Identifier: MPL-2.0
# /System/Library/Frameworks/ServiceManagement.framework/Versions/A/ServiceManagement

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
_TC_BASE := $(BUILD_ROOT)/Developer/Platforms/EdenOS.platform/Developer/Toolchains/Default.xctoolchain
ifeq ($(wildcard $(_TC_BASE)/usr/bin/clang),)
  _TC_BASE := $(BUILD_ROOT)/Developer/Platforms/ravynOS.platform/Developer/Toolchains/Default.xctoolchain
endif
TC := $(_TC_BASE)/usr/bin
SDK_ARM64 := $(BUILD_ROOT)/Developer/Platforms/EdenOS.platform/Developer/SDKs/ravynOS-arm64.sdk
SYSROOT_DIR ?= $(if $(EDEN_SYSROOT),$(EDEN_SYSROOT),$(BUILD_ROOT)/sysroot-$(ARCH_TAG))
OBJ_ARCH := $(ARCH_TAG)

ifeq ($(ARCH_TAG),arm64)
  TARGET_TRIPLE := aarch64-apple-darwin19
  EXTRA_CFLAGS :=
  SDK_DIR := $(if $(EDEN_SDKROOT),$(EDEN_SDKROOT),$(SDK_ARM64))
else
  TARGET_TRIPLE := x86_64-apple-darwin19
  _DEF_SDK_AMD64 := $(if $(wildcard $(ROOT)/out/amd64-sdk/usr/lib/libSystem.B.dylib),$(ROOT)/out/amd64-sdk,$(SYSROOT_DIR))
  SDK_DIR := $(if $(EDEN_SDKROOT),$(EDEN_SDKROOT),$(_DEF_SDK_AMD64))
  EXTRA_CFLAGS := -march=penryn -mno-avx -mno-avx2 -mno-fma \
                  $(if $(wildcard $(SDK_DIR)/usr/include/unistd.h),,-isystem $(SDK_ARM64)/usr/include) \
                  $(if $(wildcard $(SDK_DIR)/System/Library/Frameworks/Foundation.framework/Headers/Foundation.h),,-iframework $(SDK_ARM64)/System/Library/Frameworks)
endif

CC := $(TC)/clang
LD := $(TC)/ld64

FRAMEWORK := ServiceManagement
OBJ_DIR := $(BUILD_ROOT)/obj-servicemanagement-$(OBJ_ARCH)
FW_STAGE := $(OBJ_DIR)/$(FRAMEWORK).framework
FW_VER := $(FW_STAGE)/Versions/A
TARGET := $(FW_VER)/$(FRAMEWORK)

HEADERS := ServiceManagement.h SMErrors.h SMLoginItem.h SMAppService.h

CFLAGS := --target=$(TARGET_TRIPLE) --sysroot=$(SDK_DIR) -mmacos-version-min=10.15 \
          -fobjc-arc -O2 -Wall -Wextra -fPIC -fvisibility=hidden $(EXTRA_CFLAGS) \
          -Wno-incompatible-sysroot -Wno-nullability-completeness \
          -I$(CURDIR) -I$(OBJ_DIR)/inc -F$(SYSROOT_DIR)/System/Library/Frameworks

LDFLAGS := --target=$(TARGET_TRIPLE) --sysroot=$(SYSROOT_DIR) -mmacos-version-min=10.15 \
           --ld-path=$(LD) $(EXTRA_CFLAGS) -dynamiclib \
           -Wl,-syslibroot,$(SYSROOT_DIR) \
           -install_name /System/Library/Frameworks/ServiceManagement.framework/Versions/A/ServiceManagement \
           -Wl,-compatibility_version,1.0.0 -Wl,-current_version,3089.0.11 \
           -L$(SYSROOT_DIR)/usr/lib -L$(SYSROOT_DIR)/usr/lib/system -L$(SDK_DIR)/usr/lib \
           -F$(SYSROOT_DIR)/System/Library/Frameworks \
           -framework Foundation -framework CoreFoundation -lobjc -lSystem

.PHONY: all install clean

all: $(TARGET)

$(OBJ_DIR):
	mkdir -p $(OBJ_DIR)/inc/$(FRAMEWORK) $(FW_VER)/Headers $(FW_VER)/Resources
	for h in $(HEADERS); do cp -f $(CURDIR)/$$h $(OBJ_DIR)/inc/$(FRAMEWORK)/$$h; done

$(OBJ_DIR)/ServiceManagement.o: ServiceManagement.m $(HEADERS) | $(OBJ_DIR)
	$(CC) $(CFLAGS) -c ServiceManagement.m -o $@

$(TARGET): $(OBJ_DIR)/ServiceManagement.o Info.plist
	$(CC) $(LDFLAGS) -o $@ $(OBJ_DIR)/ServiceManagement.o
	for h in $(HEADERS); do cp -f $(CURDIR)/$$h $(FW_VER)/Headers/$$h; done
	cp -f Info.plist $(FW_VER)/Resources/Info.plist
	ln -sfn A $(FW_STAGE)/Versions/Current
	ln -sfn Versions/Current/$(FRAMEWORK) $(FW_STAGE)/$(FRAMEWORK)
	ln -sfn Versions/Current/Headers $(FW_STAGE)/Headers
	ln -sfn Versions/Current/Resources $(FW_STAGE)/Resources

install: $(TARGET)
	mkdir -p "$(SYSROOT_DIR)/System/Library/Frameworks"
	rm -rf "$(SYSROOT_DIR)/System/Library/Frameworks/$(FRAMEWORK).framework"
	cp -Rf $(FW_STAGE) "$(SYSROOT_DIR)/System/Library/Frameworks/"
	@if [ -z "$(EDEN_SYSROOT)" ] && [ -d "$(SDK_DIR)" ]; then \
		sdk_real=$$(cd "$(SDK_DIR)" && pwd -P); \
		if [ "$(OBJ_ARCH)" = "arm64" ] || ! printf '%s\n' "$$sdk_real" | grep -q "arm64"; then \
			mkdir -p "$(SDK_DIR)/System/Library/Frameworks"; \
			rm -rf "$(SDK_DIR)/System/Library/Frameworks/$(FRAMEWORK).framework"; \
			cp -Rf $(FW_STAGE) "$(SDK_DIR)/System/Library/Frameworks/"; \
		fi; \
	fi

clean:
	rm -rf $(OBJ_DIR)
