#!/bin/sh
# A9 gate (item 3): full userland parity table -- the canonical 38-row set
# (w3-parity-cmds.txt), split into two <=25-row guest tables, must account for
# all 38 rows with zero unexplained DIFFs.  mkfifo and hostname are cross-lane
# PENDING (A6 HFS FIFO / A5 boot hostname), not failures.
set -u
HERE=$(CDPATH= cd -- "$(dirname -- "$0")" && pwd)
ROOT=$(CDPATH= cd -- "$HERE/../.." && pwd)
cd "$ROOT" || exit 1

fail=0
for part in t1 t2; do
    n=$(grep -v '^#\|^$' "$HERE/A9-$part-cmds.txt" | wc -l | tr -d ' ')
    echo "A9-PARITY: table $part has $n rows"
    if [ "$n" -gt 25 ] || [ "$n" -eq 0 ]; then
        echo "A9-PARITY: FAIL table $part row count $n" >&2
        fail=1
    fi
    W3_PARITY_NOFAIL=1 sh tools/tests/w3-cmdparity.sh "a9-$part" \
        "$HERE/A9-$part-cmds.txt" > "$ROOT/out/A9-parity-$part.table.txt" 2>&1 || true
done

python3 - "$ROOT" <<'PY'
import os, re, sys
root = sys.argv[1]
rows = {}
tables = {}
for part in ("t1", "t2"):
    p = os.path.join(root, "out", "A9-parity-%s.table.txt" % part)
    txt = open(p, errors="replace").read() if os.path.exists(p) else ""
    found = {}
    for line in txt.splitlines():
        m = re.match(r"^(\S+)\s+(PASS|DIFF)\s", line)
        if m:
            found[m.group(1)] = m.group(2)
    tables[part] = found
    rows.update(found)

PENDING = {"mkfifo": "A6: HFS mknod FIFO support",
           "hostname": "A5: kernel hostname init at boot"}
all_names = set()
for part in ("t1", "t2"):
    for line in open(os.path.join(root, "tools", "tests", "A9-%s-cmds.txt" % part)):
        line = line.rstrip("\n")
        if line.strip() and not line.lstrip().startswith("#"):
            all_names.add(line.split("|", 1)[0])

print("A9-PARITY: table t1=%d rows, t2=%d rows, union=%d" %
      (len(tables["t1"]), len(tables["t2"]), len(rows)))
missing = sorted(all_names - set(rows))
extra = sorted(set(rows) - all_names)
bad = []
pend_seen = []
for name, result in rows.items():
    if result == "PASS":
        continue
    if name in PENDING:
        pend_seen.append(name)
        continue
    bad.append(name)
npass = sum(1 for r in rows.values() if r == "PASS")
print("A9-PARITY: %d PASS, %d PENDING, %d FAIL, %d expected rows" %
      (npass, len(pend_seen), len(bad), len(all_names)))
for name in sorted(pend_seen):
    print("  PENDING %-10s %s" % (name, PENDING[name]))
fail = 0
if missing:
    print("  MISSING rows: %s" % ", ".join(missing)); fail = 1
if extra:
    print("  EXTRA rows: %s" % ", ".join(extra)); fail = 1
if bad:
    print("  FAIL rows: %s" % ", ".join(sorted(bad))); fail = 1
if len(all_names) != 38:
    print("  expected 38 rows, found %d" % len(all_names)); fail = 1
if fail:
    print("A9-PARITY-GATE: FAIL")
    sys.exit(1)
print("A9-PARITY-GATE: PASS (38/38 rows accounted: %d PASS + %d cross-lane PENDING)"
      % (npass, len(pend_seen)))
PY
prc=$?
[ "$prc" -eq 0 ] && [ "$fail" -eq 0 ] || exit 1
echo "A9-PARITY-GATE: PASS"
