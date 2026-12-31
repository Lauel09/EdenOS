#!/bin/sh
# SPDX-License-Identifier: MPL-2.0
# Contributor name: Siddharth Upadhyay
# Contributor email: siddharthu333@gmail.com
# Year: 2026
# HB-P1-ROOTGROW gate: eden-rootgrow (grow the booted RAVYNROOT GPT partition
# and HFS+ volume to fill the disk on first boot).
#
# Host checks:
#   - prune-stage-root.sh keeps /usr/libexec/eden-rootgrow and
#     org.edenos.rootgrow.plist while still dropping the usual dev/AI artifacts
#   - the LaunchDaemon plist runs /usr/libexec/eden-rootgrow at load
# QEMU proof (tools/tests/HB-P1-ROOTGROW-proof.py):
#   - unjournaled image -> 8 MiB journal -> GPT grow (FirstUsableLBA 66,
#     primary array LBA 34, gdisk -l clean) -> HFS grow -> MBR size -> fsck
#   - dummy non-boot NVMe untouched; rerun is a no-op; stale MBR-only fix
#   - same-size disk stays unjournaled; 120 GiB disk gets a 16 MiB journal
#   - -no_rootgrow and read-only root (single-user remount) stop untouched
#   - power cuts after journal enable and each GPT write (backup, primary,
#     primary header) recover on the next boot and fix the MBR
set -eu

export PATH="/opt/homebrew/bin:/usr/local/bin:$PATH"
SCRIPT_DIR="$(CDPATH= cd -- "$(dirname -- "$0")" && pwd)"
ROOT="$(CDPATH= cd -- "$SCRIPT_DIR/../.." && pwd)"
OUT="${P1_ROOTGROW_OUT:-$ROOT/out/HB-P1-ROOTGROW}"
WORK="/tmp/eden-rootgrow-$$"
BUILD="$(CDPATH= cd -- "$ROOT/../build" && pwd -P)"
SYSROOT="${GATE_SYSROOT_AMD64:-${XNU_BOOT_AMD64_SYSROOT:-$BUILD/sysroot-amd64}}"
trap 'rm -rf "$WORK"' EXIT INT TERM
mkdir -p "$OUT" "$OUT/evidence" "$WORK"

fail() {
    printf 'FAIL: %s\n' "$*" >&2
    exit 1
}

[ -d "$SYSROOT" ] || fail "no amd64 sysroot at $SYSROOT (build the desktop/userland first)"
SYSROOT="$(CDPATH= cd -- "$SYSROOT" && pwd -P)"
BIN="$SYSROOT/usr/libexec/eden-rootgrow"
PLIST="$SYSROOT/System/Library/LaunchDaemons/org.edenos.rootgrow.plist"
[ -x "$BIN" ] || fail "missing $BIN (run tools/build-desktop-services.sh amd64)"
[ -f "$PLIST" ] || fail "missing $PLIST (run tools/build-desktop-services.sh amd64)"
cmp -s "$PLIST" "$ROOT/SystemLibrary/LaunchDaemons/org.edenos.rootgrow.plist" ||
    fail "staged plist differs from SystemLibrary/LaunchDaemons/org.edenos.rootgrow.plist"

echo "=== [1/3] Plist + prune-stage-root.sh keep eden-rootgrow ==="
if ! python3 - "$ROOT/SystemLibrary/LaunchDaemons/org.edenos.rootgrow.plist" <<'PY'
import plistlib, sys
p = plistlib.load(open(sys.argv[1], "rb"))
assert p["Label"] == "org.edenos.rootgrow", p.get("Label")
assert p["ProgramArguments"] == ["/usr/libexec/eden-rootgrow"], p["ProgramArguments"]
assert p["RunAtLoad"] is True and p["KeepAlive"] is False, p
print("plist OK: RunAtLoad=true KeepAlive=false ProgramArguments=/usr/libexec/eden-rootgrow")
PY
then
    fail "invalid org.edenos.rootgrow.plist"
fi

PRUNE_WORK="$WORK/prune"
mkdir -p "$PRUNE_WORK/usr/libexec" "$PRUNE_WORK/usr/lib" \
         "$PRUNE_WORK/System/Library/LaunchDaemons" \
         "$PRUNE_WORK/System/Library/CoreServices" "$WORK/symbols"
