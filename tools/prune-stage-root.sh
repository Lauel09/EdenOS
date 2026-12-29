#!/bin/sh
# SPDX-License-Identifier: MPL-2.0
# Contributor name: Siddharth Upadhyay
# Contributor email: siddharthu333@gmail.com
# Year: 2026
# prune-stage-root.sh -- Apply the "ship less" transforms to a staged image root
# (never the shared sysroot) right before it is packed into an HFS image.
#
# Every EdenOS image -- arm64 desktop, amd64 laptop USB, the ramdisk, and the
# xnu-boot root -- runs this exactly once on its own staged copy.
#
#   1. strip -S -x: remove debug and local symbols from shipped Mach-O shared
#      libraries (filetype MH_DYLIB), keeping exported symbols unchanged, then
#      re-sign each file (strip invalidates the code signature).  Apple's
#      library strip.  Biggest wins: libWPEWebKit, libJavaScriptCore,
#      libvk_swiftshader, libeden_vkmetal.  When EDEN_SHIP_SYMBOLS_DIR is set
#      (build-image.sh points it at $OUT/symbols), the unstripped original of
#      every stripped library is copied there, keeping its relative path, so
#      crash reports from the shipped image can be symbolicated.
#   2. drop build/dev/test artifacts: *.a, *.dSYM, *.swiftmodule, framework
#      Headers/PrivateHeaders/Modules, and gate/test programs.
#   3. drop the local-AI stack (usr/lib/ggml, libggml*, libllama*, eden-modeld,
#      org.edenos.modeld.plist, FoundationModels.framework) so a sysroot a test
#      once installed into still packs a clean image.
#
# Usage: sh tools/prune-stage-root.sh <staged-root>
set -eu

ROOT_DIR=${1:?usage: sh tools/prune-stage-root.sh <staged-root>}
[ -d "$ROOT_DIR" ] || { echo "prune-stage-root: not a directory: $ROOT_DIR" >&2; exit 2; }
ROOT_DIR=${ROOT_DIR%/}

PYTHON=$(command -v python3 2>/dev/null || true)
STRIP="${EDEN_STRIP:-$(command -v strip 2>/dev/null || true)}"
CODESIGN="${EDEN_CODESIGN:-$(command -v codesign 2>/dev/null || true)}"
SYMBOLS_DIR="${EDEN_SHIP_SYMBOLS_DIR:-}"
[ -z "$SYMBOLS_DIR" ] || mkdir -p "$SYMBOLS_DIR"

# --- 1. strip debug + local symbols from Mach-O libraries, then re-sign ------
# Detect thin/fat Mach-O shared libraries (filetype MH_DYLIB) and strip each in
# place.  Executables and kext bundles are left alone so their entitlements and
# signatures are preserved; only the libraries that carry the bulk of the debug
# and local symbols are touched.
if [ -n "$STRIP" ] && [ -n "$PYTHON" ]; then
    "$PYTHON" - "$ROOT_DIR" <<'PY' | while IFS= read -r _lib; do
import os, struct, sys
root = sys.argv[1]
MH_DYLIB = 6
thin_le = (b'\xcf\xfa\xed\xfe', b'\xce\xfa\xed\xfe')   # MH_MAGIC_64 / MH_MAGIC (LE)
thin_be = (b'\xfe\xed\xfa\xce', b'\xfe\xed\xfa\xcf')   # MH_MAGIC_64 / MH_MAGIC (BE)
fat     = (b'\xca\xfe\xba\xbe', b'\xca\xfe\xba\xbf')   # FAT_MAGIC / FAT_MAGIC_64
for dp, dirs, files in os.walk(root):
    for name in files:
        p = os.path.join(dp, name)
        if os.path.islink(p):
            continue
        try:
            with open(p, 'rb') as f:
                magic = f.read(4)
        except OSError:
            continue
        if len(magic) < 4:
            continue
        if magic in thin_le or magic in thin_be:
            fmt = '<I' if magic in thin_le else '>I'
            try:
                with open(p, 'rb') as f:
                    f.seek(12)
                    ft = struct.unpack(fmt, f.read(4))[0]
            except (OSError, struct.error):
                continue
            if ft == MH_DYLIB:
                print(p)
        elif magic in fat:
            # Our per-arch sysroots are thin; a fat dylib is stripped as-is.
            print(p)
PY
        [ -f "$_lib" ] || continue
        if [ -n "$SYMBOLS_DIR" ]; then
            _rel=${_lib#"$ROOT_DIR"/}
            mkdir -p "$SYMBOLS_DIR/$(dirname "$_rel")"
            cp -p "$_lib" "$SYMBOLS_DIR/$_rel" || { echo "prune-stage-root: cannot save symbols for $_rel" >&2; exit 1; }
        fi
        "$STRIP" -S -x "$_lib" 2>/dev/null || true
        if [ -n "$CODESIGN" ]; then
            "$CODESIGN" -f -s - "$_lib" >/dev/null 2>&1 || true
        fi
    done
fi

# --- 2. drop build/dev/test artifacts ---------------------------------------
find "$ROOT_DIR/usr/lib" -maxdepth 2 -name '*.a' -delete 2>/dev/null || true
find "$ROOT_DIR" -name '*.dSYM' -exec rm -rf {} + 2>/dev/null || true
if [ -d "$ROOT_DIR/usr/lib/swift" ]; then
    find "$ROOT_DIR/usr/lib/swift" -name '*.swiftmodule' -exec rm -rf {} + 2>/dev/null || true
fi
for _fwroot in "$ROOT_DIR/System/Library/Frameworks" \
               "$ROOT_DIR/System/Library/PrivateFrameworks"; do
    [ -d "$_fwroot" ] || continue
    find "$_fwroot" -maxdepth 4 -type d \
        \( -name Headers -o -name PrivateHeaders -o -name Modules \) \
        -exec rm -rf {} + 2>/dev/null || true
done
if [ -d "$ROOT_DIR/usr/local/bin" ]; then
    rm -f "$ROOT_DIR/usr/local/bin"/HB-* \
          "$ROOT_DIR/usr/local/bin"/hb-* \
          "$ROOT_DIR/usr/local/bin"/P8-* \
          "$ROOT_DIR/usr/local/bin"/p8-* \
          "$ROOT_DIR/usr/local/bin"/p8_* \
          "$ROOT_DIR/usr/local/bin"/p1_* \
          "$ROOT_DIR/usr/local/bin"/p0-* \
          "$ROOT_DIR/usr/local/bin"/obs_* \
          "$ROOT_DIR/usr/local/bin"/test_* 2>/dev/null || true
fi

# --- 3. drop the local-AI stack (never shipped in the image) -----------------
rm -rf "$ROOT_DIR/usr/lib/ggml" 2>/dev/null || true
rm -f "$ROOT_DIR/usr/lib/libggml"*.dylib 2>/dev/null || true
rm -f "$ROOT_DIR/usr/lib/libllama"*.dylib 2>/dev/null || true
rm -f "$ROOT_DIR/System/Library/CoreServices/eden-modeld" 2>/dev/null || true
rm -f "$ROOT_DIR/System/Library/LaunchDaemons/org.edenos.modeld.plist" 2>/dev/null || true
rm -rf "$ROOT_DIR/System/Library/Frameworks/FoundationModels.framework" 2>/dev/null || true

echo "prune-stage-root: stripped and pruned $ROOT_DIR" >&2
