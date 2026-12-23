# SPDX-License-Identifier: MPL-2.0
# Parameterized dual-arch Makefile for mDNSResponder (mDNSPosix).
# Usage:
#   gmake -C SysApps/mDNSResponder EDEN_ARCH=arm64 install
#   gmake -C SysApps/mDNSResponder EDEN_ARCH=amd64 install

EDEN_ARCH ?= arm64
EDEN_ROOT := $(abspath $(dir $(lastword $(MAKEFILE_LIST)))/../..)
include $(EDEN_ROOT)/tools/build/eden-toolchain.mk

MDNS_SDKROOT := $(EDEN_SDKROOT)
ifeq ($(EDEN_ARCH),amd64)
  ifeq ($(origin EDEN_SDKROOT),file)
    ifneq ($(wildcard $(EDEN_ROOT)/out/amd64-sdk/usr/lib/libSystem.B.dylib),)
      MDNS_SDKROOT := $(EDEN_ROOT)/out/amd64-sdk
    endif
  endif
endif

SRC    := $(EDEN_ROOT)/BSD/usr.sbin/mDNSResponder
OBJDIR := $(EDEN_BUILD_DIR)/obj-$(EDEN_ARCH)/SysApps/mDNSResponder
BIN    := $(OBJDIR)/mDNSResponder
PLIST  := $(EDEN_ROOT)/SystemLibrary/LaunchDaemons/com.apple.mDNSResponder.plist

SRCS := \
	mDNSCore/mDNS.c \
	mDNSCore/DNSCommon.c \
	mDNSCore/uDNS.c \
	mDNSCore/CryptoAlg.c \
	mDNSCore/DNSDigest.c \
	mDNSPosix/mDNSPosix.c \
	mDNSPosix/mDNSUNP.c \
	mDNSPosix/PosixDaemon.c \
	mDNSPosix/posix_utilities.c \
	mDNSShared/uds_daemon.c \
	mDNSShared/dnssd_ipc.c \
	mDNSShared/mDNSDebug.c \
	mDNSShared/ClientRequests.c \
	mDNSShared/PlatformCommon.c \
	mDNSShared/GenLinkedList.c

OBJS := $(patsubst %.c,$(OBJDIR)/%.o,$(notdir $(SRCS)))

CFLAGS := \
	-target $(EDEN_TRIPLE) \
	-arch $(EDEN_CLANG_ARCH) \
	$(EDEN_CPU_FLAGS) \
	-mmacosx-version-min=$(EDEN_MACOS_VERSION_MIN) \
	-isysroot $(MDNS_SDKROOT) \
	-I$(EDEN_ROOT)/include \
	-w -O2 -Wno-incompatible-sysroot \
	-D__RAVYNOS__ \
	-DHAVE_IPV6=1 \
	-DMDNS_UDS_SERVERPATH='"/var/run/mDNSResponder"' \
	-DPID_FILE='"/var/run/mDNSResponder.pid"' \
	-I$(SRC)/mDNSCore \
	-I$(SRC)/mDNSShared \
	-I$(SRC)/mDNSPosix

LDFLAGS := \
	-target $(EDEN_TRIPLE) \
	-arch $(EDEN_CLANG_ARCH) \
	-mmacosx-version-min=$(EDEN_MACOS_VERSION_MIN) \
	-isysroot $(MDNS_SDKROOT) \
	-L$(EDEN_SYSROOT)/usr/lib \
	-L$(MDNS_SDKROOT)/usr/lib \
	--ld-path=$(EDEN_LD) \
	-Wl,-no_uuid \
	-lSystem

vpath %.c $(SRC)/mDNSCore $(SRC)/mDNSPosix $(SRC)/mDNSShared

.PHONY: all install verify clean

all: $(BIN)

$(OBJDIR):
	mkdir -p $(OBJDIR)

$(OBJDIR)/%.o: %.c | $(OBJDIR)
	unset MACOSX_DEPLOYMENT_TARGET; \
	CCACHE_DIR=$(EDEN_BUILD_DIR)/ccache \
	$(EDEN_CC) $(CFLAGS) -c -o $@ $<

$(BIN): $(OBJS) | $(OBJDIR)
	unset MACOSX_DEPLOYMENT_TARGET; \
	$(EDEN_TC)/usr/bin/clang $(LDFLAGS) -o $@ $(OBJS)

install: $(BIN)
	mkdir -p $(EDEN_SYSROOT)/usr/sbin \
		$(EDEN_SYSROOT)/System/Library/LaunchDaemons \
		$(MDNS_SDKROOT)/usr/include
	install -m 755 $(BIN) $(EDEN_SYSROOT)/usr/sbin/mDNSResponder
	install -m 644 $(PLIST) $(EDEN_SYSROOT)/System/Library/LaunchDaemons/com.apple.mDNSResponder.plist
	install -m 644 $(SRC)/mDNSShared/dns_sd.h $(MDNS_SDKROOT)/usr/include/dns_sd.h

verify: install
	$(call eden-verify-bin,$(EDEN_SYSROOT)/usr/sbin/mDNSResponder)

clean:
	rm -rf $(OBJDIR)
