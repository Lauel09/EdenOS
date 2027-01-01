# EdenOS — derived from ravynOS (2021-2026, ravynOS Project).
# EdenOS modifications: Copyright (C) 2026 Siddharth Upadhyay.
# Licensed under this file's existing license terms.

# EdenDesktopApp — AppKit desktop shell (guest arm64 + host validation).
#
#   make            ravynOS arm64 SDK (needs staged AppKit: A14 build)
#   make host       host Mac AppKit, output host-build/EdenDesktopApp
#   make install    stage EdenDesktop.app into $(SYSROOT)/Applications

REPO   ?= $(CURDIR)/../../..
BUILD  ?= $(REPO)/../build
TARGET_ARCH ?= arm64

ifeq ($(TARGET_ARCH),arm64)
TRIPLE = aarch64-apple-darwin
else
TRIPLE = x86_64-apple-darwin
endif
SDK     = $(or $(realpath $(BUILD)/Developer/Platforms/EdenOS.platform/Developer/SDKs/EdenOS-$(TARGET_ARCH).sdk/usr/include/../..),$(BUILD)/Developer/Platforms/EdenOS.platform/Developer/SDKs/ravynOS-$(TARGET_ARCH).sdk)
SYSROOT = $(BUILD)/sysroot-$(TARGET_ARCH)
TC      = $(BUILD)/Developer/Platforms/EdenOS.platform/Developer/Toolchains/Default.xctoolchain
CC      = $(TC)/usr/bin/clang
LD      = $(TC)/usr/bin/ld64
APPOUT  ?= $(REPO)/out/A13/apps
APP     = $(APPOUT)/EdenDesktop-$(TARGET_ARCH).app/Contents/MacOS/EdenDesktopApp

CFLAGS  = --target=$(TRIPLE) -fobjc-arc -fobjc-exceptions -g \
          -mmacos-version-min=10.15 --sysroot=$(SDK) \
          -I$(REPO)/Frameworks -I$(REPO)/Frameworks/AppKit/Headers \
          -I$(REPO)/Frameworks/Foundation/Headers
LDFLAGS = --target=$(TRIPLE) --sysroot=$(SDK) --ld-path=$(LD) -pthread \
          -F$(SYSROOT)/System/Library/Frameworks \
          -framework AppKit -framework Foundation -framework CoreGraphics \
          -framework Onyx2D -framework CoreFoundation -lobjc -lSystem -lm

all: $(APP)

$(APP): EdenDesktopApp.m
	@mkdir -p `dirname $(APP)`
	$(CC) $(CFLAGS) -o $(APP) EdenDesktopApp.m $(LDFLAGS)
	@echo "EdenDesktop.app built: $(APP)"

install: $(APP)
	@mkdir -p $(SYSROOT)/Applications/EdenDesktop.app/Contents/MacOS
	cp -f $(APP) $(SYSROOT)/Applications/EdenDesktop.app/Contents/MacOS/
	cp -f Info.plist $(SYSROOT)/Applications/EdenDesktop.app/Contents/Info.plist
	@echo "staged $(SYSROOT)/Applications/EdenDesktop.app"

host:
	@mkdir -p $(APPOUT)/host
	xcrun clang -fobjc-arc -fobjc-exceptions -g -o $(APPOUT)/host/EdenDesktopApp \
	    EdenDesktopApp.m -framework AppKit -framework Foundation -lm
	@echo "host EdenDesktopApp built: $(APPOUT)/host/EdenDesktopApp"

clean:
	rm -rf $(APPOUT)/EdenDesktop-$(TARGET_ARCH).app $(APPOUT)/host/EdenDesktopApp

.PHONY: all install host clean
