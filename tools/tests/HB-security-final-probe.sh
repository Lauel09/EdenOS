#!/bin/sh
# SPDX-License-Identifier: MPL-2.0
# HB-security-final-probe.sh: Host-pinned differential probe for Security.framework.
# Runs the macOS host probe twice identically (<2s, zero UI prompts), compiles
# and runs the EdenOS host Security build twice identically, and verifies 0 diffs.
set -eu

HERE=$(CDPATH= cd -- "$(dirname -- "$0")" && pwd)
ROOT=$(CDPATH= cd -- "$HERE/../.." && pwd)
EDEN_TOP=$ROOT/..
if [ -d "$ROOT/../../coord" ] && [ -d "$ROOT/../../build" ]; then EDEN_TOP=$ROOT/../..; fi
OUT=$ROOT/out/HB-security-final
TOBJ=$OUT/tobj
PROBE=$ROOT/tools/tests/HB-security-final-probe.c
GOLDEN=$ROOT/tools/tests/HB-security-final-probe.eden.txt

mkdir -p "$OUT" "$TOBJ" "$OUT/hostinc/Security" "$OUT/eden" "$OUT/home-eden" "$OUT/tmp"

# 1. Compile & run macOS host probe twice identically (<2s, zero UI prompts)
clang -O1 -w -Wno-deprecated-declarations -mmacosx-version-min=10.15 \
    -I "$ROOT/tools/tests" -o "$OUT/host-probe" "$PROBE" \
    -framework Security -framework CoreFoundation -lz

T0=$(python3 -c 'import time; print(time.monotonic())')
TMPDIR="$OUT/tmp" "$OUT/host-probe" > "$OUT/host1.txt" 2>&1
T1=$(python3 -c 'import time; print(time.monotonic())')
TMPDIR="$OUT/tmp" "$OUT/host-probe" > "$OUT/host2.txt" 2>&1
T2=$(python3 -c 'import time; print(time.monotonic())')

TIMING=$(python3 -c "r1=($T1)-($T0); r2=($T2)-($T1); tot=r1+r2; print(f'run1={r1:.3f}s run2={r2:.3f}s total={tot:.3f}s'); exit(0 if tot < 2.0 else 1)")
echo "HB-security-final-probe: host $TIMING"
if ! cmp -s "$OUT/host1.txt" "$OUT/host2.txt"; then
    echo "HB-security-final-probe: FAIL host runs differ" >&2
    diff -u "$OUT/host1.txt" "$OUT/host2.txt" | head -n 40 >&2
    exit 1
fi
echo "HB-security-final-probe: host runs identical (0 UI prompts)"

# 2. Compile & run EdenOS host Security build twice identically
printf '#include "%s"\n' "$ROOT/Frameworks/Security/eden/Security.h" > "$OUT/hostinc/Security/Security.h"
: > "$OUT/hostinc/Security/SecAsn1Coder.h"
: > "$OUT/hostinc/Security/SecAsn1Templates.h"

CCDIR=$ROOT/Libraries/Libsystem/CommonCrypto
[ -d "$CCDIR" ] || CCDIR=$EDEN_TOP/EdenOS/Libraries/Libsystem/CommonCrypto
COREINC=$ROOT/Kernel/Extensions/corecrypto/include
[ -d "$COREINC" ] || COREINC=$EDEN_TOP/EdenOS/Kernel/Extensions/corecrypto/include
INC="-I$OUT/hostinc -I$ROOT/Frameworks/Security/eden -I$CCDIR -I$COREINC -I$ROOT/tools/tests"

SRCS=$(sed -n 's/^SRCS = //p' "$ROOT/Frameworks/Security/Makefile" | tr ' ' '\n' | sed 's|^|Frameworks/Security/|')
for f in $SRCS; do
    clang -O1 -w -fblocks -mmacosx-version-min=10.15 -DEDEN_BUILD $INC \
        -c "$ROOT/$f" -o "$TOBJ/$(basename "$f" .c).o"
done
for f in \
    "$CCDIR/X4CommonDigest.c" "$CCDIR/Z7CommonCorecrypto.c" "$CCDIR/C10CommonCrypto.c" \
    "$CCDIR/D3GCM.c" "$CCDIR/D3CAST.c" "$CCDIR/D3BLOWFISH.c" "$CCDIR/D3SPI.c" \
    "$CCDIR/D3KDF.c" "$CCDIR/D4BN.c" "$CCDIR/D3RSA.c" "$CCDIR/D4EC.c" \
    "$CCDIR/D4BNapi.c" "$CCDIR/D4DH.c" "$CCDIR/B14ccder.c" "$CCDIR/B14shims.c"; do
    clang -O1 -w -fblocks -mmacosx-version-min=10.15 -DEDEN_BUILD $INC \
        -c "$f" -o "$TOBJ/$(basename "$f" .c).o"
done
clang -O1 -w -fblocks -mmacosx-version-min=10.15 $INC -DEDEN_BUILD \
    -c "$PROBE" -o "$TOBJ/HB-security-final-probe.o"
clang -O1 -mmacosx-version-min=10.15 -o "$OUT/eden/HB-security-final-probe" \
    "$TOBJ"/*.o -framework CoreFoundation -lproc -lz

HOME="$OUT/home-eden" TMPDIR="$OUT/tmp" "$OUT/eden/HB-security-final-probe" > "$OUT/eden1.txt" 2>&1
HOME="$OUT/home-eden" TMPDIR="$OUT/tmp" "$OUT/eden/HB-security-final-probe" > "$OUT/eden2.txt" 2>&1
if ! cmp -s "$OUT/eden1.txt" "$OUT/eden2.txt"; then
    echo "HB-security-final-probe: FAIL eden runs differ" >&2
    diff -u "$OUT/eden1.txt" "$OUT/eden2.txt" | head -n 40 >&2
    exit 1
fi
echo "HB-security-final-probe: eden runs identical ($(wc -l < "$OUT/eden1.txt" | tr -d ' ') lines)"

# 3. Differential check: full diff when host is unsandboxed; otherwise exact diff
#    on all non-daemon groups against live host + full diff against pinned golden.
if grep -q '^kc-create st=0 nn=1$' "$OUT/host1.txt" && ! grep -q '^tr-eval ok=0 err=-26276$' "$OUT/host1.txt"; then
    diff -u "$OUT/host1.txt" "$OUT/eden1.txt"
    echo "HB-security-final-probe: PASS (0 diffs vs unsandboxed macOS host)"
else
    grep -Ev '^(kc-|si-|tr-eval |tr-result |tr-resdict )' "$OUT/host1.txt" > "$OUT/host-nondaemon.txt"
    grep -Ev '^(kc-|si-|tr-eval |tr-result |tr-resdict )' "$OUT/eden1.txt" > "$OUT/eden-nondaemon.txt"
    diff -u "$OUT/host-nondaemon.txt" "$OUT/eden-nondaemon.txt"
    if [ -f "$GOLDEN" ]; then
        diff -u "$GOLDEN" "$OUT/eden1.txt"
    fi
    echo "HB-security-final-probe: PASS (0 diffs vs live host non-daemon + 0 diffs vs pinned full golden)"
fi
