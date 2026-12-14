#!/bin/sh
# SPDX-License-Identifier: MPL-2.0
set -eu
ROOT=$(CDPATH= cd -- "$(dirname -- "$0")/../../.." && pwd -P)
BUILD=${BUILD:-$(CDPATH= cd -- "$ROOT/../../build" && pwd -P)}
COORD=$(CDPATH= cd -- "$ROOT/../../coord" && pwd -P)
SYSROOT=${SYSROOT:-$BUILD/sysroot-F54}
TOOLS=$BUILD/Developer/Platforms/ravynOS.platform/Developer/Toolchains/Default.xctoolchain/usr/bin
SDK=${SDK:-$BUILD/Developer/Platforms/ravynOS.platform/Developer/SDKs/ravynOS-arm64.sdk}
MIN=10.15
SRC=$ROOT/tools/tests/F54-probe
OUT=$ROOT/out/F54
LOCK_TIMEOUT_S=${LOCK_TIMEOUT_S:-1800}

mkdir -p "$OUT/host/bin" "$OUT/guest-bin" "$SRC/golden"

echo "F54-probes: host build"
clang -O2 -o "$OUT/host/bin/f54-pngprobe" "$SRC/F54-pngprobe.m" -framework ImageIO -framework CoreGraphics -framework CoreFoundation

echo "F54-probes: host golden x2"
"$OUT/host/bin/f54-pngprobe" > "$OUT/host-run1.txt"
"$OUT/host/bin/f54-pngprobe" > "$OUT/host-run2.txt"
diff -q "$OUT/host-run1.txt" "$OUT/host-run2.txt"
python3 - "$OUT/host-run1.txt" "$SRC/golden/f54-pngprobe.host.txt" <<'PYEOF'
import sys
lines = open(sys.argv[1]).read().splitlines()
out = [l for l in lines if l.startswith("F54 ") and not l.startswith("F54 matches=")]
open(sys.argv[2], "w").write("\n".join(out) + "\n")
print("golden checks:", len(out))
PYEOF

[ -d "$SDK" ] || { echo "F54-probes: SKIP no SDK at $SDK" >&2; exit 2; }
[ -d "$SYSROOT" ] || { echo "F54-probes: SKIP no SYSROOT at $SYSROOT" >&2; exit 2; }

lock_acquire() {
    _deadline=$(( $(date +%s) + LOCK_TIMEOUT_S ))
    until mkdir "$COORD/buildlock" 2>/dev/null; do
        if [ "$(date +%s)" -ge "$_deadline" ]; then
            echo "F54-probes: buildlock busy >${LOCK_TIMEOUT_S}s" >&2
            return 1
        fi
        sleep 5
    done
    printf 'F54 %s probes build\n' "$$" > "$COORD/buildlock/owner"
}
lock_release() { rm -rf "$COORD/buildlock"; }
trap 'lock_release 2>/dev/null || true' EXIT INT TERM

echo "F54-probes: guest build into $SYSROOT/usr/local/bin"
lock_acquire
mkdir -p "$SYSROOT/usr/local/bin" "$SYSROOT/usr/local/share"
"$TOOLS/clang" -arch arm64 -O2 -x objective-c -mmacos-version-min=$MIN --sysroot=$SDK \
    -I"$ROOT/Frameworks" -I"$SDK/usr/include" -I"$ROOT/Libraries/zlib" \
    -F"$SYSROOT/System/Library/Frameworks" \
    -o "$SYSROOT/usr/local/bin/f54-pngprobe" "$SRC/F54-pngprobe.m" \
    -framework ImageIO -framework CoreGraphics -framework CoreFoundation -lobjc -lSystem
chmod 755 "$SYSROOT/usr/local/bin/f54-pngprobe"
cp "$SRC/golden/f54-pngprobe.host.txt" "$SYSROOT/usr/local/share/f54-pngprobe-golden.txt"
chmod 644 "$SYSROOT/usr/local/share/f54-pngprobe-golden.txt"
cp "$SYSROOT/usr/local/bin/f54-pngprobe" "$OUT/guest-bin/"
cp "$SRC/F54-gate" "$SYSROOT/usr/local/bin/F54-gate"
chmod 755 "$SYSROOT/usr/local/bin/F54-gate"
lock_release
trap - EXIT INT TERM
echo "F54-probes: artifacts"
shasum -a 256 "$SYSROOT/usr/local/bin/f54-pngprobe" "$SYSROOT/usr/local/share/f54-pngprobe-golden.txt" "$SYSROOT/usr/local/bin/F54-gate"
echo "F54-probes: PASS"
