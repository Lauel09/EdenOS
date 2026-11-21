#!/bin/sh
# Z4 gate: host-vs-guest parity for the full userland table plus the new
# developer/network tools, plus a presence/smoke check for pkill.  The two
# kernel-owned DIFFs (mkfifo -> Y6 HFS FIFO, hostname -> Y5/Y6 boot hostname)
# are explained cross-lane requests, not silently ignored.
# Usage: sh tools/tests/Z4-gate.sh [out-name] [cmd-list]
set -u
HERE=$(CDPATH= cd -- "$(dirname -- "$0")" && pwd)
ROOT=$(CDPATH= cd -- "$HERE/../.." && pwd)
NAME=${1:-z4-split}
TABLE=$ROOT/out/Z4-$NAME.table.txt
SYS=$ROOT/../build/sysroot/usr/bin

cd "$ROOT" || exit 1
# Two short boots: a single ~59-row table overruns the guest serial tty and
# drops bytes (PROGRESS.md gotcha).  Each list is ~30 rows.
: > "$TABLE"
for part in t1 t2; do
    echo "=== Z4 table $part ===" | tee -a "$TABLE"
    W3_PARITY_NOFAIL=1 sh tools/tests/w3-cmdparity.sh "$NAME-$part" \
        "$HERE/Z4-$part-cmds.txt" >> "$TABLE" 2>&1
    cat "$TABLE" | tail -70
done

python3 - "$TABLE" <<'PY'
import re, sys
tbl = open(sys.argv[1], errors="replace").read()
rows = {}
for line in tbl.splitlines():
    m = re.match(r"^(\S+)\s+(PASS|DIFF)\s", line)
    if m:
        rows[m.group(1)] = m.group(2)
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
    print("Z4-GATE: FAIL (no table produced)")
    sys.exit(1)
if bad:
    print("Z4-GATE: FAIL unexpected DIFF: %s" % ", ".join(sorted(bad)))
    sys.exit(1)
print("Z4-GATE: PARITY PASS (%d/%d PASS, %d explained cross-lane DIFF)" %
      (np, total, nd))
PY
prc=$?

# pkill/pgrep are built and smoke-tested host-side (the in-guest table proves
# pgrep format; pkill must be present and able to enumerate processes).
if [ -x "$SYS/pkill" ] && [ -x "$SYS/pgrep" ] && \
   PATH="$SYS:$PATH" pgrep . >/dev/null 2>&1; then
    echo "Z4-GATE: pkill/pgrep installed + smoke PASS"
else
    echo "Z4-GATE: FAIL pkill/pgrep missing or smoke failed" >&2
    prc=1
fi

[ "$prc" -eq 0 ] || exit 1
echo "Z4-GATE: PASS (out/Z4-$NAME)"
