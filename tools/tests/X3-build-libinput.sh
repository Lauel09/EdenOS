#!/bin/sh
# X3: rebuild libinput.c into the private build's SRCKEY libinput.a
# (temporary instrumentation build helper).
set -eu
ROOT=$(CDPATH= cd -- "$(dirname -- "$0")/../.." && pwd)
BUILD=$ROOT/../build
TOOLS=$BUILD/Developer/Platforms/ravynOS.platform/Developer/Toolchains/Default.xctoolchain/usr/bin
SDK=$BUILD/Developer/Platforms/ravynOS.platform/Developer/SDKs/ravynOS.sdk
SRCKEY=/Users/ariya/Documents/ravyn-os-test/ravynos
LI=$BUILD$SRCKEY/CoreServices/WindowServer/libinput
SRC=$ROOT/CoreServices/WindowServer/libinput

"$TOOLS/clang" --sysroot=$SDK -D__ravynos__ \
  -I$SRC -I$SRC/src -I$SRC/include -I$LI -I$ROOT/CoreServices/WindowServer/libevdev \
  -mmacos-version-min=10.15 -Wno-everything \
  -DHTTP_DOC_LINK='"https://wayland.freedesktop.org/libinput/doc/1.25.0"' \
  -DLIBINPUT_QUIRKS_DIR='"/System/Library/CoreServices/WindowServer.app/Contents/Resources"' \
  -DLIBINPUT_QUIRKS_OVERRIDE_FILE='"/System/Library/CoreServices/WindowServer.app/Contents/Resources/local-overrides.quirks"' \
  -DLIBINPUT_QUIRKS_SRCDIR='"'$ROOT'/CoreServices/WindowServer/libinput/quirks"' \
  -D_GNU_SOURCE=1 -DHAVE_LOCALE_H -DMESON_BUILD_ROOT='""' \
  -DHAVE_LIBEVDEV_DISABLE_PROPERTY -DHAVE_LIBWACOM=0 -fPIC \
  -c "$SRC/src/libinput.c" -o "$LI/libinput.o"
"$TOOLS/ar" rcs "$LI/libinput.a" "$LI/libinput.o"
echo "X3: rebuilt $LI/libinput.a"
