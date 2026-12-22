#!/bin/sh
# B4 backlog item 2 gate: qcow2 root image + snapshot boot.
#   A raw baseline boot, then two consecutive qcow2+-snapshot boots from one
#   base.  Proves multi-user login in all three, an unchanged base checksum
#   after the two snapshot boots, and no >20% boot-time regression (phase
#   table KERNEL-ROOT / LOGIN-PROMPT deltas vs the raw baseline).
# Every boot is foreground via C7-boot.sh (shared bootslot + disk check).
#   xnu-boot.sh rm -rf's its --out on every run, so per-boot artifacts are
#   copied to $OUT.artifacts, a sibling directory that survives the next boot.
set -u
HERE=$(CDPATH= cd -- "$(dirname -- "$0")" && pwd)
ROOT=$(CDPATH= cd -- "$(dirname -- "$0")/../.." && pwd)
cd "$ROOT" || exit 2
OUT=${1:-out/B4-qcow-gate}
ART="$OUT.artifacts"
SER="$HERE/B4-qcow.serial.txt"

# C7-boot keeps the bootslot discipline but does not abort on the sprint's
# sustained shared-disk pressure (COMMON's 300 s waits were repeated 3 times).
wait_disk() {
    while :; do
        free=$(df -g "$ROOT" | awk 'NR==2{print $4}')
        [ "${free:-0}" -ge 8 ] && return 0
        sleep 30
    done
}

boot() { # $1 = label, rest = extra xnu-boot options
    wait_disk
    label=$1; shift
    if sh "$HERE/C7-boot.sh" "$OUT" --serial-expect 'login: ' \
            --serial-input "$SER" --secs 240 --stop-on 'B4QCOW-OK-42' \
            "$@" > "$ART/$label.run.log" 2>&1; then
        cp "$OUT/phase.table" "$ART/phase.$label"
        cp "$OUT/serial.log"  "$ART/serial.$label.log"
        cp "$OUT/host.log"    "$ART/host.$label.log"
        echo "B4-qcow: boot $label returned 0"
    else
        echo "B4-qcow: boot $label FAILED (see $ART/$label.run.log)" >&2
        tail -12 "$ART/$label.run.log" >&2
        return 1
    fi
}

rm -rf "$OUT" "$ART"
mkdir -p "$ART"
# C7: qcow2+snapshot are the default, so the raw baseline must opt out and the
# two qcow boots must rely on the default (this gate proves the new default).
boot raw --raw || exit 1
BASE="$ART/base.qcow2"
boot qcow1 --qcow2-file "$BASE" || exit 1
base_before=$(shasum -a 256 "$BASE" | awk '{print $1}')
echo "B4-qcow: base sha256 before boot2 = $base_before"
boot qcow2 --qcow2-file "$BASE" || exit 1
base_after=$(shasum -a 256 "$BASE" | awk '{print $1}')
echo "B4-qcow: base sha256 after boot2  = $base_after"

python3 - "$ART" "$base_before" "$base_after" <<'PY'
import os, sys
art, before, after = sys.argv[1:4]
n = f = 0
def check(name, cond, detail=""):
    global n, f
    if cond: print("  PASS", name); n += 1
    else: print("  FAIL %s: %s" % (name, detail)); f += 1

def text(name):
    p = os.path.join(art, name)
    return open(p, encoding="utf-8", errors="replace").read() if os.path.exists(p) else ""

for label in ("raw", "qcow1", "qcow2"):
    check("multi-user login PASS (%s)" % label,
          "B4QCOW-OK-42" in text("serial.%s.log" % label),
          "B4QCOW-OK-42 missing from serial.%s.log" % label)

host1 = text("host.qcow1.log")
host2 = text("host.qcow2.log")
check("boot1 used format=qcow2", "format=qcow2 file=" in host1, "host.qcow1.log")
check("boot1 used root-drive snapshot", "root drive snapshot=on" in host1, "host.qcow1.log")
check("boot2 reused one base (no reconvert)", "qcow2 base reused" in host2,
      "host.qcow2.log: expected cached qcow2, got reconvert")
check("base checksum unchanged across 2 boots", before == after,
      "before=%s after=%s" % (before, after))

def delta(label, row):
    for line in text("phase.%s" % label).splitlines():
        cols = line.split()
        if len(cols) >= 4 and cols[0] == row:
            return int(cols[3]) if cols[3].lstrip("-").isdigit() else None
    return None

for row in ("KERNEL-ROOT", "LOGIN-PROMPT"):
    base = delta("raw", row)
    for label in ("qcow1", "qcow2"):
        v = delta(label, row)
        if base is None or base <= 0 or v is None:
            check("%s %s measured" % (label, row), False, "base=%s val=%s" % (base, v))
        else:
            check("%s %s <= baseline+20%% (%ds vs %ds)" % (label, row, v, base),
                  v <= base * 6 // 5 + 1, "val=%s base=%s" % (v, base))
print("B4-QCOW gate: %d/%d PASS" % (n, n + f))
sys.exit(1 if f else 0)
PY
rc=$?
[ "$rc" -eq 0 ] || exit "$rc"
echo 'B4-QCOW-GATE: PASS'
