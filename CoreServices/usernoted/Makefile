# SPDX-License-Identifier: MPL-2.0
# Build and stage /System/Library/CoreServices/usernoted and com.apple.usernoted.plist
# for arm64 or amd64.

ARCH ?= arm64
BUILD_DIR := $(if $(EDEN_BUILD_DIR),$(EDEN_BUILD_DIR),$(abspath $(CURDIR)/../../../build))
TC := $(BUILD_DIR)/Developer/Platforms/EdenOS.platform/Developer/Toolchains/Default.xctoolchain/usr/bin
SDK_ARM64 := $(if $(wildcard $(BUILD_DIR)/Developer/Platforms/EdenOS.platform/Developer/SDKs/EdenOS-arm64.sdk/usr/include),$(BUILD_DIR)/Developer/Platforms/EdenOS.platform/Developer/SDKs/EdenOS-arm64.sdk,$(if $(wildcard $(BUILD_DIR)/Developer/Platforms/EdenOS.platform/Developer/SDKs/ravynOS-arm64.sdk/usr/include),$(BUILD_DIR)/Developer/Platforms/EdenOS.platform/Developer/SDKs/ravynOS-arm64.sdk,$(BUILD_DIR)/Developer/Platforms/EdenOS.platform/Developer/SDKs/EdenOS.sdk))
SDK_AMD64 := $(abspath $(CURDIR)/../../out/amd64-sdk)
SQLITE_DIR := $(abspath $(CURDIR)/../../contrib/sqlite3)

ifeq ($(ARCH),arm64)
  SYSROOT_DIR ?= $(BUILD_DIR)/sysroot-arm64
  OBJ_DIR := $(BUILD_DIR)/obj/usernoted-arm64
  SDK_DIR := $(if $(EDEN_SDKROOT),$(EDEN_SDKROOT),$(SDK_ARM64))
  TARGET_FLAGS := --target=aarch64-apple-darwin19 -mmacos-version-min=10.15 \
                  --sysroot=$(SDK_DIR) -isysroot $(SDK_DIR)
  LINK_DIRS := -L$(SYSROOT_DIR)/usr/lib
else ifeq ($(ARCH),amd64)
  SYSROOT_DIR ?= $(BUILD_DIR)/sysroot-amd64
  OBJ_DIR := $(BUILD_DIR)/obj/usernoted-amd64
  SDK_DIR := $(if $(EDEN_SDKROOT),$(EDEN_SDKROOT),$(if $(wildcard $(SDK_AMD64)/usr/lib/libSystem.B.dylib),$(SDK_AMD64),$(SYSROOT_DIR)))
  TARGET_FLAGS := --target=x86_64-apple-darwin19 -mmacos-version-min=10.15 \
                  -march=penryn -mno-avx -mno-avx2 -mno-fma \
                  --sysroot=$(SDK_DIR) -isysroot $(SDK_DIR) \
                  $(if $(wildcard $(SDK_DIR)/usr/include/unistd.h),,-isystem $(SDK_ARM64)/usr/include)
  LINK_DIRS := -L$(SYSROOT_DIR)/usr/lib -L$(SYSROOT_DIR)/usr/lib/system -L$(SDK_DIR)/usr/lib/system
else ifeq ($(ARCH),x86_64)
  SYSROOT_DIR ?= $(BUILD_DIR)/sysroot-amd64
  OBJ_DIR := $(BUILD_DIR)/obj/usernoted-amd64
  SDK_DIR := $(if $(EDEN_SDKROOT),$(EDEN_SDKROOT),$(if $(wildcard $(SDK_AMD64)/usr/lib/libSystem.B.dylib),$(SDK_AMD64),$(SYSROOT_DIR)))
  TARGET_FLAGS := --target=x86_64-apple-darwin19 -mmacos-version-min=10.15 \
                  -march=penryn -mno-avx -mno-avx2 -mno-fma \
                  --sysroot=$(SDK_DIR) -isysroot $(SDK_DIR) \
                  $(if $(wildcard $(SDK_DIR)/usr/include/unistd.h),,-isystem $(SDK_ARM64)/usr/include)
  LINK_DIRS := -L$(SYSROOT_DIR)/usr/lib -L$(SYSROOT_DIR)/usr/lib/system -L$(SDK_DIR)/usr/lib/system
else
  $(error Unsupported ARCH=$(ARCH); use arm64 or amd64)
endif

CC := $(TC)/clang

CFLAGS := $(TARGET_FLAGS) -std=c11 -O2 -Wall -Wextra -fblocks \
          -I$(CURDIR) -I$(SQLITE_DIR) -I$(SYSROOT_DIR)/usr/include \
          -DSQLITE_THREADSAFE=1 -DUSE_PREAD=1 -DHAVE_USLEEP=1
LDFLAGS := $(TARGET_FLAGS) $(LINK_DIRS) -lSystem -lpthread

BIN := $(OBJ_DIR)/usernoted
OBJS := $(OBJ_DIR)/main.o $(OBJ_DIR)/store.o

# Link in-tree /usr/lib/libsqlite3.dylib when staged in sysroot; otherwise
# compile directly from in-tree contrib/sqlite3/sqlite3.c (zero duplicate vendoring).
ifneq ($(wildcard $(SYSROOT_DIR)/usr/lib/libsqlite3.dylib),)
  LDFLAGS += -lsqlite3
else
  OBJS += $(OBJ_DIR)/sqlite3.o
endif

.PHONY: all install clean

all: $(BIN)

$(OBJ_DIR):
	mkdir -p $(OBJ_DIR)

$(OBJ_DIR)/main.o: $(CURDIR)/main.c $(CURDIR)/usernoted_proto.h $(CURDIR)/store.h | $(OBJ_DIR)
	$(CC) $(CFLAGS) -c $< -o $@

$(OBJ_DIR)/store.o: $(CURDIR)/store.c $(CURDIR)/store.h | $(OBJ_DIR)
	$(CC) $(CFLAGS) -c $< -o $@

$(OBJ_DIR)/sqlite3.o: $(SQLITE_DIR)/sqlite3.c | $(OBJ_DIR)
	$(CC) $(TARGET_FLAGS) -O2 -w \
	      -DSQLITE_THREADSAFE=1 -DUSE_PREAD=1 -DHAVE_USLEEP=1 -c $< -o $@

$(BIN): $(OBJS)
	$(CC) $(OBJS) $(LDFLAGS) -o $@

install: $(BIN)
	mkdir -p $(SYSROOT_DIR)/System/Library/CoreServices $(SYSROOT_DIR)/System/Library/LaunchDaemons
	cp -f $(BIN) $(SYSROOT_DIR)/System/Library/CoreServices/usernoted
	chmod 0755 $(SYSROOT_DIR)/System/Library/CoreServices/usernoted
	cp -f $(CURDIR)/com.apple.usernoted.plist $(SYSROOT_DIR)/System/Library/LaunchDaemons/com.apple.usernoted.plist
	chmod 0644 $(SYSROOT_DIR)/System/Library/LaunchDaemons/com.apple.usernoted.plist

clean:
	rm -rf $(OBJ_DIR)
