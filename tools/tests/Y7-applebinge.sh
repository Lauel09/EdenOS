#!/bin/bash
# Y7 Apple-binary gate: compile with the HOST toolchain/SDK, run the SAME
 # unmodified binary in the guest.  Proves the os_log/malloc_type ABI fixes.
set -u
HERE=$(CDPATH= cd -- "$(dirname -- "$0")" && pwd)
ROOT=$(CDPATH= cd -- "$HERE/../.." && pwd)
BUILD=$ROOT/../build
SYS=$BUILD/sysroot
COORD=$(sh "$ROOT/tools/find-rt.sh" "$ROOT")/coord
OUT=${1:-out/Y7-applebin}
cd "$ROOT" || exit 2
mkdir -p "$OUT"

# x86_64 on purpose: the guest is x86_64-only; the Apple Silicon host builds
# an x86_64 slice with -arch x86_64 (Rosetta runs it on the host too).
clang -arch x86_64 -O0 -w "$HERE/Y7-applebin.c" -o "$OUT/applebin-host" || exit 1
"$OUT/applebin-host" > "$OUT/host.txt" || exit 1
cp -f "$OUT/applebin-host" "$SYS/usr/local/bin/Y7applebin" || exit 1
# Make sure every import resolves in our closure before spending a bootslot.
miss=0
for s in $(nm -u "$OUT/applebin-host" | grep '^_' | grep -v dyld_stub_binder); do
    ok=0
    for f in "$SYS"/usr/lib/system/*.dylib "$SYS"/usr/lib/libSystem.B.dylib; do
        nm -gU "$f" 2>/dev/null | awk '{print $NF}' | grep -qx "$s" && { ok=1; break; }
    done
    [ "$ok" -eq 1 ] || { echo "Y7-applebin: UNRESOLVED $s"; miss=1; }
done
[ "$miss" -eq 0 ] || { echo "Y7-applebin: FAIL unresolved imports"; exit 1; }

printf '/usr/local/bin/Y7applebin\necho "Y7APPLE-$((6*7))-DONE"\n' > "$OUT/serial.txt"
SLOT=""
cleanup() { [ -z "$SLOT" ] || { rm -f "$COORD/$SLOT/owner"; rmdir "$COORD/$SLOT" 2>/dev/null || true; }; }
trap cleanup EXIT HUP INT TERM
until mkdir "$COORD/bootslot.1" 2>/dev/null || mkdir "$COORD/bootslot.2" 2>/dev/null \
      || mkdir "$COORD/bootslot.3" 2>/dev/null; do sleep 20; done
for n in 1 2 3; do [ -f "$COORD/bootslot.$n/owner" ] || { SLOT=bootslot.$n; break; }; done
[ -n "$SLOT" ] || { echo "Y7-applebin: FAIL no slot"; exit 1; }
echo "Y7 $(date +%s) applebin" > "$COORD/$SLOT/owner"

tools/xnu-boot.sh --boot-args -s --fast --serial-input "$OUT/serial.txt" \
    --stop-on '^Y7APPLE-$((6*7))-DONE' --secs 600 --out "$OUT/boot" \
    > "$OUT/run.log" 2>&1
rc=$?
cleanup; SLOT=""
[ "$rc" -eq 0 ] || { echo "Y7-applebin: FAIL boot rc=$rc"; exit 1; }
tr -d '\r' < "$OUT/boot/serial.log" \
  | grep -aE '^(applebin |Y7_APPLEBIN_DONE)' > "$OUT/guest.txt" || exit 1
if diff -u "$OUT/host.txt" "$OUT/guest.txt" > "$OUT/diff.txt"; then
    echo "Y7-applebin: PASS (host-built binary runs unmodified in guest, $OUT)"
else
    echo "Y7-applebin: FAIL diff:"; cat "$OUT/diff.txt"; exit 1
fi
