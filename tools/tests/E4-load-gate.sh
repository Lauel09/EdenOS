#!/bin/bash
# E4 step 3 gate: one Apple OSS kext built unmodified from tools/kexts, staged
# into the guest at test time, is loaded + started and its Apple class appears
# in the IORegistry.  Uses the public E4-ioreg probe (KextManager +
# IOServiceMatching), takes one shared bootslot, boots in the foreground.
#
# Usage: sh tools/tests/E4-load-gate.sh NAME BUNDLE_ID CLASS
# Gate prints PASS or a specific observed reason on every path.
set -u
HERE=$(CDPATH= cd -- "$(dirname -- "$0")" && pwd)
ROOT=$(CDPATH= cd -- "$HERE/../.." && pwd)
RT=$(CDPATH= cd -- "$ROOT/../../.." && pwd)
COORD=$RT/coord
BUILD=${E4_BUILD:-$ROOT/../build}
SYS=$BUILD/sysroot
TMP=/private/var/folders/70/3sf2jl0x4rz019_1qqpgmfz00000gn/T/opencode

name=${1:-} bid=${2:-} cls=${3:-}
[ -n "$name" ] && [ -n "$bid" ] && [ -n "$cls" ] || {
    echo "E4-load-$name: FAIL usage: E4-load-gate.sh NAME BUNDLE_ID CLASS"; exit 2; }
OUT=out/E4-load-$name
kext=$RT/wt/E4/kexts-build/$name/$name.kext

fail() { echo "E4-load-$name: FAIL $*"; exit 1; }
cd "$ROOT" || exit 2

free=$(df -g "$ROOT" | awk 'NR==2{print $4}')
[ "${free:-0}" -ge 10 ] || fail "disk low (${free} GB)"
[ -d "$kext" ] || fail "no built kext at $kext (run tools/kexts/build.sh)"

# Stage at test time only; never into an Apple path in the source tree.
mkdir -p "$SYS/System/Library/Extensions"
rm -rf "$SYS/System/Library/Extensions/$name.kext"
cp -RL "$kext" "$SYS/System/Library/Extensions/"
sh tools/tests/E4-build-ioreg.sh >/dev/null 2>&1 || fail "probe build"
# IONDRVSupport needs Apple's IOGraphicsFamily library id; stage it at test time.
if [ "$name" = IONDRVSupport ]; then
    sh tools/tests/E4-stage-deps.sh >/dev/null 2>&1 || fail "dependency staging"
fi

# The echoed command line must not itself match any gate marker: use arithmetic.
INPUT=$TMP/E4-$name-input.txt
mkdir -p "$TMP"
cat > "$INPUT" <<EOF
/usr/local/bin/E4-ioreg kext $bid class $cls
echo "E4-GATE-\$((6*7))"
EOF

SLOT=
release() {
  if [ -n "$SLOT" ]; then
    rm -f "$COORD/$SLOT/owner" 2>/dev/null || true
    rmdir "$COORD/$SLOT" 2>/dev/null || true
    SLOT=
  fi
}
trap release EXIT HUP INT TERM
while :; do
  for n in 1 2 3; do
    if mkdir "$COORD/bootslot.$n" 2>/dev/null; then SLOT=bootslot.$n; break; fi
  done
  [ -n "$SLOT" ] && break
  sleep 20
done
printf 'E4 %s %s load-%s\n' "$$" "$(date +%s)" "$name" > "$COORD/$SLOT/owner"
echo "E4-load-$name: took $SLOT"

tools/xnu-boot.sh --fast --boot-args -s \
  --serial-expect '# ' --serial-input "$INPUT" --stop-on 'E4-GATE-42' \
  --secs 600 --out "$OUT" > "$OUT-run.log" 2>&1
rc=$?
release
[ "$rc" -eq 0 ] || fail "boot rc=$rc (see $OUT-run.log)"

serial=$OUT/serial.log
[ -f "$serial" ] || fail "no serial.log"
grep -aq 'BSD root:' "$serial" || fail "never reached BSD root (see $serial)"
grep -aq 'E4-GATE-42' "$serial" || fail "gate marker absent: probe never ran (see $serial)"
if grep -aqE 'panic|Panic|FAULT|fatal trap|Triple fault' "$serial"; then
    grep -aE 'panic|Panic|FAULT|fatal trap|Triple fault' "$serial" | head -5
    fail "panic in guest serial log"
fi

tr -d '\r' < "$serial" > "$TMP/E4-$name-serial.txt"
line=$(grep -a "^E4K $bid " "$TMP/E4-$name-serial.txt" | tail -1)
[ "${line##* }" = YES ] || fail "kext not loaded: got '${line:-no E4K line}'"
line=$(grep -a "^E4C $cls " "$TMP/E4-$name-serial.txt" | tail -1)
[ "${line##* }" = YES ] || fail "class not in IORegistry: got '${line:-no E4C line}'"
done_line=$(grep -a '^E4-DONE ' "$TMP/E4-$name-serial.txt" | tail -1)
echo "E4-load-$name: kext=YES class=YES ${done_line:-E4-DONE missing}"

rm -rf "$OUT/root.img" "$OUT/vars.fd" "$OUT/fat" "$OUT/root"
rm -f "$INPUT" "$TMP/E4-$name-serial.txt"
echo "E4-load-$name: PASS (out=$OUT)"
