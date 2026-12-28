# SPDX-License-Identifier: MPL-2.0
# Contributor name: Siddharth Upadhyay
# Contributor email: siddharthu333@gmail.com
# Year: 2026
# Parameterized dual-arch Makefile for configd.

EDEN_ARCH ?= arm64
EDEN_ROOT := $(abspath $(dir $(lastword $(MAKEFILE_LIST)))/../..)
include $(EDEN_ROOT)/tools/build/eden-toolchain.mk

TARGET := configd
OBJDIR := $(EDEN_BUILD_DIR)/obj-$(EDEN_ARCH)/SysApps/configd
BIN := $(OBJDIR)/$(TARGET)
PLIST := $(EDEN_ROOT)/SystemLibrary/LaunchDaemons/com.apple.SystemConfiguration.configd.plist
MIG ?= /usr/bin/mig

CFLAGS := $(EDEN_COMMON_CFLAGS) -O2 -Wall -Wextra -Werror -Wno-incompatible-sysroot \
	-I$(OBJDIR) \
	-I$(EDEN_ROOT)/Frameworks/SystemConfiguration \
	-I$(EDEN_SYSROOT)/System/Library/Frameworks/CoreFoundation.framework/Headers
LDFLAGS := -target $(EDEN_TRIPLE) -arch $(EDEN_CLANG_ARCH) \
	-mmacosx-version-min=$(EDEN_MACOS_VERSION_MIN) \
	-isysroot $(EDEN_SYSROOT) \
	-L$(EDEN_SYSROOT)/usr/lib \
	-F$(EDEN_SYSROOT)/System/Library/Frameworks \
	--ld-path=$(EDEN_LD) \
	-framework CoreFoundation -lSystem

.PHONY: all install verify clean

all: $(BIN)

$(OBJDIR):
	mkdir -p $(OBJDIR)

$(OBJDIR)/configServer.c: $(EDEN_ROOT)/Frameworks/SystemConfiguration/config.defs \
		$(EDEN_ROOT)/Frameworks/SystemConfiguration/config_types.h | $(OBJDIR)
	grep -v "UseSpecialReplyPort" $< > $(OBJDIR)/config.defs.mig
	$(MIG) -arch $(EDEN_CLANG_ARCH) \
		-I$(EDEN_ROOT)/Frameworks/SystemConfiguration \
		-header $(OBJDIR)/config.h \
		-sheader $(OBJDIR)/configServer.h \
		-user $(OBJDIR)/configUser.c \
		-server $(OBJDIR)/configServer.c \
		$(OBJDIR)/config.defs.mig

$(OBJDIR)/configServer.o: $(OBJDIR)/configServer.c | $(OBJDIR)
	unset MACOSX_DEPLOYMENT_TARGET; \
	CCACHE_DIR=$(EDEN_BUILD_DIR)/ccache \
	$(EDEN_CC) $(CFLAGS) -c -o $@ $<

$(OBJDIR)/configd.o: configd.c $(OBJDIR)/configServer.c | $(OBJDIR)
	unset MACOSX_DEPLOYMENT_TARGET; \
	CCACHE_DIR=$(EDEN_BUILD_DIR)/ccache \
	$(EDEN_CC) $(CFLAGS) -c -o $@ $<

$(BIN): $(OBJDIR)/configServer.o $(OBJDIR)/configd.o | $(OBJDIR)
	unset MACOSX_DEPLOYMENT_TARGET; \
	$(EDEN_TC)/usr/bin/clang $(LDFLAGS) -o $@ $^

install: $(BIN)
	mkdir -p $(EDEN_SYSROOT)/usr/libexec $(EDEN_SYSROOT)/System/Library/LaunchDaemons
	install -m 755 $(BIN) $(EDEN_SYSROOT)/usr/libexec/$(TARGET)
	install -m 644 $(PLIST) $(EDEN_SYSROOT)/System/Library/LaunchDaemons/com.apple.SystemConfiguration.configd.plist

verify: install
	$(call eden-verify-bin,$(EDEN_SYSROOT)/usr/libexec/$(TARGET))

clean:
	rm -rf $(OBJDIR)
