# SPDX-License-Identifier: MPL-2.0
# Makefile for EdenOS /usr/lib/libfuse.dylib (OpenBSD lib/libfuse ISC + FUSE 7.x wire helpers)

TARGET_ARCH ?= arm64
ROOT_SOURCE_DIR ?= $(abspath $(dir $(lastword $(MAKEFILE_LIST)))/../..)
ROOT_BINARY_DIR ?= $(if $(EDEN_BUILD_DIR),$(EDEN_BUILD_DIR),$(abspath $(ROOT_SOURCE_DIR)/../build))
TOOLCHAIN_BIN ?= $(ROOT_BINARY_DIR)/Developer/Platforms/EdenOS.platform/Developer/Toolchains/Default.xctoolchain/usr/bin
EDEN_CC = $(TOOLCHAIN_BIN)/clang
EDEN_LD = $(TOOLCHAIN_BIN)/ld64.lld
ARM64_SDK = $(if $(EDEN_SDKROOT),$(EDEN_SDKROOT),$(or $(realpath $(ROOT_BINARY_DIR)/Developer/Platforms/EdenOS.platform/Developer/SDKs/EdenOS-arm64.sdk/usr/include/../..),$(ROOT_BINARY_DIR)/Developer/Platforms/EdenOS.platform/Developer/SDKs/ravynOS-arm64.sdk))
AMD64_SDK = $(if $(EDEN_SDKROOT),$(EDEN_SDKROOT),$(ROOT_BINARY_DIR)/Developer/Platforms/EdenOS.platform/Developer/SDKs/EdenOS-amd64.sdk)

ifeq ($(TARGET_ARCH),arm64)
  TRIPLE = aarch64-apple-darwin19
  SYSROOT ?= $(ROOT_BINARY_DIR)/sysroot-arm64
  ARCH_CFLAGS =
  CFLAGS_SYS = --sysroot=$(ARM64_SDK) -isysroot $(ARM64_SDK)
  LDFLAGS_SYS = --sysroot=$(ARM64_SDK) -isysroot $(ARM64_SDK) \
                -L$(SYSROOT)/usr/lib -L$(ARM64_SDK)/usr/lib/system
else
  ifeq ($(wildcard $(AMD64_SDK)/usr/include),)
    $(error libfuse: amd64 SDK missing or empty at '$(AMD64_SDK)' (refusing to fall back to arm64))
  endif
  TRIPLE = x86_64-apple-darwin19
  SYSROOT ?= $(ROOT_BINARY_DIR)/sysroot-amd64
  ARCH_CFLAGS = -march=penryn -mno-avx -mno-avx2 -mno-fma
  CFLAGS_SYS = --sysroot=$(AMD64_SDK) -isysroot $(AMD64_SDK)
  LDFLAGS_SYS = --sysroot=$(AMD64_SDK) -isysroot $(AMD64_SDK) \
                -L$(SYSROOT)/usr/lib -L$(AMD64_SDK)/usr/lib/system
endif

OBJDIR = $(ROOT_BINARY_DIR)/obj-$(TARGET_ARCH)/Libraries/libfuse
SRCS = src/fuse_chan.c src/fuse_opt.c src/fuse_lowlevel.c src/fuse.c
OBJS = $(patsubst src/%.c,$(OBJDIR)/%.o,$(SRCS))
DYLIB = $(OBJDIR)/libfuse.dylib

CFLAGS = --target=$(TRIPLE) -mmacos-version-min=10.15 $(ARCH_CFLAGS) $(CFLAGS_SYS) \
         -Iinclude -O2 -fPIC -Wall -Wextra -Wno-unused-parameter

LDFLAGS = --target=$(TRIPLE) -mmacos-version-min=10.15 $(LDFLAGS_SYS) \
          -fuse-ld=$(EDEN_LD) \
          -dynamiclib \
          -install_name /usr/lib/libfuse.dylib \
          -current_version 2.9.0 -compatibility_version 2.0.0

.PHONY: all install clean

all: $(DYLIB)

$(OBJDIR)/%.o: src/%.c
	@mkdir -p $(OBJDIR)
	$(EDEN_CC) $(CFLAGS) -c $< -o $@

$(DYLIB): $(OBJS)
	@mkdir -p $(OBJDIR)
	$(EDEN_CC) $(LDFLAGS) $(OBJS) -lSystem -o $@

install: $(DYLIB)
	@mkdir -p $(SYSROOT)/usr/lib $(SYSROOT)/usr/include/fuse
	cp -f $(DYLIB) $(SYSROOT)/usr/lib/libfuse.dylib
	cp -f include/fuse.h $(SYSROOT)/usr/include/fuse.h
	cp -f include/fuse/*.h $(SYSROOT)/usr/include/fuse/

clean:
	rm -rf $(OBJDIR)
