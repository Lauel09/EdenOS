# RavynDesktopApp — AppKit desktop shell (guest arm64 + host validation).
#
#   make            ravynOS arm64 SDK (needs staged AppKit: A14 build)
#   make host       host Mac AppKit, output host-build/RavynDesktopApp
#   make install    stage RavynDesktop.app into $(SYSROOT)/Applications

REPO   ?= $(CURDIR)/../../..
BUILD  ?= $(REPO)/../build
TARGET_ARCH ?= arm64

ifeq ($(TARGET_ARCH),arm64)
TRIPLE = aarch64-apple-darwin
else
TRIPLE = x86_64-apple-darwin
endif
SDK     = $(BUILD)/Developer/Platforms/ravynOS.platform/Developer/SDKs/ravynOS-$(TARGET_ARCH).sdk
SYSROOT = $(BUILD)/sysroot-$(TARGET_ARCH)
TC      = $(BUILD)/Developer/Platforms/ravynOS.platform/Developer/Toolchains/Default.xctoolchain
CC      = $(TC)/usr/bin/clang
LD      = $(TC)/usr/bin/ld64
APPOUT  ?= $(REPO)/out/A13/apps
APP     = $(APPOUT)/RavynDesktop-$(TARGET_ARCH).app/Contents/MacOS/RavynDesktopApp

CFLAGS  = --target=$(TRIPLE) -fobjc-arc -fobjc-exceptions -g \
          -mmacos-version-min=10.15 --sysroot=$(SDK) \
          -I$(REPO)/Frameworks -I$(REPO)/Frameworks/AppKit/Headers \
          -I$(REPO)/Frameworks/Foundation/Headers
LDFLAGS = --target=$(TRIPLE) --sysroot=$(SDK) --ld-path=$(LD) -pthread \
          -F$(SYSROOT)/System/Library/Frameworks \
          -framework AppKit -framework Foundation -framework CoreGraphics \
          -framework Onyx2D -framework CoreFoundation -lobjc -lSystem -lm

all: $(APP)

$(APP): RavynDesktopApp.m
	@mkdir -p `dirname $(APP)`
	$(CC) $(CFLAGS) -o $(APP) RavynDesktopApp.m $(LDFLAGS)
	@echo "RavynDesktop.app built: $(APP)"

install: $(APP)
	@mkdir -p $(SYSROOT)/Applications/RavynDesktop.app/Contents/MacOS
	cp -f $(APP) $(SYSROOT)/Applications/RavynDesktop.app/Contents/MacOS/
	cp -f Info.plist $(SYSROOT)/Applications/RavynDesktop.app/Contents/Info.plist
	@echo "staged $(SYSROOT)/Applications/RavynDesktop.app"

host:
	@mkdir -p $(APPOUT)/host
	xcrun clang -fobjc-arc -fobjc-exceptions -g -o $(APPOUT)/host/RavynDesktopApp \
	    RavynDesktopApp.m -framework AppKit -framework Foundation -lm
	@echo "host RavynDesktopApp built: $(APPOUT)/host/RavynDesktopApp"

clean:
	rm -rf $(APPOUT)/RavynDesktop-$(TARGET_ARCH).app $(APPOUT)/host/RavynDesktopApp

.PHONY: all install host clean
