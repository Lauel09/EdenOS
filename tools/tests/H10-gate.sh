#!/bin/sh
set -u
ROOT=$(CDPATH= cd -- "$(dirname -- "$0")/../.." && pwd -P)
PARENT=$ROOT
while [ "$PARENT" != / ] && [ ! -d "$PARENT/build" ]; do PARENT=$(dirname "$PARENT"); done
BUILD=$PARENT/build
SYSROOT=$BUILD/sysroot-H10
SDKS=$BUILD/Developer/Platforms/ravynOS.platform/Developer/SDKs
SDK=$SDKS/ravynOS-arm64-H10.sdk
TC=$BUILD/Developer/Platforms/ravynOS.platform/Developer/Toolchains/Default.xctoolchain
OUT=$ROOT/out/H10
mkdir -p "$OUT"
FAILS=0
pass() { printf 'PASS %s\n' "$1"; }
fail() { printf 'FAIL %s\n' "$1"; FAILS=$((FAILS + 1)); }
check() { if eval "$2"; then pass "$1"; else fail "$1"; fi; }

check "H10-build.sh syntax" "sh -n '$ROOT/tools/tests/H10-build.sh'"

clang -DH10_HOST -I "$ROOT/Libraries/Libsystem" -fno-omit-frame-pointer \
    -g -O0 -Wall -Wextra \
    "$ROOT/tools/tests/H10-crash-probe.c" \
    "$ROOT/Libraries/Libsystem/libsystem_c/gen/eden_crash.c" \
    -o "$OUT/H10-crash-probe-host" > "$OUT/h10-hostbuild.log" 2>&1
check "host probe builds" "[ -x '$OUT/H10-crash-probe-host' ]"

"$OUT/H10-crash-probe-host" all > "$OUT/h10-hostprobe.log" 2>&1
check "host once-per-site log" "grep -q '^H10-UNIMPL-ONCE PASS lines=1$' '$OUT/h10-hostprobe.log'"
check "host strict trap SIGABRT" "grep -q '^H10-UNIMPL-STRICT PASS sig=6 lines=1$' '$OUT/h10-hostprobe.log'"
check "host SIGSEGV backtrace format" "grep -q '^H10-CRASH PASS frames=[0-9][0-9]* reports=1$' '$OUT/h10-hostprobe.log'"
check "host probe all pass" "grep -q '^H10-ALL PASS$' '$OUT/h10-hostprobe.log'"
cp -f "$OUT/h10-hostprobe.log" "$ROOT/tools/tests/H10-crashprobe.host.txt"

if [ -d "$SDK" ] && [ -x "$TC/usr/bin/clang" ]; then
    "$TC/usr/bin/clang" --target=arm64-apple-darwin --sysroot="$SDK" \
        -mmacos-version-min=10.15 -O0 -fno-omit-frame-pointer -Wall \
        "$ROOT/tools/tests/H10-crash-probe.c" \
        -L"$SDK/usr/lib/system" -lsystem_configuration \
        -o "$OUT/H10-crash-probe" > "$OUT/h10-guestbuild.log" 2>&1
    check "guest C probe builds (arm64)" "[ -x '$OUT/H10-crash-probe' ]"
    "$TC/usr/bin/clang" --target=arm64-apple-darwin --sysroot="$SDK" \
        -mmacos-version-min=10.15 -O0 -fno-omit-frame-pointer -Wall \
        -fobjc-exceptions \
        "$ROOT/tools/tests/H10-objc-probe.m" -lobjc \
        -o "$OUT/H10-objc-probe" >> "$OUT/h10-guestbuild.log" 2>&1
    check "guest ObjC probe builds (arm64)" "[ -x '$OUT/H10-objc-probe' ]"
else
    printf 'SKIP guest probe build (no SDK/toolchain)\n'
fi

if [ -d "$SYSROOT" ] && [ -f "$SYSROOT/usr/lib/system/libsystem_c.dylib" ]; then
    mkdir -p "$SYSROOT/usr/local/bin"
    [ -x "$OUT/H10-crash-probe" ] && cp -f "$OUT/H10-crash-probe" "$SYSROOT/usr/local/bin/"
    [ -x "$OUT/H10-objc-probe" ] && cp -f "$OUT/H10-objc-probe" "$SYSROOT/usr/local/bin/"
    shasum -a 256 "$SYSROOT/usr/lib/system/libsystem_c.dylib" \
        "$SYSROOT/usr/lib/libobjc.A.dylib" \
        "$SYSROOT/usr/local/bin/H10-crash-probe" \
        "$SYSROOT/usr/local/bin/H10-objc-probe" 2>/dev/null
else
    printf 'SKIP staging (no %s)\n' "$SYSROOT"
fi

if [ "$FAILS" -eq 0 ]; then
    printf 'H10-gate: PASS\n'
    exit 0
fi
printf 'H10-gate: FAIL (%d checks)\n' "$FAILS"
exit 1
