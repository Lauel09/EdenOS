#!/bin/sh
# B2 item 3 gate: a non-frontmost app may hide/show the cursor, matching the
# host (A0/A3 found the host returns 0 while WS returned 1004).  A foreground
# windowed app (w2-keyapp) owns curApp; the probe creates no window.  Takes and
# releases a shared bootslot; run in the FOREGROUND.
set -eu
ROOT=$(CDPATH= cd -- "$(dirname -- "$0")/../.." && pwd)
COORD=$(sh "$ROOT/tools/find-rt.sh" "$ROOT")/coord
OUT=${1:-out/B2-bghide-1}
mkdir -p "$OUT"

SLOT=
release() {
    if [ -n "$SLOT" ]; then
        rm -f "$COORD/$SLOT/owner" 2>/dev/null || true
        rmdir "$COORD/$SLOT" 2>/dev/null || true
        SLOT=
    fi
}
trap release EXIT HUP INT TERM
while [ -z "$SLOT" ]; do
    for n in 1 2 3; do
        if mkdir "$COORD/bootslot.$n" 2>/dev/null; then SLOT="bootslot.$n"; break; fi
    done
    [ -n "$SLOT" ] || sleep 20
done
printf 'B2 %s %s bghide\n' "$$" "$(date +%s)" > "$COORD/$SLOT/owner"
echo "B2-bghidegate: took $SLOT"

sh "$ROOT/tools/tests/w1-build-ws.sh" > "$OUT-build.log" 2>&1 || {
    echo "B2-bghidegate: WS build failed"; tail -20 "$OUT-build.log"; exit 1; }
sh "$ROOT/tools/tests/w2-build-keyapp.sh" >> "$OUT-build.log" 2>&1
sh "$ROOT/tools/tests/B2-build-bgprobe.sh" >> "$OUT-build.log" 2>&1 || {
    echo "B2-bghidegate: probe build failed"; tail -20 "$OUT-build.log"; exit 1; }
BUILD=$ROOT/../build
cp -f "$BUILD/sysroot/usr/local/bin/WindowServer" \
      "$BUILD/sysroot/System/Library/CoreServices/WindowServer.app/Contents/MacOS/WindowServer"

MAIN=/Users/ariya/Documents/ravyn-os-test/ravynos
mkdir -p "$ROOT/tools/bootloader"
[ -f "$ROOT/tools/bootloader/BOOTX64.EFI" ] || \
    cp -f "$MAIN/tools/bootloader/BOOTX64.EFI" "$ROOT/tools/bootloader/BOOTX64.EFI"

sh "$ROOT/tools/tests/w2-xnu-boot.sh" \
    --boot-args -s --no-build --fast \
    --test-job "$ROOT/tools/tests/org.ravyn.w2cursor.plist" \
    --serial-input "$ROOT/tools/tests/B2-bghide-serial.txt" \
    --stop-on "B2BG-STOP-$((6*7))" \
    --secs 700 --out "$OUT" > "$OUT-run.log" 2>&1 || true

log="$OUT/serial.log"
[ -f "$log" ] || { echo "B2-bghidegate: FAIL no serial log" >&2; exit 1; }
echo "---- background probe output ----"
grep -a '^B2BG-' "$log" | tr -d '\r' | head -20 || true

python3 - "$log" <<'PY'
import re, sys
raw = open(sys.argv[1], "rb").read().decode("utf-8", "replace").replace("\r", "")
def kv(tag):
    m = re.search(r"(?m)^%s=([^\n]+)" % tag, raw)
    return m.group(1).strip() if m else None
if not re.search(r"(?m)^W2KEYAPP-READY$", raw):
    sys.exit("B2-bghidegate: FAIL foreground app never became ready")
for k in ("HIDE", "WARP", "SHOW"):
    v = kv("B2BG-%s-RET" % k)
    if v != "0":
        sys.exit("B2-bghidegate: FAIL background app %s returned %r want 0 "
                 "(host allows hide/show from any app)" % (k, v))
if not re.search(r"(?m)^B2BG-DONE$", raw):
    sys.exit("B2-bghidegate: FAIL probe did not finish")
if not re.search(r"(?m)^B2BG-EXIT=0$", raw):
    sys.exit("B2-bghidegate: FAIL probe did not exit 0")
print("B2-bghidegate: PASS non-frontmost app HIDE/WARP/SHOW=0/0/0 "
      "(host parity; foreground app owned curApp)")
PY
echo "B2-bghidegate: PASS (out=$OUT)"
