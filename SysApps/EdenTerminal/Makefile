# EdenOS — derived from ravynOS (2021-2026, ravynOS Project).
# EdenOS modifications: Copyright (C) 2026 Siddharth Upadhyay.
# Licensed under this file's existing license terms.

# Vendored GNUstep Prompt terminal -> ravynOS Terminal.app
#
# Plain make so it works without bmake/GNUstep-make; the sources are
# upstream and unmodified (see VERSION). Two SDK targets:
#
#   make            ravynOS arm64 SDK/sysroot (default; TARGET_ARCH=arm64)
#   make host       the host Mac's real macOS SDK (validation build)
#   make install    stage Terminal.app into $(SYSROOT)/Applications
#
# The desktop gate launches the staged bundle directly; no loginwindow
# session is required.

REPO    ?= $(CURDIR)/../..
BUILD   ?= $(REPO)/../build
TARGET_ARCH ?= arm64

SRC      = third_party/gnustep-prompt
SRCS     = main.m AppController.m TerminalView.m TerminalPreferences.m \
           TerminalWallpaper.m Terminal/TerminalParser_VT100.m
APPOUT   ?= $(REPO)/out/A13/apps
OBJ      = $(APPOUT)/obj-$(TARGET_ARCH)
PRODUCT  = $(APPOUT)/Terminal-$(TARGET_ARCH).app/Contents/MacOS/Terminal

ifeq ($(TARGET_ARCH),arm64)
TRIPLE  = aarch64-apple-darwin
else
TRIPLE  = x86_64-apple-darwin
endif

SDK     ?= $(or $(realpath $(BUILD)/Developer/Platforms/EdenOS.platform/Developer/SDKs/EdenOS-$(TARGET_ARCH).sdk/usr/include/../..),$(BUILD)/Developer/Platforms/EdenOS.platform/Developer/SDKs/ravynOS-$(TARGET_ARCH).sdk)
SYSROOT ?= $(BUILD)/sysroot-$(TARGET_ARCH)
TC      ?= $(BUILD)/Developer/Platforms/EdenOS.platform/Developer/Toolchains/Default.xctoolchain
CC      = $(TC)/usr/bin/clang
LD      = $(TC)/usr/bin/ld64

CFLAGS = --target=$(TRIPLE) -fno-objc-arc -fobjc-exceptions \
         -Wno-ignored-pragmas -DTERMINAL_RAVYN_APPKIT \
         -include $(CURDIR)/compat/gnustep_compat.h \
         -g -O1 --sysroot=$(SDK) \
         -I$(REPO)/Frameworks -I$(REPO)/Frameworks/AppKit/Headers \
         -I$(REPO)/Frameworks/Foundation/Headers -I$(CURDIR)/$(SRC)
LDFLAGS = --target=$(TRIPLE) --sysroot=$(SDK) --ld-path=$(LD) -pthread \
          -F$(SYSROOT)/System/Library/Frameworks \
          -framework AppKit -framework Foundation -framework CoreGraphics \
          -framework Onyx2D -framework CoreFoundation -lobjc -lSystem -lm

all: $(PRODUCT)

$(PRODUCT): $(SRCS:%=$(SRC)/%)
	@mkdir -p $(OBJ)
	@set -e; for f in $(SRCS); do \
	    o=$(OBJ)/`basename $$f .m`.o; \
	    echo "  CC $$f"; \
	    $(CC) $(CFLAGS) -c $(SRC)/$$f -o $$o; \
	done
	@mkdir -p `dirname $(PRODUCT)`
	$(CC) -o $(PRODUCT) $(OBJ)/*.o $(LDFLAGS)
	@echo "Terminal.app built: $(PRODUCT)"

install: $(PRODUCT)
	@mkdir -p $(SYSROOT)/Applications/Terminal.app/Contents/MacOS \
	          $(SYSROOT)/Applications/Terminal.app/Contents/Resources
	cp -f $(PRODUCT) $(SYSROOT)/Applications/Terminal.app/Contents/MacOS/Terminal
	cp -f Info.plist $(SYSROOT)/Applications/Terminal.app/Contents/Info.plist
	cp -f $(SRC)/Resources/Terminal.png \
	      $(SYSROOT)/Applications/Terminal.app/Contents/Resources/
	cp -f $(SRC)/COPYING $(SRC)/COPYING.engine \
	      $(SYSROOT)/Applications/Terminal.app/Contents/Resources/
	@echo "staged $(SYSROOT)/Applications/Terminal.app"

# Host-SDK validation build of the same sources (no ravynOS SDK).
host:
	@mkdir -p $(APPOUT)/host-obj
	@set -e; for f in $(SRCS); do \
	    o=$(APPOUT)/host-obj/`basename $$f .m`.o; \
	    echo "  CC(host) $$f"; \
	    xcrun clang -fno-objc-arc -fobjc-exceptions -Wno-ignored-pragmas \
	        -include $(CURDIR)/compat/gnustep_compat.h -g -O1 \
	        -I$(CURDIR)/$(SRC) -c $(SRC)/$$f -o $$o; \
	done
	@mkdir -p $(APPOUT)/host
	xcrun clang -o $(APPOUT)/host/Terminal $(APPOUT)/host-obj/*.o \
	    -framework AppKit -framework Foundation -lm
	@echo "host Terminal built: $(APPOUT)/host/Terminal"

clean:
	rm -rf $(OBJ) $(APPOUT)/Terminal-$(TARGET_ARCH).app $(APPOUT)/host $(APPOUT)/host-obj

.PHONY: all install host clean
