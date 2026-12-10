#!/bin/sh
# B3 gate (backlog item 2): host-made .tar.bz2 and .tar.xz list `tar -tvf`
# and extract exactly as the host does, in the guest.  Batches both formats in
# one boot.  Uses the real libarchive bsdtar built by B3-build.sh.
set -u
HERE=$(CDPATH= cd -- "$(dirname -- "$0")" && pwd)
ROOT=$(CDPATH= cd -- "$HERE/../.." && pwd)
COORD=$(sh "$ROOT/tools/find-rt.sh" "$ROOT")/coord
BUILD=$ROOT/../build
SYS=$BUILD/sysroot
OUT=$ROOT/out/B3-bsdtar
SERIAL=$ROOT/out/B3-bsdtar.serial.txt
FX=/tmp/b3-bsdtar-fixture

cd "$ROOT" || exit 1
mkdir -p "$OUT"
free=$(df -g "$ROOT" | awk 'NR==2{print $4}')
if [ "${free:-0}" -lt 20 ]; then
    rm -rf "$ROOT"/out/B3-*/root.img "$ROOT"/out/B3-*/vars.fd \
          "$ROOT"/out/B3-*/fat "$ROOT"/out/B3-*/root 2>/dev/null || true
fi
if [ "${free:-0}" -lt 10 ]; then
    echo "B3-bsdtar: disk under 10 GB, refusing to boot" >&2; exit 2
fi

# 1. Host-made fixtures (Apple /usr/bin/tar, the ground truth).
rm -rf "$FX" && mkdir -p "$FX/src/dir"
printf 'B3-BZIP-DATA\n' > "$FX/src/bz.txt"
printf 'B3-XZ-DATA\nsecond line\n' > "$FX/src/dir/xz.txt"
( cd "$FX/src" && COPYFILE_DISABLE=1 tar --format=ustar -cjf "$FX/f.tar.bz2" bz.txt dir )
( cd "$FX/src" && COPYFILE_DISABLE=1 tar --format=ustar -cJf "$FX/f.tar.xz" bz.txt dir )
mkdir -p "$SYS/usr/local/bin"
cp "$FX/f.tar.bz2" "$SYS/usr/local/bin/b3-f.tar.bz2"
cp "$FX/f.tar.xz" "$SYS/usr/local/bin/b3-f.tar.xz"

SLOT=
CLEANUP() {
    rm -f "$SYS/usr/local/bin/b3-f.tar.bz2" "$SYS/usr/local/bin/b3-f.tar.xz"
    if [ -n "${SLOT:-}" ]; then
        rm -f "$COORD/$SLOT/owner" 2>/dev/null || true
        rmdir "$COORD/$SLOT" 2>/dev/null || true
        SLOT=
    fi
}
trap CLEANUP EXIT HUP INT TERM

# Controlled locale/timezone on both sides: the guest has no localized
# locale database, so compare under the C locale / UTC (host default here is
# IST + a day-first LC_TIME, which changes only the timestamp display).
HOST_TVB=$(cd "$FX/src" && TZ=UTC LC_ALL=C tar -tvf "$FX/f.tar.bz2")
HOST_TVX=$(cd "$FX/src" && TZ=UTC LC_ALL=C tar -tvf "$FX/f.tar.xz")
printf '%s\n' "$HOST_TVB" > "$FX/expected-tvb.txt"
printf '%s\n' "$HOST_TVX" > "$FX/expected-tvx.txt"
printf 'B3-BZIP-DATA\n' > "$FX/expected-bz.txt"
printf 'B3-XZ-DATA\nsecond line\n' > "$FX/expected-xz.txt"

# Markers use arithmetic so the echoed command line cannot match.
cat > "$SERIAL" <<'EOF'
sleep 3
mount -uw /
rm -rf /tmp/b3x /tmp/b3y; mkdir -p /tmp/b3x /tmp/b3y
TZ=UTC; LC_ALL=C; export TZ LC_ALL
echo B3Q$((6*7))B0
tar -tvf /usr/local/bin/b3-f.tar.bz2 2>&1; echo B3Q$((6*7))E0:$?
echo B3Q$((6*7))B1
tar -xjf /usr/local/bin/b3-f.tar.bz2 -C /tmp/b3x 2>&1; echo B3Q$((6*7))E1:$?
echo B3Q$((6*7))B2
cat /tmp/b3x/bz.txt 2>&1; echo B3Q$((6*7))E2:$?
echo B3Q$((6*7))B3
tar -tvf /usr/local/bin/b3-f.tar.xz 2>&1; echo B3Q$((6*7))E3:$?
echo B3Q$((6*7))B4
tar -xJf /usr/local/bin/b3-f.tar.xz -C /tmp/b3y 2>&1; echo B3Q$((6*7))E4:$?
echo B3Q$((6*7))B5
cat /tmp/b3y/dir/xz.txt 2>&1; echo B3Q$((6*7))E5:$?
echo B3Q$((6*7))DONE
EOF

