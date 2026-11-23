#!/bin/sh
# B2 item 2 gate: SLS cursor functions reach the CG->WS path.  Builds SkyLight
# + WindowServer + the B2 SLS probe, boots, and checks the WS-backed getter
# (SLS getter sees a CG warp), the SLS warp reaching WS, and host/guest CG
# return-code parity.  Takes/releases a shared bootslot; run in the FOREGROUND.
set -eu
ROOT=$(CDPATH= cd -- "$(dirname -- "$0")/../.." && pwd)
COORD=$(sh "$ROOT/tools/find-rt.sh" "$ROOT")/coord
OUT=${1:-out/B2-sls-1}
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
printf 'B2 %s %s sls\n' "$$" "$(date +%s)" > "$COORD/$SLOT/owner"
echo "B2-sls: took $SLOT"

sh "$ROOT/tools/tests/w4-build-skylight.sh" > "$OUT-build.log" 2>&1 || {
    echo "B2-sls: SkyLight build failed"; tail -20 "$OUT-build.log"; exit 1; }
sh "$ROOT/tools/tests/w1-build-ws.sh" >> "$OUT-build.log" 2>&1 || {
    echo "B2-sls: WS build failed"; tail -20 "$OUT-build.log"; exit 1; }
sh "$ROOT/tools/tests/B2-build-slsprobe.sh" >> "$OUT-build.log" 2>&1 || {
    echo "B2-sls: probe build failed"; tail -20 "$OUT-build.log"; exit 1; }
BUILD=$ROOT/../build
cp -f "$BUILD/sysroot/usr/local/bin/WindowServer" \
      "$BUILD/sysroot/System/Library/CoreServices/WindowServer.app/Contents/MacOS/WindowServer"

MAIN=/Users/ariya/Documents/ravyn-os-test/ravynos
mkdir -p "$ROOT/tools/bootloader"
[ -f "$ROOT/tools/bootloader/BOOTX64.EFI" ] || \
    cp -f "$MAIN/tools/bootloader/BOOTX64.EFI" "$ROOT/tools/bootloader/BOOTX64.EFI"

"$ROOT/out/B2-sls/B2-sls-host" > "$OUT.cursor-host.txt" 2>&1 || true

sh "$ROOT/tools/tests/w2-xnu-boot.sh" \
    --boot-args -s --no-build --fast \
    --test-job "$ROOT/tools/tests/org.ravyn.d16ws.plist" \
    --serial-input "$ROOT/tools/tests/B2-sls-serial.txt" \
    --stop-on "B2SLS-STOP-$((6*7))" \
    --secs 600 --out "$OUT" > "$OUT-run.log" 2>&1 || true

log="$OUT/serial.log"
[ -f "$log" ] || { echo "B2-sls: FAIL no serial log" >&2; exit 1; }
echo "---- SLS probe output ----"
sed -n '/B2SLS-BEGIN/,/B2SLS-END/p' "$log" | tr -d '\r' | head -30 || true

python3 - "$log" "$OUT.cursor-host.txt" <<'PY'
import re, sys
raw = open(sys.argv[1], "rb").read().decode("utf-8", "replace").replace("\r", "")
def kv(tag):
    m = re.search(r"(?m)^%s=([^\n]+)" % tag, raw)
    return m.group(1).strip() if m else None
initial = kv("SLS_LOC_INITIAL")
sls_warp = kv("SLS_LOC_AFTER_SLS_WARP")
if initial is None or sls_warp is None:
    sys.exit("B2-sls: FAIL SLS cursor getters did not run")
if initial == "-1,-1":
    sys.exit("B2-sls: FAIL SLS getter returned sentinel (RPC never reached WS)")
if sls_warp != "444,555":
    sys.exit("B2-sls: FAIL SLS getter after SLS warp = %s want 444,555 "
             "(SLSWarpCursorPosition did not reach WS)" % sls_warp)
for t in ("SLS_HIDE_DONE", "SLS_SHOW_DONE"):
    if not re.search(r"(?m)^%s$" % t, raw):
        sys.exit("B2-sls: FAIL %s missing" % t)
if not re.search(r"(?m)^B2SLS-PROBE-EXIT=0$", raw):
    sys.exit("B2-sls: FAIL probe did not exit 0")
host = dict(l.split("=", 1) for l in open(sys.argv[2]).read().splitlines() if "=" in l)
for k in ("HIDE_RC", "WARP_RC", "SHOW_RC"):
    if host.get(k) != "0":
        sys.exit("B2-sls: FAIL host CG %s=%r want 0" % (k, host.get(k)))
if "HOST_CG_DONE" not in open(sys.argv[2]).read():
    sys.exit("B2-sls: FAIL host reference probe did not complete")
print("B2-sls: PASS SLS getter is WS-backed (initial=%s), SLS warp reached WS "
      "(444,555), hide/show ran; host CG codes HIDE/WARP/SHOW=0/0/0" % initial)
PY
echo "B2-sls: PASS (out=$OUT)"
