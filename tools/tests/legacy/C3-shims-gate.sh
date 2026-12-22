#!/bin/sh
# C3 gate 3: with the B3 version shims gone, guest tar reports the real
# bz2lib/1.0.8 and liblzma/5.4.3 from the staged libraries, and host-made
# .tar.bz2 / .tar.xz archives still list and extract exactly as on the host.
set -u
HERE=$(CDPATH= cd -- "$(dirname -- "$0")" && pwd)
ROOT=$(CDPATH= cd -- "$(dirname -- "$0")/../.." && pwd)
COORD=$(sh "$ROOT/tools/find-rt.sh" "$ROOT")/coord
BUILD=$ROOT/../build
SYS=$BUILD/sysroot
OUT=$ROOT/out/C3-shims
SERIAL=$ROOT/out/C3-shims.serial.txt
FX=/tmp/c3-shims-fixture

cd "$ROOT" || exit 1
mkdir -p "$OUT"
rm -rf "$OUT/root.img" "$OUT/vars.fd" "$OUT/fat" "$OUT/root"
i=0
while [ "$(df -g "$ROOT" | awk 'NR==2{print $4}')" -lt 10 ] && [ $i -lt 6 ]; do
    echo "C3-shims: disk under 10 GB, waiting (sleep 300)"
    sleep 300
    i=$((i+1))
done
[ "$(df -g "$ROOT" | awk 'NR==2{print $4}')" -ge 10 ] || {
    echo "C3-shims: disk under 10 GB, refusing to boot" >&2; exit 2; }

rm -rf "$FX" && mkdir -p "$FX/src/dir"
printf 'C3-BZIP-DATA\n' > "$FX/src/bz.txt"
printf 'C3-XZ-DATA\nsecond line\n' > "$FX/src/dir/xz.txt"
( cd "$FX/src" && COPYFILE_DISABLE=1 tar --format=ustar -cjf "$FX/f.tar.bz2" bz.txt dir )
( cd "$FX/src" && COPYFILE_DISABLE=1 tar --format=ustar -cJf "$FX/f.tar.xz" bz.txt dir )
HOST_VER=$(tar --version 2>&1)
HOST_TVB=$(cd "$FX/src" && TZ=UTC LC_ALL=C tar -tvf "$FX/f.tar.bz2")
HOST_TVX=$(cd "$FX/src" && TZ=UTC LC_ALL=C tar -tvf "$FX/f.tar.xz")
printf '%s\n' "$HOST_VER" > "$FX/expected-version.txt"
printf '%s\n' "$HOST_TVB" > "$FX/expected-tvb.txt"
printf '%s\n' "$HOST_TVX" > "$FX/expected-tvx.txt"
printf 'C3-BZIP-DATA\n' > "$FX/expected-bz.txt"
printf 'C3-XZ-DATA\nsecond line\n' > "$FX/expected-xz.txt"
mkdir -p "$SYS/usr/local/bin"
cp -f "$FX/f.tar.bz2" "$SYS/usr/local/bin/c3-f.tar.bz2"
cp -f "$FX/f.tar.xz" "$SYS/usr/local/bin/c3-f.tar.xz"

SLOT=
CLEANUP() {
    rm -f "$SYS/usr/local/bin/c3-f.tar.bz2" "$SYS/usr/local/bin/c3-f.tar.xz"
    if [ -n "${SLOT:-}" ]; then
        rm -f "$COORD/$SLOT/owner"; rmdir "$COORD/$SLOT" 2>/dev/null || true
        SLOT=
    fi
}
trap CLEANUP EXIT HUP INT TERM