cp -p "$BIN" "$PRUNE_WORK/usr/libexec/eden-rootgrow"
cp "$PLIST" "$PRUNE_WORK/System/Library/LaunchDaemons/org.edenos.rootgrow.plist"
cp "$ROOT/SystemLibrary/LaunchDaemons/org.edenos.modeld.plist" \
   "$PRUNE_WORK/System/Library/LaunchDaemons/org.edenos.modeld.plist"
: > "$PRUNE_WORK/usr/lib/libprune-sentinel.a"
: > "$PRUNE_WORK/System/Library/CoreServices/eden-modeld"
EDEN_SHIP_SYMBOLS_DIR="$WORK/symbols" sh "$ROOT/tools/prune-stage-root.sh" "$PRUNE_WORK" \
    > "$OUT/prune-test.log" 2>&1 || fail "prune-stage-root.sh failed (see $OUT/prune-test.log)"
[ -x "$PRUNE_WORK/usr/libexec/eden-rootgrow" ] ||
    fail "prune-stage-root.sh removed /usr/libexec/eden-rootgrow"
[ -f "$PRUNE_WORK/System/Library/LaunchDaemons/org.edenos.rootgrow.plist" ] ||
    fail "prune-stage-root.sh removed org.edenos.rootgrow.plist"
[ ! -e "$PRUNE_WORK/usr/lib/libprune-sentinel.a" ] || fail "prune did not drop .a artifact"
[ ! -e "$PRUNE_WORK/System/Library/CoreServices/eden-modeld" ] || fail "prune did not drop eden-modeld"
[ ! -e "$PRUNE_WORK/System/Library/LaunchDaemons/org.edenos.modeld.plist" ] ||
    fail "prune did not drop org.edenos.modeld.plist"
echo "prune OK: eden-rootgrow + plist kept; dev/AI artifacts pruned"

echo "=== [2/3] Build amd64 laptop USB image from $SYSROOT ==="
rm -rf "$OUT/image"
XNU_BOOT_AMD64_SYSROOT="$SYSROOT" sh "$ROOT/tools/xnu-boot.sh" \
    --arch x86_64 --laptop --build-only --out "$OUT/image" \
    > "$OUT/image-build.log" 2>&1 ||
    fail "image build failed (see $OUT/image-build.log)"
python3 "$ROOT/tools/image/usbdisk.py" verify "$OUT/image/usb.img" ||
    fail "usb.img verify failed"
[ -x "$OUT/image/root/usr/libexec/eden-rootgrow" ] ||
    fail "built image root is missing /usr/libexec/eden-rootgrow"
[ -f "$OUT/image/root/System/Library/LaunchDaemons/org.edenos.rootgrow.plist" ] ||
    fail "built image root is missing org.edenos.rootgrow.plist"
echo "image OK: $(python3 - "$OUT/image/usb.img" <<'PY'
import os, sys
print(f"{os.path.getsize(sys.argv[1]) >> 20} MiB")
PY
)"

if command -v gdisk >/dev/null 2>&1; then
    echo "gdisk: $(command -v gdisk)"
else
    echo "note: gdisk not installed; independent GPT/MBR verifier still checks every image"
fi

echo "=== [3/3] QEMU grow, crash-recovery, journal, RO and no-op proof ==="
python3 "$ROOT/tools/tests/HB-P1-ROOTGROW-proof.py" \
    --base-img "$OUT/image/usb.img" \
    --work "$WORK" \
    --evidence "$OUT/evidence" \
    --jobs "${ROOTGROW_JOBS:-3}" ||
    fail "rootgrow proof failed (see $OUT/evidence/rootgrow-proof.json)"

grep -q '"failed": \[\]' "$OUT/evidence/rootgrow-proof.json" ||
    fail "proof finished with failures"

echo "GATE-OK [HB-P1-ROOTGROW]: journal-before-grow, FirstUsableLBA 66, gdisk clean, fsck OK, power-cut recovery, large journal, same-size unjournaled, -no_rootgrow, read-only root, non-boot disk untouched, prune keeps files"
