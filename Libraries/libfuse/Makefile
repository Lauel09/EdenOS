# SPDX-License-Identifier: MPL-2.0
# Makefile for EdenOS /usr/lib/libfuse.dylib (OpenBSD lib/libfuse ISC + FUSE 7.x wire helpers)

TARGET_ARCH ?= arm64
ARCH_TAG := $(if $(filter x86_64,$(TARGET_ARCH)),amd64,$(TARGET_ARCH))
ROOT_SOURCE_DIR ?= $(abspath $(dir $(lastword $(MAKEFILE_LIST)))/../..)
ROOT_BINARY_DIR ?= $(if $(EDEN_BUILD_DIR),$(EDEN_BUILD_DIR),$(abspath $(ROOT_SOURCE_DIR)/../build))
TOOLCHAIN_BIN ?= $(ROOT_BINARY_DIR)/Developer/Platforms/EdenOS.platform/Developer/Toolchains/Default.xctoolchain/usr/bin
EDEN_CC = $(TOOLCHAIN_BIN)/clang
EDEN_LD = $(TOOLCHAIN_BIN)/ld64.lld
ARM64_SDK = $(ROOT_BINARY_DIR)/Developer/Platforms/EdenOS.platform/Developer/SDKs/ravynOS-arm64.sdk
SYSROOT ?= $(if $(EDEN_SYSROOT),$(EDEN_SYSROOT),$(if $(SYSROOT_DIR),$(SYSROOT_DIR),$(ROOT_BINARY_DIR)/sysroot-$(ARCH_TAG)))

ifeq ($(ARCH_TAG),arm64)
  TRIPLE = aarch64-apple-darwin19
  ARCH_CFLAGS =
  CFLAGS_SYS = --sysroot=$(ARM64_SDK) -isysroot $(ARM64_SDK)
  LDFLAGS_SYS = --sysroot=$(ARM64_SDK) -isysroot $(ARM64_SDK) \
                -L$(SYSROOT)/usr/lib -L$(ARM64_SDK)/usr/lib/system
else
  TRIPLE = x86_64-apple-darwin19
  ARCH_CFLAGS = -march=penryn -mno-avx -mno-avx2 -mno-fma
  CFLAGS_SYS = --sysroot=$(SYSROOT) -isysroot $(SYSROOT) -isystem $(ARM64_SDK)/usr/include
  LDFLAGS_SYS = --sysroot=$(SYSROOT) -isysroot $(SYSROOT) \
                -L$(SYSROOT)/usr/lib -L$(SYSROOT)/usr/lib/system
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
