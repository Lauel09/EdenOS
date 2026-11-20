#!/bin/sh
# w3-regfloor.sh -- COMMON.md section 4 regression floor for W3:
#   * tools/tests/drawshot.sh (CoreGraphics pixel proof)
#   * multi-user login boot with mu-login-serial.txt (--serial-expect 'login: ')
# Each xnu-boot takes a shared bootslot and always releases it (COMMON section 2).
set -u
HERE=$(CDPATH= cd -- "$(dirname -- "$0")" && pwd)
ROOT=$(CDPATH= cd -- "$HERE/../.." && pwd)
COORD=$(CDPATH= cd -- "$ROOT/../../.." && pwd)/coord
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
    printf 'W3 %s %s\n' "$$" "$(date +%s)" > "$COORD/$SLOT/owner"
    printf 'w3-regfloor: took %s\n' "$SLOT"
}

FAIL=0

# 1. drawshot (uses its own out dir)
take_slot
printf 'w3-regfloor: drawshot start %s\n' "$(date +%s)"
if sh tools/tests/drawshot.sh out/W3-drawshot > out/W3-drawshot-run.log 2>&1; then
    printf 'w3-regfloor: drawshot PASS (out/W3-drawshot)\n'
else
    printf 'w3-regfloor: drawshot FAIL (see out/W3-drawshot-run.log)\n' >&2
    FAIL=1
fi
release

# 2. multi-user login
take_slot
printf 'w3-regfloor: mu-login start %s\n' "$(date +%s)"
if tools/xnu-boot.sh --no-build \
        --serial-expect 'login: ' \
        --serial-input tools/tests/mu-login-serial.txt \
        --secs 240 --out out/W3-mulogin > out/W3-mulogin-run.log 2>&1 &&
   grep -aq 'MU-SHELL-LATE-56' out/W3-mulogin/serial.log; then
    printf 'w3-regfloor: mu-login PASS (out/W3-mulogin)\n'
else
    printf 'w3-regfloor: mu-login FAIL (see out/W3-mulogin-run.log)\n' >&2
    FAIL=1
fi
release

# Keep logs/screenshots; free bulky boot images.
rm -rf out/W3-mulogin/root.img out/W3-mulogin/vars.fd out/W3-mulogin/fat out/W3-mulogin/root
rm -rf out/W3-drawshot/root.img out/W3-drawshot/vars.fd out/W3-drawshot/fat out/W3-drawshot/root

[ "$FAIL" = 0 ] || { printf 'w3-regfloor: FAILED\n' >&2; exit 1; }
printf 'w3-regfloor: PASS (both regression-floor boots)\n'