cat > "$SERIAL" <<'EOF'
sleep 3
mount -uw /
rm -rf /tmp/c3sx /tmp/c3sy; mkdir -p /tmp/c3sx /tmp/c3sy
TZ=UTC; LC_ALL=C; export TZ LC_ALL
echo C3Q$((6*7))B0
tar --version 2>&1
echo C3Q$((6*7))E0:$?
echo C3Q$((6*7))B1
tar -tvf /usr/local/bin/c3-f.tar.bz2 2>&1
echo C3Q$((6*7))E1:$?
echo C3Q$((6*7))B2
tar -xjf /usr/local/bin/c3-f.tar.bz2 -C /tmp/c3sx 2>&1
cat /tmp/c3sx/bz.txt
echo C3Q$((6*7))E2:$?
echo C3Q$((6*7))B3
tar -tvf /usr/local/bin/c3-f.tar.xz 2>&1
echo C3Q$((6*7))E3:$?
echo C3Q$((6*7))B4
tar -xJf /usr/local/bin/c3-f.tar.xz -C /tmp/c3sy 2>&1
cat /tmp/c3sy/dir/xz.txt
echo C3Q$((6*7))E4:$?
echo C3Q$((6*7))DONE
EOF

if [ "${C3_SKIP_BOOT:-0}" = 1 ]; then
    echo "C3-shims: reusing existing serial.log"
else
    while :; do
        if mkdir "$COORD/bootslot.1" 2>/dev/null; then SLOT=bootslot.1; break; fi
        if mkdir "$COORD/bootslot.2" 2>/dev/null; then SLOT=bootslot.2; break; fi
        if mkdir "$COORD/bootslot.3" 2>/dev/null; then SLOT=bootslot.3; break; fi
        sleep 20
    done
    printf 'C3 %s %s shims\n' "$$" "$(date +%s)" > "$COORD/$SLOT/owner"
    echo "C3-shims: took $SLOT, booting"
    if sh tools/xnu-boot.sh --boot-args -s --serial-input "$SERIAL" \
            --stop-on 'C3Q42DONE' --secs 900 --out "$OUT" > "$OUT-run.log" 2>&1; then
        echo "C3-shims: boot completed"
    else
        echo "C3-shims: boot command returned nonzero (see $OUT-run.log)" >&2
    fi
fi
CLEANUP
trap - EXIT HUP INT TERM

python3 - "$FX" "$OUT/serial.log" <<'PY'
import os, re, sys
fx, serial = sys.argv[1:3]
data = open(serial, errors="replace").read().replace("\r", "")
begins = [(m.start(), int(m.group(1))) for m in re.finditer(r"C3Q42B(\d+)", data)]
ends = [(m.start(), int(m.group(1)), int(m.group(2)))
        for m in re.finditer(r"C3Q42E(\d+):(\d+)", data)]
blocks = {}
for start, idx in begins:
    end = next(((p, rc) for p, i, rc in ends if i == idx and p > start), None)
    if end is None: continue
    pos, rc = end
    chunk = data[start + len("C3Q42B%d" % idx):pos]
    keep = []
    for raw in chunk.split("\n"):
        s = raw.rstrip(" \t")
        if not s.strip(): continue
        if (s.strip().startswith("# ") or "C3Q" in s or "$((6*7))" in s
                or "2>&1" in s or "echo " in s
                or re.match(r"^(tar|cat|mkdir|rm|mount|sleep|TZ|export)\b", s.strip())):
            continue
        s = re.sub(r"^.*?(?:echo|#)\s*", "", s)
        s = re.sub(r"C3Q42[BE]\d+:?\$?\??", "", s).strip()
        if s: keep.append(s)
    blocks[idx] = ("\n".join(keep).strip("\n"), rc)

def expected(name):
    return open(os.path.join(fx, name), errors="replace").read().rstrip("\n")

checks = [
    (0, "tar --version", "expected-version.txt"),
    (1, "list .tar.bz2", "expected-tvb.txt"),
    (2, "extract .tar.bz2", "expected-bz.txt"),
    (3, "list .tar.xz", "expected-tvx.txt"),
    (4, "extract .tar.xz", "expected-xz.txt"),
]
fail = 0
for idx, label, expfile in checks:
    got, rc = blocks.get(idx, ("<none>", -1))
    exp = expected(expfile)
    ok = got.strip() == exp.strip()
    print("%s %s%s" % ("PASS" if ok else "FAIL", label,
                       "" if ok else " -- guest=%r host=%r" % (got[:200], exp[:200])))
    if not ok: fail += 1
print("C3-shims gate: %s" % ("PASS" if fail == 0 else "FAIL (%d)" % fail))
sys.exit(1 if fail else 0)
PY
rc=$?
echo "C3-shims: out=$OUT"
exit $rc
