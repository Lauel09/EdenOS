# SPDX-License-Identifier: MPL-2.0
# EdenOS dual-arch Makefile for upstream xiph/speexdsp 1.2.1 (BSD-3-Clause)
# Builds libspeexdsp.a and libspeexdsp.1.dylib for arm64 (NEON) and amd64 (SSE2, -mno-avx -mno-avx2).

ARCH ?= arm64
ROOT_DIR := $(abspath $(CURDIR)/../..)
BUILD_ROOT := $(abspath $(ROOT_DIR)/../build)
TOOLCHAIN ?= $(BUILD_ROOT)/Developer/Platforms/EdenOS.platform/Developer/Toolchains/Default.xctoolchain
CC ?= $(TOOLCHAIN)/usr/bin/clang
AR ?= $(TOOLCHAIN)/usr/bin/ar
RANLIB ?= $(TOOLCHAIN)/usr/bin/ranlib

ifeq ($(ARCH),arm64)
  TARGET_TRIPLE := arm64-apple-darwin19
  ARCH_FLAGS := -arch arm64
  SDKROOT ?= $(BUILD_ROOT)/Developer/Platforms/EdenOS.platform/Developer/SDKs/ravynOS-arm64.sdk
  SYSROOT_DIR ?= $(BUILD_ROOT)/sysroot-arm64
  OBJ_DIR ?= $(BUILD_ROOT)/obj/speexdsp-arm64
else ifeq ($(ARCH),amd64)
  TARGET_TRIPLE := x86_64-apple-darwin19
  ARCH_FLAGS := -arch x86_64 -msse2 -mno-avx -mno-avx2
  SDKROOT ?= $(ROOT_DIR)/out/amd64-sdk
  SYSROOT_DIR ?= $(BUILD_ROOT)/sysroot-amd64
  OBJ_DIR ?= $(BUILD_ROOT)/obj/speexdsp-amd64
else ifeq ($(ARCH),x86_64)
  TARGET_TRIPLE := x86_64-apple-darwin19
  ARCH_FLAGS := -arch x86_64 -msse2 -mno-avx -mno-avx2
  SDKROOT ?= $(ROOT_DIR)/out/amd64-sdk
  SYSROOT_DIR ?= $(BUILD_ROOT)/sysroot-amd64
  OBJ_DIR ?= $(BUILD_ROOT)/obj/speexdsp-amd64
else
  $(error Unsupported ARCH=$(ARCH); use arm64 or amd64)
endif

LIBNAME := libspeexdsp.1.dylib
STATICLIB := libspeexdsp.a

SRCS := \
	$(CURDIR)/libspeexdsp/preprocess.c \
	$(CURDIR)/libspeexdsp/jitter.c \
	$(CURDIR)/libspeexdsp/mdf.c \
	$(CURDIR)/libspeexdsp/fftwrap.c \
	$(CURDIR)/libspeexdsp/filterbank.c \
	$(CURDIR)/libspeexdsp/resample.c \
	$(CURDIR)/libspeexdsp/buffer.c \
	$(CURDIR)/libspeexdsp/scal.c \
	$(CURDIR)/libspeexdsp/smallft.c

OBJS := $(patsubst $(CURDIR)/libspeexdsp/%.c,$(OBJ_DIR)/%.o,$(SRCS))

CFLAGS := -target $(TARGET_TRIPLE) $(ARCH_FLAGS) -isysroot $(SDKROOT) \
	-mmacos-version-min=10.15 -O2 -fPIC -fvisibility=hidden \
	-DHAVE_CONFIG_H -I$(CURDIR) -I$(CURDIR)/include -I$(CURDIR)/include/speex \
	-I$(CURDIR)/libspeexdsp -Wall -Wno-unused-variable -Wno-unused-function -Wno-sign-compare

LDFLAGS := -target $(TARGET_TRIPLE) $(ARCH_FLAGS) -isysroot $(SDKROOT) \
	-mmacos-version-min=10.15 \
	--ld-path=$(TOOLCHAIN)/usr/bin/ld64 \
	-Wl,-install_name,/usr/lib/$(LIBNAME) \
	-Wl,-current_version,1.5.2 -Wl,-compatibility_version,1.0.0 \
	-lm -lSystem

.PHONY: all install clean

all: $(OBJ_DIR)/$(STATICLIB) $(OBJ_DIR)/$(LIBNAME)

$(OBJ_DIR):
	mkdir -p $(OBJ_DIR)

$(OBJ_DIR)/%.o: $(CURDIR)/libspeexdsp/%.c $(CURDIR)/config.h $(CURDIR)/include/speex/speexdsp_config_types.h | $(OBJ_DIR)
	$(CC) $(CFLAGS) -c $< -o $@

$(OBJ_DIR)/$(STATICLIB): $(OBJS)
	rm -f $@
	$(AR) rcs $@ $(OBJS)
	$(RANLIB) $@

$(OBJ_DIR)/$(LIBNAME): $(OBJS)
	$(CC) -dynamiclib $(OBJS) $(LDFLAGS) -o $@

install: all
	mkdir -p $(SYSROOT_DIR)/usr/lib $(SYSROOT_DIR)/usr/include/speex
	cp -f $(OBJ_DIR)/$(STATICLIB) $(SYSROOT_DIR)/usr/lib/$(STATICLIB)
	cp -f $(OBJ_DIR)/$(LIBNAME) $(SYSROOT_DIR)/usr/lib/$(LIBNAME)
	ln -sf $(LIBNAME) $(SYSROOT_DIR)/usr/lib/libspeexdsp.dylib
	cp -f $(CURDIR)/include/speex/*.h $(SYSROOT_DIR)/usr/include/speex/
	mkdir -p $(SDKROOT)/usr/lib $(SDKROOT)/usr/include/speex
	cp -f $(OBJ_DIR)/$(STATICLIB) $(SDKROOT)/usr/lib/$(STATICLIB)
	cp -f $(OBJ_DIR)/$(LIBNAME) $(SDKROOT)/usr/lib/$(LIBNAME)
	ln -sf $(LIBNAME) $(SDKROOT)/usr/lib/libspeexdsp.dylib
	cp -f $(CURDIR)/include/speex/*.h $(SDKROOT)/usr/include/speex/

clean:
	rm -rf $(OBJ_DIR)
