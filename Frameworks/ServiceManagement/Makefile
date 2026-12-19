# SPDX-License-Identifier: MPL-2.0
# /System/Library/Frameworks/ServiceManagement.framework/Versions/A/ServiceManagement

ARCH ?= arm64
ifeq ($(ARCH),amd64)
  CLANG_ARCH := x86_64
  EXTRA_CFLAGS := -mno-avx -mno-avx2
else
  CLANG_ARCH := arm64
  EXTRA_CFLAGS :=
endif

ROOT := $(abspath $(CURDIR)/../..)
BUILD_ROOT := $(abspath $(ROOT)/../build)
SYSROOT := $(BUILD_ROOT)/sysroot-$(ARCH)
SDK_DIR := $(BUILD_ROOT)/Developer/Platforms/EdenOS.platform/Developer/SDKs/ravynOS-arm64.sdk
HOST_SDK := $(shell xcrun --show-sdk-path)

FRAMEWORK := ServiceManagement
OBJ_DIR := $(BUILD_ROOT)/obj-servicemanagement-$(ARCH)
FW_STAGE := $(OBJ_DIR)/$(FRAMEWORK).framework
FW_VER := $(FW_STAGE)/Versions/A
TARGET := $(FW_VER)/$(FRAMEWORK)

HEADERS := ServiceManagement.h SMErrors.h SMLoginItem.h SMAppService.h

CFLAGS := -arch $(CLANG_ARCH) -isysroot $(HOST_SDK) -mmacosx-version-min=10.15 \
          -fobjc-arc -O2 -Wall -Wextra -fPIC -fvisibility=hidden $(EXTRA_CFLAGS) \
          -I$(CURDIR) -I$(OBJ_DIR)/inc

LDFLAGS := -arch $(CLANG_ARCH) -isysroot $(HOST_SDK) -mmacosx-version-min=10.15 \
           -dynamiclib \
           -install_name /System/Library/Frameworks/ServiceManagement.framework/Versions/A/ServiceManagement \
           -compatibility_version 1.0.0 -current_version 3089.0.11 \
           -F$(SYSROOT)/System/Library/Frameworks \
           -framework Foundation -framework CoreFoundation

.PHONY: all install clean

all: $(TARGET)

$(OBJ_DIR):
	mkdir -p $(OBJ_DIR)/inc/$(FRAMEWORK) $(FW_VER)/Headers $(FW_VER)/Resources
	for h in $(HEADERS); do cp -f $(CURDIR)/$$h $(OBJ_DIR)/inc/$(FRAMEWORK)/$$h; done

$(OBJ_DIR)/ServiceManagement.o: ServiceManagement.m $(HEADERS) | $(OBJ_DIR)
	clang $(CFLAGS) -c ServiceManagement.m -o $@

$(TARGET): $(OBJ_DIR)/ServiceManagement.o Info.plist
	clang $(LDFLAGS) -o $@ $(OBJ_DIR)/ServiceManagement.o
	codesign -s - --force $@
	for h in $(HEADERS); do cp -f $(CURDIR)/$$h $(FW_VER)/Headers/$$h; done
	cp -f Info.plist $(FW_VER)/Resources/Info.plist
	ln -sf A $(FW_STAGE)/Versions/Current
	ln -sf Versions/Current/$(FRAMEWORK) $(FW_STAGE)/$(FRAMEWORK)
	ln -sf Versions/Current/Headers $(FW_STAGE)/Headers
	ln -sf Versions/Current/Resources $(FW_STAGE)/Resources

install: $(TARGET)
	mkdir -p $(SYSROOT)/System/Library/Frameworks
	rm -rf $(SYSROOT)/System/Library/Frameworks/$(FRAMEWORK).framework
	cp -Rf $(FW_STAGE) $(SYSROOT)/System/Library/Frameworks/
	if [ -d "$(SDK_DIR)" ] && [ "$(ARCH)" = "arm64" ]; then \
		mkdir -p "$(SDK_DIR)/System/Library/Frameworks"; \
		rm -rf "$(SDK_DIR)/System/Library/Frameworks/$(FRAMEWORK).framework"; \
		cp -Rf $(FW_STAGE) "$(SDK_DIR)/System/Library/Frameworks/"; \
	fi

clean:
	rm -rf $(OBJ_DIR)
