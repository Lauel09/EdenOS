# SPDX-License-Identifier: MPL-2.0
# eden-toolchain.mk -- Single source of truth for EdenOS dual-arch Makefile builds.
#
# Include from any component Makefile:
#   EDEN_ARCH ?= arm64   # or amd64
#   include $(EDEN_ROOT)/tools/build/eden-toolchain.mk
#
# Exports:
#   EDEN_ARCH          (arm64 | amd64)
#   EDEN_TRIPLE        (aarch64-apple-darwin | x86_64-apple-darwin)
#   EDEN_BUILD_DIR     (../build)
#   EDEN_TC            (Default.xctoolchain)
#   EDEN_SYSROOT       (../build/sysroot-arm64 | ../build/sysroot-amd64)
#   EDEN_SDKROOT       (EdenOS-<arch>.sdk; arm64 also as ravynOS-arm64.sdk)
#   EDEN_CC, EDEN_CXX, EDEN_AR, EDEN_LIBTOOL, EDEN_LD, EDEN_STRIP
#   EDEN_COMMON_CFLAGS (includes -march=penryn -mno-avx -mno-avx2 -mno-fma on amd64)
#   EDEN_COMMON_LDFLAGS

EDEN_ARCH ?= arm64
EDEN_ROOT ?= $(abspath $(dir $(lastword $(MAKEFILE_LIST)))/../..)
EDEN_BUILD_DIR ?= $(abspath $(EDEN_ROOT)/../build)
EDEN_MACOS_VERSION_MIN ?= 10.15

EDEN_TC := $(EDEN_BUILD_DIR)/Developer/Platforms/EdenOS.platform/Developer/Toolchains/Default.xctoolchain
ifeq ($(wildcard $(EDEN_TC)/usr/bin/clang),)
  EDEN_TC := $(EDEN_BUILD_DIR)/Developer/Platforms/ravynOS.platform/Developer/Toolchains/Default.xctoolchain
endif

ifeq ($(EDEN_ARCH),arm64)
  EDEN_TRIPLE      := aarch64-apple-darwin
  EDEN_CLANG_ARCH  := arm64
  EDEN_SYSROOT     := $(EDEN_BUILD_DIR)/sysroot-arm64
  EDEN_SDKROOT     := $(or $(realpath $(EDEN_BUILD_DIR)/Developer/Platforms/EdenOS.platform/Developer/SDKs/EdenOS-arm64.sdk/usr/include/../..),$(EDEN_BUILD_DIR)/Developer/Platforms/EdenOS.platform/Developer/SDKs/ravynOS-arm64.sdk)
  EDEN_CPU_FLAGS   :=
else ifeq ($(filter $(EDEN_ARCH),amd64 x86_64),$(EDEN_ARCH))
  EDEN_ARCH        := amd64
  EDEN_TRIPLE      := x86_64-apple-darwin
  EDEN_CLANG_ARCH  := x86_64
  EDEN_SYSROOT     := $(EDEN_BUILD_DIR)/sysroot-amd64
  EDEN_SDKROOT     := $(EDEN_BUILD_DIR)/Developer/Platforms/EdenOS.platform/Developer/SDKs/EdenOS-amd64.sdk
  EDEN_CPU_FLAGS   := -march=penryn -mno-avx -mno-avx2 -mno-fma
  ifeq ($(strip $(EDEN_SDKROOT)),)
    $(error eden-toolchain.mk: amd64 SDK missing (refusing to fall back to arm64))
  endif
  ifeq ($(wildcard $(EDEN_SDKROOT)/usr/include),)
    $(error eden-toolchain.mk: amd64 SDK missing or empty at '$(EDEN_SDKROOT)' (refusing to fall back to arm64))
  endif
else
  $(error eden-toolchain.mk: unsupported EDEN_ARCH='$(EDEN_ARCH)' (expected arm64 or amd64))
endif

EDEN_CCACHE := $(shell command -v ccache 2>/dev/null)
ifeq ($(EDEN_NO_CCACHE),1)
  EDEN_CCACHE :=
endif

EDEN_CC      := $(EDEN_CCACHE) $(EDEN_TC)/usr/bin/clang
EDEN_CXX     := $(EDEN_CCACHE) $(EDEN_TC)/usr/bin/clang++
EDEN_AR      := $(EDEN_TC)/usr/bin/ar
EDEN_RANLIB  := $(EDEN_TC)/usr/bin/ranlib
EDEN_LIBTOOL := $(EDEN_TC)/usr/bin/libtool
EDEN_LD      := $(EDEN_TC)/usr/bin/ld64
EDEN_STRIP   := $(EDEN_TC)/usr/bin/strip
EDEN_LIPO    := $(EDEN_TC)/usr/bin/lipo

EDEN_COMMON_CFLAGS := \
  -target $(EDEN_TRIPLE) \
  -arch $(EDEN_CLANG_ARCH) \
  $(EDEN_CPU_FLAGS) \
  -mmacosx-version-min=$(EDEN_MACOS_VERSION_MIN) \
  -isysroot $(EDEN_SDKROOT) \
  -I$(EDEN_ROOT)/include

EDEN_COMMON_LDFLAGS := \
  -target $(EDEN_TRIPLE) \
  -arch $(EDEN_CLANG_ARCH) \
  -isysroot $(EDEN_SDKROOT) \
  -L$(EDEN_SYSROOT)/usr/lib \
  -F$(EDEN_SYSROOT)/System/Library/Frameworks

# Helper: stamp include/eden/buildstamp.h (branch, commit, arch, UTC)
define eden-gen-buildstamp
	sh $(EDEN_ROOT)/tools/build/gen-buildstamp.sh --arch $(EDEN_ARCH)
endef

# Helper: run verify-bin.sh on a built binary
#   $(call eden-verify-bin,/path/to/binary)
define eden-verify-bin
	sh $(EDEN_ROOT)/tools/fleet/verify-bin.sh $(EDEN_ARCH) "$(1)"
endef
