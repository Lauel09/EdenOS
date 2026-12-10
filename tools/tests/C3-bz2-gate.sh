#!/bin/sh
# C3 gate 1: bzip2 1.0.8.  One boot proves: the real BZ2_bzlibVersion(),
# the guest --version banner, byte-identical -9 output versus host Apple
# bzip2, and a guest compress/decompress round trip.
set -u
HERE=$(CDPATH= cd -- "$(dirname -- "$0")" && pwd)
ROOT=$(CDPATH= cd -- "$(dirname -- "$0")/../.." && pwd)
COORD=$(sh "$ROOT/tools/find-rt.sh" "$ROOT")/coord
BUILD=$ROOT/../build
SYS=$BUILD/sysroot
OUT=$ROOT/out/C3-bz2
SERIAL=$ROOT/out/C3-bz2.serial.txt
FX=/tmp/c3-bz2-fixture
APP_SDK=/Library/Developer/CommandLineTools/SDKs/MacOSX.sdk

cd "$ROOT" || exit 1
mkdir -p "$OUT"
rm -rf "$ROOT"/out/C3-*/root.img "$ROOT"/out/C3-*/vars.fd \
      "$ROOT"/out/C3-*/fat "$ROOT"/out/C3-*/root 2>/dev/null || true
i=0
while [ "$(df -g "$ROOT" | awk 'NR==2{print $4}')" -lt 10 ] && [ $i -lt 6 ]; do
    echo "C3-bz2: disk under 10 GB, waiting (sleep 300)"
    sleep 300
    i=$((i+1))
done
[ "$(df -g "$ROOT" | awk 'NR==2{print $4}')" -ge 10 ] || {
    echo "C3-bz2: disk under 10 GB, refusing to boot" >&2; exit 2; }

rm -rf "$FX" && mkdir -p "$FX"
python3 -c '
import sys
sys.stdout.write("".join("line %05d " % i + "abcdefghij" * 6 + "\n" for i in range(4096)))' \
    > "$FX/input"
/usr/bin/bzip2 -9 -c "$FX/input" > "$FX/host.bz2"
HOST_BZ=$(md5 -q "$FX/host.bz2")
HOST_IN=$(md5 -q "$FX/input")
HOST_VER=$(/usr/bin/bzip2 --version 2>&1 | head -1)

clang -arch x86_64 -isysroot "$APP_SDK" -mmacos-version-min=10.15 -O2 -w \
    -o "$FX/C3-bzver" tools/tests/C3-bzver.c \
    "$SYS/usr/lib/libbz2.1.0.dylib" || {
    echo "C3-bz2: probe build failed" >&2; exit 1; }
mkdir -p "$SYS/usr/local/bin"
cp -f "$FX/input" "$SYS/usr/local/bin/c3-bz2-input"
cp -f "$FX/C3-bzver" "$SYS/usr/local/bin/C3-bzver"

SLOT=
CLEANUP() {
    rm -f "$SYS/usr/local/bin/c3-bz2-input" "$SYS/usr/local/bin/C3-bzver"
    if [ -n "${SLOT:-}" ]; then
        rm -f "$COORD/$SLOT/owner"; rmdir "$COORD/$SLOT" 2>/dev/null || true
        SLOT=
    fi
}
trap CLEANUP EXIT HUP INT TERM

# Markers use arithmetic so the echoed command line cannot match.
cat > "$SERIAL" <<'EOF'
sleep 3
mount -uw /
echo C3Q$((6*7))B0
/usr/local/bin/C3-bzver; echo C3Q$((6*7))E0:$?
echo C3Q$((6*7))B1
bzip2 --version < /dev/null > /tmp/c3-ver.txt 2>&1
head -1 /tmp/c3-ver.txt
echo C3Q$((6*7))E1:$?
echo C3Q$((6*7))B2
bzip2 -9 -c /usr/local/bin/c3-bz2-input > /tmp/c3.bz2; echo C3Q$((6*7))E2:$?
echo C3Q$((6*7))B3
md5 -q /tmp/c3.bz2; echo C3Q$((6*7))E3:$?
echo C3Q$((6*7))B4
bzip2 -dc /tmp/c3.bz2 > /tmp/c3.out; echo C3Q$((6*7))E4:$?
echo C3Q$((6*7))B5
md5 -q /tmp/c3.out; echo C3Q$((6*7))E5:$?
echo C3Q$((6*7))DONE
EOF

