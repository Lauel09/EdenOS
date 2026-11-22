#!/bin/sh
# A4 backlog item 2 gate: root.img content-stamp reuse.
#
# Host-side only (uses xnu-boot.sh --image-only, no QEMU, no bootslot):
#   1. first image-only build caches root.img
#   2. a second run with unchanged inputs reuses it (identical bytes)
#   3. adding a file under the sysroot forces a rebuild (no reuse)
# Prints PASS/FAIL rows and a final N/N line.
set -u
HERE=$(CDPATH= cd -- "$(dirname -- "$0")" && pwd)
ROOT=$(CDPATH= cd -- "$(dirname -- "$0")/../.." && pwd)
cd "$ROOT" || exit 2
BUILD="$ROOT/../build"
PROBE="$BUILD/sysroot/bin/.a4-reuse-probe"
pass=0; fail=0
ok()  { printf '  PASS %s\n' "$1"; pass=$((pass+1)); }
bad() { printf '  FAIL %s: %s\n' "$1" "$2"; fail=$((fail+1)); }

cleanup() { rm -f "$PROBE"; }
trap cleanup EXIT HUP INT TERM
rm -rf "$ROOT/out/.A4-image-cache" "$ROOT/out/A4-gate-r1" "$ROOT/out/A4-gate-r2" \
       "$ROOT/out/A4-gate-r3"
rm -f "$PROBE"

run_image() { # $1 = out dir
    sh tools/xnu-boot.sh --image-only --reuse-image --out "$1" > "$1.run.log" 2>&1
}

echo 'A4 image-reuse gate (host-side)'
run_image out/A4-gate-r1
h1=out/A4-gate-r1/host.log
grep -q 'root.img cached under stamp' "$h1" && ok 'first build cached root.img' \
    || bad 'first build' "no cache marker: $(tail -2 "$h1")"
grep -q 'reused=0' "$h1" && ok 'first build did not reuse' \
    || bad 'first build' 'reused=1 unexpectedly'
[ -s out/A4-gate-r1/root.img ] && ok 'root.img produced' \
    || bad 'root.img' 'missing or empty'

run_image out/A4-gate-r2
h2=out/A4-gate-r2/host.log
grep -q 'root.img reused (content stamp' "$h2" && ok 'second build reused cached image' \
    || bad 'second build' "no reuse marker: $(tail -2 "$h2")"
grep -q 'reused=1' "$h2" && ok 'reuse flag set in IMAGE-ONLY' \
    || bad 'reuse flag' 'reused=0 unexpectedly'
grep -q 'IMAGE-BUILD-DONE epoch=[0-9]* (reused)' "$h2" && ok 'image build phase skipped' \
    || bad 'image build skip' 'no (reused) phase marker'
if cmp -s out/A4-gate-r1/root.img out/A4-gate-r2/root.img; then
    ok 'reused image is byte-identical'
else
    bad 'reused image' 'bytes differ from first build'
fi

printf 'a4-probe\n' > "$PROBE"
run_image out/A4-gate-r3
h3=out/A4-gate-r3/host.log
if grep -q 'root.img reused (content stamp' "$h3"; then
    bad 'changed sysroot' 'reused despite a new sysroot file'
else
    ok 'changed sysroot forced a rebuild'
fi
grep -q 'reused=0' "$h3" && ok 'rebuild flag reported' \
    || bad 'rebuild flag' 'reused=1 unexpectedly'
rm -f "$PROBE"

printf 'A4-reuse gate: %d/%d PASS\n' "$pass" $((pass+fail))
[ "$fail" -eq 0 ]
