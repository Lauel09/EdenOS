#!/bin/bash
# Y7 gates 2/3/4 in ONE boot (slots are scarce): host-vs-guest parity for
#   (2) newly-exported libSystem families + already-present gate families
#   (3) libdispatch async/group/semaphore/after/source ordering and timing class
#   (4) libmalloc introspection (malloc_size/good_size/zone_*)
# Also asserts the true abidiff gap count went down and symaudit gained no
# load-time gap.  Every boot runs in the FOREGROUND under a shared bootslot.
set -u
HERE=$(CDPATH= cd -- "$(dirname -- "$0")" && pwd)
ROOT=$(CDPATH= cd -- "$HERE/../.." && pwd)
BUILD=$ROOT/../build
TOOLS=$BUILD/Developer/Platforms/ravynOS.platform/Developer/Toolchains/Default.xctoolchain/usr/bin
SDK=$BUILD/Developer/Platforms/ravynOS.platform/Developer/SDKs/ravynOS.sdk
SYS=$BUILD/sysroot
COORD=$(sh "$ROOT/tools/find-rt.sh" "$ROOT")/coord
OUT=${1:-out/Y7-probes}
cd "$ROOT" || exit 2
mkdir -p "$OUT"

fail() { echo "Y7-probes: FAIL $*"; exit 1; }

# --- (a) audits -------------------------------------------------------------
bash tools/tests/Y7-symaudit-triage.sh "$SYS" > "$OUT/symaudit.txt" 2>&1 || fail "symaudit triage"
python3 -I tools/tests/Y7-libsystem-audit.py "$SYS" --rank 0 > "$OUT/abidiff.txt" 2>&1 || fail "abidiff audit"
now=$(grep -m1 'TRUE missing' "$OUT/abidiff.txt" | grep -oE '[0-9]+')
[ -n "${now:-}" ] || fail "no true-missing count"
[ "$now" -lt 4482 ] || fail "missing count $now !< baseline 4482"
echo "Y7-probes: audits PASS (true missing 4482 -> $now, load-time 0)"

# --- (b) build host + guest probes -----------------------------------------
for p in lib dispatch malloc; do
    case $p in
        dispatch) extra="-fblocks";; *) extra="";;
    esac
    clang -w $extra "$HERE/Y7-${p}probe.c" -o "$OUT/${p}-host" || fail "host build $p"
    "$OUT/${p}-host" > "$OUT/${p}-host.txt" || fail "host run $p"
    "$TOOLS/clang" -w $extra "$HERE/Y7-${p}probe.c" -o "$SYS/usr/local/bin/Y7${p}probe" \
        --sysroot="$SDK" -mmacos-version-min=10.15 -L"$SDK/usr/lib" -lSystem || fail "guest build $p"
done

# --- (c) one boot under a slot lock (foreground) ----------------------------
SLOT=""
cleanup() {
    [ -z "$SLOT" ] || { rm -f "$COORD/$SLOT/owner"; rmdir "$COORD/$SLOT" 2>/dev/null || true; }
}
trap cleanup EXIT HUP INT TERM
until mkdir "$COORD/bootslot.1" 2>/dev/null || mkdir "$COORD/bootslot.2" 2>/dev/null \
      || mkdir "$COORD/bootslot.3" 2>/dev/null; do sleep 20; done
for n in 1 2 3; do
    [ -f "$COORD/bootslot.$n/owner" ] || { SLOT=bootslot.$n; break; }
done
[ -n "$SLOT" ] || fail "no free bootslot"
echo "Y7 $(date +%s) probes" > "$COORD/$SLOT/owner"
echo "Y7-probes: using $SLOT"

tools/xnu-boot.sh --boot-args -s --fast \
    --serial-input "$HERE/Y7-probes-serial.txt" \
    --stop-on '^Y7MALLOC-$((6*7))-DONE' \
    --secs 900 --out "$OUT/boot" > "$OUT/run.log" 2>&1
boot_rc=$?
cleanup; SLOT=""
echo "Y7-probes: boot rc=$boot_rc"
[ "$boot_rc" -eq 0 ] || fail "boot (see $OUT/run.log)"
for tag in LIB DISPATCH MALLOC; do
    grep -a "^Y7${tag}-42-DONE" "$OUT/boot/serial.log" >/dev/null || fail "no $tag marker"
done

# --- (d) three comparisons --------------------------------------------------
tr -d '\r' < "$OUT/boot/serial.log" > "$OUT/serial.clean"
extract() { grep -aE "$1" "$OUT/serial.clean" > "$OUT/$2-guest.txt" || fail "extract $2"; }
extract '^(strtonum |malloc_type_|os_unfair_lock |arc4random_uniform |strlcpy |getentropy |posix_spawn_fa |Y7_LIBPROBE_DONE)' lib
extract '^(queue |async |group |sem |after |timer |Y7_DISPATCHPROBE_DONE)' dispatch
extract '^(malloc |default_zone |zone_malloc |zone_realloc |Y7_MALLOCPROBE_DONE)' malloc

all_ok=1
for p in lib dispatch malloc; do
    if diff -u "$OUT/$p-host.txt" "$OUT/$p-guest.txt" > "$OUT/$p-diff.txt"; then
        echo "Y7-probes: $p PASS ($(wc -l < "$OUT/$p-host.txt" | tr -d ' ') lines identical host vs guest)"
    else
        echo "Y7-probes: $p FAIL diff:"; cat "$OUT/$p-diff.txt"; all_ok=0
    fi
done
[ "$all_ok" -eq 1 ] || fail "host/guest mismatch"
echo "Y7-probes: ALL PASS (gates 2, 3, 4)"
