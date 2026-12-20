# SPDX-License-Identifier: MPL-2.0
# Build and stage UserNotifications.framework for arm64 or amd64.

ARCH ?= arm64
BUILD_DIR := $(abspath $(CURDIR)/../../../build)
TC := $(BUILD_DIR)/Developer/Platforms/EdenOS.platform/Developer/Toolchains/Default.xctoolchain/usr/bin
SDK_ARM64 := $(BUILD_DIR)/Developer/Platforms/EdenOS.platform/Developer/SDKs/EdenOS-arm64.sdk

ifeq ($(ARCH),arm64)
  SYSROOT_DIR := $(BUILD_DIR)/sysroot-arm64
  OBJ_DIR := $(BUILD_DIR)/obj/UserNotifications-arm64
  TARGET_FLAGS := --target=aarch64-apple-darwin19 -mmacos-version-min=10.15 \
                  --sysroot=$(SDK_ARM64) -isysroot $(SDK_ARM64)
  LINK_DIRS := -L$(SYSROOT_DIR)/usr/lib -F$(SYSROOT_DIR)/System/Library/Frameworks
  STAGE_DIRS := $(SYSROOT_DIR) $(SDK_ARM64)
else ifeq ($(ARCH),amd64)
  SYSROOT_DIR := $(BUILD_DIR)/sysroot-amd64
  OBJ_DIR := $(BUILD_DIR)/obj/UserNotifications-amd64
  TARGET_FLAGS := --target=x86_64-apple-darwin19 -mmacos-version-min=10.15 \
                  --sysroot=$(SYSROOT_DIR) -isysroot $(SYSROOT_DIR) \
                  -isystem $(SDK_ARM64)/usr/include
  LINK_DIRS := -L$(SYSROOT_DIR)/usr/lib -L$(SYSROOT_DIR)/usr/lib/system -F$(SYSROOT_DIR)/System/Library/Frameworks
  STAGE_DIRS := $(SYSROOT_DIR)
else ifeq ($(ARCH),x86_64)
  SYSROOT_DIR := $(BUILD_DIR)/sysroot-amd64
  OBJ_DIR := $(BUILD_DIR)/obj/UserNotifications-amd64
  TARGET_FLAGS := --target=x86_64-apple-darwin19 -mmacos-version-min=10.15 \
                  --sysroot=$(SYSROOT_DIR) -isysroot $(SYSROOT_DIR) \
                  -isystem $(SDK_ARM64)/usr/include
  LINK_DIRS := -L$(SYSROOT_DIR)/usr/lib -L$(SYSROOT_DIR)/usr/lib/system -F$(SYSROOT_DIR)/System/Library/Frameworks
  STAGE_DIRS := $(SYSROOT_DIR)
else
  $(error Unsupported ARCH=$(ARCH); use arm64 or amd64)
endif

CC := $(TC)/clang
INSTALL_NAME := /System/Library/Frameworks/UserNotifications.framework/Versions/A/UserNotifications

CFLAGS := $(TARGET_FLAGS) -O2 -fPIC -fblocks -Wall -Wextra -Wno-nullability-completeness \
          -I$(CURDIR) -F$(SYSROOT_DIR)/System/Library/Frameworks
LDFLAGS := $(TARGET_FLAGS) $(LINK_DIRS) -dynamiclib \
           -install_name $(INSTALL_NAME) \
           -Wl,-compatibility_version,1.0.0 -Wl,-current_version,1.0.0 \
           -framework Foundation -framework CoreFoundation -lobjc -lSystem

DYLIB := $(OBJ_DIR)/UserNotifications.framework/Versions/A/UserNotifications

.PHONY: all install clean

all: $(DYLIB)

$(OBJ_DIR):
	mkdir -p $(OBJ_DIR)/UserNotifications.framework/Versions/A/Headers \
	         $(OBJ_DIR)/UserNotifications.framework/Versions/A/Resources

$(OBJ_DIR)/UserNotifications.o: $(CURDIR)/UserNotifications.m $(CURDIR)/UserNotifications.h | $(OBJ_DIR)
	$(CC) $(CFLAGS) -c $< -o $@

$(DYLIB): $(OBJ_DIR)/UserNotifications.o | $(OBJ_DIR)
	$(CC) $< $(LDFLAGS) -o $@
	cp -f $(CURDIR)/UserNotifications.h $(OBJ_DIR)/UserNotifications.framework/Versions/A/Headers/
	cp -f $(CURDIR)/Info.plist $(OBJ_DIR)/UserNotifications.framework/Versions/A/Resources/
	ln -sfn A $(OBJ_DIR)/UserNotifications.framework/Versions/Current
	ln -sfn Versions/Current/Headers $(OBJ_DIR)/UserNotifications.framework/Headers
	ln -sfn Versions/Current/Resources $(OBJ_DIR)/UserNotifications.framework/Resources
	ln -sfn Versions/Current/UserNotifications $(OBJ_DIR)/UserNotifications.framework/UserNotifications

install: $(DYLIB)
	for d in $(STAGE_DIRS); do \
	  mkdir -p "$$d/System/Library/Frameworks"; \
	  rm -rf "$$d/System/Library/Frameworks/UserNotifications.framework"; \
	  cp -Rf $(OBJ_DIR)/UserNotifications.framework "$$d/System/Library/Frameworks/"; \
	done

clean:
	rm -rf $(OBJ_DIR)
