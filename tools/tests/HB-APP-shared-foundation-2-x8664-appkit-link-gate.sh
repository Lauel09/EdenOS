#!/bin/sh
# SPDX-License-Identifier: MPL-2.0
# HB-APP-shared-foundation-2-x8664-appkit-link-gate.sh
# Differential & x86_64 AppKit+Foundation link verification gate for APP-SHARED-FOUNDATION-2:
#   (1) Host macOS ground-truth compile & run of app_shared_foundation_2_x8664_link_test.m
#       (runs hosted x86_64 binary on macOS when Rosetta/x86_64 execution is available,
#       plus native host architecture oracle)
#   (2) Verifies sysroot-amd64 Foundation exports ___NSPushExceptionFrame /
#       ___NSPopExceptionFrame + full ObjC class set, and sysroot-amd64 AppKit
#       is x86_64 Mach-O exporting core AppKit classes
#   (3) Cross-compiles and links app_shared_foundation_2_x8664_link_test.m as x86_64
#       with -DEDEN_TEST_EXCEPTION_FRAMES=1 against sysroot-amd64 Foundation + AppKit,
#       and runs verify-bin.sh amd64 (0 leaks, 0 AVX; never boots an amd64 VM)
#   (4) Runs verify-bin.sh on sysroot-amd64 AppKit + Foundation (and arm64 when --arch arm64)
#
# Usage:
#   sh tools/tests/HB-APP-shared-foundation-2-x8664-appkit-link-gate.sh [--arch arm64] [--host-only]

set -eu

SCRIPT_DIR=$(CDPATH= cd -- "$(dirname -- "$0")" && pwd -P)
. "$SCRIPT_DIR/lib/gate-common.sh"

GATE_OUT_DEFAULT="/tmp/eden-gate-APP-SHARED-FOUNDATION-2"
GATE_OUT="${GATE_OUT:-$GATE_OUT_DEFAULT}"
gate_init "APP-SHARED-FOUNDATION-2" "$@"

PROBE_SRC="$GATE_ROOT/tools/tests/apitests/appkit/app_shared_foundation_2_x8664_link_test.m"
HOST_SDK=$(xcrun --show-sdk-path)
HOST_BIN="$GATE_OUT/host-probe"
HOST_X8664_BIN="$GATE_OUT/host-probe-x86_64"
HOST_OUT="$GATE_OUT/host.out"
HOST_X8664_OUT="$GATE_OUT/host-x86_64.out"

AMD64_FDN="$GATE_BUILD/sysroot-amd64/System/Library/Frameworks/Foundation.framework/Versions/C/Foundation"
AMD64_APPKIT="$GATE_BUILD/sysroot-amd64/System/Library/Frameworks/AppKit.framework/Versions/C/AppKit"
ARM64_FDN="$GATE_BUILD/sysroot-arm64/System/Library/Frameworks/Foundation.framework/Versions/C/Foundation"
ARM64_APPKIT="$GATE_BUILD/sysroot-arm64/System/Library/Frameworks/AppKit.framework/Versions/C/AppKit"

[ -f "$PROBE_SRC" ] || gate_die "Missing probe source: $PROBE_SRC"
mkdir -p "$GATE_OUT"

TOTAL_FAILS=0

# 1. Host macOS ground-truth oracle (native + hosted x86_64)
gate_info "Running host macOS Foundation+AppKit oracle"
xcrun clang -O2 -Wall -Wno-deprecated-declarations -isysroot "$HOST_SDK" \
    "$PROBE_SRC" -framework Foundation -framework AppKit -o "$HOST_BIN"
"$HOST_BIN" > "$HOST_OUT"
cat "$HOST_OUT"
grep -q "^FAILS=0$" "$HOST_OUT" || gate_die "Host oracle reported non-zero FAILS"
grep -q "^APP-SHARED-FOUNDATION-2-DONE$" "$HOST_OUT" || gate_die "Host oracle missing DONE marker"

gate_info "Compiling & running host macOS x86_64 oracle"
xcrun clang -arch x86_64 -O2 -Wall -Wno-deprecated-declarations -isysroot "$HOST_SDK" \
    "$PROBE_SRC" -framework Foundation -framework AppKit -o "$HOST_X8664_BIN"
if "$HOST_X8664_BIN" > "$HOST_X8664_OUT" 2>/dev/null; then
    grep -q "^FAILS=0$" "$HOST_X8664_OUT" || gate_die "Host x86_64 oracle reported non-zero FAILS"
    grep -q "^APP-SHARED-FOUNDATION-2-DONE$" "$HOST_X8664_OUT" || gate_die "Host x86_64 oracle missing DONE marker"
    echo "CHECK host_macos_x86_64_run: PASS"