if [ "${C3_SKIP_BOOT:-0}" = 1 ]; then
    echo "C3-bz2: reusing existing serial.log"
else
    while :; do
        if mkdir "$COORD/bootslot.1" 2>/dev/null; then SLOT=bootslot.1; break; fi
        if mkdir "$COORD/bootslot.2" 2>/dev/null; then SLOT=bootslot.2; break; fi
        if mkdir "$COORD/bootslot.3" 2>/dev/null; then SLOT=bootslot.3; break; fi
        sleep 20
    done
    printf 'C3 %s %s bz2\n' "$$" "$(date +%s)" > "$COORD/$SLOT/owner"
    echo "C3-bz2: took $SLOT, booting"
    if sh tools/xnu-boot.sh --boot-args -s --serial-input "$SERIAL" \
            --stop-on 'C3Q42DONE' --secs 900 --out "$OUT" > "$OUT-run.log" 2>&1; then
        echo "C3-bz2: boot completed"
    else
        echo "C3-bz2: boot command returned nonzero (see $OUT-run.log)" >&2
    fi
fi
CLEANUP
trap - EXIT HUP INT TERM

python3 - "$OUT/serial.log" "$FX" "$HOST_BZ" "$HOST_IN" "$HOST_VER" <<'PY'
import re, sys
serial, fx, host_bz, host_in, host_ver = sys.argv[1:6]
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
        s = raw.strip()
        if not s: continue
        if (s.startswith("# ") or "C3Q" in s or "$((6*7))" in s or "echo " in s):
            continue
        s = re.sub(r"C3Q42[BE]\d+:?\$?\??", "", s).strip()
        if s: keep.append(s)
    blocks[idx] = ("\n".join(keep).strip("\n"), rc)

version = blocks.get(0, ("<none>", -1))[0]
banner = blocks.get(1, ("<none>", -1))[0]
compress_marker = blocks.get(2, ("<none>", -1))[0]
compressed_md5 = blocks.get(3, ("<none>", -1))[0]
decompress_marker = blocks.get(4, ("<none>", -1))[0]
roundtrip_md5 = blocks.get(5, ("<none>", -1))[0]
checks = [
    ("BZ2_bzlibVersion() = 1.0.8, 13-Jul-2019", version == "1.0.8, 13-Jul-2019",
     "guest=%r" % version),
    ("bzip2 --version banner = host", banner == host_ver,
     "guest=%r host=%r" % (banner, host_ver)),
    ("guest -9 compress rc=0", blocks.get(2, ("", -1))[1] == 0,
     "marker=%r rc=%d" % (compress_marker, blocks.get(2, ("", -1))[1])),
    ("compressed bytes identical to host", compressed_md5 == host_bz,
     "guest=%s host=%s" % (compressed_md5, host_bz)),
    ("guest decompress rc=0", blocks.get(4, ("", -1))[1] == 0,
     "marker=%r rc=%d" % (decompress_marker, blocks.get(4, ("", -1))[1])),
    ("round trip restores input", roundtrip_md5 == host_in,
     "guest=%s host=%s" % (roundtrip_md5, host_in)),
]
fail = 0
for label, ok, detail in checks:
    print("%s %s%s" % ("PASS" if ok else "FAIL", label, "" if ok else " -- " + detail))
    if not ok: fail += 1
print("C3-bz2 gate: %s" % ("PASS" if fail == 0 else "FAIL (%d)" % fail))
sys.exit(1 if fail else 0)
PY
rc=$?
echo "C3-bz2: out=$OUT"
exit $rc
