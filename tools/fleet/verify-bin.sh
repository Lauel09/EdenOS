#!/bin/sh
# Fast 1-call binary/ABI/zero-AVX hygiene verifier for EdenOS (arm64 + amd64).
# Usage: sh tools/fleet/verify-bin.sh <arm64|amd64> <path-to-macho> [more-paths...]
set -eu

if [ "$#" -lt 2 ]; then
    echo "Usage: $0 <arm64|amd64> <path-to-macho> [more-paths...]" >&2
    exit 2
fi

ARCH="$1"
shift

case "$ARCH" in
    arm64) EXPECTED_ARCH="arm64" ;;
    amd64|x86_64) EXPECTED_ARCH="x86_64" ;;
    *) echo "ERROR: arch must be arm64 or amd64 (got '$ARCH')" >&2; exit 2 ;;
esac

FAILS=0

for BIN in "$@"; do
    BIN_FAILS=0
    if [ ! -f "$BIN" ]; then
        echo "FAIL [$BIN]: file does not exist"
        FAILS=$((FAILS + 1))
        continue
    fi

    # 1. Architecture check
    ARCHS=$(lipo -archs "$BIN" 2>/dev/null || true)
    if ! printf '%s\n' "$ARCHS" | grep -qw "$EXPECTED_ARCH"; then
        echo "FAIL [$BIN]: expected arch '$EXPECTED_ARCH', got '${ARCHS:-non-MachO}'"
        FAILS=$((FAILS + 1))
        continue
    fi

    # 2. Install name (-D) and linked dylib (-L) leak check (skip otool header lines ending in ':')
    OTOOL_OUT=$(otool -D -L "$BIN" 2>/dev/null | grep -v ':$' || true)
    LEAKS=$(printf '%s\n' "$OTOOL_OUT" | grep -E '/opt/homebrew|/usr/local/|/Users/|@rpath|@loader_path|@executable_path' || true)
    if [ -n "$LEAKS" ]; then
        echo "FAIL [$BIN]: leaked install/link paths:"
        printf '%s\n' "$LEAKS" | sed 's/^/  /'
        BIN_FAILS=$((BIN_FAILS + 1))
    fi

    # 3. amd64 zero-AVX / AVX2 / FMA check (QEMU TCG -cpu Penryn safety)
    if [ "$EXPECTED_ARCH" = "x86_64" ]; then
        AVX_HITS=$(objdump -d --arch-name=x86-64 "$BIN" 2>/dev/null \
            | awk '/\t/{print $0}' \
            | grep -E '\t(v[a-z0-9]+|kmov|kand|kor|kxor|knot|vp[a-z0-9]+|vfm[a-z0-9]+)[[:space:]]' \
            | head -n 5 || true)
        if [ -n "$AVX_HITS" ]; then
            echo "FAIL [$BIN]: detected AVX/AVX2/FMA instructions on amd64 (Penryn-unsafe):"
            printf '%s\n' "$AVX_HITS" | sed 's/^/  /'
            BIN_FAILS=$((BIN_FAILS + 1))
        fi
    fi

    if [ "$BIN_FAILS" -eq 0 ]; then
        echo "PASS [$EXPECTED_ARCH] $BIN (0 leaks, 0 AVX)"
    else
        FAILS=$((FAILS + BIN_FAILS))
    fi
done

if [ "$FAILS" -gt 0 ]; then
    echo "VERIFY-BIN: FAILED ($FAILS error(s))" >&2
    exit 1
fi
echo "VERIFY-BIN: ALL PASS ($EXPECTED_ARCH)"
