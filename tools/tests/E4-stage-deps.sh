#!/bin/sh
# E4: test-time staging of a library dependency for the unmodified Apple
# IONDRVSupport kext.  No source file is edited and nothing is committed.
#
# IONDRVSupport demands library kext com.apple.iokit.IOGraphicsFamily (v1.1).
# ravyn builds its in-tree IOGraphicsFamily sources as IOGOPFramebuffer.kext
# with bundle id com.ravynos.iokit.IOGOPFramebuffer v1.0.0, so kextload cannot
# find the library.  Expose that same built binary under Apple's bundle id and
# version for the boot only; replace (never duplicate) the kext so the class
# registry sees no duplicate IOService subclass.  Cross-lane request: make the
# in-tree kext's bundle id/version Apple-faithful (Docs/handoff/E4.md).
set -eu
HERE=$(CDPATH= cd -- "$(dirname -- "$0")" && pwd)
ROOT=$(CDPATH= cd -- "$HERE/../.." && pwd)
BUILD=${E4_BUILD:-$ROOT/../build}
SYS=$BUILD/sysroot/System/Library/Extensions

src=$SYS/IOGOPFramebuffer.kext
dst=$SYS/IOGraphicsFamily.kext
[ -d "$dst" ] && exit 0
[ -d "$src" ] || { echo "E4-stage-deps: FAIL no $src"; exit 1; }

mv "$src" "$dst"
p=$dst/Contents/Info.plist
sed -i '' 's/com\.ravynos\.iokit\.IOGOPFramebuffer/com.apple.iokit.IOGraphicsFamily/g' "$p"
plutil -replace CFBundleVersion -string 1.1 "$p" >/dev/null
plutil -replace OSBundleCompatibleVersion -string 1.1 "$p" >/dev/null
plutil -lint "$p" >/dev/null || { echo "E4-stage-deps: FAIL plutil"; exit 1; }
echo "E4-stage-deps: PASS staged $dst as com.apple.iokit.IOGraphicsFamily 1.1"
