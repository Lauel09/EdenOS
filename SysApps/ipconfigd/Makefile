# SPDX-License-Identifier: MPL-2.0
# Parameterized dual-arch Makefile for eden-ipconfigd.
# Usage:
#   make -C SysApps/ipconfigd EDEN_ARCH=arm64 install
#   make -C SysApps/ipconfigd EDEN_ARCH=amd64 install

EDEN_ARCH ?= arm64
EDEN_ROOT := $(abspath $(dir $(lastword $(MAKEFILE_LIST)))/../..)
include $(EDEN_ROOT)/tools/build/eden-toolchain.mk

TARGET := eden-ipconfigd
OBJDIR := $(EDEN_BUILD_DIR)/obj-$(EDEN_ARCH)/SysApps/ipconfigd
OBJ := $(OBJDIR)/$(TARGET).o
BIN := $(OBJDIR)/$(TARGET)
PLIST := $(EDEN_ROOT)/SystemLibrary/LaunchDaemons/org.eden.ipconfigd.plist

CFLAGS := $(EDEN_COMMON_CFLAGS) -O2 -Wall -Wextra -Werror -Wno-incompatible-sysroot \
	-I$(EDEN_ROOT)/Frameworks \
	-I$(EDEN_ROOT)/Frameworks/SystemConfiguration \
	-I$(EDEN_SYSROOT)/System/Library/Frameworks/CoreFoundation.framework/Headers \
	-I$(EDEN_SYSROOT)/System/Library/Frameworks/SystemConfiguration.framework/Headers
LDFLAGS := -target $(EDEN_TRIPLE) -arch $(EDEN_CLANG_ARCH) \
	-mmacosx-version-min=$(EDEN_MACOS_VERSION_MIN) \
	-isysroot $(EDEN_SYSROOT) \
	-L$(EDEN_SYSROOT)/usr/lib \
	-F$(EDEN_SYSROOT)/System/Library/Frameworks \
	--ld-path=$(EDEN_LD) \
	-framework CoreFoundation -framework SystemConfiguration -lSystem

.PHONY: all install verify clean

all: $(BIN)

$(OBJDIR):
	mkdir -p $(OBJDIR)

$(OBJ): eden-ipconfigd.c | $(OBJDIR)
	unset MACOSX_DEPLOYMENT_TARGET; \
	CCACHE_DIR=$(EDEN_BUILD_DIR)/ccache \
	$(EDEN_CC) $(CFLAGS) -c -o $@ $<

$(BIN): $(OBJ) | $(OBJDIR)
	unset MACOSX_DEPLOYMENT_TARGET; \
	$(EDEN_TC)/usr/bin/clang $(LDFLAGS) -o $@ $<

install: $(BIN)
	mkdir -p $(EDEN_SYSROOT)/usr/libexec $(EDEN_SYSROOT)/System/Library/LaunchDaemons
	install -m 755 $(BIN) $(EDEN_SYSROOT)/usr/libexec/$(TARGET)
	install -m 644 $(PLIST) $(EDEN_SYSROOT)/System/Library/LaunchDaemons/org.eden.ipconfigd.plist

verify: install
	$(call eden-verify-bin,$(EDEN_SYSROOT)/usr/libexec/$(TARGET))

clean:
	rm -rf $(OBJDIR)
