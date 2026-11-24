#!/bin/sh
# C5 item 2 gate: every dyld_shared_cache_* / dyld_image_* sibling declared by
# dyld_introspection.h is callable in the guest, and the probe prints the same
# C5S-* shape as the Apple host.
set -u
HERE=$(CDPATH= cd -- "$(dirname -- "$0")" && pwd)
ROOT=$(CDPATH= cd -- "$HERE/../.." && pwd)
OUT=${1:-out/C5-siblings}
cd "$ROOT" || exit 2
mkdir -p "$ROOT/$OUT/include/mach-o"

fail() { echo "C5-siblings: FAIL $*"; exit 1; }

cp -f "$ROOT/Developer/ravynOS.sdk/usr/include/mach-o/dyld_introspection.h" \
      "$ROOT/$OUT/include/mach-o/dyld_introspection.h"
clang -O0 -fblocks -mmacos-version-min=12.0 -I"$ROOT/$OUT/include" \
    -o "$ROOT/$OUT-host" "$HERE/C5-siblings-probe.c" \
    > "$ROOT/$OUT-host-build.log" 2>&1 || fail "host probe build failed"
"$ROOT/$OUT-host" > "$ROOT/$OUT-host.txt" 2>&1 || fail "host probe crashed"

sh "$HERE/C5-build-dyld.sh" > "$ROOT/$OUT-build.log" 2>&1 || \
    fail "libdyld build failed (see $OUT-build.log)"
sh "$HERE/C5-build-siblings-probe.sh" > "$ROOT/$OUT-probe.log" 2>&1 || \
    fail "guest probe build failed (see $OUT-probe.log)"
sh "$HERE/Y5-boot.sh" "$OUT" --no-reuse-image --serial-expect 'login: ' \
    --serial-input "$HERE/C5-siblings-probe.serial.txt" \
    --stop-on 'C5SIBEND-42' > "$ROOT/$OUT-run.log" 2>&1 || \
    fail "boot failed (see $OUT-run.log)"

python3 - "$ROOT/$OUT/serial.log" "$ROOT/$OUT-host.txt" <<'PY'
import re, sys
s = open(sys.argv[1], encoding="utf-8", errors="replace").read()
s = re.sub(r"\x1b\[[0-9;?]*[A-Za-z]", "", s)
lines = [l.strip() for l in s.splitlines()]
b = next((i for i,l in enumerate(lines) if l.startswith("C5S-BEG")), None)
e = next((i for i,l in enumerate(lines) if l.startswith("C5S-END")), None)
if b is None or e is None:
    print("C5-siblings: probe markers missing (beg=%s end=%s)" % (b, e)); sys.exit(1)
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
need = ["C5S-proc-current", "C5S-proc-task", "C5S-proc-dispose", "C5S-snap",
        "C5S-snap-from-data", "C5S-notif-image", "C5S-notif-event",
        "C5S-notif-unregister", "C5S-cache", "C5S-installed",
        "C5S-installed-root", "C5S-for-file", "C5S-img-path",
        "C5S-img-install", "C5S-img-uuid", "C5S-img-segments",
        "C5S-img-sections", "C5S-img-content-seg", "C5S-img-content-sect",
        "C5S-img-nlist", "C5S-img-seen"]
for k in need:
    if k not in g:
        print("C5-siblings: guest missing %s" % k); sys.exit(1)
    if k not in h:
        print("C5-siblings: host missing %s" % k); sys.exit(1)
for k, v in [("C5S-proc-current", "ok"), ("C5S-snap", "ok kr=0"),
             ("C5S-snap-from-data", "null"), ("C5S-notif-unregister", "ok"),
             ("C5S-img-seen", "yes")]:
    if g[k] != v:
        print("C5-siblings: guest %s=%r expected %r" % (k, g[k], v)); sys.exit(1)
if not g["C5S-proc-task"].startswith("ok"):
    print("C5-siblings: create_for_task=%s" % g["C5S-proc-task"]); sys.exit(1)
if g["C5S-img-uuid"] != "ok":
    print("C5-siblings: image UUID copy failed"); sys.exit(1)
if not g["C5S-img-segments"].startswith("ok"):
    print("C5-siblings: segment iteration failed"); sys.exit(1)
if not g["C5S-img-sections"].startswith("ok"):
    print("C5-siblings: section iteration failed"); sys.exit(1)
# Every guest key must also be printed by Apple (same probe, same shape).
gkeys = {l.split("=",1)[0] for l in guest if l.startswith("C5S-")}
hkeys = {l.split("=",1)[0] for l in host if l.startswith("C5S-")}
missing = sorted(k for k in gkeys if k not in hkeys)
if missing:
    print("C5-siblings: guest keys absent on host: %s" % ", ".join(missing)); sys.exit(1)
print("C5-siblings: %d functions probed in guest, %d keys match host shape" %
      (len(need), len(gkeys)))
print("C5-SIBLINGS-GATE: PASS")
PY
