#!/bin/sh
# D1 step 3 gate: the instantiated object graph from unmodified host nibs must
# agree between the Apple host and the guest, per check.  Three host fixtures:
# a MainMenu.nib and two window nibs.  Usage: sh tools/tests/D1-gate3.sh [out]
# Determinism (defect 6): NSNib's top-level-object order is not stable on the
# host -- measured 2026-12-10 over 20 host runs, every fixture's raw order
# flipped between runs (Win2 roughly half the time), consistent with keyed-
# archive/hash iteration rather than a loader ordering rule.  There is no
# stable raw order to compare against, so both the probe (D1-nibgraph.m) and
# the compare below sort each top-level object's record as a whole block;
# order inside a record (e.g. menu items) is preserved.  Sorted host output
# was byte-identical over 10/10 runs and matches D1-nibgraph.host.txt.
set -u
ROOT=$(CDPATH= cd -- "$(dirname -- "$0")/../.." && pwd)
COORD=$(sh "$ROOT/tools/find-rt.sh" "$ROOT")/coord
OUT=${1:-out/D1-gate3}
WORK=${OUT}.work
HOST=$WORK/host
BUILD=$ROOT/../build
TOOLS=$BUILD/Developer/Platforms/ravynOS.platform/Developer/Toolchains/Default.xctoolchain/usr/bin
SDK=$BUILD/Developer/Platforms/ravynOS.platform/Developer/SDKs/ravynOS.sdk
SYSROOT=$BUILD/sysroot
SERIAL=${OUT}.serial.txt
cd "$ROOT" || exit 2
mkdir -p "$HOST" "$SYSROOT/usr/local/bin/D1graph"

# 1. Three unmodified host nibs, each as a minimal bundle named Case.nib.
W=$WORK/bundles
rm -rf "$W" "$SYSROOT/usr/local/bin/D1graph"
mkdir -p "$W" "$SYSROOT/usr/local/bin/D1graph"
mk() { mkdir -p "$W/$1.app/Contents/Resources"; cp -f "$2" "$W/$1.app/Contents/Resources/Case.nib"; }
mk Main "/System/Library/Frameworks/CryptoTokenKit.framework/ctkbind.app/Contents/Resources/Base.lproj/MainMenu.nib"
mk Win1 "/System/Applications/Utilities/AirPort Utility.app/Contents/Resources/en.lproj/AirPortAssistantController.nib"
mk Win2 "/System/Applications/Mail.app/Contents/Resources/Base.lproj/PreferencesWindow.storyboardc/2Df-fm-yda-view-SDm-8t-ju7.nib"
cp -R "$W"/Main.app "$W"/Win1.app "$W"/Win2.app "$SYSROOT/usr/local/bin/D1graph/"

# 2. Host probe.
clang -O0 -fobjc-exceptions -o "$HOST/D1-nibgraph" tools/tests/D1-nibgraph.m \
    -framework AppKit -framework Foundation > "$HOST/build.log" 2>&1 || {
    echo "D1-gate3: FAIL host probe build"; exit 2; }
"$HOST/D1-nibgraph" "$W"/Main.app "$W"/Win1.app "$W"/Win2.app \
    > "$HOST/host.txt" 2>"$HOST/host.err"
cp -f "$HOST/host.txt" tools/tests/D1-nibgraph.host.txt

# 3. Guest rebuild + probe.
sh tools/tests/D1-build-appkit.sh > "$HOST/appkit.log" 2>&1 || {
    echo "D1-gate3: FAIL AppKit build"; tail -25 "$HOST/appkit.log"; exit 2; }
"$TOOLS/clang" -O0 -fobjc-exceptions -mmacos-version-min=10.15 --sysroot="$SDK" \
    -I"$ROOT/Frameworks/AppKit/nib.subproj" -I"$ROOT/Frameworks" \
    -F"$SYSROOT/System/Library/Frameworks" \
    -o "$SYSROOT/usr/local/bin/D1nibgraph" tools/tests/D1-nibgraph.m \
    -framework Foundation -framework AppKit -lobjc >> "$HOST/build.log" 2>&1 || {
    echo "D1-gate3: FAIL guest probe build"; tail -20 "$HOST/build.log"; exit 2; }
