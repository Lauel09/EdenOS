#!/bin/sh
# SPDX-License-Identifier: MPL-2.0
# HB-logd-build.sh: Build & stage strict-Denim logd, /usr/bin/log,
# com.apple.logd.plist, updated libsystem_trace.dylib, HB-logd-probe,
# and HB-logd-gate.sh into ../build/sysroot-arm64 under ../coord/buildlock.
set -eu
export PATH="/opt/homebrew/bin:/usr/local/bin:$PATH"

ROOT=$(CDPATH= cd -- "$(dirname -- "$0")/../.." && pwd -P)
BUILD=$(CDPATH= cd -- "$ROOT/../build" && pwd -P)
COORD=$(CDPATH= cd -- "$ROOT/../coord" && pwd -P)
SYSROOT=$BUILD/sysroot-arm64
OBJDIR=$BUILD/out/arm64-obj
SDK=$BUILD/Developer/Platforms/EdenOS.platform/Developer/SDKs/ravynOS-arm64.sdk
TC=$BUILD/Developer/Platforms/EdenOS.platform/Developer/Toolchains/Default.xctoolchain
LOCK="$COORD/buildlock"
. "$ROOT/tools/lib/denim.sh"
eden_denim_select || exit 2
DENIM=$EDEN_DENIM_BIN

[ -d "$SDK" ] || { echo "HB-logd-build: missing SDK $SDK" >&2; exit 2; }
[ -d "$SYSROOT" ] || { echo "HB-logd-build: missing sysroot $SYSROOT" >&2; exit 2; }
[ -x "$TC/usr/bin/clang" ] || { echo "HB-logd-build: missing toolchain clang" >&2; exit 2; }

# 1. Verify strict Denim formatting, proofs, and unit tests first (before taking buildlock)
"$DENIM" fmt --check "$ROOT/CoreServices/logd/elog/src/" "$ROOT/CoreServices/logd/src/" "$ROOT/tools/clt/log/src/"
"$DENIM" check "$ROOT/CoreServices/logd/elog"
"$DENIM" test "$ROOT/CoreServices/logd/elog"
"$DENIM" check "$ROOT/CoreServices/logd"
"$DENIM" test "$ROOT/CoreServices/logd"
"$DENIM" check "$ROOT/tools/clt/log"
"$DENIM" test "$ROOT/tools/clt/log"

STAGE="$OBJDIR/hb-logd-stage"
rm -rf "$STAGE"
mkdir -p "$STAGE"

# 2. Emit C11 from strict Denim packages and cross-compile for EdenOS arm64
rm -f "$STAGE"/logd_denim.ext_*.c "$STAGE"/log_cli_denim.ext_*.c
"$DENIM" build "$ROOT/CoreServices/logd" --emit-c "$STAGE/logd_denim.c"
LOGD_SHIMS=
for _c in "$STAGE"/logd_denim.ext_*.c; do
    [ -f "$_c" ] && LOGD_SHIMS="$LOGD_SHIMS $_c"
done
# shellcheck disable=SC2086
"$TC/usr/bin/clang" --target=aarch64-apple-darwin -isysroot "$SDK" \
    -mmacos-version-min=11.0 -O2 -std=c11 -Wall -Wextra \
    -Wno-unused-function -Wno-unused-parameter -fno-strict-aliasing \
    -fuse-ld="$TC/usr/bin/ld64" \
    -I"$STAGE" -o "$STAGE/logd" "$ROOT/CoreServices/logd/c/os_kqueue.c" $LOGD_SHIMS

"$DENIM" build "$ROOT/tools/clt/log" --emit-c "$STAGE/log_cli_denim.c"
LOG_SHIMS=
for _c in "$STAGE"/log_cli_denim.ext_*.c; do
    [ -f "$_c" ] && LOG_SHIMS="$LOG_SHIMS $_c"
done
# shellcheck disable=SC2086
"$TC/usr/bin/clang" --target=aarch64-apple-darwin -isysroot "$SDK" \
    -mmacos-version-min=11.0 -O2 -std=c11 -Wall -Wextra \
    -Wno-unused-function -Wno-unused-parameter -fno-strict-aliasing \
    -fuse-ld="$TC/usr/bin/ld64" \
    -I"$STAGE" -o "$STAGE/log" "$ROOT/tools/clt/log/c/os_sock.c" $LOG_SHIMS

