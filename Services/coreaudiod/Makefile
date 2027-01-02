# SPDX-License-Identifier: MPL-2.0
# Dual-arch Makefile for Services/coreaudiod (/usr/sbin/coreaudiod + LaunchDaemon plist).

ARCH ?= arm64
ROOT_DIR := $(abspath $(CURDIR)/../..)
BUILD_ROOT ?= $(abspath $(ROOT_DIR)/../build)
TOOLCHAIN ?= $(BUILD_ROOT)/Developer/Platforms/EdenOS.platform/Developer/Toolchains/Default.xctoolchain
EDEN_CC ?= $(TOOLCHAIN)/usr/bin/clang
EDEN_LD ?= $(TOOLCHAIN)/usr/bin/ld64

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
$(error coreaudiod: amd64 SDK missing (refusing to fall back to arm64))
endif
ifeq ($(wildcard $(SDKROOT)/usr/include),)
$(error coreaudiod: amd64 SDK missing or empty at '$(SDKROOT)' (refusing to fall back to arm64))
endif
endif

SYSROOT_DIR ?= $(BUILD_ROOT)/sysroot-$(OBJ_ARCH)
OBJ_DIR ?= $(BUILD_ROOT)/obj/coreaudiod-$(OBJ_ARCH)

SPEEXDSP_INC := $(ROOT_DIR)/contrib/speexdsp/include
IOAUDIO_INC  := $(ROOT_DIR)/Kernel/Extensions/IOAudioFamily

CFLAGS := -target $(TARGET_TRIPLE) $(ARCH_FLAGS) -isysroot $(SDKROOT) \
	-mmacos-version-min=10.15 -std=c11 -O2 -Wall -Wextra -Wno-four-char-constants \
	-I$(CURDIR) -I$(SPEEXDSP_INC) -I$(IOAUDIO_INC)

LDFLAGS := -target $(TARGET_TRIPLE) $(ARCH_FLAGS) -isysroot $(SDKROOT) \
	-mmacos-version-min=10.15 --ld-path=$(EDEN_LD) \
	-Wl,-syslibroot,$(SYSROOT_DIR) \
	-L$(SYSROOT_DIR)/usr/lib -L$(SYSROOT_DIR)/usr/lib/system \
	-lspeexdsp -lm -lpthread -lSystem

SRCS := \
	$(CURDIR)/coreaudiod.c \
	$(CURDIR)/coreaudiod_mixer.c \
	$(CURDIR)/coreaudiod_pll.c \
	$(CURDIR)/coreaudiod_plugin.c

OBJS := $(patsubst $(CURDIR)/%.c,$(OBJ_DIR)/%.o,$(SRCS))
BIN  := $(OBJ_DIR)/coreaudiod

.PHONY: all install clean

all: $(BIN)

$(OBJ_DIR):
	mkdir -p $(OBJ_DIR)

$(OBJ_DIR)/%.o: $(CURDIR)/%.c $(CURDIR)/coreaudiod_proto.h $(CURDIR)/coreaudiod_mixer.h $(CURDIR)/coreaudiod_pll.h $(CURDIR)/coreaudiod_plugin.h | $(OBJ_DIR)
	$(EDEN_CC) $(CFLAGS) -c $< -o $@

$(BIN): $(OBJS)
	$(EDEN_CC) $(OBJS) $(LDFLAGS) -o $@

install: $(BIN)
	mkdir -p $(SYSROOT_DIR)/usr/sbin $(SYSROOT_DIR)/System/Library/LaunchDaemons $(SYSROOT_DIR)/Library/Audio/Plug-Ins/HAL
	cp -f $(BIN) $(SYSROOT_DIR)/usr/sbin/coreaudiod
	chmod 0755 $(SYSROOT_DIR)/usr/sbin/coreaudiod
	cp -f $(CURDIR)/com.apple.audio.coreaudiod.plist $(SYSROOT_DIR)/System/Library/LaunchDaemons/com.apple.audio.coreaudiod.plist
	chmod 0644 $(SYSROOT_DIR)/System/Library/LaunchDaemons/com.apple.audio.coreaudiod.plist

clean:
	rm -rf $(OBJ_DIR)
