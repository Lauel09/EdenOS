#!/bin/sh
# D1 step 2 gate: nib file selection.  The Apple host's NSNib is observed by
# stamping component atimes; the guest reports NSNib's selection.  Ten
# controlled cases (flat file, tagged directories, unversioned fallback,
# runtime.nib, a real host MainMenu.nib directory) must agree per case.
# Usage: sh tools/tests/D1-gate2.sh [out/D1-gate2]
set -u
ROOT=$(CDPATH= cd -- "$(dirname -- "$0")/../.." && pwd)
COORD=$(sh "$ROOT/tools/find-rt.sh" "$ROOT")/coord
OUT=${1:-out/D1-gate2}
WORK=${OUT}.work
HOST=$WORK/host
BUILD=$ROOT/../build
TOOLS=$BUILD/Developer/Platforms/ravynOS.platform/Developer/Toolchains/Default.xctoolchain/usr/bin
SDK=$BUILD/Developer/Platforms/ravynOS.platform/Developer/SDKs/ravynOS.sdk
SYSROOT=$BUILD/sysroot
SERIAL=${OUT}.serial.txt
cd "$ROOT" || exit 2
mkdir -p "$HOST" "$SYSROOT/usr/local/bin/D1bundles"

# 1. Fixtures: two small host-compiled NIBArchives plus a real MainMenu.nib.
A=$ROOT/out/D1-gate4.work/fixtures/n01.nib
B=$ROOT/out/D1-gate4.work/fixtures/n02.nib
[ -f "$A" ] || A=$(find /System/Library/CoreServices/Finder.app -name BrowserWindow.nib -type f | head -1)
[ -f "$B" ] || B=$(find /System/Library/CoreServices/Finder.app -name ProgressWindow.nib -type f | head -1)
mkdir -p "$WORK/bundles"
w=$WORK/bundles
mkcase() { mkdir -p "$w/$1.app/Contents/Resources"; }
for n in 01 02 03 04 05 06 07 08 09 10; do mkcase "Case$n"; done
cp -f "$A" "$w/Case01.app/Contents/Resources/Case.nib"          # flat file
mkdir -p "$w/Case02.app/Contents/Resources/Case.nib"
cp -f "$A" "$w/Case02.app/Contents/Resources/Case.nib/keyedobjects-101300.nib"
mkdir -p "$w/Case03.app/Contents/Resources/Case.nib"
cp -f "$A" "$w/Case03.app/Contents/Resources/Case.nib/keyedobjects-101500.nib"
cp -f "$B" "$w/Case03.app/Contents/Resources/Case.nib/keyedobjects-110000.nib"
mkdir -p "$w/Case04.app/Contents/Resources/Case.nib"
cp -f "$A" "$w/Case04.app/Contents/Resources/Case.nib/keyedobjects-101300.nib"
cp -f "$B" "$w/Case04.app/Contents/Resources/Case.nib/keyedobjects-110000.nib"
mkdir -p "$w/Case05.app/Contents/Resources/Case.nib"
cp -f "$A" "$w/Case05.app/Contents/Resources/Case.nib/keyedobjects.nib"
mkdir -p "$w/Case06.app/Contents/Resources/Case.nib"
cp -f "$A" "$w/Case06.app/Contents/Resources/Case.nib/keyedobjects-101300.nib"
cp -f "$B" "$w/Case06.app/Contents/Resources/Case.nib/keyedobjects.nib"
mkdir -p "$w/Case07.app/Contents/Resources/Case.nib"
cp -f "$B" "$w/Case07.app/Contents/Resources/Case.nib/runtime.nib"
cp -f "$A" "$w/Case07.app/Contents/Resources/Case.nib/keyedobjects-101300.nib"
mkdir -p "$w/Case08.app/Contents/Resources/Case.nib"
cp -f "$A" "$w/Case08.app/Contents/Resources/Case.nib/runtime.nib"
mkdir -p "$w/Case09.app/Contents/Resources/Case.nib"
cp -f "$A" "$w/Case09.app/Contents/Resources/Case.nib/keyedobjects-101300.nib"
cp -f "$A" "$w/Case09.app/Contents/Resources/Case.nib/keyedobjects-110000.nib"
cp -f "$B" "$w/Case09.app/Contents/Resources/Case.nib/keyedobjects-150000.nib"
cp -R "/System/Library/CoreServices/Language Chooser.app/Contents/Resources/MainMenu.nib" \
      "$w/Case10.app/Contents/Resources/Case.nib"
rm -rf "$SYSROOT/usr/local/bin/D1bundles"
mkdir -p "$SYSROOT/usr/local/bin/D1bundles"
cp -R "$w"/Case*.app "$SYSROOT/usr/local/bin/D1bundles/"

# 2. Host oracle: atime of the component Apple's NSNib actually opened.
clang -O0 -fobjc-exceptions -o "$HOST/D1-nibselect" tools/tests/D1-nibselect.m \
    -framework AppKit -framework Foundation > "$HOST/build.log" 2>&1 || {
    echo "D1-gate2: FAIL host probe build"; exit 2; }