# 4. Boot.
echo "D1-gate3 staged probe: $(ls -l "$SYSROOT/usr/local/bin/D1nibgraph" 2>&1)"
echo "D1-gate3 staged nibs: $(find "$SYSROOT/usr/local/bin/D1graph" -name '*.nib' | wc -l | tr -d ' ')"
cat > "$SERIAL" <<'EOF'
stty -echo 2>/dev/null || true
sleep 3
mount -uw /
/sbin/mount_hfs -o update /dev/disk1s1 / 2>/dev/null || true
/bin/launchctl load /System/Library/LaunchDaemons/org.ravyn.d16ws.plist 2>/dev/null || true
/bin/sleep 15
echo D1G$((6*7))B0
/usr/local/bin/D1nibgraph /usr/local/bin/D1graph/Main.app /usr/local/bin/D1graph/Win1.app /usr/local/bin/D1graph/Win2.app; echo D1G$((6*7))E0:$?
sleep 2
echo D1G$((6*7))DONE
EOF
SLOT=
cleanup() {
    [ -n "$SLOT" ] && { rm -f "$COORD/$SLOT/owner"; rmdir "$COORD/$SLOT" 2>/dev/null; SLOT=; }
    rm -rf "$OUT/root.img" "$OUT/vars.fd" "$OUT/fat" "$OUT/root" "$OUT"/*.qcow2 2>/dev/null
    rm -rf "$SYSROOT/usr/local/bin/D1graph" "$SYSROOT/usr/local/bin/D1nibgraph"
    return 0
}
trap cleanup EXIT HUP INT TERM
while [ -z "$SLOT" ]; do
    for n in 1 2; do
        if mkdir "$COORD/bootslot.$n" 2>/dev/null; then SLOT="bootslot.$n"; break; fi
    done
    [ -n "$SLOT" ] || sleep 20
done
printf 'D1 %s %s nibgraph\n' "$$" "$(date +%s)" > "$COORD/$SLOT/owner"
df -g "$ROOT/.." | awk 'NR==2{print "D1-gate3 free GB:", $4}'
sh tools/xnu-boot.sh --boot-args -s --fast \
    --test-job "$ROOT/tools/tests/org.ravyn.d16ws.plist" \
    --serial-input "$SERIAL" --stop-on 'D1G42DONE' --secs 900 \
    --out "$OUT" > "${OUT}.run.log" 2>&1 || true
[ -f "$OUT/serial.log" ] || { echo "D1-gate3: FAIL no serial log"; exit 1; }
cleanup
trap - EXIT HUP INT TERM

# 5. Compare per check line.
python3 - "$OUT/serial.log" "$HOST/host.txt" <<'PY'
import re, sys
s = open(sys.argv[1], encoding="utf-8", errors="replace").read()
s = re.sub(r"\x1b\[[0-9;?]*[A-Za-z]", "", s).replace("\r", "")
lines = [l.strip() for l in s.splitlines()]
b = next((i for i, l in enumerate(lines) if l == "D1GRAPH-BEGIN"), None)
e = next((i for i, l in enumerate(lines) if l == "D1GRAPH-END" and b is not None and i > b), None)
if b is None or e is None:
    print("D1-gate3: FAIL markers missing (beg=%s end=%s)" % (b, e)); sys.exit(1)
logline = re.compile(r"\d{4}-\d\d-\d\d \d\d:\d\d:\d\d\.\d+ \S+\[\d+:")
def checks(ls):
    ls = [l for l in ls
          if re.match(r"^(INSTANTIATE=|EXCEPTION |OBJ |VIEW |MENU |ITEM |=== |NIL-NIB$)", l)
          and not logline.match(l)]
    # NSNib top-level-object order is not stable on the host (see header).
    # Within each fixture, keep the header, sort whole top-level object
    # records (same rule as D1-nibgraph.m), preserve order inside a record.
    out, block, record, headers = [], [], None, []
    def flush_record():
        nonlocal record
        if record is not None:
            block.append(record); record = None
    def flush_block():
        nonlocal block, headers
        flush_record()
        out.extend(headers)
        out.extend(l for r in sorted(block, key=lambda r: tuple(r)) for l in r)
        block, headers = [], []
    for l in ls:
        if l.startswith("=== "):
            flush_block(); headers.append(l)
        elif l.startswith("INSTANTIATE=") or l == "NIL-NIB":
            headers.append(l)
        elif re.match(r"^(OBJ|MENU) 0 ", l):
            flush_record(); record = [l]
        elif record is not None:
            record.append(l)
        else:
            headers.append(l)
    flush_block()
    return out
guest = checks(lines[b + 1:e]); host = checks(open(sys.argv[2]).read().splitlines())
if not guest or guest != host:
    for i, (h, g) in enumerate(zip(host, guest)):
        if h != g:
            print("D1-gate3: FAIL line %d host=%r guest=%r" % (i, h, g)); break
    else:
        print("D1-gate3: FAIL length host=%d guest=%d (guest first=%r)" %
              (len(host), len(guest), guest[:3]))
    sys.exit(1)
print("D1-gate3: PASS (%d graph checks identical host vs guest)" % len(host))
PY
