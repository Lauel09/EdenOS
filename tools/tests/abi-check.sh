#!/bin/sh
# SPDX-License-Identifier: MPL-2.0
# abi-check.sh -- Compile-time ABI/layout/constant parity verifier against Apple's MacOSX.sdk.
#
# Compiles an ABI probe (default: tools/tests/apitests/abi/darwin_abi_probe.c) to LLVM IR
# against BOTH the host Apple MacOSX.sdk and EdenOS's SDK for arm64 and/or amd64, then
# compares every emitted ABI_<key> constant (sizeof, offsetof, alignof, enum/macro values).
# Runs purely at compile time (<1s per arch) — no VM or Rosetta required.
#
# Usage:
#   sh tools/tests/abi-check.sh [--arch both|arm64|amd64] [probe.c] [-- extra-cflags...]
set -eu

SCRIPT_DIR=$(CDPATH= cd -- "$(dirname -- "$0")" && pwd -P)
REPO=$(CDPATH= cd -- "$SCRIPT_DIR/../.." && pwd -P)
BUILD_DIR=$(CDPATH= cd -- "$REPO/../build" 2>/dev/null && pwd -P || echo "$REPO/../build")

ARCH_SPEC="both"
PROBE="$SCRIPT_DIR/apitests/abi/darwin_abi_probe.c"
EXTRA_CFLAGS=""

usage() {
    cat <<'EOF'
Usage: sh tools/tests/abi-check.sh [--arch both|arm64|amd64] [probe.c] [-- extra-cflags...]

Verifies compile-time ABI parity (sizeof, offsetof, alignof, Darwin/Mach/BSD constants)
between Apple's host MacOSX.sdk and EdenOS's target SDK(s) without booting a VM.
EOF
}

while [ $# -gt 0 ]; do
    case "$1" in
        --arch) ARCH_SPEC="$2"; shift 2 ;;
        -h|--help) usage; exit 0 ;;
        --) shift; EXTRA_CFLAGS="$*"; break ;;
        -*) echo "ERROR: unknown option '$1'" >&2; usage >&2; exit 2 ;;
        *)  PROBE="$1"; shift ;;
    esac
done

[ -f "$PROBE" ] || { echo "ERROR: ABI probe not found: $PROBE" >&2; exit 2; }

HOST_SDK=$(xcrun --show-sdk-path 2>/dev/null || true)
[ -d "$HOST_SDK" ] || { echo "ERROR: host MacOSX.sdk not found via xcrun --show-sdk-path" >&2; exit 1; }
HOST_CLANG=$(xcrun --find clang 2>/dev/null || command -v clang)

EDEN_TC="$BUILD_DIR/Developer/Platforms/EdenOS.platform/Developer/Toolchains/Default.xctoolchain"
[ -x "$EDEN_TC/usr/bin/clang" ] || EDEN_TC="$BUILD_DIR/Developer/Platforms/ravynOS.platform/Developer/Toolchains/Default.xctoolchain"
EDEN_CLANG="$EDEN_TC/usr/bin/clang"
[ -x "$EDEN_CLANG" ] || EDEN_CLANG="$HOST_CLANG"

case "$ARCH_SPEC" in
    both)  ARCHES="arm64 amd64" ;;
    arm64) ARCHES="arm64" ;;
    amd64|x86_64) ARCHES="amd64" ;;
    *) echo "ERROR: unsupported --arch '$ARCH_SPEC'" >&2; exit 2 ;;
esac

TMP_DIR="/tmp/eden-abi-check-$$"
mkdir -p "$TMP_DIR"
trap 'rm -rf "$TMP_DIR"' EXIT INT TERM

# Extract "@ABI_<name> = ... constant i64 <val>" from LLVM IR into sorted "key=val" pairs.
extract_ir_values() {
    _ir="$1"
    python3 - "$_ir" <<'PY'
import re, sys

path = sys.argv[1]
text = open(path, "r", encoding="utf-8", errors="replace").read()
# Match both unquoted @ABI_foo and quoted @"ABI_foo" with integer constant (or zeroinitializer -> 0)
pat = re.compile(
    r'^@"?(ABI_[A-Za-z0-9_]+)"?\s*=\s*[^=\n]*\bconstant\s+i(?:32|64)\s+(-?\d+|zeroinitializer)\b',
    re.MULTILINE,
)
items = {}
for m in pat.finditer(text):
    k = m.group(1)
    v = "0" if m.group(2) == "zeroinitializer" else m.group(2)
    items[k] = v

if not items:
    sys.stderr.write(f"ERROR: no ABI_* constants extracted from {path}\n")
    sys.exit(2)

for k in sorted(items):
    print(f"{k}={items[k]}")
PY
}

