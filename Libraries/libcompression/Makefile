# SPDX-License-Identifier: MPL-2.0
# /usr/lib/libcompression.dylib -- Apple Compression framework/library ABI
# Wraps upstream Apple lzfse, upstream lz4, and sysroot libz.1.dylib + liblzma.5.dylib.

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

LZFSE_DIR := $(BUILD_ROOT)/lzfse-$(ARCH)
LZ4_DIR := $(BUILD_ROOT)/lz4-$(ARCH)
OBJ_DIR := $(BUILD_ROOT)/obj-libcompression-$(ARCH)
TARGET := $(OBJ_DIR)/libcompression.dylib

CFLAGS := -arch $(CLANG_ARCH) -isysroot $(HOST_SDK) -mmacosx-version-min=10.15 \
          -std=c11 -O2 -Wall -Wextra -fPIC -fvisibility=hidden $(EXTRA_CFLAGS) \
          -I$(CURDIR) -I$(LZFSE_DIR)/include -I$(LZ4_DIR)/include \
          -I$(SYSROOT)/usr/include

LDFLAGS := -arch $(CLANG_ARCH) -isysroot $(HOST_SDK) -mmacosx-version-min=10.15 \
           -dynamiclib \
           -install_name /usr/lib/libcompression.dylib \
           -compatibility_version 1.0.0 -current_version 1.0.0 \
           -Wl,-dead_strip

.PHONY: all install clean

all: $(TARGET)

$(OBJ_DIR):
	mkdir -p $(OBJ_DIR)

$(OBJ_DIR)/libcompression.o: libcompression.c compression.h | $(OBJ_DIR)
	clang $(CFLAGS) -c libcompression.c -o $@

$(TARGET): $(OBJ_DIR)/libcompression.o $(LZFSE_DIR)/lib/liblzfse.a $(LZ4_DIR)/lib/liblz4.a
	clang $(LDFLAGS) -o $@ $(OBJ_DIR)/libcompression.o \
		$(LZFSE_DIR)/lib/liblzfse.a $(LZ4_DIR)/lib/liblz4.a \
		$(SYSROOT)/usr/lib/libz.1.dylib $(SYSROOT)/usr/lib/liblzma.5.dylib
	codesign -s - --force $@

install: $(TARGET)
	mkdir -p $(SYSROOT)/usr/lib $(SYSROOT)/usr/include
	cp -f $(TARGET) $(SYSROOT)/usr/lib/libcompression.dylib
	cp -f compression.h $(SYSROOT)/usr/include/compression.h
	if [ -d "$(SDK_DIR)" ]; then \
		mkdir -p "$(SDK_DIR)/usr/include" "$(SDK_DIR)/usr/lib"; \
		cp -f compression.h "$(SDK_DIR)/usr/include/compression.h"; \
		if [ "$(ARCH)" = "arm64" ]; then \
			cp -f $(TARGET) "$(SDK_DIR)/usr/lib/libcompression.dylib"; \
		fi; \
	fi

clean:
	rm -rf $(OBJ_DIR)
