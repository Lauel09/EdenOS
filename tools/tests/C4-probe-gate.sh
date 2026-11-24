#!/bin/bash
# C4 items 1+2 gate: build the two dylibs and the probes, take a bootslot,
# and require the guest probe output to be byte-identical to the Apple host.
set -u
HERE=$(CDPATH= cd -- "$(dirname -- "$0")" && pwd)
ROOT=$(CDPATH= cd -- "$HERE/../.." && pwd)
OUT=${1:-out/C4-probe}
HOST=$OUT.host		# xnu-boot.sh rm -rf's OUT, so keep host refs beside it
cd "$ROOT" || exit 2
mkdir -p "$HOST"

# Host reference: same probe source, Apple SDK, no bootslot needed.
for p in feature qtn malloc; do
    clang -O2 -std=gnu17 -o "$HOST/c4$p" "$HERE/C4-$p-probe.c" -ldl \
        2> "$HOST/c4$p-build.log" || {
            echo "C4-probe: host $p build failed (see $HOST/c4$p-build.log)"; exit 2; }
    "$HOST/c4$p" > "$HOST/c4$p.txt" 2>&1 || {
        echo "C4-probe: host $p probe failed"; exit 2; }
done

# Guest side, foreground.
sh "$HERE/C4-build-featureflags.sh" > "$HOST/ff-build.log" 2>&1 || {
    echo "C4-probe: featureflags build failed (see $HOST/ff-build.log)"; exit 2; }
sh "$HERE/C4-build-quarantine.sh" > "$HOST/qtn-build.log" 2>&1 || {
    echo "C4-probe: quarantine build failed (see $HOST/qtn-build.log)"; exit 2; }
bash "$HERE/C4-build-libmalloc.sh" > "$HOST/malloc-build.log" 2>&1 || {
    echo "C4-probe: libmalloc build failed (see $HOST/malloc-build.log)"; exit 2; }
sh "$HERE/C4-build-probes.sh" > "$HOST/probe-build.log" 2>&1 || {
    echo "C4-probe: guest probe build failed (see $HOST/probe-build.log)"; exit 2; }

# Item 3 gate: the three libmalloc symbols left the true-missing set and the
# ABI gap dropped (4425 -> 4422 after items 1+2).
python3 -I tools/tests/Y7-libsystem-audit.py "$ROOT/../build/sysroot" \
    --json "$HOST/missing.json" > "$HOST/audit.log" 2>&1 || {
        echo "C4-probe: audit failed (see $HOST/audit.log)"; exit 2; }
python3 - "$HOST/missing.json" <<'PY' || exit 2
import json, sys
missing = set(json.load(open(sys.argv[1])))
for s in ("_malloc_type_posix_memalign", "_malloc_type_zone_malloc",
          "_malloc_type_zone_realloc"):
    if s in missing:
        print("C4-probe: %s still missing" % s)
        sys.exit(1)
gap = len(missing)
if gap > 4422:
    print("C4-probe: gap %d !<= 4422" % gap)
    sys.exit(1)
print("C4-probe: export gap 4425 -> %d, 3 libmalloc symbols exported" % gap)
PY

sh "$HERE/Y5-boot.sh" "$OUT" --no-reuse-image --serial-expect 'login: ' \
    --serial-input "$HERE/C4-probe.serial.txt" \
    --stop-on 'C4RUNEND-42' > "$HOST/run.log" 2>&1 || {
        echo "C4-probe: boot failed (see $HOST/run.log)"; exit 1; }

python3 - "$OUT/serial.log" "$HOST" <<'PY'
import re, sys
s = open(sys.argv[1], encoding="utf-8", errors="replace").read()
s = re.sub(r"\x1b\[[0-9;?]*[A-Za-z]", "", s)
lines = [l.strip() for l in s.splitlines()]
rc = 0
for key, name, beg, end in (("feature", "feature", "C4-FEATURE-BEG", "C4-FEATURE-END"),
                            ("qtn", "quarantine", "C4-QTN-BEG", "C4-QTN-END"),
                            ("malloc", "malloc_type", "C4-MALLOC-BEG", "C4-MALLOC-END")):
    b = next((i for i, l in enumerate(lines) if l.startswith(beg)), None)
    e = next((i for i, l in enumerate(lines) if l.startswith(end)), None)
    if b is None or e is None:
        print("C4-probe: %s markers missing (beg=%s end=%s)" % (name, b, e))
        rc = 1
        continue
    guest = [l for l in lines[b:e + 1] if l]
    host = [l.strip() for l in open(sys.argv[2] + "/c4%s.txt" % key)
            if l.strip()]
    print("%s host : %s" % (name, host))
    print("%s guest: %s" % (name, guest))
    if guest == host:
        print("%s: PASS" % name)
    else:
        print("%s: FAIL guest != host" % name)
        rc = 1
print("C4-PROBE-GATE:", "PASS" if rc == 0 else "FAIL")
sys.exit(rc)
PY
