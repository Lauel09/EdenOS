#!/bin/sh
# B5 item 3 gate: the dispatch-ABI probe's output must be byte-identical on
# the Apple host and in the guest, proving the three exported symbols have
# Apple behavior on both sides.  Host side needs no bootslot.
set -u
HERE=$(CDPATH= cd -- "$(dirname -- "$0")" && pwd)
ROOT=$(CDPATH= cd -- "$(dirname -- "$0")/../.." && pwd)
OUT=${1:-out/B5-dispatch}
cd "$ROOT" || exit 2

# Host reference.
clang -o "$OUT-host" "$HERE/B5-dispatch-probe.c" \
    -L/Library/Developer/CommandLineTools/SDKs/MacOSX.sdk/usr/lib/system \
    -ldispatch 2> "$OUT-host-build.log" || {
        echo "B5-dispatch: host probe build failed (see $OUT-host-build.log)"; exit 2; }
"$OUT-host" > "$OUT-host.txt" 2>&1 || {
    echo "B5-dispatch: host probe failed"; exit 2; }

# Guest side: rebuild the dylib and the probe, then boot.
sh "$HERE/B5-build-libdispatch.sh" > "$OUT-build.log" 2>&1 || {
    echo "B5-dispatch: libdispatch build failed (see $OUT-build.log)"; exit 2; }
sh "$HERE/B5-build-dispatch-probe.sh" > "$OUT-probe.log" 2>&1 || {
    echo "B5-dispatch: guest probe build failed (see $OUT-probe.log)"; exit 2; }
sh "$HERE/Y5-boot.sh" "$OUT" --no-reuse-image --serial-expect 'login: ' \
    --serial-input "$HERE/B5-dispatch.serial.txt" \
    --stop-on 'B5DSPEND-42' > "$OUT-run.log" 2>&1 || {
        echo "B5-dispatch: boot failed (see $OUT-run.log)"; exit 1; }

python3 - "$OUT/serial.log" "$OUT-host.txt" <<'PY'
import re, sys
s = open(sys.argv[1], encoding="utf-8", errors="replace").read()
s = re.sub(r"\x1b\[[0-9;?]*[A-Za-z]", "", s)
lines = [l.strip() for l in s.splitlines()]
b = next((i for i,l in enumerate(lines) if l.startswith("B5-PROBE-BEG")), None)
e = next((i for i,l in enumerate(lines) if l.startswith("B5-PROBE-END")), None)
if b is None or e is None:
    print("B5-dispatch: probe markers missing (beg=%s end=%s)" % (b, e))
    sys.exit(1)
guest = [l for l in lines[b:e+1] if l]
host = [l.strip() for l in open(sys.argv[2]) if l.strip()]
print("host :", host)
print("guest:", guest)
ok = guest == host
print("B5-DISPATCH-GATE:", "PASS" if ok else "FAIL")
sys.exit(0 if ok else 1)
PY