TOTAL_FAILS=0

for arch in $ARCHES; do
    if [ "$arch" = "arm64" ]; then
        CLANG_ARCH="arm64"
        TRIPLE="arm64-apple-macos10.15"
        EDEN_SDK="$BUILD_DIR/Developer/Platforms/EdenOS.platform/Developer/SDKs/ravynOS-arm64.sdk"
        EDEN_SYSROOT="$BUILD_DIR/sysroot-arm64"
    else
        CLANG_ARCH="x86_64"
        TRIPLE="x86_64-apple-macos10.15"
        EDEN_SDK="$BUILD_DIR/Developer/Platforms/EdenOS.platform/Developer/SDKs/EdenOS.sdk"
        EDEN_SYSROOT="$BUILD_DIR/sysroot-amd64"
    fi

    if [ ! -d "$EDEN_SDK/usr/include" ]; then
        echo "ERROR: EdenOS SDK headers missing at $EDEN_SDK/usr/include" >&2
        exit 1
    fi

    HOST_IR="$TMP_DIR/host-$arch.ll"
    EDEN_IR="$TMP_DIR/eden-$arch.ll"
    HOST_KV="$TMP_DIR/host-$arch.kv"
    EDEN_KV="$TMP_DIR/eden-$arch.kv"

    echo "=== abi-check [$arch]: $(basename "$PROBE") ==="
    # shellcheck disable=SC2086
    "$HOST_CLANG" -S -emit-llvm -O0 -std=c11 \
        -target "$TRIPLE" -arch "$CLANG_ARCH" \
        -isysroot "$HOST_SDK" \
        -DEDEN_ABI_HOST_SDK=1 \
        $EXTRA_CFLAGS \
        "$PROBE" -o "$HOST_IR"

    # shellcheck disable=SC2086
    "$EDEN_CLANG" -S -emit-llvm -O0 -std=c11 \
        -target "$TRIPLE" -arch "$CLANG_ARCH" \
        -isysroot "$EDEN_SDK" \
        -I"$REPO/include" \
        -F"$EDEN_SYSROOT/System/Library/Frameworks" \
        -DEDEN_ABI_EDEN_SDK=1 \
        -Wno-incompatible-sysroot \
        $EXTRA_CFLAGS \
        "$PROBE" -o "$EDEN_IR"

    extract_ir_values "$HOST_IR" > "$HOST_KV"
    extract_ir_values "$EDEN_IR" > "$EDEN_KV"

    if ! python3 - "$arch" "$HOST_KV" "$EDEN_KV" <<'PY'
import sys

arch, host_path, eden_path = sys.argv[1:4]
def load(p):
    out = {}
    for line in open(p, "r", encoding="utf-8"):
        line = line.strip()
        if "=" in line:
            k, v = line.split("=", 1)
            out[k] = v
    return out

host = load(host_path)
eden = load(eden_path)
all_keys = sorted(set(host) | set(eden))
matched = 0
drifts = []
for k in all_keys:
    hv = host.get(k)
    ev = eden.get(k)
    if hv == ev:
        matched += 1
    else:
        drifts.append((k, hv, ev))

if drifts:
    for k, hv, ev in drifts:
        print(f"  DRIFT [{arch}] {k}: macOS_SDK={hv}  EdenOS_SDK={ev}")
    print(f"ABI-CHECK [{arch}]: FAIL (matched={matched}/{len(all_keys)}, drift={len(drifts)})")
    sys.exit(1)

print(f"ABI-CHECK [{arch}]: PASS (matched={matched}/{len(all_keys)}, drift=0)")
PY
    then
        TOTAL_FAILS=$((TOTAL_FAILS + 1))
    fi
done

if [ "$TOTAL_FAILS" -ne 0 ]; then
    echo "ABI-CHECK OVERALL: FAIL ($TOTAL_FAILS arch(es) drifted)" >&2
    exit 1
fi
echo "ABI-CHECK OVERALL: PASS"
exit 0
