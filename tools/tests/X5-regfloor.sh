#!/bin/sh
# X5-regfloor.sh -- COMMON.md section 4 regression floor for X5:
#   * tools/tests/drawshot.sh (CoreGraphics pixel proof)
#   * multi-user login boot with mu-login-serial.txt (--serial-expect 'login: ')
# Each boot takes a shared bootslot and always releases it.
set -u
HERE=$(CDPATH= cd -- "$(dirname -- "$0")" && pwd)
ROOT=$(CDPATH= cd -- "$HERE/../.." && pwd)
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
        echo "X5 regfloor: waiting for bootslot"
        sleep 20
    done
    printf 'X5 %s\n' "$(date +%s)" > "$COORD/$SLOT/owner"
}

FAIL=0

# 1. drawshot
take_slot
echo "X5 regfloor: drawshot start $(date +%s)"
if sh tools/tests/drawshot.sh out/X5-drawshot > out/X5-drawshot-run.log 2>&1; then
    echo "X5 regfloor: drawshot PASS (out/X5-drawshot)"
else
    echo "X5 regfloor: drawshot FAIL (see out/X5-drawshot-run.log)" >&2
    FAIL=1
fi
release

# 2. multi-user login
take_slot
echo "X5 regfloor: mu-login start $(date +%s)"
if tools/xnu-boot.sh --no-build \
        --serial-expect 'login: ' \
        --serial-input tools/tests/mu-login-serial.txt \
        --secs 600 --out out/X5-mulogin > out/X5-mulogin-run.log 2>&1 &&
   grep -aq 'MU-SHELL-LATE-56' out/X5-mulogin/serial.log; then
    echo "X5 regfloor: mu-login PASS (out/X5-mulogin)"
else
    echo "X5 regfloor: mu-login FAIL (see out/X5-mulogin-run.log)" >&2
    FAIL=1
fi
release

# Keep logs; free bulky boot images (disk < 20 GB).
rm -rf out/X5-drawshot/root.img out/X5-drawshot/vars.fd out/X5-drawshot/fat out/X5-drawshot/root
rm -rf out/X5-mulogin/root.img out/X5-mulogin/vars.fd out/X5-mulogin/fat out/X5-mulogin/root

[ "$FAIL" = 0 ] || { echo "X5 regfloor: FAILED" >&2; exit 1; }
echo "X5 regfloor: PASS (both regression-floor boots)"
