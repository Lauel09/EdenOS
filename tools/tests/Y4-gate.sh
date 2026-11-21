#!/bin/sh
# Y4 parity gate.  Runs the host-vs-guest command table and requires every row
# to PASS except the two kernel/launchd-owned DIFFs that are filed as
# cross-lane requests (mkfifo -> Y6 HFS FIFO, hostname -> Y5/Y6 boot hostname).
# Usage: sh tools/tests/Y4-gate.sh [out-name] [cmd-list]
set -u
HERE=$(CDPATH= cd -- "$(dirname -- "$0")" && pwd)
ROOT=$(CDPATH= cd -- "$HERE/../.." && pwd)
NAME=${1:-y4-full}
CMDS=${2:-$HERE/Y4-full-cmds.txt}
TABLE=$ROOT/out/Y4-$NAME.table.txt

cd "$ROOT" || exit 1
W3_PARITY_NOFAIL=1 sh tools/tests/w3-cmdparity.sh "$NAME" "$CMDS" > "$TABLE" 2>&1
cat "$TABLE"

python3 - "$TABLE" <<'PY'
import re, sys
tbl = open(sys.argv[1], errors="replace").read()
rows = {}
for line in tbl.splitlines():
    m = re.match(r"^(\S+)\s+(PASS|DIFF)\s", line)
    if m:
        rows[m.group(1)] = m.group(2)
# Known cross-lane DIFFs: explained, not silently ignored.
EXPECTED_DIFF = {
    "mkfifo":   "Y6: HFS mknod lacks FIFO support (EOPNOTSUPP)",
    "hostname": "Y5/Y6: kernel hostname never initialized at boot",
}
bad = []
for name, result in rows.items():
    if result == "PASS":
        continue
    if name in EXPECTED_DIFF:
        print("EXPLAINED %-12s %s" % (name, EXPECTED_DIFF[name]))
        continue
    bad.append(name)
total = len(rows)
np = sum(1 for r in rows.values() if r == "PASS")
nd = sum(1 for r in rows.values() if r == "DIFF")
print("TOTAL %d rows, %d PASS, %d DIFF" % (total, np, nd))
if not rows:
    print("Y4-GATE: FAIL (no table produced)")
    sys.exit(1)
if bad:
    print("Y4-GATE: FAIL unexpected DIFF: %s" % ", ".join(sorted(bad)))
    sys.exit(1)
print("Y4-GATE: PASS (%d/%d PASS, %d explained cross-lane DIFF)" %
      (np, total, nd))
sys.exit(0)
PY
