#!/bin/sh
# SPDX-License-Identifier: MPL-2.0
set -eu
ROOT=$(CDPATH= cd -- "$(dirname -- "$0")/../../.." && pwd -P)
BUILD=${BUILD:-$(CDPATH= cd -- "$ROOT/../../build" && pwd -P)}
COORD=$(CDPATH= cd -- "$ROOT/../../coord" && pwd -P)
SYSROOT=${SYSROOT:-$BUILD/sysroot-F29}
TOOLS=$BUILD/Developer/Platforms/ravynOS.platform/Developer/Toolchains/Default.xctoolchain/usr/bin
SDK=${SDK:-$BUILD/Developer/Platforms/ravynOS.platform/Developer/SDKs/ravynOS-arm64.sdk}
MIN=10.15
SRC=$ROOT/tools/tests/F29-probe
OUT=$ROOT/out/F29
LOCK_TIMEOUT_S=${LOCK_TIMEOUT_S:-1800}

mkdir -p "$OUT/host/bin" "$OUT/guest-bin" "$SRC/golden"

echo "F29-probes: host build"
clang -O2 -o "$OUT/host/bin/f29-probe" "$SRC/F29-probe.m" -framework ImageIO -framework CoreGraphics -framework CoreFoundation -lz

echo "F29-probes: host golden x2"
"$OUT/host/bin/f29-probe" all > "$OUT/host-run1.txt"
"$OUT/host/bin/f29-probe" all > "$OUT/host-run2.txt"
diff -q "$OUT/host-run1.txt" "$OUT/host-run2.txt"
python3 - "$OUT/host-run1.txt" "$SRC/golden/f29-probe.host.txt" <<'PYEOF'
import sys
lines = open(sys.argv[1]).read().splitlines()
out = [l for l in lines if l.startswith("F29 ") and not l.startswith("F29 BEGIN") and not l.startswith("F29 matches=")]
open(sys.argv[2], "w").write("\n".join(out) + "\n")
print("golden checks:", len(out))
PYEOF

[ -d "$SDK" ] || { echo "F29-probes: SKIP no SDK at $SDK" >&2; exit 2; }
[ -d "$SYSROOT" ] || { echo "F29-probes: SKIP no SYSROOT at $SYSROOT" >&2; exit 2; }

lock_acquire() {
    _deadline=$(( $(date +%s) + LOCK_TIMEOUT_S ))
    until mkdir "$COORD/buildlock" 2>/dev/null; do
        if [ "$(date +%s)" -ge "$_deadline" ]; then
            echo "F29-probes: buildlock busy >${LOCK_TIMEOUT_S}s" >&2
            return 1
        fi
        sleep 5
    done
    printf 'F29 %s probes build\n' "$$" > "$COORD/buildlock/owner"
}
lock_release() { rm -rf "$COORD/buildlock"; }
trap 'lock_release 2>/dev/null || true' EXIT INT TERM

echo "F29-probes: guest build into $SYSROOT/usr/local/bin"
lock_acquire
mkdir -p "$SYSROOT/usr/local/bin" "$SYSROOT/usr/local/share"
"$TOOLS/clang" -arch arm64 -O2 -x objective-c -mmacos-version-min=$MIN --sysroot=$SDK \
    -I"$ROOT/Frameworks" -I"$SDK/usr/include" -I"$ROOT/Libraries/zlib" \
    -F"$SYSROOT/System/Library/Frameworks" \
    -o "$SYSROOT/usr/local/bin/f29-probe" "$SRC/F29-probe.m" \
    -framework ImageIO -framework CoreGraphics -framework CoreFoundation -lobjc -lSystem -lz
chmod 755 "$SYSROOT/usr/local/bin/f29-probe"
cp "$SRC/golden/f29-probe.host.txt" "$SYSROOT/usr/local/share/f29-probe-golden.txt"
chmod 644 "$SYSROOT/usr/local/share/f29-probe-golden.txt"
cp "$SYSROOT/usr/local/bin/f29-probe" "$OUT/guest-bin/"
lock_release
trap - EXIT INT TERM
echo "F29-probes: artifacts"
shasum -a 256 "$SYSROOT/usr/local/bin/f29-probe" "$SYSROOT/usr/local/share/f29-probe-golden.txt"
echo "F29-probes: PASS"
