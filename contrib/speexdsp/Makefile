# SPDX-License-Identifier: MPL-2.0
# EdenOS dual-arch Makefile for upstream xiph/speexdsp 1.2.1 (BSD-3-Clause)
# Builds libspeexdsp.a and libspeexdsp.1.dylib for arm64 (NEON) and amd64 (SSE2, -mno-avx -mno-avx2).

ARCH ?= arm64
ROOT_DIR := $(abspath $(CURDIR)/../..)
BUILD_ROOT ?= $(abspath $(ROOT_DIR)/../build)
TOOLCHAIN ?= $(BUILD_ROOT)/Developer/Platforms/EdenOS.platform/Developer/Toolchains/Default.xctoolchain
CC ?= $(TOOLCHAIN)/usr/bin/clang
AR ?= $(TOOLCHAIN)/usr/bin/ar
RANLIB ?= $(TOOLCHAIN)/usr/bin/ranlib

ifeq ($(ARCH),arm64)
  OBJ_ARCH := arm64
  TARGET_TRIPLE := arm64-apple-darwin19
  ARCH_FLAGS := -arch arm64
  SDKROOT ?= $(or $(realpath $(BUILD_ROOT)/Developer/Platforms/EdenOS.platform/Developer/SDKs/EdenOS-arm64.sdk/usr/include/../..),$(BUILD_ROOT)/Developer/Platforms/EdenOS.platform/Developer/SDKs/ravynOS-arm64.sdk)
else ifneq ($(filter $(ARCH),amd64 x86_64),)
  OBJ_ARCH := amd64
  TARGET_TRIPLE := x86_64-apple-darwin19
  ARCH_FLAGS := -arch x86_64 -march=penryn -mno-avx -mno-avx2 -mno-fma
  SDKROOT ?= $(if $(EDEN_SDKROOT),$(EDEN_SDKROOT),$(BUILD_ROOT)/Developer/Platforms/EdenOS.platform/Developer/SDKs/EdenOS-amd64.sdk)
else
  $(error Unsupported ARCH=$(ARCH); use arm64, amd64, or x86_64)
endif

ifneq ($(filter $(ARCH),amd64 x86_64),)
ifeq ($(strip $(SDKROOT)),)
$(error speexdsp: amd64 SDK missing (refusing to fall back to arm64))
endif
ifeq ($(wildcard $(SDKROOT)/usr/include),)
$(error speexdsp: amd64 SDK missing or empty at '$(SDKROOT)' (refusing to fall back to arm64))
endif
endif

SYSROOT_DIR ?= $(BUILD_ROOT)/sysroot-$(OBJ_ARCH)
OBJ_DIR ?= $(BUILD_ROOT)/obj/speexdsp-$(OBJ_ARCH)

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
	-Wl,-syslibroot,$(SYSROOT_DIR) \
	-L$(SYSROOT_DIR)/usr/lib -L$(SYSROOT_DIR)/usr/lib/system \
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
	@_sdk_rc=0; \
	sh "$(ROOT_DIR)/tools/lib/sdk-guard.sh" "$(SDKROOT)" "$(OBJ_ARCH)" "speexdsp" || _sdk_rc=$$?; \
	if [ "$$_sdk_rc" -eq 1 ]; then exit 1; fi; \
	_sdk_ok=0; \
	if [ "$$_sdk_rc" -eq 0 ]; then _sdk_ok=1; fi; \
		if [ "$$_sdk_ok" = "1" ]; then \
			mkdir -p "$(SDKROOT)/usr/lib" "$(SDKROOT)/usr/include/speex"; \
			cp -f "$(OBJ_DIR)/$(STATICLIB)" "$(SDKROOT)/usr/lib/$(STATICLIB)"; \
			cp -f "$(OBJ_DIR)/$(LIBNAME)" "$(SDKROOT)/usr/lib/$(LIBNAME)"; \
			ln -sf "$(LIBNAME)" "$(SDKROOT)/usr/lib/libspeexdsp.dylib"; \
			cp -f "$(CURDIR)/include/speex/"*.h "$(SDKROOT)/usr/include/speex/"; \
		fi;

clean:
	rm -rf $(OBJ_DIR)
