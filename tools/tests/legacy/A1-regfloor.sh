#!/bin/sh
# A1 COMMON.md section 4 regression floor, each boot under a shared bootslot:
#   drawshot (CoreGraphics pixels), wsdrawshot (WS compositor), multi-user login.
set -u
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
        if mkdir "$COORD/bootslot.3" 2>/dev/null; then SLOT=bootslot.3; break; fi
        sleep 5
    done
    echo "A1 $(date +%s) regfloor" > "$COORD/$SLOT/owner"
    echo "A1-regfloor: took $SLOT"
}
scratch_clean() {
    rm -rf "$1/root.img" "$1/vars.fd" "$1/fat" "$1/root"
}

FAIL=0
take_slot
if XNU_BOOT_FAST=1 sh tools/tests/drawshot.sh out/A1-reg-drawshot > out/A1-reg-drawshot-run.log 2>&1; then
    echo "A1-regfloor: drawshot PASS (out/A1-reg-drawshot)"
else
    echo "A1-regfloor: drawshot FAIL" >&2; FAIL=1
fi
scratch_clean out/A1-reg-drawshot
release

take_slot
if XNU_BOOT_FAST=1 sh tools/tests/wsdrawshot.sh out/A1-reg-wsdrawshot > out/A1-reg-wsdrawshot-run.log 2>&1; then
    echo "A1-regfloor: wsdrawshot PASS (out/A1-reg-wsdrawshot)"
else
    echo "A1-regfloor: wsdrawshot FAIL" >&2; FAIL=1
fi
scratch_clean out/A1-reg-wsdrawshot
release

take_slot
if XNU_BOOT_FAST=1 tools/xnu-boot.sh --no-build \
        --serial-expect 'login: ' \
        --serial-input tools/tests/mu-login-serial.txt \
        --stop-on 'MU-SHELL-LATE-56' \
        --secs 600 --out out/A1-reg-mulogin > out/A1-reg-mulogin-run.log 2>&1 &&
   grep -aq 'MU-SHELL-LATE-56' out/A1-reg-mulogin/serial.log; then
    echo "A1-regfloor: mu-login PASS (out/A1-reg-mulogin)"
else
    echo "A1-regfloor: mu-login FAIL" >&2; FAIL=1
fi
scratch_clean out/A1-reg-mulogin
release
exit $FAIL