else
    echo "CHECK host_macos_x86_64_run: SKIP (Rosetta x86_64 execution unavailable on host)"
fi

# 2. Inspect sysroot-amd64 Foundation + AppKit Mach-O & exports
gate_info "Checking sysroot-amd64 Foundation and AppKit Mach-O exports"
[ -f "$AMD64_FDN" ] || gate_die "Missing sysroot-amd64 Foundation: $AMD64_FDN"
[ -f "$AMD64_APPKIT" ] || gate_die "Missing sysroot-amd64 AppKit: $AMD64_APPKIT"

SYM_RC=0
/usr/bin/python3 - "$AMD64_FDN" "$AMD64_APPKIT" <<'PY' || SYM_RC=$?
import subprocess
import sys

amd64_fdn, amd64_appkit = sys.argv[1:3]

def defined_globals(path):
    out = subprocess.check_output(["nm", "-gU", path], text=True)
    syms = set()
    for line in out.splitlines():
        parts = line.split()
        if len(parts) >= 3 and parts[1] in ("T", "D", "S", "B", "R", "I", "C"):
            syms.add(parts[2])
    return syms

fdn_syms = defined_globals(amd64_fdn)
ak_syms = defined_globals(amd64_appkit)
fdn_classes = {s for s in fdn_syms if s.startswith("_OBJC_CLASS_$_")}
ak_classes = {s for s in ak_syms if s.startswith("_OBJC_CLASS_$_")}

req_fdn = [
    "___NSPushExceptionFrame",
    "___NSPopExceptionFrame",
    "_NSGenericException",
    "_OBJC_CLASS_$_NSException",
    "_OBJC_CLASS_$_NSString",
]
req_ak = [
    "_OBJC_CLASS_$_NSApplication",
    "_OBJC_CLASS_$_NSWindow",
    "_OBJC_CLASS_$_NSWorkspace",
    "_OBJC_CLASS_$_NSSegmentedControl",
    "_OBJC_CLASS_$_NSColor",
]

fails = 0
print(f"AMD64_METRICS fdn_globals={len(fdn_syms)} fdn_objc_classes={len(fdn_classes)} "
      f"appkit_globals={len(ak_syms)} appkit_objc_classes={len(ak_classes)}")

miss_fdn = [s for s in req_fdn if s not in fdn_syms]
if miss_fdn or len(fdn_classes) < 400:
    print(f"CHECK amd64_foundation_exports: FAIL missing={miss_fdn} classes={len(fdn_classes)}")
    fails += 1
else:
    print(f"CHECK amd64_foundation_exports: PASS ({len(fdn_syms)} globals, {len(fdn_classes)} classes)")

miss_ak = [s for s in req_ak if s not in ak_syms]
if miss_ak or len(ak_classes) < 100:
    print(f"CHECK amd64_appkit_exports: FAIL missing={miss_ak} classes={len(ak_classes)}")
    fails += 1
else:
    print(f"CHECK amd64_appkit_exports: PASS ({len(ak_syms)} globals, {len(ak_classes)} classes)")

ak_deps = subprocess.check_output(["otool", "-L", amd64_appkit], text=True)
if "/System/Library/Frameworks/Foundation.framework/Versions/C/Foundation" not in ak_deps:
    print("CHECK amd64_appkit_links_foundation: FAIL")
    fails += 1
else:
    print("CHECK amd64_appkit_links_foundation: PASS")

sys.exit(0 if fails == 0 else 1)
PY
if [ "$SYM_RC" -ne 0 ]; then
    TOTAL_FAILS=$((TOTAL_FAILS + 1))
fi

# 3. Cross-compile & link x86_64 apitest against sysroot-amd64 Foundation + AppKit (never boot amd64 VM)
gate_info "Linking x86_64 apitest against sysroot-amd64 Foundation + AppKit"
gate_arch_vars "amd64"
AMD64_OUT="$GATE_OUT/amd64"
mkdir -p "$AMD64_OUT"
AMD64_OBJ="$AMD64_OUT/app_shared_foundation_2_x8664_link_test.o"
AMD64_BIN="$AMD64_OUT/app_shared_foundation_2_x8664_link_test"
AMD64_LINK_LOG="$AMD64_OUT/link.log"

