#!/bin/bash
# SPDX-License-Identifier: MPL-2.0
set -eu
ROOT=$(CDPATH= cd -- "$(dirname -- "$0")/../.." && pwd -P)
RT=$(git -C "$ROOT" rev-parse --path-format=absolute --git-common-dir 2>/dev/null | xargs dirname | xargs dirname)
[ -n "$RT" ] && [ -d "$RT/coord" ] || RT=$(sh "$ROOT/tools/find-rt.sh" "$ROOT")
[ -d "$RT/build/Developer" ] || { echo "B42-build: FAIL no $RT/build/Developer (RT=$RT)"; exit 1; }
REALBASE=$RT/build
SYSROOT=${SYSROOT:-$REALBASE/sysroot-B42}
SDK=$REALBASE/Developer/Platforms/ravynOS.platform/Developer/SDKs/ravynOS-arm64.sdk
TC=$REALBASE/Developer/Platforms/ravynOS.platform/Developer/Toolchains/Default.xctoolchain
LOCK=$RT/coord/buildlock
OUT=$ROOT/out/B42
GOLDEN=$ROOT/tools/tests/B42-probe.host.txt
UPDATE=${B42_UPDATE_GOLDEN:-0}
mkdir -p "$OUT"
INC="-I$ROOT/tools/tests -I$ROOT/BSD/usr.sbin/configd/dnsinfo -I$ROOT/Libraries/Libsystem/libresolv"

clang -O1 -g -Wall -Wextra -Wno-unused-parameter -mmacosx-version-min=11.0 \
    $INC "$ROOT/tools/tests/B42-probe.c" -o "$OUT/B42-probe-host" -lresolv
timeout 120 "$OUT/B42-probe-host" > "$OUT/host1.txt" 2> "$OUT/host1.err" || {
    echo "B42-build: FAIL probe rc=$? on host"; cat "$OUT/host1.err"; exit 1; }
timeout 120 "$OUT/B42-probe-host" > "$OUT/host2.txt" 2> "$OUT/host2.err" || exit 1
if ! diff -u "$OUT/host1.txt" "$OUT/host2.txt" > "$OUT/host.diff"; then
    echo "B42-build: FAIL host output not deterministic"; cat "$OUT/host.diff"; exit 1
fi
if [ "$UPDATE" = 1 ] || [ ! -f "$GOLDEN" ]; then
    cp "$OUT/host1.txt" "$GOLDEN"
fi
if ! diff -u "$GOLDEN" "$OUT/host1.txt" > "$OUT/golden.diff"; then
    echo "B42-build: FAIL host output differs from committed golden"
    cat "$OUT/golden.diff"; exit 1
fi

"$TC/usr/bin/clang" --target=aarch64-apple-darwin --sysroot="$SDK" \
    -O1 -g -Wall -Wextra -Wno-unused-parameter -mmacos-version-min=10.15 \
    $INC -I"$SDK/usr/include" -I"$SDK/usr/include/arpa" \
    "$ROOT/tools/tests/B42-probe.c" -o "$OUT/B42-probe" \
    -L"$SDK/usr/lib" -L"$SDK/usr/lib/system" -lresolv -lsystem_configuration \
    > "$OUT/guest-build.log" 2>&1 || {
        echo "B42-build: FAIL guest compile"; tail -30 "$OUT/guest-build.log"; exit 1; }

deadline=$(( $(date +%s) + 900 ))
until mkdir "$LOCK" 2>/dev/null; do
    [ "$(date +%s)" -lt "$deadline" ] || {
        echo "B42-build: FAIL buildlock busy >900s (owner: $(cat "$LOCK/owner" 2>/dev/null))" >&2
        exit 1; }
    sleep 5
done
trap 'rm -rf "$LOCK"' EXIT INT TERM
printf 'B42 %s probe staging\n' "$$" > "$LOCK/owner"

if [ ! -d "$SYSROOT" ]; then
    cp -cR "$REALBASE/sysroot-arm64-good" "$SYSROOT"
fi
mkdir -p "$SYSROOT/usr/local/bin" "$SYSROOT/usr/local/share/B42"
cp -f "$OUT/B42-probe" "$SYSROOT/usr/local/bin/B42-probe"
cp -f "$ROOT/tools/tests/B42-gate.sh" "$SYSROOT/usr/local/bin/B42-gate"
cp -f "$GOLDEN" "$SYSROOT/usr/local/share/B42/B42-probe.host.txt"
chmod +x "$SYSROOT/usr/local/bin/B42-probe" "$SYSROOT/usr/local/bin/B42-gate"
rm -rf "$LOCK"
trap - EXIT INT TERM

echo "B42-build: PASS host golden $(grep -c . "$GOLDEN") lines"
for f in usr/local/bin/B42-probe usr/local/bin/B42-gate \
    usr/local/share/B42/B42-probe.host.txt; do
    echo "  $f $(shasum -a 256 "$SYSROOT/$f" | cut -d' ' -f1)"
done
