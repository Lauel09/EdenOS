# SPDX-License-Identifier: MPL-2.0
# Contributor name: Siddharth Upadhyay
# Contributor email: siddharthu333@gmail.com
# Year: 2026

EDEN_ARCH ?= arm64
EDEN_ROOT := $(abspath $(dir $(lastword $(MAKEFILE_LIST)))/../..)
include $(EDEN_ROOT)/tools/build/eden-toolchain.mk
export CCACHE_DIR ?= $(EDEN_BUILD_DIR)/ccache

# Prefer strictly arch-isolated sdk-edenos-$(EDEN_ARCH) when present.
ifneq ($(wildcard $(EDEN_BUILD_DIR)/sdk-edenos-$(EDEN_ARCH)/usr/include),)
  HSUI_SDKROOT ?= $(EDEN_BUILD_DIR)/sdk-edenos-$(EDEN_ARCH)
else
  HSUI_SDKROOT ?= $(EDEN_SDKROOT)
endif

HSUI_SYSROOT ?= $(EDEN_SYSROOT)
HSUI_OBJ_DIR ?= $(EDEN_BUILD_DIR)/obj-harmony-shell-ui-$(EDEN_ARCH)
HSUI_LIB     := $(HSUI_OBJ_DIR)/libHarmonyShellUI.a

HSUI_HEADERS := \
	HarmonyShellUI.h \
	HSUITheme.h \
	HSUICanvas.h \
	HSUISurfaceWindow.h \
	HSUIControls.h \
	HSUIOverlayCoordinator.h

HSUI_SRCS := \
	HSUITheme.m \
	HSUICanvas.m \
	HSUISurfaceWindow.m \
	HSUIControls.m \
	HSUIOverlayCoordinator.m

HSUI_OBJS := $(patsubst %.m,$(HSUI_OBJ_DIR)/%.o,$(HSUI_SRCS))

HSUI_CFLAGS := \
	-target $(EDEN_TRIPLE) \
	-arch $(EDEN_CLANG_ARCH) \
	$(EDEN_CPU_FLAGS) \
	-mmacosx-version-min=$(EDEN_MACOS_VERSION_MIN) \
	-isysroot $(HSUI_SDKROOT) \
	-O2 -fPIC -fblocks -fobjc-arc \
	-Wall -Wextra -Werror \
	-Wno-unused-parameter -Wno-nullability-completeness \
	-I$(CURDIR) \
	-I$(EDEN_ROOT)/include \
	-iframework $(HSUI_SYSROOT)/System/Library/Frameworks \
	-iframework $(HSUI_SYSROOT)/System/Library/PrivateFrameworks \
	-I$(EDEN_ROOT)/Frameworks \
	-I$(EDEN_ROOT)/PrivateFrameworks \
	-iframework $(HSUI_SDKROOT)/System/Library/Frameworks

.PHONY: all install clean

all: $(HSUI_LIB)

$(HSUI_OBJ_DIR):
	@mkdir -p $(HSUI_OBJ_DIR)

$(HSUI_OBJ_DIR)/HSUICanvas.o: HSUICanvas.m $(HSUI_HEADERS) | $(HSUI_OBJ_DIR)
	$(EDEN_CC) $(HSUI_CFLAGS) -fno-objc-arc -c $< -o $@

$(HSUI_OBJ_DIR)/HSUISurfaceWindow.o: HSUISurfaceWindow.m $(HSUI_HEADERS) | $(HSUI_OBJ_DIR)
	$(EDEN_CC) $(HSUI_CFLAGS) -fno-objc-arc -c $< -o $@

$(HSUI_OBJ_DIR)/HSUIControls.o: HSUIControls.m $(HSUI_HEADERS) | $(HSUI_OBJ_DIR)
	$(EDEN_CC) $(HSUI_CFLAGS) -fno-objc-arc -c $< -o $@

$(HSUI_OBJ_DIR)/HSUIOverlayCoordinator.o: HSUIOverlayCoordinator.m $(HSUI_HEADERS) | $(HSUI_OBJ_DIR)
	$(EDEN_CC) $(HSUI_CFLAGS) -fno-objc-arc -c $< -o $@

$(HSUI_OBJ_DIR)/%.o: %.m $(HSUI_HEADERS) | $(HSUI_OBJ_DIR)
	$(EDEN_CC) $(HSUI_CFLAGS) -c $< -o $@

$(HSUI_LIB): $(HSUI_OBJS)
	rm -f $@
	$(EDEN_AR) rcs $@ $(HSUI_OBJS)
	$(EDEN_RANLIB) $@

install: $(HSUI_LIB)
	mkdir -p $(HSUI_SYSROOT)/usr/lib $(HSUI_SYSROOT)/usr/include/HarmonyShellUI
	cp -f $(HSUI_LIB) $(HSUI_SYSROOT)/usr/lib/libHarmonyShellUI.a
	for h in $(HSUI_HEADERS); do \
		cp -f $(CURDIR)/$$h $(HSUI_SYSROOT)/usr/include/HarmonyShellUI/$$h; \
	done

clean:
	rm -rf $(HSUI_OBJ_DIR)
