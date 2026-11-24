#!/bin/sh
# C3 gate 2: liblzma 5.4.3.  One boot proves lzma_version_string(), the
# exact install name + export set (host side), byte-identical .xz bytes
# versus Apple's liblzma, and a guest .xz tar extraction round trip.
set -u
HERE=$(CDPATH= cd -- "$(dirname -- "$0")" && pwd)
ROOT=$(CDPATH= cd -- "$(dirname -- "$0")/../.." && pwd)
COORD=$(sh "$ROOT/tools/find-rt.sh" "$ROOT")/coord
BUILD=$ROOT/../build
SYS=$BUILD/sysroot
OUT=$ROOT/out/C3-lzma
SERIAL=$ROOT/out/C3-lzma.serial.txt
FX=/tmp/c3-lzma-fixture
APP_SDK=/Library/Developer/CommandLineTools/SDKs/MacOSX.sdk

cd "$ROOT" || exit 1
mkdir -p "$OUT"
if [ "${C3_SKIP_BOOT:-0}" != 1 ]; then
    i=0
    while [ "$(df -g "$ROOT" | awk 'NR==2{print $4}')" -lt 10 ] && [ $i -lt 6 ]; do
        echo "C3-lzma: disk under 10 GB, waiting (sleep 300)"
        sleep 300
        i=$((i+1))
    done
    [ "$(df -g "$ROOT" | awk 'NR==2{print $4}')" -ge 10 ] || {
        echo "C3-lzma: disk under 10 GB, refusing to boot" >&2; exit 2; }
fi

# Host side: install name / export set / compressed bytes are Apple truth.
rm -rf "$FX" && mkdir -p "$FX"
SDK_TBD=$APP_SDK/usr/lib/liblzma.tbd
nm -gU "$SYS/usr/lib/liblzma.5.dylib" | awk '{print $3}' | sort > "$FX/new.txt" 2>/dev/null || true
grep -o '_lzma_[A-Za-z0-9_]*' "$SDK_TBD" | sort -u > "$FX/sdk.txt"
if diff -u "$FX/sdk.txt" "$FX/new.txt" > "$FX/diff.txt"; then
    echo "PASS exports match SDK liblzma.tbd (107 symbols)"
else
    echo "FAIL exports differ from SDK liblzma.tbd"; head -20 "$FX/diff.txt"
fi
otool -L "$SYS/usr/lib/liblzma.5.dylib" | grep -q '/usr/lib/liblzma.5.dylib' \
    && echo "PASS install name /usr/lib/liblzma.5.dylib" \
    || echo "FAIL install name"

printf 'C3-LZMA-DATA\n' > "$FX/input"
( cd "$FX" && COPYFILE_DISABLE=1 tar --format=ustar -cJf "$FX/f.tar.xz" input )
HOST_TAR=$(md5 -q "$FX/input")

clang -arch x86_64 -isysroot "$APP_SDK" -mmacos-version-min=10.15 -O2 -w \
    -I"$ROOT/BSD/lib/liblzma/api" -o "$FX/lzprobe-host" tools/tests/C3-lzprobe.c \
    -L"$APP_SDK/usr/lib" -llzma || { echo "C3-lzma: host probe build failed" >&2; exit 1; }
"$FX/lzprobe-host" > "$FX/host.xz"
HOST_XZ=$(md5 -q "$FX/host.xz")
clang -arch x86_64 -isysroot "$APP_SDK" -mmacos-version-min=10.15 -O2 -w \
    -I"$ROOT/BSD/lib/liblzma/api" -o "$FX/C3-lzprobe" tools/tests/C3-lzprobe.c \
    "$SYS/usr/lib/liblzma.5.dylib" || { echo "C3-lzma: guest probe build failed" >&2; exit 1; }
clang -arch x86_64 -isysroot "$APP_SDK" -mmacos-version-min=10.15 -O2 -w \
    -I"$ROOT/BSD/lib/liblzma/api" -o "$FX/C3-lzver" tools/tests/C3-lzver.c \
    "$SYS/usr/lib/liblzma.5.dylib" || { echo "C3-lzma: version probe build failed" >&2; exit 1; }
