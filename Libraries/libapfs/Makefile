# SPDX-License-Identifier: MPL-2.0
# Makefile for Libraries/libapfs — Portable Freestanding C11 APFS Core
# Dual-arch isolated build (arm64 + amd64), kernel freestanding check, and host ASan/UBSan tests.

TARGET_ARCH ?= $(if $(ARCH),$(ARCH),arm64)
ifeq ($(TARGET_ARCH),arm64)
  ARCH_TAG := arm64
else ifneq ($(filter $(TARGET_ARCH),amd64 x86_64),)
  ARCH_TAG := amd64
else
  $(error Unsupported TARGET_ARCH=$(TARGET_ARCH); use arm64, amd64, or x86_64)
endif

ROOT_SOURCE_DIR ?= $(abspath $(dir $(lastword $(MAKEFILE_LIST)))/../..)
ROOT_BINARY_DIR ?= $(if $(EDEN_BUILD_DIR),$(EDEN_BUILD_DIR),$(abspath $(ROOT_SOURCE_DIR)/../build))
_TC_BASE := $(ROOT_BINARY_DIR)/Developer/Platforms/EdenOS.platform/Developer/Toolchains/Default.xctoolchain
ifeq ($(wildcard $(_TC_BASE)/usr/bin/clang),)
  _TC_BASE := $(ROOT_BINARY_DIR)/Developer/Platforms/ravynOS.platform/Developer/Toolchains/Default.xctoolchain
endif
TOOLCHAIN_BIN ?= $(_TC_BASE)/usr/bin
EDEN_CC = $(TOOLCHAIN_BIN)/clang
EDEN_AR = $(TOOLCHAIN_BIN)/llvm-ar
EDEN_LD = $(TOOLCHAIN_BIN)/ld64
ARM64_SDK = $(ROOT_BINARY_DIR)/Developer/Platforms/EdenOS.platform/Developer/SDKs/ravynOS-arm64.sdk
SYSROOT_DIR ?= $(if $(EDEN_SYSROOT),$(EDEN_SYSROOT),$(ROOT_BINARY_DIR)/sysroot-$(ARCH_TAG))
SYSROOT ?= $(SYSROOT_DIR)
AMD64_SDK ?= $(if $(wildcard $(ROOT_SOURCE_DIR)/out/amd64-sdk/usr/lib/libSystem.B.dylib),$(ROOT_SOURCE_DIR)/out/amd64-sdk,$(SYSROOT))

ifeq ($(ARCH_TAG),arm64)
  TRIPLE = aarch64-apple-darwin19
  SDKROOT = $(if $(EDEN_SDKROOT),$(EDEN_SDKROOT),$(ARM64_SDK))
  ARCH_CFLAGS =
  FREESTANDING_ARCH_CFLAGS = -mgeneral-regs-only
else
  TRIPLE = x86_64-apple-darwin19
  SDKROOT = $(if $(EDEN_SDKROOT),$(EDEN_SDKROOT),$(AMD64_SDK))
  ARCH_CFLAGS = -march=penryn -mno-avx -mno-avx2 -mno-fma $(if $(wildcard $(SDKROOT)/usr/include/unistd.h),,-isystem $(ARM64_SDK)/usr/include)
  FREESTANDING_ARCH_CFLAGS = -march=penryn -mno-sse -mno-sse2 -mno-avx -mno-avx2 -mno-fma
endif

OBJDIR = $(ROOT_BINARY_DIR)/obj-$(ARCH_TAG)/Libraries/libapfs
FREESTANDING_OBJDIR = $(OBJDIR)/freestanding
HOST_OBJDIR = $(ROOT_BINARY_DIR)/obj-host/Libraries/libapfs

CORE_SRCS = src/apfs_cksum.c \
            src/apfs_unicode.c \
            src/apfs_btree.c \
            src/apfs_omap.c \
            src/apfs_spaceman.c \
            src/apfs_container.c \
            src/apfs_catalog.c \
            src/apfs_snapshot.c \
            src/apfs_decmpfs.c \
            src/apfs_fsck.c

CORE_OBJS = $(patsubst src/%.c,$(OBJDIR)/%.o,$(CORE_SRCS))
FREESTANDING_OBJS = $(patsubst src/%.c,$(FREESTANDING_OBJDIR)/%.o,$(CORE_SRCS))
LIB = $(OBJDIR)/libapfs.a
GUEST_TEST_BIN = $(OBJDIR)/test_libapfs

COMMON_WARN = -std=c11 -Wall -Wextra -Werror -Wno-unused-parameter

CFLAGS = --target=$(TRIPLE) -mmacos-version-min=10.15 --sysroot=$(SDKROOT) \
         $(ARCH_CFLAGS) -O2 -fPIC -ffreestanding -fno-builtin \
         $(COMMON_WARN) -Iinclude -Isrc

FREESTANDING_CFLAGS = --target=$(TRIPLE) -mmacos-version-min=10.15 \
                      $(FREESTANDING_ARCH_CFLAGS) -O2 -ffreestanding -fno-builtin \
                      -fno-stack-protector $(COMMON_WARN) -Iinclude -Isrc

TEST_CFLAGS = --target=$(TRIPLE) -mmacos-version-min=10.15 --sysroot=$(SDKROOT) \
              $(ARCH_CFLAGS) -O2 $(COMMON_WARN) -Wno-sign-compare \
              -Iinclude -I$(ROOT_SOURCE_DIR)/contrib/lzfse/src \
              -I$(ROOT_SOURCE_DIR)/Libraries/zlib