while :; do
    if mkdir "$COORD/bootslot.1" 2>/dev/null; then SLOT=bootslot.1; break; fi
    if mkdir "$COORD/bootslot.2" 2>/dev/null; then SLOT=bootslot.2; break; fi
    if mkdir "$COORD/bootslot.3" 2>/dev/null; then SLOT=bootslot.3; break; fi
    sleep 20
done
printf 'B3 %s %s bsdtar-bz2-xz\n' "$$" "$(date +%s)" > "$COORD/$SLOT/owner"
echo "B3-bsdtar: took $SLOT, booting"
if sh tools/xnu-boot.sh --boot-args -s --serial-input "$SERIAL" \
        --stop-on 'B3Q42DONE' --secs 900 --out "$OUT" > "$OUT-run.log" 2>&1; then
    echo "B3-bsdtar: boot completed"
else
    echo "B3-bsdtar: boot command returned nonzero (see $OUT-run.log)" >&2
fi
CLEANUP
trap - EXIT HUP INT TERM

python3 - "$FX" "$OUT/serial.log" <<'PY'
import os, re, sys
fx, serial = sys.argv[1:3]
data = open(serial, errors="replace").read().replace("\r", "")
begins = [(m.start(), int(m.group(1))) for m in re.finditer(r"B3Q42B(\d+)", data)]
ends = [(m.start(), int(m.group(1)), int(m.group(2)))
        for m in re.finditer(r"B3Q42E(\d+):(\d+)", data)]
blocks = {}
for start, idx in begins:
    end = next(((p, rc) for p, i, rc in ends if i == idx and p > start), None)
    if end is None: continue
    pend, rc = end
    chunk = data[start + len("B3Q42B%d" % idx):pend]
    keep = []
    for raw in chunk.split("\n"):
        s = raw.rstrip(" \t")
        if not s.strip(): continue
        if ("B3Q" in s or "$((6*7))" in s or "2>&1" in s or "echo " in s
                or re.match(r"^(tar|cat|mount|mkdir|rm|sleep)\b", s.strip())
                or s.strip().startswith("# ")):
            continue
        s = re.sub(r"^.*?(?:echo|#)\s*", "", s)
        s = re.sub(r"B3Q42[BE]\d+:?\$?\??", "", s)
        s = s.strip()
        if s: keep.append(s)
    blocks[idx] = ("\n".join(keep).strip("\n"), rc)

def expected(name):
    return open(os.path.join(fx, name), errors="replace").read().rstrip("\n")

checks = [
    (0, "tvf-bz2", "expected-tvb.txt"),
    (1, "extract-bz2-rc", None),
    (2, "bz.txt bytes", "expected-bz.txt"),
    (3, "tvf-xz", "expected-tvx.txt"),
    (4, "extract-xz-rc", None),
    (5, "xz.txt bytes", "expected-xz.txt"),
]
fail = 0
for idx, label, expfile in checks:
    got, rc = blocks.get(idx, ("<no output>", -1))
    if label.endswith("-rc"):
        ok = (rc == 0); detail = "rc=%d" % rc
    else:
        exp = expected(expfile); ok = (got.strip() == exp.strip())
        detail = "" if ok else "guest=%r host=%r" % (got[:200], exp[:200])
    print("%-18s %-4s %s" % (label, "PASS" if ok else "FAIL", detail))
    if not ok: fail += 1
print()
if fail:
    print("B3-BSDTAR-GATE: FAIL (%d)" % fail); sys.exit(1)
print("B3-BSDTAR-GATE: PASS (out/B3-bsdtar)")
PY
prc=$?
rm -rf "$OUT/root.img" "$OUT/vars.fd" "$OUT/fat" "$OUT/root"
exit "$prc"
