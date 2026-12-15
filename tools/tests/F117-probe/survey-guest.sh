#!/bin/sh
# SPDX-License-Identifier: MPL-2.0
# F117 survey build/install (temporary during survey phase).
set -eu
ROOT=$(CDPATH= cd -- "$(dirname -- "$0")/../../.." && pwd -P)
BUILD=$(CDPATH= cd -- "$ROOT/../../build" && pwd -P)
COORD=$(CDPATH= cd -- "$ROOT/../../coord" && pwd -P)
SYSROOT=${SYSROOT:-$BUILD/sysroot-F117}
OBJDIR=$BUILD/out/arm64-obj-F117
BASE_SDK=$BUILD/Developer/Platforms/ravynOS.platform/Developer/SDKs/ravynOS-arm64.sdk
LANE_SDK=$OBJDIR/sdk/ravynOS-arm64.sdk
TC=$BUILD/Developer/Platforms/ravynOS.platform/Developer/Toolchains/Default.xctoolchain
OUT=$ROOT/out/F117
MIN=10.15
SRC=$ROOT/tools/tests/F117-probe

mkdir -p "$OUT/host/bin" "$OUT/guest-bin" "$OBJDIR/tools" "$OBJDIR/sdk" "$SYSROOT/usr/local/bin" "$SYSROOT/usr/local/share"

echo "F117-survey: host build + golden"
clang -O1 -I "$ROOT/tools/tests/F84-probe" -o "$OUT/host/bin/f117-survey" "$SRC/survey.m" \
    -framework ImageIO -framework CoreGraphics -framework CoreFoundation
"$OUT/host/bin/f117-survey" > "$OUT/survey-host1.txt" 2>&1
"$OUT/host/bin/f117-survey" > "$OUT/survey-host2.txt" 2>&1
diff -q "$OUT/survey-host1.txt" "$OUT/survey-host2.txt"
grep '^F117S ' "$OUT/survey-host1.txt" > "$OUT/survey-golden.txt"
echo "golden checks: $(wc -l < "$OUT/survey-golden.txt")"

[ -x "$TC/usr/bin/clang" ] || { echo "F117-survey: SKIP toolchain missing" >&2; exit 2; }
[ -d "$LANE_SDK" ] || cp -cR "$BASE_SDK" "$LANE_SDK"

lock_acquire() {
    _deadline=$(( $(date +%s) + 1800 ))
    until mkdir "$COORD/buildlock" 2>/dev/null; do
        [ "$(date +%s)" -ge "$_deadline" ] && { echo "F117-survey: buildlock busy" >&2; return 1; }
        sleep 5
    done
    printf 'F117 %s survey build\n' "$$" > "$COORD/buildlock/owner"
}
lock_release() { rm -rf "$COORD/buildlock"; }
trap 'lock_release 2>/dev/null || true' EXIT INT TERM

echo "F117-survey: guest build"
lock_acquire
"$TC/usr/bin/clang" --target=aarch64-apple-darwin -O1 -x objective-c -mmacos-version-min=$MIN --sysroot="$LANE_SDK" \
    -I"$ROOT/Frameworks" -I"$LANE_SDK/usr/include" -I"$ROOT/tools/tests/F84-probe" \
    -F"$SYSROOT/System/Library/Frameworks" \
    -o "$SYSROOT/usr/local/bin/f117-survey" "$SRC/survey.m" \
    -framework ImageIO -framework CoreGraphics -framework CoreFoundation -lobjc -lSystem
chmod 755 "$SYSROOT/usr/local/bin/f117-survey"
cp "$OUT/survey-golden.txt" "$SYSROOT/usr/local/share/f117-survey-golden.txt"
chmod 644 "$SYSROOT/usr/local/share/f117-survey-golden.txt"
cat > "$SYSROOT/usr/local/bin/F117-survey-gate" <<'GATE'
#!/bin/sh
probe=${PROBE:-/usr/local/bin/f117-survey}
gold=${GOLD:-/usr/local/share/f117-survey-golden.txt}
act=/tmp/f117-survey-act.$$
trap 'rm -f "$act"' EXIT INT TERM
[ -x "$probe" ] && [ -f "$gold" ] || { echo "F117S-GATE FAIL missing probe or golden"; exit 1; }
"$probe" 2>/dev/null | grep '^F117S ' > "$act" || true
if diff -u "$gold" "$act" > /tmp/f117-survey-diff.$$; then
    echo "F117S-GATE PASS checks=$(wc -l < "$gold")"
else
    head -120 /tmp/f117-survey-diff.$$
    echo "F117S-GATE FAIL"
fi
rm -f /tmp/f117-survey-diff.$$
GATE
chmod 755 "$SYSROOT/usr/local/bin/F117-survey-gate"
cp "$SYSROOT/usr/local/bin/f117-survey" "$OUT/guest-bin/"
lock_release
trap - EXIT INT TERM
echo "F117-survey: artifacts"
shasum -a 256 "$SYSROOT/usr/local/bin/f117-survey" "$SYSROOT/usr/local/share/f117-survey-golden.txt" "$SYSROOT/usr/local/bin/F117-survey-gate"
echo "F117-survey: PASS"
