#!/bin/sh
# SPDX-License-Identifier: MPL-2.0
set -eu
ROOT=$(CDPATH= cd -- "$(dirname -- "$0")/../.." && pwd -P)
BUILD=
for cand in "$ROOT/../../build" "$ROOT/../build"; do
    if [ -d "$cand/Developer" ] || [ -d "$cand/sysroot-arm64-good" ]; then
        BUILD=$(CDPATH= cd -- "$cand" && pwd -P)
        break
    fi
done
[ -n "$BUILD" ] || { echo "C274-host-diff: FAIL no build dir" >&2; exit 1; }
SYSROOT=${SYSROOT:-$BUILD/sysroot-C274}
GOLDEN=$ROOT/tools/tests/C274-probe.host.txt
W="${TMPDIR:-/tmp}/c217diff.$$"
PROBE="$W/C274-probe-host"
LIBS="$W/libs"
mkdir -p "$W" "$LIBS"
ln -s "$SYSROOT/usr/lib/system/libxpc.dylib" "$LIBS/libxpc.dylib"
trap 'rm -rf "$W"' EXIT INT TERM
xcrun --sdk macosx clang -fblocks -Wall -Wno-deprecated-declarations -Wno-nonnull \
    -o "$PROBE" "$ROOT/tools/tests/C274-probe.c"
TZ=UTC0 DYLD_LIBRARY_PATH="$LIBS" "$PROBE" > "$W/run.txt" 2> "$W/run.err" || true
awk '
    function norm(line,   s) {
        s = line
        gsub(/error 141 - Reentrancy avoided/, "error LOOKUP", s)
        gsub(/error 3 - No such process/, "error LOOKUP", s)
        gsub(/error 1 - Operation not permitted/, "error LOOKUP", s)
        return s
    }
    NR == FNR { host[FNR] = $0; next }
    {
        if ((host[FNR] ~ /^C207 conn-getters: / ||
             host[FNR] ~ /^C201 rich-err: / ||
             host[FNR] ~ /^C207 session-create-invalid: /) &&
            norm($0) == norm(host[FNR])) {
            print host[FNR]
            next
        }
        print
    }
' "$GOLDEN" "$W/run.txt" > "$W/patched.txt"
if cmp -s "$GOLDEN" "$W/patched.txt"; then
    echo "C274 host-diff: PASS $(grep -cE '^C[12][0-9][0-9] ' "$W/run.txt") lines identical (lookup-code lines normalized: Apple unmanaged 141 vs Eden 3, cf. Docs/compat/libxpc.md)"
    exit 0
fi
echo "C274 host-diff: FAIL"
diff "$GOLDEN" "$W/patched.txt" | head -60
exit 1
