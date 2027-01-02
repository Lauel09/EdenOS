# SPDX-License-Identifier: MPL-2.0
# Contributor name: Siddharth Upadhyay
# Contributor email: siddharthu333@gmail.com
# Year: 2027
#
# Build and assemble Editor.app. All build products (SwiftPM scratch path,
# generated icon and the app bundle) stay outside the source tree in
# ../build, as the EdenOS build rules require.

ROOT        := $(abspath ../..)
BUILD_ROOT  ?= $(abspath $(ROOT)/../build)
ARCH        ?= arm64
ifeq ($(ARCH),amd64)
SWIFT_ARCH  := x86_64
SYSROOT_ARCH := amd64
else ifeq ($(ARCH),x86_64)
SWIFT_ARCH  := x86_64
SYSROOT_ARCH := amd64
else
SWIFT_ARCH  := arm64
SYSROOT_ARCH := arm64
endif
SYSROOT_DIR ?= $(BUILD_ROOT)/sysroot-$(SYSROOT_ARCH)
CONFIG      ?= release
APP_NAME    := Editor
APP_BUNDLE  := Editor.app
OUT_DIR     := $(BUILD_ROOT)/$(APP_BUNDLE)
STAGE_DIR   := $(SYSROOT_DIR)/Applications/$(APP_BUNDLE)
SCRATCH     := $(BUILD_ROOT)/editor-swift-$(SYSROOT_ARCH)
ICON_DIR    := $(BUILD_ROOT)/editor-icon
ICON        := $(ICON_DIR)/AppIcon.icns
SWIFT       ?= xcrun swift
SWIFT_BUILD ?= xcrun swift build

.PHONY: all app stage-arch icon clean run

all: app

icon:
	@mkdir -p "$(ICON_DIR)"
	@if [ ! -f "$(ICON)" ] || [ Tools/make_appicon.swift -nt "$(ICON)" ]; then \
		$(SWIFT) Tools/make_appicon.swift "$(ICON)"; \
	fi

app: icon
	@mkdir -p "$(SCRATCH)"
	$(SWIFT_BUILD) --package-path . --scratch-path "$(SCRATCH)" --arch $(SWIFT_ARCH) -c $(CONFIG)
	rm -rf "$(OUT_DIR)"
	mkdir -p "$(OUT_DIR)/Contents/MacOS" "$(OUT_DIR)/Contents/Resources"
	cp -f "$(SCRATCH)/$(CONFIG)/$(APP_NAME)" "$(OUT_DIR)/Contents/MacOS/$(APP_NAME)"
	cp -f Resources/Info.plist "$(OUT_DIR)/Contents/Info.plist"
	printf 'APPL????' > "$(OUT_DIR)/Contents/PkgInfo"
	cp -f "$(ICON)" "$(OUT_DIR)/Contents/Resources/AppIcon.icns"
	codesign --force --deep --sign - "$(OUT_DIR)" >/dev/null 2>&1 || true
	@echo "Built $(OUT_DIR) ($(SWIFT_ARCH))"

stage-arch: icon
	@mkdir -p "$(SCRATCH)" "$(SYSROOT_DIR)/Applications"
	$(SWIFT_BUILD) --package-path . --scratch-path "$(SCRATCH)" --arch $(SWIFT_ARCH) -c $(CONFIG)
	rm -rf "$(STAGE_DIR)"
	mkdir -p "$(STAGE_DIR)/Contents/MacOS" "$(STAGE_DIR)/Contents/Resources"
	cp -f "$(SCRATCH)/$(CONFIG)/$(APP_NAME)" "$(STAGE_DIR)/Contents/MacOS/$(APP_NAME)"
	cp -f Resources/Info.plist "$(STAGE_DIR)/Contents/Info.plist"
	printf 'APPL????' > "$(STAGE_DIR)/Contents/PkgInfo"
	cp -f "$(ICON)" "$(STAGE_DIR)/Contents/Resources/AppIcon.icns"
	codesign --force --deep --sign - "$(STAGE_DIR)" >/dev/null 2>&1 || true
	@echo "Staged $(STAGE_DIR) ($(SWIFT_ARCH))"

clean:
	rm -rf "$(OUT_DIR)" "$(ICON_DIR)" "$(SCRATCH)"
