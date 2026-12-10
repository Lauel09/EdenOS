#!/bin/bash
# IMPL1 libquarantine gate (Docs/specs/libquarantine.md 2-4).
# Clean-room implementation from Docs/specs/libquarantine.md (interoperability,
# Indian Copyright Act s52(1)(ab)); no Apple code.
# Builds libquarantine and the parity probes (IMPL1-qtn-probe.c, C4-qtn-probe.c),
# runs them on the Apple host, boots the guest and requires byte-identical
# output.  Usage: bash tools/tests/IMPL1-qtn-gate.sh [out/IMPL1-qtn]
set -u
HERE=$(CDPATH= cd -- "$(dirname -- "$0")" && pwd)
ROOT=$(CDPATH= cd -- "$HERE/../.." && pwd)
OUT=${1:-out/IMPL1-qtn}
HOST=$OUT.host		# xnu-boot.sh rm -rf's OUT, so keep host refs beside it
BUILD=$ROOT/../build
SDK=$BUILD/Developer/Platforms/ravynOS.platform/Developer/SDKs/ravynOS.sdk
TOOLS=$BUILD/Developer/Platforms/ravynOS.platform/Developer/Toolchains/Default.xctoolchain/usr/bin
cd "$ROOT" || exit 2
mkdir -p "$HOST"

for p in IMPL1-qtn C4-qtn; do
    clang -O1 -std=gnu17 -o "$HOST/$p" "$HERE/$p-probe.c" 2> "$HOST/$p-build.log" || {
        echo "IMPL1-qtn: host $p build failed"; exit 2; }
    "$HOST/$p" > "$HOST/$p.txt" 2>&1 || { echo "IMPL1-qtn: host $p probe failed"; exit 2; }
done

sh "$HERE/C4-build-quarantine.sh" > "$HOST/qtn-build.log" 2>&1 || {
    echo "IMPL1-qtn: quarantine build failed (see $HOST/qtn-build.log)"; exit 2; }
mkdir -p "$BUILD/sysroot/usr/bin"
for p in IMPL1-qtn:impl1qtn C4-qtn:c4qtn; do
    "$TOOLS/clang" -O1 -std=gnu17 --sysroot="$SDK" -mmacos-version-min=10.15 \
        -o "$BUILD/sysroot/usr/bin/${p#*:}" "$HERE/${p%%:*}-probe.c" \
        -L"$SDK/usr/lib/system" -lSystem -Wl,-flat_namespace -undefined dynamic_lookup \
        >> "$HOST/probe-build.log" 2>&1 || {
            echo "IMPL1-qtn: guest probe build failed (see $HOST/probe-build.log)"; exit 2; }
done

sh "$HERE/Y5-boot.sh" "$OUT" --no-reuse-image --serial-expect 'login: ' \
    --serial-input "$HERE/IMPL1-qtn-serial.txt" \
    --stop-on 'IMPL1RUNEND-42' > "$HOST/run.log" 2>&1 || {
        echo "IMPL1-qtn: boot failed (see $HOST/run.log)"; exit 1; }

python3 - "$OUT/serial.log" "$HOST" <<'PY'
import re, sys
s = open(sys.argv[1], encoding="utf-8", errors="replace").read()
s = re.sub(r"\x1b\[[0-9;?]*[A-Za-z]", "", s)
lines = [l.strip() for l in s.splitlines()]
rc = 0
for key, beg, end in (("IMPL1-qtn", "IMPL1-QTN-BEG", "IMPL1-QTN-END"),
                      ("C4-qtn", "C4-QTN-BEG", "C4-QTN-END")):
    b = next((i for i, l in enumerate(lines) if l.startswith(beg)), None)
    e = next((i for i, l in enumerate(lines) if l.startswith(end)), None)
    host = [l.strip() for l in open(sys.argv[2] + "/%s.txt" % key) if l.strip()]
    hb = next(i for i, l in enumerate(host) if l.startswith(beg))
    host = host[hb:]
    if b is None or e is None:
        print("%s: FAIL markers missing (beg=%s end=%s)" % (key, b, e))
        rc = 1
        continue
    guest = [l for l in lines[b:e + 1] if l]
    if guest == host:
        print("%s: PASS (%d lines identical)" % (key, len(host)))
    else:
        rc = 1
        print("%s: FAIL guest != host" % key)
        for i, (h, g) in enumerate(zip(host, guest)):
            if h != g:
                print("  first diff at line %d\n  host : %s\n  guest: %s" % (i, h[:300], g[:300]))
                break
        else:
            print("  length host=%d guest=%d" % (len(host), len(guest)))
print("IMPL1-QTN-GATE:", "PASS" if rc == 0 else "FAIL")
sys.exit(rc)
PY
