#!/bin/sh
# E8 step 4 gate: a host-linked binary that binds NSDate/NSUserDefaults class
# symbols to CoreFoundation must load in the guest and match host output.
set -u
ROOT=$(CDPATH= cd -- "$(dirname -- "$0")/../.." && pwd)
COORD=$(sh "$ROOT/tools/find-rt.sh" "$ROOT")/coord
SYS="$ROOT/../build/sysroot"
HERE="$ROOT/tools/tests"
OUT="$ROOT/out/E8-cf"
WORK="$ROOT/out/E8-cf-work"
SDK=$(xcrun --show-sdk-path)
cd "$ROOT" || exit 2
mkdir -p "$WORK"

free=$(df -g "$ROOT" | awk 'NR==2{print $4}')
[ "${free:-0}" -ge 10 ] || { echo "E8-cf: low disk ($free GB)" >&2; exit 2; }

echo "E8-cf: building host binary with Apple SDK $SDK"
xcrun clang -arch x86_64 -isysroot "$SDK" -mmacos-version-min=10.15 -O1 -w \
    -fobjc-arc -framework Foundation -framework CoreFoundation -lobjc \
    -o "$WORK/e8-cf-classes" "$HERE/E8-cf-classes.m" || exit 2
mkdir -p "$SYS/usr/local/bin"
cp -f "$WORK/e8-cf-classes" "$SYS/usr/local/bin/e8-cf-classes"
chmod 755 "$SYS/usr/local/bin/e8-cf-classes"

echo "E8-cf: symaudit (CoreFoundation class re-exports must resolve)"
python3 -I "$ROOT/tools/symaudit.py" "$SYS" /usr/local/bin/e8-cf-classes || exit 1

cat > "$WORK/serial.txt" <<'EOF'
mount -uw /
/usr/local/bin/e8-cf-classes
echo "E8CF-$((6*7))-DONE"
EOF

SLOT=
release() {
    if [ -n "$SLOT" ]; then
        rm -f "$COORD/$SLOT/owner" 2>/dev/null || true
        rmdir "$COORD/$SLOT" 2>/dev/null || true
        SLOT=
    fi
}
trap release EXIT HUP INT TERM
while :; do
    if mkdir "$COORD/bootslot.1" 2>/dev/null; then SLOT=bootslot.1; break; fi
    if mkdir "$COORD/bootslot.2" 2>/dev/null; then SLOT=bootslot.2; break; fi
    if mkdir "$COORD/bootslot.3" 2>/dev/null; then SLOT=bootslot.3; break; fi
    sleep 20
done
echo "E8 $(date +%s)" > "$COORD/$SLOT/owner"
echo "E8-cf: took $SLOT, booting"
sh tools/xnu-boot.sh --boot-args -s --fast --serial-input "$WORK/serial.txt" \
    --stop-on 'E8CF-42-DONE' --secs 600 --out "$OUT" > "$OUT-run.log" 2>&1
rc=$?
release
trap - EXIT HUP INT TERM
[ "$rc" -eq 0 ] || { echo "E8-cf FAIL: boot rc=$rc"; tail -10 "$OUT-run.log"; exit 1; }

tr -d '\r' < "$OUT/serial.log" | grep -aE '^E8C(DONE|:)' > "$WORK/guest.txt" || true
if diff -u "$HERE/E8-cf-classes.host.txt" "$WORK/guest.txt"; then
    echo "E8-cf PASS: $(wc -l < "$WORK/guest.txt" | tr -d ' ') checks match host"
    prc=0
else
    echo "E8-cf FAIL: guest output differs from host"
    prc=1
fi
rm -rf "$OUT/root.img" "$OUT/vars.fd" "$OUT/fat" "$OUT/root"
exit "$prc"