"$HOST/D1-nibselect" "$w"/Case*.app > "$HOST/host.txt" 2>"$HOST/host.err"
cp -f "$HOST/host.txt" tools/tests/D1-nibselect.host.txt

# 3. Guest probe + rebuilt AppKit (NSNib selector).
sh tools/tests/D1-build-appkit.sh > "$HOST/appkit.log" 2>&1 || {
    echo "D1-gate2: FAIL AppKit build"; tail -20 "$HOST/appkit.log"; exit 2; }
"$TOOLS/clang" -O0 -fobjc-exceptions -mmacos-version-min=10.15 --sysroot="$SDK" \
    -I"$ROOT/Frameworks/AppKit/nib.subproj" -I"$ROOT/Frameworks" \
    -F"$SYSROOT/System/Library/Frameworks" \
    -o "$SYSROOT/usr/local/bin/D1nibselect" tools/tests/D1-nibselect.m \
    -framework Foundation -framework AppKit -lobjc >> "$HOST/build.log" 2>&1 || {
    echo "D1-gate2: FAIL guest probe build"; tail -20 "$HOST/build.log"; exit 2; }
cat > "$SYSROOT/usr/local/bin/D1nibselect-run.sh" <<'EOF'
#!/bin/sh
exec /usr/local/bin/D1nibselect /usr/local/bin/D1bundles/Case01.app /usr/local/bin/D1bundles/Case02.app /usr/local/bin/D1bundles/Case03.app /usr/local/bin/D1bundles/Case04.app /usr/local/bin/D1bundles/Case05.app /usr/local/bin/D1bundles/Case06.app /usr/local/bin/D1bundles/Case07.app /usr/local/bin/D1bundles/Case08.app /usr/local/bin/D1bundles/Case09.app /usr/local/bin/D1bundles/Case10.app
EOF
chmod +x "$SYSROOT/usr/local/bin/D1nibselect-run.sh"

# 4. Boot.
cat > "$SERIAL" <<'EOF'
stty -echo 2>/dev/null || true
sleep 3
mount -uw /
sleep 1
echo D1G$((6*7))B0
/usr/local/bin/D1nibselect-run.sh; echo D1G$((6*7))E0:$?
sleep 2
echo D1G$((6*7))DONE
EOF
SLOT=
cleanup() {
    [ -n "$SLOT" ] && { rm -f "$COORD/$SLOT/owner"; rmdir "$COORD/$SLOT" 2>/dev/null; SLOT=; }
    rm -rf "$OUT/root.img" "$OUT/vars.fd" "$OUT/fat" "$OUT/root" "$OUT"/*.qcow2 2>/dev/null
    rm -rf "$SYSROOT/usr/local/bin/D1bundles" "$SYSROOT/usr/local/bin/D1nibselect" \
           "$SYSROOT/usr/local/bin/D1nibselect-run.sh"
    return 0
}
trap cleanup EXIT HUP INT TERM
while [ -z "$SLOT" ]; do
    for n in 1 2 3; do
        if mkdir "$COORD/bootslot.$n" 2>/dev/null; then SLOT="bootslot.$n"; break; fi
    done
    [ -n "$SLOT" ] || sleep 20
done
printf 'D1 %s %s nibselect\n' "$$" "$(date +%s)" > "$COORD/$SLOT/owner"
df -g "$ROOT/.." | awk 'NR==2{print "D1-gate2 free GB:", $4}'
sh tools/xnu-boot.sh --boot-args -s --fast --serial-input "$SERIAL" \
    --stop-on 'D1G42DONE' --secs 900 --out "$OUT" > "${OUT}.run.log" 2>&1 || true
[ -f "$OUT/serial.log" ] || { echo "D1-gate2: FAIL no serial log"; exit 1; }
cleanup
trap - EXIT HUP INT TERM

# 5. Compare per case.
python3 - "$OUT/serial.log" "$HOST/host.txt" <<'PY'
import re, sys
s = open(sys.argv[1], encoding="utf-8", errors="replace").read()
s = re.sub(r"\x1b\[[0-9;?]*[A-Za-z]", "", s).replace("\r", "")
lines = [l.strip() for l in s.splitlines()]
b = next((i for i, l in enumerate(lines) if l == "D1SEL-BEGIN"), None)
e = next((i for i, l in enumerate(lines) if l == "D1SEL-END" and b is not None and i > b), None)
if b is None or e is None:
    print("D1-gate2: FAIL markers missing (beg=%s end=%s)" % (b, e)); sys.exit(1)
pat = re.compile(r"D1SEL (Case\d+\.app) (\S+)")
def checks(ls): return [m.groups() for l in ls for m in [pat.search(l)] if m]
guest = checks(lines[b + 1:e]); host = checks(open(sys.argv[2]).read().splitlines())
if len(guest) != 10 or len(host) != 10:
    print("D1-gate2: FAIL check count host=%d guest=%d (want 10)" % (len(host), len(guest)))
    sys.exit(1)
if guest != host:
    for i, (h, g) in enumerate(zip(host, guest)):
        if h != g:
            print("D1-gate2: FAIL case %d host=%r guest=%r" % (i, h, g)); break
    sys.exit(1)
print("D1-gate2: PASS (10/10 selections identical host vs guest)")
PY
