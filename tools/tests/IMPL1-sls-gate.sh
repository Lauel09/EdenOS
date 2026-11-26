#!/bin/sh
# IMPL1 SkyLight ABI gate (Docs/specs/skylight-abi-audit.md sections 1-2).
# Clean-room implementation from Docs/specs/skylight-abi-audit.md
# (interoperability, Indian Copyright Act s52(1)(ab)); no Apple code.
# Builds SkyLight + CoreGraphics and IMPL1-sls-probe.c for host and guest,
# boots the guest with WindowServer running and requires the probe output to
# be byte-identical to the Apple host.  Takes/releases a shared bootslot.
# Usage: sh tools/tests/IMPL1-sls-gate.sh [out/IMPL1-slsprobe]
set -u
ROOT=$(CDPATH= cd -- "$(dirname -- "$0")/../.." && pwd)
COORD=$(sh "$ROOT/tools/find-rt.sh" "$ROOT")/coord
OUT=${1:-out/IMPL1-slsprobe}
HOST=$OUT.host
BUILD=$ROOT/../build
TOOLS=$BUILD/Developer/Platforms/ravynOS.platform/Developer/Toolchains/Default.xctoolchain/usr/bin
SDK=$BUILD/Developer/Platforms/ravynOS.platform/Developer/SDKs/ravynOS.sdk
SYSROOT=$BUILD/sysroot
cd "$ROOT" || exit 2
mkdir -p "$HOST"

clang -O0 -o "$HOST/slsprobe" tools/tests/IMPL1-sls-probe.c \
    -framework CoreGraphics -framework CoreFoundation > "$HOST/build.log" 2>&1 || {
    echo "IMPL1-sls: host probe build failed"; exit 2; }
"$HOST/slsprobe" > "$HOST/host.txt" 2>&1 || { echo "IMPL1-sls: host probe failed"; exit 2; }

sh tools/tests/w4-build-skylight.sh >> "$HOST/build.log" 2>&1 || {
    echo "IMPL1-sls: SkyLight build failed (see $HOST/build.log)"; exit 2; }
mkdir -p "$SYSROOT/usr/local/bin"
"$TOOLS/clang" -O0 -x objective-c -mmacos-version-min=10.15 --sysroot=$SDK \
    -F$SYSROOT/System/Library/Frameworks -F$SYSROOT/System/Library/PrivateFrameworks \
    -o "$SYSROOT/usr/local/bin/impl1slsprobe" tools/tests/IMPL1-sls-probe.c \
    -framework CoreGraphics -framework CoreFoundation -lobjc -lSystem >> "$HOST/build.log" 2>&1 || {
    echo "IMPL1-sls: guest probe build failed (see $HOST/build.log)"; exit 2; }

MAIN=/Users/ariya/Documents/ravyn-os-test/ravynos
mkdir -p tools/bootloader
[ -f tools/bootloader/BOOTX64.EFI ] || cp -f "$MAIN/tools/bootloader/BOOTX64.EFI" tools/bootloader/BOOTX64.EFI

SLOT=
release() {
    [ -n "$SLOT" ] && { rm -f "$COORD/$SLOT/owner"; rmdir "$COORD/$SLOT" 2>/dev/null; SLOT=; }
    rm -rf "$OUT/root.img" "$OUT/vars.fd" "$OUT/fat" "$OUT/root" "$OUT"/*.qcow2 2>/dev/null
    return 0
}
trap release EXIT HUP INT TERM
while [ -z "$SLOT" ]; do
    for n in 1 2 3; do
        if mkdir "$COORD/bootslot.$n" 2>/dev/null; then SLOT="bootslot.$n"; break; fi
    done
    [ -n "$SLOT" ] || sleep 20
done
printf 'IMPL1 %s %s slsprobe\n' "$$" "$(date +%s)" > "$COORD/$SLOT/owner"

sh tools/tests/w2-xnu-boot.sh --boot-args -s --no-build --fast \
    --test-job "$ROOT/tools/tests/org.ravyn.d16ws.plist" \
    --serial-input "$ROOT/tools/tests/IMPL1-sls-serial.txt" \
    --stop-on "IMPL1SLS-STOP-$((6*7))" \
    --secs 600 --out "$OUT" > "$HOST/run.log" 2>&1 || true
[ -f "$OUT/serial.log" ] || { echo "IMPL1-sls: FAIL no serial log"; exit 1; }

python3 - "$OUT/serial.log" "$HOST/host.txt" <<'PY'
import re, sys
s = open(sys.argv[1], encoding="utf-8", errors="replace").read()
s = re.sub(r"\x1b\[[0-9;?]*[A-Za-z]", "", s).replace("\r", "")
lines = [l.strip() for l in s.splitlines()]
host = [l.strip() for l in open(sys.argv[2]) if l.strip()]
b = next((i for i, l in enumerate(lines) if l == "IMPL1-SLS-BEG"), None)
e = next((i for i, l in enumerate(lines) if l == "IMPL1-SLS-END"), None)
if b is None or e is None:
    print("IMPL1-sls: FAIL probe markers missing (beg=%s end=%s)" % (b, e)); sys.exit(1)
# Drop daemon log lines (WindowServer NSLog "date proc[pid:tid] ...") that the
# serial console interleaves with the probe's output.
logline = re.compile(r"\d{4}-\d\d-\d\d \d\d:\d\d:\d\d\.\d+ \S+\[\d+:")
guest = [l for l in lines[b:e + 1] if l and not logline.match(l)]
if guest != host:
    for i, (h, g) in enumerate(zip(host, guest)):
        if h != g:
            print("IMPL1-sls: FAIL line %d host=%r guest=%r" % (i, h, g)); break
    else:
        print("IMPL1-sls: FAIL length host=%d guest=%d" % (len(host), len(guest)))
    sys.exit(1)
if not re.search(r"(?m)^IMPL1SLS-PROBE-EXIT=0$", s):
    print("IMPL1-sls: FAIL probe did not exit 0"); sys.exit(1)
print("IMPL1-sls: PASS (%d lines byte-identical host vs guest)" % len(host))
PY
