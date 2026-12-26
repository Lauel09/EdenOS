# SPDX-License-Identifier: MPL-2.0
# Makefile for upstream Apple lzfse (BSD-3-Clause) static library liblzfse.a
# Builds cleanly for both arm64 and amd64 into isolated sysroots.

TARGET_ARCH ?= arm64
ROOT_SOURCE_DIR ?= $(abspath $(CURDIR)/../..)
ROOT_BINARY_DIR ?= $(abspath $(ROOT_SOURCE_DIR)/../build)
TOOLCHAIN_BIN ?= $(ROOT_BINARY_DIR)/Developer/Platforms/EdenOS.platform/Developer/Toolchains/Default.xctoolchain/usr/bin
EDEN_CC = $(TOOLCHAIN_BIN)/clang
EDEN_AR = $(TOOLCHAIN_BIN)/llvm-ar
ARM64_SDK = $(ROOT_BINARY_DIR)/Developer/Platforms/EdenOS.platform/Developer/SDKs/ravynOS-arm64.sdk

ifeq ($(TARGET_ARCH),arm64)
  OBJ_ARCH = arm64
  TRIPLE = aarch64-apple-darwin19
  SYSROOT = $(ROOT_BINARY_DIR)/sysroot-arm64
  SDKROOT ?= $(if $(EDEN_SDKROOT),$(EDEN_SDKROOT),$(ARM64_SDK))
  CFLAGS_SYS = --sysroot=$(SDKROOT) -isysroot $(SDKROOT)
else ifneq ($(filter $(TARGET_ARCH),amd64 x86_64),)
  OBJ_ARCH = amd64
  TRIPLE = x86_64-apple-darwin19
  SYSROOT = $(ROOT_BINARY_DIR)/sysroot-amd64
  ifneq ($(EDEN_SDKROOT),)
    SDKROOT ?= $(EDEN_SDKROOT)
  else ifneq ($(wildcard $(ROOT_SOURCE_DIR)/out/amd64-sdk/usr/lib/libSystem.B.dylib),)
    SDKROOT ?= $(ROOT_SOURCE_DIR)/out/amd64-sdk
  else
    SDKROOT ?= $(ROOT_BINARY_DIR)/Developer/Platforms/EdenOS.platform/Developer/SDKs/EdenOS.sdk
  endif
  CFLAGS_SYS = --sysroot=$(SDKROOT) -isysroot $(SDKROOT) -mno-avx -mno-avx2
else
  $(error Unsupported TARGET_ARCH=$(TARGET_ARCH); use arm64, amd64, or x86_64)
endif

OBJDIR = $(ROOT_BINARY_DIR)/obj-$(OBJ_ARCH)/contrib/lzfse
SRCS = src/lzfse_decode.c \
       src/lzfse_decode_base.c \
       src/lzfse_encode.c \
       src/lzfse_encode_base.c \
       src/lzfse_fse.c \
       src/lzvn_decode_base.c \
       src/lzvn_encode_base.c
OBJS = $(patsubst src/%.c,$(OBJDIR)/%.o,$(SRCS))
LIB = $(OBJDIR)/liblzfse.a

CFLAGS = --target=$(TRIPLE) -mmacos-version-min=10.15 $(CFLAGS_SYS) \
         -Isrc -O2 -fPIC -Wall -Wno-unused-function -Wno-unused-variable -Wno-sign-compare

.PHONY: all install clean

all: $(LIB)

$(OBJDIR)/%.o: src/%.c
	@mkdir -p $(OBJDIR)
	$(EDEN_CC) $(CFLAGS) -c $< -o $@

$(LIB): $(OBJS)
	@mkdir -p $(OBJDIR)
	rm -f $@
	$(EDEN_AR) rcs $@ $(OBJS)

install: $(LIB)
	@mkdir -p $(SYSROOT)/usr/lib $(SYSROOT)/usr/include
	cp -f $(LIB) $(SYSROOT)/usr/lib/liblzfse.a
	cp -f src/lzfse.h $(SYSROOT)/usr/include/lzfse.h
	cp -f src/lzvn_decode_base.h $(SYSROOT)/usr/include/lzvn_decode_base.h

clean:
	rm -rf $(OBJDIR)