# 3. Compile unmodified macOS arm64 HB-logd-probe (Foundation + os_log + os_signpost)
clang -arch arm64 -mmacosx-version-min=11.0 -O2 -fobjc-arc \
    -framework Foundation \
    -o "$STAGE/HB-logd-probe" "$ROOT/tools/tests/HB-logd-probe.m"

# 4. Acquire buildlock, rebuild libsystem_trace.dylib, and stage all artifacts into sysroot-arm64
mkdir -p "$COORD" "$OBJDIR/tools"
until mkdir "$LOCK" 2>/dev/null; do
    _o=$(awk '{print $2; exit}' "$LOCK/owner" 2>/dev/null || true)
    if [ -n "$_o" ] && ! kill -0 "$_o" 2>/dev/null; then
        rm -rf "$LOCK"
        continue
    fi
    sleep 2
done
printf 'HB-logd %s %s\n' "$$" "$(date)" > "$LOCK/owner"
trap 'rm -rf "$LOCK"' EXIT

# Rebuild libsystem_trace.dylib cleanly against arm64 SDK
TRACE_OBJ="$STAGE/trace-obj"
mkdir -p "$TRACE_OBJ"
TRACE_SRC="$ROOT/Libraries/Libsystem/libsystem_trace"
TRACE_CFLAGS="--target=aarch64-apple-darwin --sysroot=$SDK -mmacos-version-min=11.0 -O2 -ObjC -x objective-c -fblocks -DNUL='\0' -Wno-nullability-completeness -I$SDK/usr/local/include/kernel -I$ROOT/Kernel/xnu/libkern -I$ROOT/Frameworks -I$SDK/usr/include -I$SDK/System/Library/Frameworks/System.framework/PrivateHeaders"

for src in log.c signpost.c init.c d7_trace.c os_activity.c trace_stubs.c os_log_class.m logd_client.c; do
    "$TC/usr/bin/clang" $TRACE_CFLAGS -c "$TRACE_SRC/$src" -o "$TRACE_OBJ/${src}.o"
done

"$TC/usr/bin/clang" --target=aarch64-apple-darwin --sysroot="$SDK" \
    -mmacos-version-min=11.0 -fuse-ld="$TC/usr/bin/ld64" -shared -dylib \
    -Wl,-install_name,/usr/lib/system/libsystem_trace.dylib \
    -Wl,-current_version,1815.80.2 -Wl,-compatibility_version,1 \
    -L"$SDK/usr/lib/system" -L"$SDK/usr/lib" \
    -umbrella System -Wl,-upward-lobjc -lsystem_c -lsystem_platform \
    -ldispatch -ldyld \
    "$TRACE_OBJ"/*.o -o "$STAGE/libsystem_trace.dylib"

# Stage into SDK and sysroot-arm64
mkdir -p "$SYSROOT/usr/libexec" "$SYSROOT/usr/bin" \
    "$SYSROOT/usr/lib/system" "$SYSROOT/System/Library/LaunchDaemons" \
    "$SYSROOT/usr/local/bin" "$SYSROOT/var/db/diagnostics"

install -m 0755 "$STAGE/logd" "$SYSROOT/usr/libexec/logd"
install -m 0755 "$STAGE/log" "$SYSROOT/usr/bin/log"
install -m 0644 "$ROOT/SystemLibrary/LaunchDaemons/com.apple.logd.plist" \
    "$SYSROOT/System/Library/LaunchDaemons/com.apple.logd.plist"
install -m 0755 "$STAGE/libsystem_trace.dylib" "$SYSROOT/usr/lib/system/libsystem_trace.dylib"
install -m 0755 "$STAGE/libsystem_trace.dylib" "$SDK/usr/lib/system/libsystem_trace.dylib"
rm -f "$SDK/usr/lib/system/libsystem_trace.tbd"
install -m 0755 "$STAGE/HB-logd-probe" "$SYSROOT/usr/local/bin/HB-logd-probe"
install -m 0755 "$ROOT/tools/tests/HB-logd-gate.sh" "$SYSROOT/usr/local/bin/HB-logd-gate.sh"

echo "=== Promoted SHA-256s ==="
shasum -a 256 \
    "$SYSROOT/usr/libexec/logd" \
    "$SYSROOT/usr/bin/log" \
    "$SYSROOT/System/Library/LaunchDaemons/com.apple.logd.plist" \
    "$SYSROOT/usr/lib/system/libsystem_trace.dylib" \
    "$SYSROOT/usr/local/bin/HB-logd-probe" \
    "$SYSROOT/usr/local/bin/HB-logd-gate.sh"
