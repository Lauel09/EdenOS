#!/bin/sh
# D1 step 1 gate: the guest NIBArchive decoder's dump must equal the host's,
# per file, per line, for ten unmodified host-compiled nibs.  Clean-room
# implementation from Docs/specs/nib-archive.md.
# Usage: sh tools/tests/D1-gate1.sh [out/D1-gate1]
set -u
ROOT=$(CDPATH= cd -- "$(dirname -- "$0")/../.." && pwd)
COORD=$(sh "$ROOT/tools/find-rt.sh" "$ROOT")/coord
OUT=${1:-out/D1-gate1}
# xnu-boot.sh does `rm -rf $OUT`; keep scripts/fixtures/host output outside it.
WORK=${OUT}.work
HOST=$WORK/host
BUILD=$ROOT/../build
TOOLS=$BUILD/Developer/Platforms/ravynOS.platform/Developer/Toolchains/Default.xctoolchain/usr/bin
SDK=$BUILD/Developer/Platforms/ravynOS.platform/Developer/SDKs/ravynOS.sdk
SYSROOT=$BUILD/sysroot
FIX=$WORK/fixtures
SERIAL=${OUT}.serial.txt
cd "$ROOT" || exit 2
mkdir -p "$FIX" "$HOST" "$SYSROOT/usr/local/bin/D1nibs"

# 1. Ten unmodified host .nib files (Apple-compiled, NIBArchive container).
cat > "$WORK/nibs.list" <<'EOF'
/System/Library/CoreServices/Finder.app/Contents/Resources/BrowserWindow.nib
/System/Library/CoreServices/Finder.app/Contents/Resources/ProgressWindow.nib
/System/Library/CoreServices/Finder.app/Contents/Resources/CloudStatusViewController.nib
/System/Applications/Books.app/Contents/Resources/BKLibraryBookCoverViewController.nib
/System/Applications/Books.app/Contents/Resources/BKUploadStatusCell.nib
/System/Applications/Books.app/Contents/Resources/GoalPickerViewController.nib
/System/Library/Image Capture/Automatic Tasks/MakePDF.app/Contents/Resources/Base.lproj/MainMenu.nib
/System/Library/CoreServices/Dock.app/Contents/XPCServices/DockHelper.xpc/Contents/Resources/MainMenu.nib
/System/Applications/Contacts.app/Contents/Resources/ABTemplateUIXPreferencesModule.nib
/System/Applications/FindMy.app/Contents/Resources/PasscodePin4template.nib
EOF
i=0
while IFS= read -r p; do
    [ -f "$p" ] || { echo "D1-gate1: FAIL missing fixture $p"; exit 2; }
    i=$((i+1)); n=$(printf 'n%02d' "$i")
    cp -f "$p" "$FIX/$n.nib"
    cp -f "$p" "$SYSROOT/usr/local/bin/D1nibs/$n.nib"
done < "$WORK/nibs.list"

# 2. Host probe (the reference decoder dump).
clang -O0 -I"$ROOT/Frameworks/AppKit/nib.subproj" \
    -o "$HOST/D1-nibdump" tools/tests/D1-nibdump.c \
    > "$HOST/build.log" 2>&1 || { echo "D1-gate1: FAIL host probe build"; exit 2; }
"$HOST/D1-nibdump" "$FIX"/n*.nib > "$HOST/dump.txt" 2>"$HOST/probe.err" || {
    echo "D1-gate1: FAIL host probe run"; exit 2; }
"$HOST/D1-nibdump" --digest "$FIX"/n*.nib > "$HOST/digest.txt" || {
    echo "D1-gate1: FAIL host digest run"; exit 2; }
cp -f "$HOST/digest.txt" tools/tests/D1-nibdump.host-digest.txt

# 3. Guest decoder + probe.
sh tools/tests/D1-build-appkit.sh > "$HOST/appkit.log" 2>&1 || {
    echo "D1-gate1: FAIL AppKit build (see $HOST/appkit.log)"; tail -20 "$HOST/appkit.log"; exit 2; }
"$TOOLS/clang" -O0 -fobjc-exceptions -mmacos-version-min=10.15 --sysroot="$SDK" \
    -I"$ROOT/Frameworks/AppKit/nib.subproj" -I"$ROOT/Frameworks" \
    -F"$SYSROOT/System/Library/Frameworks" \
    -o "$SYSROOT/usr/local/bin/D1nibdump" tools/tests/D1-nibdump.m \
    -framework Foundation -framework AppKit -lobjc \
    >> "$HOST/build.log" 2>&1 || { echo "D1-gate1: FAIL guest probe build"; tail -20 "$HOST/build.log"; exit 2; }

