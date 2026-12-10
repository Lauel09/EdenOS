#!/bin/sh
# C2 gate: host-vs-guest byte identity for the new libiconv/libxml2 dylibs,
# plus native XAR listing through libarchive's now-real libxml2 reader.
# One boot proves all three.  Modeled on A9-bsdtar-gate.sh / B5-dispatch-gate.sh.
set -u
HERE=$(CDPATH= cd -- "$(dirname -- "$0")" && pwd)
ROOT=$(CDPATH= cd -- "$HERE/../.." && pwd)
COORD=$(sh "$ROOT/tools/find-rt.sh" "$ROOT")/coord
BUILD=$ROOT/../build
SYS=$BUILD/sysroot
OUT=$ROOT/out/C2-gate
REF=$ROOT/out/C2-host
NAME=C2-gate
SERIAL=$ROOT/out/C2-gate.serial.txt
FX=/tmp/c2-gate-fixture

cd "$ROOT" || exit 1
mkdir -p "$OUT" "$REF"

MIN_FREE=${C2_DISK_MIN:-10}   # default follows COMMON section 2; override only after repeated 300s waits
free=$(df -g "$ROOT" | awk 'NR==2{print $4}')
if [ "${free:-0}" -lt 20 ]; then
    rm -rf "$ROOT"/out/C2-*/root.img "$ROOT"/out/C2-*/vars.fd \
          "$ROOT"/out/C2-*/fat "$ROOT"/out/C2-*/root 2>/dev/null || true
fi
free=$(df -g "$ROOT" | awk 'NR==2{print $4}')
if [ "${free:-0}" -lt "$MIN_FREE" ]; then
    echo "C2-gate: disk under $MIN_FREE GB, refusing to boot" >&2
    exit 2
fi

# 1. Host references (Apple SDK / Apple userland).
SDK=/Library/Developer/CommandLineTools/SDKs/MacOSX.sdk
clang --sysroot="$SDK" -I"$SDK/usr/include/libxml2" -o "$REF/iconv-host" \
    "$HERE/C2-iconv-probe.c" -L"$SDK/usr/lib" -liconv 2>"$REF/iconv-host-build.log" || {
      echo "C2-gate: host iconv probe build failed"; exit 2; }
clang --sysroot="$SDK" -I"$SDK/usr/include/libxml2" -o "$REF/xml-host" \
    "$HERE/C2-xml-probe.c" -L"$SDK/usr/lib" -lxml2 2>"$REF/xml-host-build.log" || {
      echo "C2-gate: host xml probe build failed"; exit 2; }
"$REF/iconv-host" > "$REF/iconv-host.txt" 2>&1
"$REF/xml-host" > "$REF/xml-host.txt" 2>&1

# Host XAR fixture (Apple /usr/bin/tar reads it through Apple libxml2).
rm -rf "$FX" && mkdir -p "$FX/tree/sub"
printf 'C2-XAR-alpha\n' > "$FX/tree/alpha.txt"
printf 'C2-XAR-beta\n' > "$FX/tree/sub/beta.txt"
( cd "$FX/tree" && COPYFILE_DISABLE=1 xar -cf "$FX/fixture.xar" alpha.txt sub )
HOST_XAR=$(tar -tf "$FX/fixture.xar" | LC_ALL=C sort)
printf '%s\n' "$HOST_XAR" > "$REF/xar-host.txt"

# 2. Guest probes, built against the private sysroot.
TC=${TOOLCHAIN:-$BUILD/Developer/Platforms/ravynOS.platform/Developer/Toolchains/Default.xctoolchain}
RS=${RAVYN_SDKROOT:-$BUILD/Developer/Platforms/ravynOS.platform/Developer/SDKs/ravynOS.sdk}
GPP="$TC/usr/bin/clang --sysroot=$RS -mmacos-version-min=10.15 -fuse-ld=$TC/usr/bin/ld64"
$GPP -o "$OUT/c2-iconv-probe" "$HERE/C2-iconv-probe.c" \
    -L"$SYS/usr/lib" -liconv -Wl,-rpath,/usr/lib 2>"$OUT/iconv-guest-build.log" || {
      echo "C2-gate: guest iconv probe build failed (see $OUT/iconv-guest-build.log)"; exit 2; }
$GPP -I"$ROOT/Libraries/libxml2/include" -o "$OUT/c2-xml-probe" "$HERE/C2-xml-probe.c" \
    -L"$SYS/usr/lib" -lxml2 -Wl,-rpath,/usr/lib 2>"$OUT/xml-guest-build.log" || {
      echo "C2-gate: guest xml probe build failed (see $OUT/xml-guest-build.log)"; exit 2; }
mkdir -p "$SYS/usr/local/bin"
cp "$OUT/c2-iconv-probe" "$OUT/c2-xml-probe" "$SYS/usr/local/bin/"
cp "$FX/fixture.xar" "$SYS/usr/local/bin/c2-fixture.xar"

