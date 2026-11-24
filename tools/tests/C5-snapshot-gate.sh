#!/bin/sh
# C5 item 1 gate: dyld_process_snapshot_* snapshots the current process and
# lists image paths that match _dyld_image_count/_dyld_get_image_name in the
# same process.  The same probe on the Apple host must print the same shape
# (same set of C5-* keys); only the guest is required to report match=yes,
# because Apple's install-name list differs from the legacy image-name list.
set -u
HERE=$(CDPATH= cd -- "$(dirname -- "$0")" && pwd)
ROOT=$(CDPATH= cd -- "$HERE/../.." && pwd)
OUT=${1:-out/C5-snapshot}
cd "$ROOT" || exit 2
mkdir -p "$ROOT/$OUT/include/mach-o"

fail() { echo "C5-snapshot: FAIL $*"; exit 1; }

# Host reference.  The CLT SDK has no dyld_introspection.h, so use the
# Apple-derived header tracked in our SDK source tree.
cp -f "$ROOT/Developer/ravynOS.sdk/usr/include/mach-o/dyld_introspection.h" \
      "$ROOT/$OUT/include/mach-o/dyld_introspection.h"
clang -O0 -fblocks -mmacos-version-min=12.0 -I"$ROOT/$OUT/include" \
    -o "$ROOT/$OUT-host" "$HERE/C5-snapshot-probe.c" \
    > "$ROOT/$OUT-host-build.log" 2>&1 || fail "host probe build failed"
"$ROOT/$OUT-host" > "$ROOT/$OUT-host.txt" 2>&1 || fail "host probe crashed"

# Guest: rebuild libdyld + probe, then boot.
sh "$HERE/C5-build-dyld.sh" > "$ROOT/$OUT-build.log" 2>&1 || \
    fail "libdyld build failed (see $OUT-build.log)"
sh "$HERE/C5-build-snapshot-probe.sh" > "$ROOT/$OUT-probe.log" 2>&1 || \
    fail "guest probe build failed (see $OUT-probe.log)"
sh "$HERE/Y5-boot.sh" "$OUT" --no-reuse-image --serial-expect 'login: ' \
    --serial-input "$HERE/C5-snapshot.serial.txt" \
    --stop-on 'C5SPEND-42' > "$ROOT/$OUT-run.log" 2>&1 || \
    fail "boot failed (see $OUT-run.log)"

python3 - "$ROOT/$OUT/serial.log" "$ROOT/$OUT-host.txt" <<'PY'
import re, sys
s = open(sys.argv[1], encoding="utf-8", errors="replace").read()
s = re.sub(r"\x1b\[[0-9;?]*[A-Za-z]", "", s)
lines = [l.strip() for l in s.splitlines()]
b = next((i for i,l in enumerate(lines) if l.startswith("C5-PROBE-BEG")), None)
e = next((i for i,l in enumerate(lines) if l.startswith("C5-PROBE-END")), None)
if b is None or e is None:
    print("C5-snapshot: probe markers missing (beg=%s end=%s)" % (b, e))
    sys.exit(1)
guest = [l for l in lines[b:e+1] if l]
host = [l.strip() for l in open(sys.argv[2]) if l.strip()]

def kv(ls):
    d = {}
    for l in ls:
        if "=" in l:
            k, v = l.split("=", 1)
            d[k] = v
    return d

g, h = kv(guest), kv(host)
need = ["C5-count", "C5-proc", "C5-snap", "C5-snap-count",
        "C5-match", "C5-cache"]
for k in need:
    if k not in g:
        print("C5-snapshot: guest missing %s" % k); sys.exit(1)
    if k not in h:
        print("C5-snapshot: host missing %s" % k); sys.exit(1)
if g["C5-proc"] != "ok":
    print("C5-snapshot: create_for_current_task=%s" % g["C5-proc"]); sys.exit(1)
if not g["C5-snap"].startswith("ok"):
    print("C5-snapshot: snapshot create=%s" % g["C5-snap"]); sys.exit(1)
try:
    n, m = int(g["C5-count"]), int(g["C5-snap-count"])
except ValueError:
    print("C5-snapshot: bad counts %r %r" % (g.get("C5-count"), g.get("C5-snap-count")))
    sys.exit(1)
if n == 0 or m != n:
    print("C5-snapshot: image count %d != snapshot count %d" % (n, m)); sys.exit(1)
if g["C5-match"] != "yes":
    print("C5-snapshot: snapshot paths do not match _dyld_get_image_name"); sys.exit(1)
imgs = [l for l in guest if l.startswith("C5-img[")]
if len(imgs) != m:
    print("C5-snapshot: %d C5-img lines, expected %d" % (len(imgs), m)); sys.exit(1)
# Shape = the set of C5-* keys printed by each side (values legitimately differ:
# host uses install names from the dyld shared cache).
gkeys = {l.split("=",1)[0] for l in guest if l.startswith("C5-")}
hkeys = {l.split("=",1)[0] for l in host if l.startswith("C5-")}
missing = sorted(k for k in gkeys if k not in hkeys)
if missing:
    print("C5-snapshot: guest keys absent on host: %s" % ", ".join(missing)); sys.exit(1)
print("C5-snapshot: guest images=%d, match=%s, cache=%s" %
      (m, g["C5-match"], g["C5-cache"]))
print("C5-snapshot: host shape keys=%d, guest shape keys=%d" %
      (len(hkeys), len(gkeys)))
print("C5-SNAPSHOT-GATE: PASS")
PY