TEST_LDFLAGS = --target=$(TRIPLE) -mmacos-version-min=10.15 --sysroot=$(SDKROOT) \
               --ld-path=$(EDEN_LD) -L$(SYSROOT)/usr/lib -L$(SDKROOT)/usr/lib \
               -llzfse -lz.1 -lSystem

LZFSE_SRCS = $(ROOT_SOURCE_DIR)/contrib/lzfse/src/lzfse_decode.c \
             $(ROOT_SOURCE_DIR)/contrib/lzfse/src/lzfse_decode_base.c \
             $(ROOT_SOURCE_DIR)/contrib/lzfse/src/lzfse_encode.c \
             $(ROOT_SOURCE_DIR)/contrib/lzfse/src/lzfse_encode_base.c \
             $(ROOT_SOURCE_DIR)/contrib/lzfse/src/lzfse_fse.c \
             $(ROOT_SOURCE_DIR)/contrib/lzfse/src/lzvn_decode_base.c \
             $(ROOT_SOURCE_DIR)/contrib/lzfse/src/lzvn_encode_base.c

.PHONY: all install freestanding-check guest-test host-test clean

all: $(LIB)

$(OBJDIR)/%.o: src/%.c include/apfs/apfs.h include/apfs/apfs_types.h src/apfs_internal.h
	@mkdir -p $(OBJDIR)
	$(EDEN_CC) $(CFLAGS) -c $< -o $@

$(LIB): $(CORE_OBJS)
	@mkdir -p $(OBJDIR)
	rm -f $@
	$(EDEN_AR) rcs $@ $(CORE_OBJS)

install: $(LIB)
	@mkdir -p $(SYSROOT)/usr/lib $(SYSROOT)/usr/include/apfs
	cp -f $(LIB) $(SYSROOT)/usr/lib/libapfs.a
	cp -f include/apfs/apfs.h $(SYSROOT)/usr/include/apfs/apfs.h
	cp -f include/apfs/apfs_types.h $(SYSROOT)/usr/include/apfs/apfs_types.h
	cp -f include/apfs/apfs_codecs.h $(SYSROOT)/usr/include/apfs/apfs_codecs.h

$(FREESTANDING_OBJDIR)/%.o: src/%.c include/apfs/apfs.h include/apfs/apfs_types.h src/apfs_internal.h
	@mkdir -p $(FREESTANDING_OBJDIR)
	$(EDEN_CC) $(FREESTANDING_CFLAGS) -c $< -o $@

freestanding-check: $(FREESTANDING_OBJS)
	@echo "Checking freestanding objects ($(TARGET_ARCH)) for zero libc/POSIX undefined symbols..."
	@UNDEF=$$(nm -u $(FREESTANDING_OBJS) 2>/dev/null | grep -E '^[[:space:]]*U[[:space:]]+_' | grep -v '_apfs_' | grep -v 'stack_chk' || true); \
	if [ -n "$$UNDEF" ]; then \
		echo "FAIL: unexpected undefined symbols in freestanding $(TARGET_ARCH) build:"; \
		echo "$$UNDEF"; \
		exit 1; \
	fi
	@echo "PASS: freestanding-check ($(TARGET_ARCH)) — 0 warnings, 0 libc/POSIX symbols"

guest-test: $(LIB)
	@mkdir -p $(OBJDIR) $(SYSROOT)/usr/local/bin
	$(EDEN_CC) $(TEST_CFLAGS) tests/test_libapfs.c $(LIB) $(TEST_LDFLAGS) -o $(GUEST_TEST_BIN)
	cp -f $(GUEST_TEST_BIN) $(SYSROOT)/usr/local/bin/test_libapfs
	chmod 755 $(SYSROOT)/usr/local/bin/test_libapfs

host-test:
	@mkdir -p $(HOST_OBJDIR)
	@for f in $(CORE_SRCS); do \
		b=$$(basename $$f .c); \
		/usr/bin/clang -std=c11 -O1 -g -fsanitize=address,undefined -fno-omit-frame-pointer \
			$(COMMON_WARN) -Iinclude -Isrc -c $$f -o $(HOST_OBJDIR)/$$b.o || exit 1; \
	done
	@for f in $(LZFSE_SRCS); do \
		b=$$(basename $$f .c); \
		/usr/bin/clang -std=c11 -O1 -g -fsanitize=address -fno-omit-frame-pointer \
			-Wno-sign-compare -I$(ROOT_SOURCE_DIR)/contrib/lzfse/src -c $$f -o $(HOST_OBJDIR)/$$b.o || exit 1; \
	done
	/usr/bin/clang -std=c11 -O1 -g -fsanitize=address,undefined -fno-omit-frame-pointer \
		$(COMMON_WARN) -Wno-sign-compare -Iinclude -Isrc \
		-I$(ROOT_SOURCE_DIR)/contrib/lzfse/src \
		-I$(ROOT_SOURCE_DIR)/Libraries/zlib \
		$(HOST_OBJDIR)/apfs_*.o $(HOST_OBJDIR)/lzfse_*.o $(HOST_OBJDIR)/lzvn_*.o \
		tests/test_libapfs.c -lz -o $(HOST_OBJDIR)/test_libapfs_host

clean:
	rm -rf $(OBJDIR) $(HOST_OBJDIR)