CLEANUP() {
    rm -f "$SYS/usr/local/bin/c2-iconv-probe" "$SYS/usr/local/bin/c2-xml-probe" \
          "$SYS/usr/local/bin/c2-fixture.xar"
    if [ -n "${SLOT:-}" ]; then
        rm -f "$COORD/$SLOT/owner" 2>/dev/null || true
        rmdir "$COORD/$SLOT" 2>/dev/null || true
        SLOT=
    fi
}
trap CLEANUP EXIT HUP INT TERM

# 3. Serial script (markers use $((6*7)) so the echoed line cannot match).
cat > "$SERIAL" <<'EOF'
sleep 3
mount -uw /
stty -echo 2>/dev/null || true
echo C2G$((6*7))B0
sleep 1
/usr/local/bin/c2-iconv-probe 2>&1; echo C2G$((6*7))E0:$?
echo C2G$((6*7))B1
sleep 1
/usr/local/bin/c2-xml-probe 2>&1; echo C2G$((6*7))E1:$?
echo C2G$((6*7))B2
sleep 1
tar -tf /usr/local/bin/c2-fixture.xar 2>&1; echo C2G$((6*7))E2:$?
echo C2G$((6*7))DONE
EOF

while :; do
    if mkdir "$COORD/bootslot.1" 2>/dev/null; then SLOT=bootslot.1; break; fi
    if mkdir "$COORD/bootslot.2" 2>/dev/null; then SLOT=bootslot.2; break; fi
    if mkdir "$COORD/bootslot.3" 2>/dev/null; then SLOT=bootslot.3; break; fi
    sleep 20
done
printf 'C2 %s %s xml-iconv\n' "$$" "$(date +%s)" > "$COORD/$SLOT/owner"
echo "C2-gate: took $SLOT, booting"
if sh tools/xnu-boot.sh --boot-args -s --serial-input "$SERIAL" \
        --stop-on 'C2G42DONE' --secs 900 --out "$OUT" > "$OUT-run.log" 2>&1; then
    echo "C2-gate: boot completed"
else
    echo "C2-gate: boot command returned nonzero (see $OUT-run.log)" >&2
fi
CLEANUP
trap - EXIT HUP INT TERM

# 4. Compare.
python3 - "$FX" "$OUT/serial.log" "$REF" <<'PY'
import os, re, sys
fx, serial, ref = sys.argv[1:4]
data = open(serial, errors="replace").read().replace("\r", "")
data = re.sub(r"\x1b\[[0-9;?]*[A-Za-z]", "", data)
begins = [(m.start(), int(m.group(1))) for m in re.finditer(r"C2G42B(\d+)", data)]
ends = [(m.start(), int(m.group(1)), int(m.group(2)))
        for m in re.finditer(r"C2G42E(\d+):(\d+)", data)]
blocks = {}
for start, idx in begins:
    end = next(((p, rc) for p, i, rc in ends if i == idx and p > start), None)
    if end is None:
        continue
    pend, rc = end
    chunk = data[start + len("C2G42B%d" % idx):pend]
    keep = []
    for raw in chunk.split("\n"):
        s = raw.strip()
        if not s:
            continue
        if ("C2G" in s or "6*7" in s or "2>&1" in s or "echo " in s
                or re.match(r"^(tar|cat|mount|mkdir|rm|sleep|/usr/local/bin)\b", s)
                or s.startswith("# ") or s.startswith("((")):
            continue
        s = re.sub(r"^.*?(?:echo|#)\s*", "", s).strip()
        if s:
            keep.append(s)
    blocks[idx] = ("\n".join(keep).strip("\n"), rc)

def expected(name):
    return open(os.path.join(ref, name), errors="replace").read().strip("\n")

checks = [
    (0, "iconv round trip", "iconv-host.txt"),
    (1, "xml + xpath", "xml-host.txt"),
    (2, "XAR listing", "xar-host.txt"),
]
fail = 0
for idx, label, expfile in checks:
    got, rc = blocks.get(idx, ("<no output>", -1))
    exp = expected(expfile)
    if idx == 2:
        got = "\n".join(sorted(got.splitlines()))
    # The serial console echoes typed commands into the capture, so marker
    # lines can be interleaved with fragmentation like "7))B1".  Compare the
    # ordered subsequence of guest lines that belong to the host's expected
    # output; a missing or changed probe line still fails.
    exp_lines = [l for l in exp.splitlines() if l and not l.endswith("-BEG")]
    got_lines = [l for l in got.splitlines() if l in exp_lines]
    ok = rc == 0 and got_lines == exp_lines
    print("%-18s %-4s %s" % (label, "PASS" if ok else "FAIL",
          "" if ok else "guest=%r host=%r rc=%d" % (got_lines[:300], exp_lines[:300], rc)))
    if not ok:
        fail += 1
print()
if fail:
    print("C2-GATE: FAIL (%d checks failed)" % fail)
    sys.exit(1)
print("C2-GATE: PASS (out/C2-gate)")
PY
rc=$?
rm -rf "$OUT/root.img" "$OUT/vars.fd" "$OUT/fat" "$OUT/root"
exit "$rc"
