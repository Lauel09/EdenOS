#!/bin/sh
set -eu
if [ $# -ne 2 ]; then
    printf 'usage: %s <in.dtb> <out.dtb>\n' "$0" >&2
    exit 2
fi
IN=$1
OUT=$2
command -v dtc >/dev/null 2>&1 || { printf 'FAIL dtc missing\n' >&2; exit 1; }
command -v python3 >/dev/null 2>&1 || { printf 'FAIL python3 missing\n' >&2; exit 1; }
[ -f "$IN" ] || { printf 'FAIL input missing: %s\n' "$IN" >&2; exit 1; }
D=$(mktemp -d "${TMPDIR:-/tmp}/x13dtb.XXXXXX")
trap 'rm -rf "$D"' EXIT INT TERM
dtc -I dtb -O dts "$IN" -o "$D/in.dts" 2>/dev/null
python3 - "$D/in.dts" "$D/out.dts" <<'PY'
import sys
lines = open(sys.argv[1]).read().splitlines(True)
compat = None
for i, l in enumerate(lines):
    if "pci-host-ecam-generic" in l:
        compat = i
        break
if compat is None:
    sys.exit(3)
start = None
for i in range(compat, -1, -1):
    if lines[i].rstrip().endswith("{"):
        start = i
        break
if start is None:
    sys.exit(4)
depth = 0
remove = set()
removed = 0
i = start
while i < len(lines):
    stripped = lines[i].lstrip()
    if depth == 1 and (stripped.startswith("ranges =") or stripped.startswith("ranges=")):
        while i < len(lines):
            remove.add(i)
            done = ";" in lines[i]
            i += 1
            if done:
                break
        removed += 1
        continue
    depth += lines[i].count("{") - lines[i].count("}")
    if depth == 0 and i > start:
        break
    i += 1
if removed != 1:
    sys.exit(5)
open(sys.argv[2], "w").write("".join(l for j, l in enumerate(lines) if j not in remove))
PY
dtc -I dts -O dtb "$D/out.dts" -o "$D/out.dtb" 2>/dev/null
dtc -I dtb -O dts "$D/out.dtb" -o "$D/check.dts" 2>/dev/null
if python3 - "$D/check.dts" <<'PY'
import sys
lines = open(sys.argv[1]).read().splitlines()
compat = None
for i, l in enumerate(lines):
    if "pci-host-ecam-generic" in l:
        compat = i
        break
if compat is None:
    sys.exit(1)
start = None
for i in range(compat, -1, -1):
    if lines[i].rstrip().endswith("{"):
        start = i
        break
if start is None:
    sys.exit(1)
depth = 0
found = False
for i in range(start, len(lines)):
    s = lines[i].lstrip()
    if depth == 1 and (s.startswith("ranges =") or s.startswith("ranges=")):
        found = True
    depth += lines[i].count("{") - lines[i].count("}")
    if depth == 0 and i > start:
        break
sys.exit(1 if found else 0)
PY
then
    cp "$D/out.dtb" "$OUT.tmp.$$"
    mv "$OUT.tmp.$$" "$OUT"
    printf 'PASS no-window DTB %s (%s bytes, sha256 %s)\n' "$OUT" "$(wc -c < "$OUT" | tr -d ' ')" "$(shasum -a 256 "$OUT" | cut -d' ' -f1)"
else
    printf 'FAIL variant DTB verification (see %s)\n' "$D/check.dts" >&2
    exit 1
fi