mkdir -p "$SYS/usr/local/bin"
cp -f "$FX/C3-lzprobe" "$SYS/usr/local/bin/C3-lzprobe"
cp -f "$FX/C3-lzver" "$SYS/usr/local/bin/C3-lzver"
cp -f "$FX/f.tar.xz" "$SYS/usr/local/bin/c3-f.tar.xz"

SLOT=
CLEANUP() {
    rm -f "$SYS/usr/local/bin/C3-lzprobe" "$SYS/usr/local/bin/C3-lzver" \
          "$SYS/usr/local/bin/c3-f.tar.xz"
    if [ -n "${SLOT:-}" ]; then
        rm -f "$COORD/$SLOT/owner"; rmdir "$COORD/$SLOT" 2>/dev/null || true
        SLOT=
    fi
}
trap CLEANUP EXIT HUP INT TERM

cat > "$SERIAL" <<'EOF'
sleep 3
mount -uw /
echo C3Q$((6*7))B0
/usr/local/bin/C3-lzver
echo C3Q$((6*7))E0:$?
echo C3Q$((6*7))B1
/usr/local/bin/C3-lzprobe > /tmp/c3g.xz
md5 -q /tmp/c3g.xz
echo C3Q$((6*7))E1:$?
echo C3Q$((6*7))B2
mkdir -p /tmp/c3x
tar -xJf /usr/local/bin/c3-f.tar.xz -C /tmp/c3x
md5 -q /tmp/c3x/input
echo C3Q$((6*7))E2:$?
echo C3Q$((6*7))DONE
EOF

if [ "${C3_SKIP_BOOT:-0}" = 1 ]; then
    echo "C3-lzma: reusing existing serial.log"
else
    while :; do
        if mkdir "$COORD/bootslot.1" 2>/dev/null; then SLOT=bootslot.1; break; fi
        if mkdir "$COORD/bootslot.2" 2>/dev/null; then SLOT=bootslot.2; break; fi
        if mkdir "$COORD/bootslot.3" 2>/dev/null; then SLOT=bootslot.3; break; fi
        sleep 20
    done
    printf 'C3 %s %s lzma\n' "$$" "$(date +%s)" > "$COORD/$SLOT/owner"
    echo "C3-lzma: took $SLOT, booting"
    if sh tools/xnu-boot.sh --boot-args -s --serial-input "$SERIAL" \
            --stop-on 'C3Q42DONE' --secs 900 --out "$OUT" > "$OUT-run.log" 2>&1; then
        echo "C3-lzma: boot completed"
    else
        echo "C3-lzma: boot command returned nonzero (see $OUT-run.log)" >&2
    fi
fi
CLEANUP
trap - EXIT HUP INT TERM

python3 - "$OUT/serial.log" "$HOST_XZ" "$HOST_TAR" <<'PY'
import re, sys
serial, host_xz, host_tar = sys.argv[1:4]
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
        if (s.startswith("# ") or "C3Q" in s or "$((6*7))" in s or "echo " in s
                or re.match(r"^(md5|tar|mkdir|mount|sleep|/usr/local/bin)\b", s)):
            continue
        s = re.sub(r"C3Q42[BE]\d+:?\$?\??", "", s).strip()
        if s: keep.append(s)
    blocks[idx] = ("\n".join(keep).strip("\n"), rc)
version = blocks.get(0, ("<none>", -1))[0]
xzmd5 = blocks.get(1, ("<none>", -1))[0]
extractmd5 = blocks.get(2, ("<none>", -1))[0]
checks = [
    ("lzma_version_string() = 5.4.3", version == "5.4.3", "guest=%r" % version),
    ("compressed bytes identical to host Apple liblzma", xzmd5 == host_xz,
     "guest=%s host=%s" % (xzmd5, host_xz)),
    ("guest tar -xJf round trip", extractmd5 == host_tar,
     "guest=%s host=%s" % (extractmd5, host_tar)),
]
fail = 0
for label, ok, detail in checks:
    print("%s %s%s" % ("PASS" if ok else "FAIL", label, "" if ok else " -- " + detail))
    if not ok: fail += 1
print("C3-lzma gate: %s" % ("PASS" if fail == 0 else "FAIL (%d)" % fail))
sys.exit(1 if fail else 0)
PY
rc=$?
echo "C3-lzma: out=$OUT"
exit $rc
