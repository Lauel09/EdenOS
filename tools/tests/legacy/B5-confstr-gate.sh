#!/bin/sh
# B5 item 1 gate: confstr(_CS_DARWIN_USER_DIR/TEMP_DIR/CACHE_DIR) return three
# non-empty Apple-shaped paths; the directories exist at mode 0700 owned by
# the user.  One multi-user boot proves all of it.
set -u
HERE=$(CDPATH= cd -- "$(dirname -- "$0")" && pwd)
ROOT=$(CDPATH= cd -- "$(dirname -- "$0")/../.." && pwd)
OUT=${1:-out/B5-confstr}
cd "$ROOT" || exit 2

sh "$HERE/B5-build-libsystem-c.sh" > "$OUT-build.log" 2>&1 || {
    echo "B5-confstr: libsystem_c build failed (see $OUT-build.log)"; exit 2; }
sh "$HERE/B5-build-confstr.sh" > "$OUT-probe.log" 2>&1 || {
    echo "B5-confstr: probe build failed (see $OUT-probe.log)"; exit 2; }

sh "$HERE/Y5-boot.sh" "$OUT" --no-reuse-image --serial-expect 'login: ' \
    --serial-input "$HERE/B5-confstr.serial.txt" \
    --stop-on 'B5END-42' > "$OUT-run.log" 2>&1 || {
        echo "B5-confstr: boot failed (see $OUT-run.log)"; exit 1; }

python3 - "$OUT/serial.log" <<'PY'
import re, sys
s = open(sys.argv[1], encoding="utf-8", errors="replace").read()
s = re.sub(r"\x1b\[[0-9;?]*[A-Za-z]", "", s)
lines = [l.strip() for l in s.splitlines()]
start = next((i for i,l in enumerate(lines) if l.startswith("B5BEG-")), None)
stop  = next((i for i,l in enumerate(lines) if l.startswith("B5END-")), None)
if start is None or stop is None:
    print("B5-confstr: markers missing (start=%s stop=%s)" % (start, stop))
    sys.exit(1)
seg = lines[start:stop+1]

def value(prefix):
    return next((l[len(prefix):] for l in seg if l.startswith(prefix)), None)

paths = {k: value("B5-%s=" % k) for k in ("DIR", "TEMP", "CACHE")}
stats = {k: value("B5-STAT-%s=" % k) for k in ("DIR", "TEMP", "CACHE")}

shape = r"^/var/folders/[A-Za-z0-9]{2}/[A-Za-z0-9]+/[0TC]/$"
shape_ok = all(bool(v) and re.match(shape, v) for v in paths.values())
# The hash and its 2-char prefix must be consistent across all three names.
hashes = set()
if shape_ok:
    for v in paths.values():
        parts = v.strip("/").split("/")
        hashes.add((parts[2], parts[3]))
hash_ok = len(hashes) == 1
leaf_ok = (shape_ok and
           paths["DIR"].endswith("/0/") and
           paths["TEMP"].endswith("/T/") and
           paths["CACHE"].endswith("/C/"))

mode_ok, owner_ok = {}, {}
for k, st in stats.items():
    mode_ok[k] = bool(st) and "drwx------" in st
    owner_ok[k] = bool(st) and "root" in st or bool(st) and "ariya" in st

print("DIR    :", repr(paths["DIR"]))
print("TEMP   :", repr(paths["TEMP"]))
print("CACHE  :", repr(paths["CACHE"]))
print("three non-empty paths         :", all(paths.values()))
print("Apple /var/folders/XX/hash/   :", shape_ok)
print("consistent hash, 0/T/C suffix :", leaf_ok and hash_ok)
for k in ("DIR", "TEMP", "CACHE"):
    print("%-6s dir 0700 + owned     : %s  %s" % (k, mode_ok[k], repr(stats[k])))
ok = (all(paths.values()) and shape_ok and leaf_ok and hash_ok and
      all(mode_ok.values()) and all(owner_ok.values()))
print("B5-CONFSTR-GATE:", "PASS" if ok else "FAIL")
sys.exit(0 if ok else 1)
PY
