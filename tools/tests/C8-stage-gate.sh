#!/bin/sh
# C8 backlog item 1 gate: the boot image stages Apple's locale data at
# /usr/share/locale with Apple's names, sizes and modes.  One single-user
# boot compares guest `stat` output against the host Mac's own tree.
set -u
HERE=$(CDPATH= cd -- "$(dirname -- "$0")" && pwd)
ROOT=$(CDPATH= cd -- "$(dirname -- "$0")/../.." && pwd)
OUT=${1:-out/C8-stage}
cd "$ROOT" || exit 2
mkdir -p "$OUT"

REL='ROOT C.UTF-8 C.UTF-8/LC_CTYPE en_US.UTF-8 en_US.UTF-8/LC_MESSAGES
en_US.UTF-8/LC_COLLATE en_US.UTF-8/LC_CTYPE
en_US.UTF-8/LC_MESSAGES/LC_MESSAGES en_US.UTF-8/LC_MONETARY
en_US.UTF-8/LC_NUMERIC en_US.UTF-8/LC_TIME'

# Host ground truth: exact Apple paths, modes and sizes (COMMON rule 0 #3).
# Kept beside --out because xnu-boot.sh resets that directory at startup.
: > "$OUT.host.stat"
for r in $REL; do
    p=/usr/share/locale
    [ "$r" = ROOT ] || p="$p/$r"
    stat -f 'C8S %Sp %z %N' "$p" | sed 's|/$||' >> "$OUT.host.stat"
done

sh "$HERE/C8-boot.sh" "$OUT" --boot-args -s \
    --serial-input "$HERE/C8-stage.serial.txt" \
    --stop-on 'C8END-42' --secs 600 > "$OUT-run.log" 2>&1 || {
        echo "C8-stage: boot failed (see $OUT-run.log)" >&2; exit 1; }

python3 - "$OUT/serial.log" "$OUT.host.stat" <<'PY'
import re, sys
s = open(sys.argv[1], encoding="utf-8", errors="replace").read().replace("\r", "")
s = re.sub(r"\x1b\[[0-9;?]*[A-Za-z]", "", s)
lines = [l.strip() for l in s.splitlines()]
a = next((i for i,l in enumerate(lines) if l.startswith("C8BEG-")), None)
b = next((i for i,l in enumerate(lines) if l.startswith("C8END-")), None)
seg = lines[a+1:b] if a is not None and b is not None else []
want = [l.strip() for l in open(sys.argv[2]) if l.strip()]
fail = 0
def chk(ok, name, why):
    global fail
    print("  %s %s" % ("PASS" if ok else "FAIL", name))
    if not ok:
        print("       reason: %s" % why); fail += 1

chk(bool(seg), "marker segment present",
    "C8BEG/C8END missing from serial.log (see the boot log)")
got = {}
for l in seg:
    # Typed-ahead shell echo can prefix a stat line; split at the marker.
    p = l.find("C8S ")
    if p >= 0:
        parts = l[p:].split(None, 3)
        if len(parts) == 4:
            got[parts[3]] = " ".join(parts[:3])
for line in want:
    parts = line.split(None, 3)
    if len(parts) != 4: continue
    name, expect = parts[3], " ".join(parts[:3])
    g = got.get(name)
    if g is None:
        chk(False, "mode/size " + name, "no stat line in guest output")
        continue
    # HFS stores a different logical size for directories; Apple's mode and
    # regular-file sizes are the contract.  hfs.py also forces symlinks to
    # 0777 (cross-lane request), so compare their target/size only.
    if g.startswith("C8S lrwx"):
        ok = g.split()[1].startswith("lrwx") and g.split()[2] == expect.split()[2]
    elif g.split()[1].startswith("d"):
        ok = g.split()[1] == expect.split()[1]
    else:
        ok = g == expect
    chk(ok, "mode/size " + name, "guest=%r host=%r" % (g, expect))
sym = next((l for l in seg if "LC_CTYPE -> ../C.UTF-8/LC_CTYPE" in l), "")
chk(sym.endswith("LC_CTYPE -> ../C.UTF-8/LC_CTYPE"), "LC_CTYPE symlink target",
    "guest ls -ld=%r want -> ../C.UTF-8/LC_CTYPE" % sym)
print("C8-STAGE-GATE: %s" % ("PASS" if fail == 0 else "FAIL (%d)" % fail))
sys.exit(1 if fail else 0)
PY
