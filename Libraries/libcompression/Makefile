# SPDX-License-Identifier: MPL-2.0
# /usr/lib/libcompression.dylib -- Apple Compression library ABI
# Wraps in-tree contrib/lzfse (BSD-3-Clause), upstream lz4 (BSD-2-Clause),
# upstream google/brotli (MIT), and sysroot libz.1.dylib + liblzma.5.dylib.

ARCH ?= arm64
ROOT := $(abspath $(CURDIR)/../..)
BUILD_ROOT := $(abspath $(ROOT)/../build)
SYSROOT := $(BUILD_ROOT)/sysroot-$(ARCH)
HOST_SDK := $(shell xcrun --show-sdk-path)

ifeq ($(ARCH),amd64)
  CLANG_ARCH := x86_64
  EXTRA_CFLAGS := -mno-avx -mno-avx2
  SDK_DIR ?= $(ROOT)/out/amd64-sdk
else
  CLANG_ARCH := arm64
  EXTRA_CFLAGS :=
  SDK_DIR ?= $(BUILD_ROOT)/Developer/Platforms/EdenOS.platform/Developer/SDKs/ravynOS-arm64.sdk
endif

LZFSE_LIB := $(SYSROOT)/usr/lib/liblzfse.a
LZ4_DIR := $(BUILD_ROOT)/lz4-$(ARCH)
BROTLI_DIR := $(BUILD_ROOT)/brotli-$(ARCH)
OBJ_DIR := $(BUILD_ROOT)/obj-libcompression-$(ARCH)
TARGET := $(OBJ_DIR)/libcompression.dylib

CFLAGS := -arch $(CLANG_ARCH) -isysroot $(HOST_SDK) -mmacosx-version-min=10.15 \
          -std=c11 -O2 -Wall -Wextra -fPIC -fvisibility=hidden $(EXTRA_CFLAGS) \
          -I$(CURDIR) -I$(SYSROOT)/usr/include -I$(ROOT)/contrib/lzfse/src \
          -I$(LZ4_DIR)/include -I$(BROTLI_DIR)/include

LDFLAGS := -arch $(CLANG_ARCH) -isysroot $(HOST_SDK) -mmacosx-version-min=10.15 \
           -dynamiclib \
           -Wl,-install_name,/usr/lib/libcompression.dylib \
           -Wl,-compatibility_version,1.0.0 -Wl,-current_version,1.0.0 \
           -Wl,-exported_symbols_list,$(CURDIR)/exports.txt \
           -Wl,-dead_strip

.PHONY: all install clean

all: $(TARGET)

$(OBJ_DIR):
	mkdir -p $(OBJ_DIR)

$(OBJ_DIR)/libcompression.o: libcompression.c compression.h | $(OBJ_DIR)
	clang $(CFLAGS) -c libcompression.c -o $@

$(TARGET): $(OBJ_DIR)/libcompression.o $(LZFSE_LIB) $(LZ4_DIR)/lib/liblz4.a \
           $(BROTLI_DIR)/lib/libbrotlienc.a $(BROTLI_DIR)/lib/libbrotlidec.a \
           $(BROTLI_DIR)/lib/libbrotlicommon.a exports.txt
	clang $(LDFLAGS) -o $@ $(OBJ_DIR)/libcompression.o \
		$(LZFSE_LIB) \
		$(LZ4_DIR)/lib/liblz4.a \
		$(BROTLI_DIR)/lib/libbrotlienc.a \
		$(BROTLI_DIR)/lib/libbrotlidec.a \
		$(BROTLI_DIR)/lib/libbrotlicommon.a \
		$(SYSROOT)/usr/lib/libz.1.dylib $(SYSROOT)/usr/lib/liblzma.5.dylib
	codesign -s - --force $@

install: $(TARGET)
	mkdir -p $(SYSROOT)/usr/lib $(SYSROOT)/usr/include
	cp -f $(TARGET) $(SYSROOT)/usr/lib/libcompression.dylib
	cp -f compression.h $(SYSROOT)/usr/include/compression.h
	cp -f compression.modulemap $(SYSROOT)/usr/include/compression.modulemap
	if [ -d "$(SDK_DIR)" ]; then \
		mkdir -p "$(SDK_DIR)/usr/include" "$(SDK_DIR)/usr/lib"; \
		cp -f compression.h "$(SDK_DIR)/usr/include/compression.h"; \
		cp -f compression.modulemap "$(SDK_DIR)/usr/include/compression.modulemap"; \
		cp -f $(TARGET) "$(SDK_DIR)/usr/lib/libcompression.dylib"; \
	fi
	if [ -n "$(EDEN_SDKROOT)" ] && [ -d "$(EDEN_SDKROOT)" ] && [ "$(EDEN_SDKROOT)" != "$(SDK_DIR)" ]; then \
		mkdir -p "$(EDEN_SDKROOT)/usr/include" "$(EDEN_SDKROOT)/usr/lib"; \
		cp -f compression.h "$(EDEN_SDKROOT)/usr/include/compression.h"; \
		cp -f compression.modulemap "$(EDEN_SDKROOT)/usr/include/compression.modulemap"; \
		cp -f $(TARGET) "$(EDEN_SDKROOT)/usr/lib/libcompression.dylib"; \
	fi

clean:
	rm -rf $(OBJ_DIR)
