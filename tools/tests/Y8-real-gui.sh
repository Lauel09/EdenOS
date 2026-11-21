#!/bin/sh
# Y8: real-image GUI gate.  Build a two-partition `mkimage --format real`
# image from the (private) sysroot with WindowServer + w1-appkitwin, boot it
# with `bootcheck --profile real`, screenshot on the app's window marker and
# assert the green window pixels with fbcheck.
#
# Usage: tools/tests/Y8-real-gui.sh [--out DIR] [--no-lock]
#   --no-lock  do not take a shared bootslot (for CI, where there is no coord/)
# Env OVMF_CODE / OVMF_VARS override the Homebrew OVMF paths.
# Gate: fbcheck PASS on the real image (not xnu-boot's staged root).
set -u
HERE=$(CDPATH= cd -- "$(dirname -- "$0")" && pwd)
ROOT=$(CDPATH= cd -- "$HERE/../.." && pwd)
SYSROOT=${SYSROOT:-$ROOT/../build/sysroot}
OUT=$ROOT/out/Y8-real-gui
NOLOCK=0
while [ $# -gt 0 ]; do
    case $1 in
        --out) OUT=$ROOT/${2:-out/Y8-real-gui}; shift ;;
        --no-lock) NOLOCK=1 ;;
        -h|--help) sed -n '2,/^$/p' "$0" | sed 's/^# \{0,1\}//'; exit 0 ;;
        *) echo "Y8-real-gui: unknown option $1" >&2; exit 2 ;;
    esac
    shift
done
COORD=
if [ "$NOLOCK" = 0 ]; then
    RT=$(sh "$ROOT/tools/find-rt.sh" "$ROOT") || exit 2
    COORD=$RT/coord
fi
cd "$ROOT" || exit 2

note() { printf 'Y8-real-gui: %s\n' "$*"; }
fail() { printf 'Y8-real-gui: FAIL %s\n' "$*" >&2; exit 1; }

[ -d "$SYSROOT" ] || fail "no sysroot $SYSROOT"
[ -x "$SYSROOT/usr/local/bin/WindowServer" ] || fail "no WindowServer in sysroot"
[ -x "$SYSROOT/usr/local/bin/w1-appkitwin" ] || fail "no w1-appkitwin in sysroot"
[ -f "$ROOT/tools/bootloader/BOOTX64.EFI" ] || fail "no loader"

free=$(df -g "$ROOT" | awk 'NR==2{print $4}')
[ "${free:-0}" -ge 10 ] || fail "disk low ($free GB)"

mkdir -p "$OUT/boot"
# mkimage deliberately strips org.ravyn.d16ws*.plist from a real root, so the
# GUI gate stages its WindowServer job under a different name.
mkdir -p "$SYSROOT/System/Library/LaunchDaemons"
cp -f "$ROOT/tools/tests/Y8-ws-gui.plist" \
      "$SYSROOT/System/Library/LaunchDaemons/Y8-ws-gui.plist"

note "building real image from private sysroot (boot-args -s)"
sh tools/mkimage.sh --root "$SYSROOT" --format real --boot-args '-s' \
    -o "$OUT/real" > "$OUT/build.log" 2>&1 \
    || { tail -20 "$OUT/build.log" >&2; fail "mkimage --format real"; }
for f in real.img real.esp.img real.hfs.img; do
    [ -s "$OUT/$f" ] || fail "missing $f"
done

SLOT=""
cleanup() {
    rm -f "$OUT/real.img" "$OUT/real.esp.img" "$OUT/real.hfs.img" \
          "$OUT/real.manifest.txt" "$OUT/real.sha256" "$OUT/real.build.json" \
          "$OUT/boot/vars.fd" "$OUT/boot/OVMF_VARS.fd" 2>/dev/null || true
    if [ -n "$SLOT" ]; then
        rm -f "$COORD/$SLOT/owner" 2>/dev/null || true
        rmdir "$COORD/$SLOT" 2>/dev/null || true
    fi
}
trap cleanup EXIT HUP INT TERM
if [ "$NOLOCK" = 0 ]; then
    SLOT=$(Z8_BOOTSLOT_TIMEOUT=${Z8_BOOTSLOT_TIMEOUT:-1800} \
           sh "$ROOT/tools/tests/Z8-bootslot.sh" "$COORD" "Y8 $(date +%s)") || {
        echo "Y8-real-gui: could not take a bootslot" >&2; exit 2; }
    note "took $SLOT"
else
    note "CI mode: no shared bootslot"
fi

# App prints W1-APPKIT-WIN-OK then keeps the window up for 25 s, so bootcheck
# stops its poll loop as soon as that marker appears and screenshots the live
# window.  The default real-profile EXPECT_RE (loader, BSD root, hfs) is kept.
FW=${OVMF_CODE:-/opt/homebrew/share/qemu/edk2-x86_64-code.fd}
VARS=${OVMF_VARS:-/opt/homebrew/share/qemu/edk2-i386-vars.fd}
note "booting with bootcheck --profile real --screenshot"
OVMF_CODE="$FW" OVMF_VARS="$VARS" \
    tools/bootcheck.sh --profile real --uefi \
        --outdir "$OUT/boot" --json "$OUT/boot/verdict.json" \
        --screenshot --expect 'W1-APPKIT-WIN-OK' \
        --send "$ROOT/tools/tests/Y8-real-gui-serial.txt" \
        --serial-expect 'Singleuser boot' --send-delay 15 \
        --timeout 420 "$OUT/real.img" > "$OUT/boot.log" 2>&1
brc=$?
grep -a -E 'W1-APPKIT-WIN-(OK|FAIL)|W1AK-EXIT|DRAW-EXIT|BSD root:|verdict' \
    "$OUT/boot/serial.log" 2>/dev/null | tail -12 || true
[ "$brc" -eq 0 ] || { tail -20 "$OUT/boot.log" >&2; fail "bootcheck rc=$brc"; }
grep -a -q '^W1-APPKIT-WIN-OK' "$OUT/boot/serial.log" || fail "no W1-APPKIT-WIN-OK"

SHOT=$OUT/boot/screenshot.ppm
[ -s "$SHOT" ] || fail "no screenshot"
note "fbcheck on $SHOT"
python3 tools/fbcheck.py "$SHOT" \
    --expect 500,340,120,120=00ff00:0.8 \
    || fail "green window pixels not in real-image screenshot"
note "PASS: real image shows the AppKit window"
