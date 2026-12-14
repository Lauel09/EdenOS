#!/bin/sh
# SPDX-License-Identifier: MPL-2.0
set -u

ROOT=$(CDPATH= cd -- "$(dirname -- "$0")/../.." && pwd)
BUILD=${F51_BUILD_DIR:-$ROOT/../build}
TCREL=Developer/Platforms/ravynOS.platform/Developer/Toolchains/Default.xctoolchain
if [ ! -x "$BUILD/$TCREL/usr/bin/clang" ] && [ -x "$ROOT/../../build/$TCREL/usr/bin/clang" ]; then
    BUILD=$ROOT/../../build
fi
OUT=${F51_OUT:-$ROOT/out/F51}
SYSROOT=${SYSROOT:-$BUILD/sysroot-F51}
RSDK=${RAVYN_SDKROOT:-$BUILD/Developer/Platforms/ravynOS.platform/Developer/SDKs/ravynOS-arm64.sdk}
TC=${F51_TOOLCHAIN:-$BUILD/Developer/Platforms/ravynOS.platform/Developer/Toolchains/Default.xctoolchain}
HOST_SDK=${F51_HOST_SDK:-$(xcrun --show-sdk-path)}
HOST_CC=${HOST_CC:-xcrun clang}
ASFW=System/Library/Frameworks/ApplicationServices.framework/Versions/A/Frameworks

mkdir -p "$OUT"
fails=0
fail() { echo "F51-GATE FAIL $*"; fails=$((fails + 1)); }
check() { echo "F51-GATE CHECK $*"; }

host_probe() {
    $HOST_CC -isysroot "$HOST_SDK" -mmacosx-version-min=11.0 \
        -framework Cocoa -framework ApplicationServices \
        "$ROOT/tools/tests/F51-probe.m" -o "$OUT/F51-probe-host" || return 1
    "$OUT/F51-probe-host" > "$OUT/host.1.txt"
    "$OUT/F51-probe-host" > "$OUT/host.2.txt"
    diff -u "$OUT/host.1.txt" "$OUT/host.2.txt" || return 1
    diff -u "$ROOT/tools/tests/F51-probe.host.txt" "$OUT/host.1.txt" || return 1
    grep -q '^F51-PROBE PASS' "$OUT/host.1.txt" || return 1
}

host_reexports() {
    dyld_info -dependents "$1" 2>/dev/null | awk '$1=="re-export"{print $2}' | sort
}

ours_reexports() {
    otool -l "$1" 2>/dev/null | awk '/LC_REEXPORT_DYLIB/{f=1;next} f&&/name /{print $2;f=0}' | sort
}

reexports_match() {
    _name=$1; _host=$2; _ours=$3
    if [ ! -e "$_ours" ]; then
        fail "$_name staged binary missing: $_ours"
        return
    fi
    host_reexports "$_host" > "$OUT/$_name.host.re"
    ours_reexports "$_ours" > "$OUT/$_name.ours.re"
    if diff -u "$OUT/$_name.host.re" "$OUT/$_name.ours.re" > "$OUT/$_name.re.diff"; then
        check "reexports $_name $(wc -l < "$OUT/$_name.host.re" | tr -d ' ') match"
    else
        fail "$_name reexports differ from Apple's binary (see $OUT/$_name.re.diff)"
    fi
}

targets_exist() {
    _name=$1; _bin=$2
    for _p in $(ours_reexports "$_bin"); do
        if [ ! -e "$SYSROOT$_p" ]; then
            fail "$_name reexports $_p but it is not staged in $SYSROOT"
        fi
    done
}

nested_links() {
    for _n in CoreGraphics CoreText ImageIO ColorSync; do
        if [ ! -e "$SYSROOT/$ASFW/$_n.framework" ]; then
            fail "$ASFW/$_n.framework missing (Apple has it as a relative symlink)"
        fi
    done
}

ours_probe() {
    "$TC/usr/bin/clang" -target arm64-apple-darwin -isysroot "$RSDK" \
        -mmacosx-version-min=10.15 -DF51_RUNTIME_LOOKUP \
        -F "$RSDK/System/Library/Frameworks/CoreServices.framework/Versions/A/Frameworks" \
        -F "$SYSROOT/System/Library/Frameworks/CoreServices.framework/Versions/A/Frameworks" \
        -F "$SYSROOT/System/Library/Frameworks" -F "$RSDK/System/Library/Frameworks" \
        -framework Cocoa -framework ApplicationServices \
        "$ROOT/tools/tests/F51-probe.m" -o "$OUT/F51-probe-arm64" \
        > "$OUT/ours-link.log" 2>&1
}

if host_probe; then
    check "host probe (Cocoa+ApplicationServices only) matches golden, two runs identical"
else
    fail "host probe does not match tools/tests/F51-probe.host.txt (see $OUT/host.1.txt)"
fi

reexports_match Cocoa /System/Library/Frameworks/Cocoa.framework/Versions/A/Cocoa \
    "$SYSROOT/System/Library/Frameworks/Cocoa.framework/Versions/A/Cocoa"
reexports_match ApplicationServices \
    /System/Library/Frameworks/ApplicationServices.framework/Versions/A/ApplicationServices \
    "$SYSROOT/System/Library/Frameworks/ApplicationServices.framework/Versions/A/ApplicationServices"
for _n in ATS ATSUI ColorSyncLegacy HIServices PrintCore QD SpeechSynthesis; do
    reexports_match "AS-$_n" "/System/Library/Frameworks/ApplicationServices.framework/Versions/A/Frameworks/$_n.framework/Versions/A/$_n" \
        "$SYSROOT/$ASFW/$_n.framework/Versions/A/$_n"
done

targets_exist Cocoa "$SYSROOT/System/Library/Frameworks/Cocoa.framework/Versions/A/Cocoa"
targets_exist ApplicationServices "$SYSROOT/System/Library/Frameworks/ApplicationServices.framework/Versions/A/ApplicationServices"
nested_links

if ours_probe; then
    check "ours probe links against only Cocoa+ApplicationServices (arm64)"
else
    fail "ours probe does not link: $(grep -m1 -E 'error|undefined|not found' "$OUT/ours-link.log" | cut -c1-200)"
fi

if [ "$fails" -eq 0 ]; then
    echo "F51-GATE PASS"
    exit 0
fi
echo "F51-GATE FAIL checks=$fails"
exit 1
