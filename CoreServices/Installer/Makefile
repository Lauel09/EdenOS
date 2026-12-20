# SPDX-License-Identifier: MPL-2.0
# Makefile for /System/Library/CoreServices/Installer.app (arm64 + amd64)

ROOT ?= $(abspath ../..)
BUILD ?= $(abspath $(ROOT)/../build)
SYSROOT_ARM64 ?= $(BUILD)/sysroot-arm64
SYSROOT_AMD64 ?= $(BUILD)/sysroot-amd64
HOST_SDK ?= $(shell xcrun --sdk macosx --show-sdk-path)
OBJ_DIR ?= $(BUILD)/obj-installer

APP_REL = System/Library/CoreServices/Installer.app
BIN_REL = $(APP_REL)/Contents/MacOS/Installer
PLIST_REL = $(APP_REL)/Contents/Info.plist

COMMON_CFLAGS = -O2 -Wall -Wextra -Wno-deprecated-declarations -Wno-nullability-completeness \
                -fno-objc-arc -fno-autolink -mmacosx-version-min=11.0 -isysroot "$(HOST_SDK)"

.PHONY: all stage stage-arm64 stage-amd64 arm64 amd64 verify clean

all: arm64 amd64
stage: all
stage-arm64: arm64
stage-amd64: amd64

arm64:
	@mkdir -p "$(OBJ_DIR)/arm64" "$(SYSROOT_ARM64)/$(APP_REL)/Contents/MacOS"
	clang -arch arm64 $(COMMON_CFLAGS) -std=c11 -c pkg_payload.c -o "$(OBJ_DIR)/arm64/pkg_payload.o"
	clang -arch arm64 $(COMMON_CFLAGS) -c pkg_engine.m -o "$(OBJ_DIR)/arm64/pkg_engine.o"
	clang -arch arm64 $(COMMON_CFLAGS) -c Installer.m -o "$(OBJ_DIR)/arm64/Installer.o"
	clang -arch arm64 -mmacosx-version-min=11.0 -fno-autolink \
		-Wl,-syslibroot,"$(SYSROOT_ARM64)" \
		-F"$(SYSROOT_ARM64)/System/Library/Frameworks" \
		-F"$(SYSROOT_ARM64)/System/Library/Frameworks/CoreServices.framework/Versions/A/Frameworks" \
		-L"$(SYSROOT_ARM64)/usr/lib" -L"$(SYSROOT_ARM64)/usr/lib/system" \
		"$(OBJ_DIR)/arm64/pkg_payload.o" \
		"$(OBJ_DIR)/arm64/pkg_engine.o" \
		"$(OBJ_DIR)/arm64/Installer.o" \
		-framework AppKit -framework Foundation -framework CoreFoundation \
		-framework CoreServices -framework LaunchServices \
		-lobjc -lSystem \
		-o "$(SYSROOT_ARM64)/$(BIN_REL)"
	chmod 0755 "$(SYSROOT_ARM64)/$(BIN_REL)"
	cp -f Info.plist "$(SYSROOT_ARM64)/$(PLIST_REL)"
	chmod 0644 "$(SYSROOT_ARM64)/$(PLIST_REL)"

amd64:
	@mkdir -p "$(OBJ_DIR)/amd64" "$(SYSROOT_AMD64)/$(APP_REL)/Contents/MacOS"
	clang -arch x86_64 $(COMMON_CFLAGS) -std=c11 -c pkg_payload.c -o "$(OBJ_DIR)/amd64/pkg_payload.o"
	clang -arch x86_64 $(COMMON_CFLAGS) -c pkg_engine.m -o "$(OBJ_DIR)/amd64/pkg_engine.o"
	clang -arch x86_64 $(COMMON_CFLAGS) -c Installer.m -o "$(OBJ_DIR)/amd64/Installer.o"
	clang -arch x86_64 -mmacosx-version-min=11.0 -fno-autolink \
		-Wl,-syslibroot,"$(SYSROOT_AMD64)" \
		-F"$(SYSROOT_AMD64)/System/Library/Frameworks" \
		-F"$(SYSROOT_AMD64)/System/Library/Frameworks/CoreServices.framework/Versions/A/Frameworks" \
		-L"$(SYSROOT_AMD64)/usr/lib" -L"$(SYSROOT_AMD64)/usr/lib/system" \
		"$(OBJ_DIR)/amd64/pkg_payload.o" \
		"$(OBJ_DIR)/amd64/pkg_engine.o" \
		"$(OBJ_DIR)/amd64/Installer.o" \
		-framework AppKit -framework Foundation -framework CoreFoundation \
		-framework CoreServices -framework LaunchServices \
		-lobjc -lSystem \
		-o "$(SYSROOT_AMD64)/$(BIN_REL)"
	chmod 0755 "$(SYSROOT_AMD64)/$(BIN_REL)"
	cp -f Info.plist "$(SYSROOT_AMD64)/$(PLIST_REL)"
	chmod 0644 "$(SYSROOT_AMD64)/$(PLIST_REL)"

verify:
	@echo "=== arm64 Installer ==="
	@lipo -archs "$(SYSROOT_ARM64)/$(BIN_REL)"
	@otool -L "$(SYSROOT_ARM64)/$(BIN_REL)"
	@echo "=== amd64 Installer ==="
	@lipo -archs "$(SYSROOT_AMD64)/$(BIN_REL)"
	@otool -L "$(SYSROOT_AMD64)/$(BIN_REL)"

clean:
	rm -rf "$(OBJ_DIR)" "$(SYSROOT_ARM64)/$(APP_REL)" "$(SYSROOT_AMD64)/$(APP_REL)"