# 4. Boot with a shared slot.  The run script is staged (not typed over the
#    serial line) so a long echoed command cannot corrupt probe output.
{
  echo '#!/bin/sh'
  echo 'exec /usr/local/bin/D1nibdump --digest /usr/local/bin/D1nibs/n01.nib /usr/local/bin/D1nibs/n02.nib /usr/local/bin/D1nibs/n03.nib /usr/local/bin/D1nibs/n04.nib /usr/local/bin/D1nibs/n05.nib /usr/local/bin/D1nibs/n06.nib /usr/local/bin/D1nibs/n07.nib /usr/local/bin/D1nibs/n08.nib /usr/local/bin/D1nibs/n09.nib /usr/local/bin/D1nibs/n10.nib'
} > "$SYSROOT/usr/local/bin/D1nibdump-run.sh"
chmod +x "$SYSROOT/usr/local/bin/D1nibdump-run.sh"
cat > "$SERIAL" <<'EOF'
stty -echo 2>/dev/null || true
sleep 3
mount -uw /
sleep 1
echo D1G$((6*7))B0
/usr/local/bin/D1nibdump-run.sh; echo D1G$((6*7))E0:$?
sleep 2
echo D1G$((6*7))DONE
EOF
SLOT=
cleanup() {
    [ -n "$SLOT" ] && { rm -f "$COORD/$SLOT/owner"; rmdir "$COORD/$SLOT" 2>/dev/null; SLOT=; }
    rm -rf "$OUT/root.img" "$OUT/vars.fd" "$OUT/fat" "$OUT/root" "$OUT"/*.qcow2 2>/dev/null
    rm -rf "$SYSROOT/usr/local/bin/D1nibs" "$SYSROOT/usr/local/bin/D1nibdump" \
           "$SYSROOT/usr/local/bin/D1nibdump-run.sh"
    return 0
}
trap cleanup EXIT HUP INT TERM
while [ -z "$SLOT" ]; do
    for n in 1 2 3; do
        if mkdir "$COORD/bootslot.$n" 2>/dev/null; then SLOT="bootslot.$n"; break; fi
    done
    [ -n "$SLOT" ] || sleep 20
done
printf 'D1 %s %s nibdump\n' "$$" "$(date +%s)" > "$COORD/$SLOT/owner"
df -g "$ROOT/.." | awk 'NR==2{print "D1-gate1 free GB:", $4}'
sh tools/xnu-boot.sh --boot-args -s --fast --serial-input "$SERIAL" \
    --stop-on 'D1G42DONE' --secs 900 --out "$OUT" > "${OUT}.run.log" 2>&1 || true
[ -f "$OUT/serial.log" ] || { echo "D1-gate1: FAIL no serial log"; exit 1; }
cleanup
trap - EXIT HUP INT TERM

# 5. Per-line comparison of the two decoded trees.
python3 - "$OUT/serial.log" "$HOST/digest.txt" <<'PY'
import re, sys
s = open(sys.argv[1], encoding="utf-8", errors="replace").read()
s = re.sub(r"\x1b\[[0-9;?]*[A-Za-z]", "", s).replace("\r", "")
lines = [l.strip() for l in s.splitlines()]
b = next((i for i, l in enumerate(lines) if l == "D1NIB-BEGIN"), None)
e = next((i for i, l in enumerate(lines) if l == "D1NIB-END" and b is not None and i > b), None)
if b is None or e is None:
    print("D1-gate1: FAIL markers missing (beg=%s end=%s)" % (b, e)); sys.exit(1)
# Only D1NIB <name> <digest> <lines> lines are checks; console noise is ignored.
pat = re.compile(r"D1NIB (n\d\d\.nib) ([0-9a-f]{16}) (\d+)")
def checks(ls):
    return [m.groups() for l in ls for m in [pat.search(l)] if m]
guest = checks(lines[b + 1:e])
host = checks(open(sys.argv[2]).read().splitlines())
if len(guest) != 10 or len(host) != 10:
    print("D1-gate1: FAIL check count host=%d guest=%d (want 10)" % (len(host), len(guest)))
    sys.exit(1)
if guest != host:
    for i, (h, g) in enumerate(zip(host, guest)):
        if h != g:
            print("D1-gate1: FAIL nib %d host=%r guest=%r" % (i, h, g)); break
    sys.exit(1)
print("D1-gate1: PASS (10/10 nib digests identical host vs guest, e.g. %s %s)" % (host[0][0], host[0][1]))
PY
