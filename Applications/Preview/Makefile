# SPDX-License-Identifier: MPL-2.0
# Contributor name: Siddharth Upadhyay
# Contributor email: siddharthu333@gmail.com
# Year: 2027
#
# Build & assemble Preview.app. All build products (SwiftPM scratch path,
# generated icon and the app bundle) stay outside the source tree in
# ../build, as the EdenOS build rules require.

ROOT        := $(abspath ../..)
BUILD_ROOT  := $(abspath $(ROOT)/../build)
CONFIG      ?= release
APP_NAME    := Preview
APP_BUNDLE  := Preview.app
OUT_DIR     := $(BUILD_ROOT)/$(APP_BUNDLE)
SCRATCH     := $(BUILD_ROOT)/preview-swift
ICON_DIR    := $(BUILD_ROOT)/preview-icon
ICON        := $(ICON_DIR)/AppIcon.icns
SIGIL_SRC   := Resources/Icons
SWIFT       ?= xcrun swift
SWIFT_BUILD ?= xcrun swift build

.PHONY: all app icon sigils clean run

all: app

icon:
	@mkdir -p "$(ICON_DIR)"
	@if [ ! -f "$(ICON)" ] || [ Tools/make_appicon.swift -nt "$(ICON)" ]; then \
		$(SWIFT) Tools/make_appicon.swift "$(ICON)"; \
	fi

sigils:
	@if [ -z "$$(ls $(SIGIL_SRC)/*.pdf 2>/dev/null)" ]; then \
		$(SWIFT) Tools/make_icons.swift "$(SIGIL_SRC)"; \
	fi

app: icon sigils
	@mkdir -p "$(SCRATCH)"
	$(SWIFT_BUILD) --package-path . --scratch-path "$(SCRATCH)" -c $(CONFIG)
	rm -rf "$(OUT_DIR)"
	mkdir -p "$(OUT_DIR)/Contents/MacOS" "$(OUT_DIR)/Contents/Resources/Icons"
	cp -f "$(SCRATCH)/$(CONFIG)/$(APP_NAME)" "$(OUT_DIR)/Contents/MacOS/$(APP_NAME)"
	cp -f Resources/Info.plist "$(OUT_DIR)/Contents/Info.plist"
	printf 'APPL????' > "$(OUT_DIR)/Contents/PkgInfo"
	cp -f "$(ICON)" "$(OUT_DIR)/Contents/Resources/AppIcon.icns"
	cp -f $(SIGIL_SRC)/*.pdf "$(OUT_DIR)/Contents/Resources/Icons/"
	codesign --force --deep --sign - "$(OUT_DIR)" >/dev/null 2>&1 || true
	@echo "Built $(OUT_DIR)"

clean:
	rm -rf "$(OUT_DIR)" "$(ICON_DIR)"
