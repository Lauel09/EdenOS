# SPDX-License-Identifier: MPL-2.0
# /System/Library/Frameworks/ServiceManagement.framework/Versions/A/ServiceManagement

ARCH ?= arm64
ROOT := $(abspath $(CURDIR)/../..)
BUILD_ROOT ?= $(abspath $(ROOT)/../build)
TC := $(BUILD_ROOT)/Developer/Platforms/EdenOS.platform/Developer/Toolchains/Default.xctoolchain/usr/bin

ifeq ($(ARCH),arm64)
  TARGET_TRIPLE := aarch64-apple-darwin19
  EXTRA_CFLAGS :=
  SYSROOT_DIR ?= $(BUILD_ROOT)/sysroot-arm64
  EDEN_SDKROOT ?= $(or $(realpath $(BUILD_ROOT)/Developer/Platforms/EdenOS.platform/Developer/SDKs/EdenOS-arm64.sdk/usr/include/../..),$(BUILD_ROOT)/Developer/Platforms/EdenOS.platform/Developer/SDKs/ravynOS-arm64.sdk)
  OBJ_ARCH := arm64
else ifneq ($(filter $(ARCH),amd64 x86_64),)
  TARGET_TRIPLE := x86_64-apple-darwin19
  EXTRA_CFLAGS := -march=penryn -mno-avx -mno-avx2 -mno-fma
  SYSROOT_DIR ?= $(BUILD_ROOT)/sysroot-amd64
  EDEN_SDKROOT ?= $(BUILD_ROOT)/Developer/Platforms/EdenOS.platform/Developer/SDKs/EdenOS-amd64.sdk
  OBJ_ARCH := amd64
else
  $(error Unsupported ARCH=$(ARCH); use arm64, amd64, or x86_64)
endif

ifneq ($(filter $(ARCH),amd64 x86_64),)
ifeq ($(strip $(EDEN_SDKROOT)),)
$(error ServiceManagement: amd64 SDK missing (refusing to fall back to arm64))
endif
ifeq ($(wildcard $(EDEN_SDKROOT)/usr/include),)
$(error ServiceManagement: amd64 SDK missing or empty at '$(EDEN_SDKROOT)' (refusing to fall back to arm64))
endif
ifeq ($(shell test -L "$(EDEN_SDKROOT)" && echo yes),yes)
$(error ServiceManagement: amd64 SDK must not be a symlink: '$(EDEN_SDKROOT)')
endif
endif

CC := $(TC)/clang
LD := $(TC)/ld64

FRAMEWORK := ServiceManagement
OBJ_DIR := $(BUILD_ROOT)/obj-servicemanagement-$(OBJ_ARCH)
FW_STAGE := $(OBJ_DIR)/$(FRAMEWORK).framework
FW_VER := $(FW_STAGE)/Versions/A
TARGET := $(FW_VER)/$(FRAMEWORK)

HEADERS := ServiceManagement.h SMErrors.h SMLoginItem.h SMAppService.h

CFLAGS := --target=$(TARGET_TRIPLE) --sysroot=$(EDEN_SDKROOT) -mmacos-version-min=10.15 \
          -fobjc-arc -O2 -Wall -Wextra -fPIC -fvisibility=hidden $(EXTRA_CFLAGS) \
          -Wno-incompatible-sysroot -Wno-nullability-completeness \
          -I$(CURDIR) -I$(OBJ_DIR)/inc -F$(SYSROOT_DIR)/System/Library/Frameworks

LDFLAGS := --target=$(TARGET_TRIPLE) --sysroot=$(SYSROOT_DIR) -mmacos-version-min=10.15 \
           --ld-path=$(LD) $(EXTRA_CFLAGS) -dynamiclib \
           -Wl,-syslibroot,$(SYSROOT_DIR) \
           -install_name /System/Library/Frameworks/ServiceManagement.framework/Versions/A/ServiceManagement \
           -Wl,-compatibility_version,1.0.0 -Wl,-current_version,3089.0.11 \
           -L$(SYSROOT_DIR)/usr/lib -L$(SYSROOT_DIR)/usr/lib/system \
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
	@_sdk_rc=0; \
	sh "$(ROOT)/tools/lib/sdk-guard.sh" "$(EDEN_SDKROOT)" "$(OBJ_ARCH)" "ServiceManagement" || _sdk_rc=$$?; \
	if [ "$$_sdk_rc" -eq 1 ]; then exit 1; fi; \
	_sdk_ok=0; \
	if [ "$$_sdk_rc" -eq 0 ]; then _sdk_ok=1; fi; \
		if [ "$$_sdk_ok" = "1" ]; then \
			mkdir -p "$(EDEN_SDKROOT)/System/Library/Frameworks"; \
			rm -rf "$(EDEN_SDKROOT)/System/Library/Frameworks/$(FRAMEWORK).framework"; \
			cp -Rf $(FW_STAGE) "$(EDEN_SDKROOT)/System/Library/Frameworks/"; \
		fi;

clean:
	rm -rf $(OBJ_DIR)
