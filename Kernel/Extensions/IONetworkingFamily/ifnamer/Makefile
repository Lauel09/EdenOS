# SPDX-License-Identifier: MPL-2.0
# Contributor name: Siddharth Upadhyay
# Contributor email: siddharthu333@gmail.com
# Year: 2026
# Parameterized dual-arch Makefile for the IONetworkStack interface namer.

EDEN_ARCH ?= arm64
EDEN_ROOT := $(abspath $(dir $(lastword $(MAKEFILE_LIST)))/../../../..)
include $(EDEN_ROOT)/tools/build/eden-toolchain.mk

TARGET := eden-ifnamer
OBJDIR := $(EDEN_BUILD_DIR)/obj-$(EDEN_ARCH)/Kernel/Extensions/IONetworkingFamily/ifnamer
BIN := $(OBJDIR)/$(TARGET)
PLIST := $(EDEN_ROOT)/SystemLibrary/LaunchDaemons/org.edenos.ifnamer.plist

CFLAGS := $(EDEN_COMMON_CFLAGS) -O2 -Wall -Wextra -Werror -Wno-incompatible-sysroot \
	-I$(EDEN_ROOT)/Kernel/Extensions/IONetworkingFamily \
	$(if $(filter arm64,$(EDEN_ARCH)),,-march=penryn -mno-avx -mno-avx2 -mno-fma) \
	-I$(EDEN_SYSROOT)/System/Library/Frameworks/CoreFoundation.framework/Headers
LDFLAGS := -target $(EDEN_TRIPLE) -arch $(EDEN_CLANG_ARCH) \
	-mmacosx-version-min=$(EDEN_MACOS_VERSION_MIN) \
	-isysroot $(EDEN_SYSROOT) \
	-L$(EDEN_SYSROOT)/usr/lib \
	-F$(EDEN_SYSROOT)/System/Library/Frameworks \
	--ld-path=$(EDEN_LD) \
	-framework IOKit -framework CoreFoundation -lSystem

.PHONY: all install verify clean

all: $(BIN)

$(OBJDIR):
	mkdir -p $(OBJDIR)

$(OBJDIR)/$(TARGET).o: eden-ifnamer.c | $(OBJDIR)
	unset MACOSX_DEPLOYMENT_TARGET; \
	CCACHE_DIR=$(EDEN_BUILD_DIR)/ccache \
	$(EDEN_CC) $(CFLAGS) -c -o $@ $<

$(BIN): $(OBJDIR)/$(TARGET).o | $(OBJDIR)
	unset MACOSX_DEPLOYMENT_TARGET; \
	$(EDEN_TC)/usr/bin/clang $(LDFLAGS) -o $@ $<

install: $(BIN)
	mkdir -p $(EDEN_SYSROOT)/usr/libexec $(EDEN_SYSROOT)/System/Library/LaunchDaemons
	# Remove the job staged under the old name, so that it cannot run twice.
	rm -f $(EDEN_SYSROOT)/usr/libexec/ravyn-ifnamer \
		$(EDEN_SYSROOT)/System/Library/LaunchDaemons/org.ravyn.ifnamer.plist
	install -m 755 $(BIN) $(EDEN_SYSROOT)/usr/libexec/$(TARGET)
	install -m 644 $(PLIST) $(EDEN_SYSROOT)/System/Library/LaunchDaemons/org.edenos.ifnamer.plist

verify: install
	$(call eden-verify-bin,$(EDEN_SYSROOT)/usr/libexec/$(TARGET))

clean:
	rm -rf $(OBJDIR)
