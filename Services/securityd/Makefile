# SPDX-License-Identifier: MPL-2.0
# Build and stage /usr/libexec/securityd and com.apple.securityd.plist for arm64 or amd64.

ARCH ?= arm64
ifeq ($(ARCH),arm64)
  TARGET_ARCH := arm64
  TARGET_TRIPLE := arm64-apple-macos14.0
  SYSROOT_DIR := $(abspath $(CURDIR)/../../../build/sysroot-arm64)
  OBJ_DIR := $(abspath $(CURDIR)/../../../build/obj/securityd-arm64)
else ifeq ($(ARCH),amd64)
  TARGET_ARCH := x86_64
  TARGET_TRIPLE := x86_64-apple-macos14.0
  SYSROOT_DIR := $(abspath $(CURDIR)/../../../build/sysroot-amd64)
  OBJ_DIR := $(abspath $(CURDIR)/../../../build/obj/securityd-amd64)
else ifeq ($(ARCH),x86_64)
  TARGET_ARCH := x86_64
  TARGET_TRIPLE := x86_64-apple-macos14.0
  SYSROOT_DIR := $(abspath $(CURDIR)/../../../build/sysroot-amd64)
  OBJ_DIR := $(abspath $(CURDIR)/../../../build/obj/securityd-amd64)
else
  $(error Unsupported ARCH=$(ARCH); use arm64 or amd64)
endif

HOST_OS := $(shell uname -s)
BUILD_ROOT := $(abspath $(CURDIR)/../../../build)
TC_BIN := $(BUILD_ROOT)/Developer/Platforms/EdenOS.platform/Developer/Toolchains/Default.xctoolchain/usr/bin
ifeq ($(HOST_OS),Darwin)
  SDKROOT ?= $(shell xcrun --show-sdk-path)
  CC ?= clang
  LD_HOST_FLAGS :=
else
  SDKROOT ?= $(BUILD_ROOT)/Developer/Platforms/EdenOS.platform/Developer/SDKs/EdenOS.sdk
  CC ?= $(TC_BIN)/clang
  LD_HOST_FLAGS := --ld-path=$(TC_BIN)/ld64
endif
SQLITE_DIR := $(abspath $(CURDIR)/../../contrib/sqlite3)

CFLAGS := -target $(TARGET_TRIPLE) -isysroot $(SDKROOT) -O2 -Wall -Wextra \
          -I$(CURDIR) -I$(SQLITE_DIR) -I$(SYSROOT_DIR)/usr/include \
          -DSQLITE_THREADSAFE=1 -DUSE_PREAD=1 -DHAVE_USLEEP=1
LDFLAGS := -target $(TARGET_TRIPLE) $(LD_HOST_FLAGS) -isysroot $(SDKROOT) \
           -L$(SYSROOT_DIR)/usr/lib -lcrypto -lpthread

BIN := $(OBJ_DIR)/securityd
OBJS := $(OBJ_DIR)/securityd.o $(OBJ_DIR)/securityd_store.o $(OBJ_DIR)/sqlite3.o

.PHONY: all install clean

all: $(BIN)

$(OBJ_DIR):
	mkdir -p $(OBJ_DIR)

$(OBJ_DIR)/securityd.o: $(CURDIR)/securityd.c $(CURDIR)/securityd_proto.h $(CURDIR)/securityd_store.h | $(OBJ_DIR)
	$(CC) $(CFLAGS) -c $< -o $@

$(OBJ_DIR)/securityd_store.o: $(CURDIR)/securityd_store.c $(CURDIR)/securityd_store.h | $(OBJ_DIR)
	$(CC) $(CFLAGS) -c $< -o $@

$(OBJ_DIR)/sqlite3.o: $(SQLITE_DIR)/sqlite3.c | $(OBJ_DIR)
	$(CC) -target $(TARGET_TRIPLE) -isysroot $(SDKROOT) -O2 -w \
	      -DSQLITE_THREADSAFE=1 -DUSE_PREAD=1 -DHAVE_USLEEP=1 -c $< -o $@

$(BIN): $(OBJS)
	$(CC) $(OBJS) $(LDFLAGS) -o $@

install: $(BIN)
	mkdir -p $(SYSROOT_DIR)/usr/libexec $(SYSROOT_DIR)/System/Library/LaunchDaemons
	cp -f $(BIN) $(SYSROOT_DIR)/usr/libexec/securityd
	chmod 0755 $(SYSROOT_DIR)/usr/libexec/securityd
	cp -f $(CURDIR)/com.apple.securityd.plist $(SYSROOT_DIR)/System/Library/LaunchDaemons/com.apple.securityd.plist
	chmod 0644 $(SYSROOT_DIR)/System/Library/LaunchDaemons/com.apple.securityd.plist

clean:
	rm -rf $(OBJ_DIR)
