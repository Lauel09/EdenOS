#!/bin/sh
# X3 regression floor (COMMON.md section 4):
#   * CoreGraphics pixel-draw proof (drawshot) with --secs 600
#   * multi-user login boot with mu-login-serial.txt (--serial-expect 'login: ')
# Each boot takes/releases a shared bootslot lock.  The 600 s timeout is the
# COMMON requirement under the 5-worker load; drawshot.sh hard-codes 240 s.
set -u
HERE=$(CDPATH= cd -- "$(dirname -- "$0")" && pwd)
ROOT=$(CDPATH= cd -- "$(dirname -- "$0")/../.." && pwd)
COORD=$(sh "$ROOT/tools/find-rt.sh" "$ROOT")/coord
cd "$ROOT" || exit 1

SLOT=
release() {
    if [ -n "$SLOT" ]; then
        rm -f "$COORD/$SLOT/owner" 2>/dev/null || true
        rmdir "$COORD/$SLOT" 2>/dev/null || true
        SLOT=
    fi
}
trap release EXIT HUP INT TERM
take_slot() {
    while :; do
        if mkdir "$COORD/bootslot.1" 2>/dev/null; then SLOT=bootslot.1; break; fi
        if mkdir "$COORD/bootslot.2" 2>/dev/null; then SLOT=bootslot.2; break; fi
        sleep 20
    done
    printf 'X3 %s\n' "$(date +%s)" > "$COORD/$SLOT/owner"
}

FAIL=0

# 1. drawshot (CoreGraphics pixel proof)
take_slot
tools/xnu-boot.sh --boot-args -s \
    --serial-input tools/tests/drawshot-serial.txt \
    --stop-on '^DRAW-EXIT' \
    --screendump 'out/X3-drawshot/draw.ppm@D14-DRAW-FB-OK' \
    --secs 600 --out out/X3-drawshot > out/X3-drawshot-run.log 2>&1 || true
if grep -a -q '^DRAW-EXIT=0' out/X3-drawshot/serial.log 2>/dev/null &&
   python3 tools/fbcheck.py out/X3-drawshot/draw.ppm \
       --expect 80,620,96,96=ff0000:0.95 \
       --expect 1100,100,100,100=0000ff:0.95; then
    echo 'X3-regfloor: drawshot PASS (out/X3-drawshot)'
else
    echo 'X3-regfloor: drawshot FAIL' >&2
    FAIL=1
fi
release

# 2. multi-user login
take_slot
tools/xnu-boot.sh --no-build \
    --serial-expect 'login: ' \
    --serial-input tools/tests/mu-login-serial.txt \
    --secs 600 --out out/X3-mulogin > out/X3-mulogin-run.log 2>&1 || true
if grep -a -q 'MU-SHELL-LATE-56' out/X3-mulogin/serial.log 2>/dev/null; then
    echo 'X3-regfloor: mu-login PASS (out/X3-mulogin)'
else
    echo 'X3-regfloor: mu-login FAIL' >&2
    FAIL=1
fi
release

# Keep logs/screenshots; free bulky boot images.
for d in X3-drawshot X3-mulogin; do
    rm -rf "out/$d/root.img" "out/$d/vars.fd" "out/$d/fat" "out/$d/root"
done

[ "$FAIL" = 0 ] || { echo 'X3-regfloor: FAILED' >&2; exit 1; }
echo 'X3-regfloor: PASS (both regression-floor boots)'