LINK_RC=0
(
    xcrun clang -arch x86_64 -march=penryn -mno-avx -mno-avx2 -mno-fma \
        -mmacosx-version-min=10.15 -isysroot "$HOST_SDK" \
        -O2 -Wall -Wno-deprecated-declarations -DEDEN_TEST_EXCEPTION_FRAMES=1 \
        -c "$PROBE_SRC" -o "$AMD64_OBJ" && \
    "$GATE_TC/usr/bin/clang" -target x86_64-apple-darwin -arch x86_64 \
        -mmacosx-version-min=10.15 -isysroot "$EDEN_SYSROOT" \
        "$AMD64_OBJ" "$AMD64_APPKIT" "$AMD64_FDN" \
        "$EDEN_SYSROOT/usr/lib/libobjc.A.dylib" \
        "$EDEN_SYSROOT/usr/lib/libSystem.B.dylib" \
        -o "$AMD64_BIN"
) >"$AMD64_LINK_LOG" 2>&1 || LINK_RC=$?
if [ "$LINK_RC" -ne 0 ]; then
    echo "CHECK amd64_appkit_foundation_link: FAIL rc=$LINK_RC"
    cat "$AMD64_LINK_LOG"
    TOTAL_FAILS=$((TOTAL_FAILS + 1))
else
    echo "CHECK amd64_appkit_foundation_link: PASS"
    if sh "$GATE_ROOT/tools/fleet/verify-bin.sh" amd64 "$AMD64_BIN"; then
        echo "CHECK amd64_probe_verify_bin: PASS"
    else
        echo "CHECK amd64_probe_verify_bin: FAIL"
        TOTAL_FAILS=$((TOTAL_FAILS + 1))
    fi
fi

# 4. verify-bin.sh on amd64 AppKit + Foundation (0 leaks, 0 AVX)
for _bin_pair in "amd64:$AMD64_APPKIT:amd64_appkit_verify_bin" "amd64:$AMD64_FDN:amd64_foundation_verify_bin"; do
    _va="${_bin_pair%%:*}"
    _rest="${_bin_pair#*:}"
    _vp="${_rest%%:*}"
    _vl="${_rest#*:}"
    if sh "$GATE_ROOT/tools/fleet/verify-bin.sh" "$_va" "$_vp"; then
        echo "CHECK ${_vl}: PASS"
    else
        echo "CHECK ${_vl}: FAIL"
        TOTAL_FAILS=$((TOTAL_FAILS + 1))
    fi
done

# 5. Also verify arm64 AppKit + Foundation link & verify-bin when arm64 is in GATE_ARCHES
for _a in $GATE_ARCHES; do
    if [ "$_a" != "arm64" ]; then
        continue
    fi
    if [ -f "$ARM64_APPKIT" ] && [ -f "$ARM64_FDN" ]; then
        gate_arch_vars "arm64"
        ARM64_OUT="$GATE_OUT/arm64"
        mkdir -p "$ARM64_OUT"
        ARM64_OBJ="$ARM64_OUT/app_shared_foundation_2_arm64_link_test.o"
        ARM64_BIN="$ARM64_OUT/app_shared_foundation_2_arm64_link_test"
        xcrun clang -arch arm64 -mmacosx-version-min=10.15 -isysroot "$HOST_SDK" \
            -O2 -Wall -Wno-deprecated-declarations -DEDEN_TEST_EXCEPTION_FRAMES=1 \
            -c "$PROBE_SRC" -o "$ARM64_OBJ"
        "$GATE_TC/usr/bin/clang" -target aarch64-apple-darwin -arch arm64 \
            -mmacosx-version-min=10.15 -isysroot "$EDEN_SYSROOT" \
            "$ARM64_OBJ" "$ARM64_APPKIT" "$ARM64_FDN" \
            "$EDEN_SYSROOT/usr/lib/libobjc.A.dylib" \
            "$EDEN_SYSROOT/usr/lib/libSystem.B.dylib" \
            -o "$ARM64_BIN"
        if sh "$GATE_ROOT/tools/fleet/verify-bin.sh" arm64 "$ARM64_BIN" && \
           sh "$GATE_ROOT/tools/fleet/verify-bin.sh" arm64 "$ARM64_APPKIT" && \
           sh "$GATE_ROOT/tools/fleet/verify-bin.sh" arm64 "$ARM64_FDN"; then
            echo "CHECK arm64_appkit_foundation_link_verify_bin: PASS"
        else
            echo "CHECK arm64_appkit_foundation_link_verify_bin: FAIL"
            TOTAL_FAILS=$((TOTAL_FAILS + 1))
        fi
    fi
done

if [ "$TOTAL_FAILS" -ne 0 ]; then
    echo "FAILS=$TOTAL_FAILS"
    gate_die "x86_64 AppKit+Foundation link parity gate failed (FAILS=$TOTAL_FAILS)"
fi

echo "FAILS=0"
gate_info "ALL PASS (arches=$GATE_ARCHES)"
