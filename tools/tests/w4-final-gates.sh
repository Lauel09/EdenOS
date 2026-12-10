#!/bin/sh
# W4 final gates (one shared boot slot, released at the end):
#   * item 6 window-info host-vs-guest probe
#   * regression floor: drawshot, wsdrawshot, multi-user login
# The item-4 CGS probe runs in w4-cgs-probe.sh (same pattern, separate boot).
set -u
ROOT=$(CDPATH= cd -- "$(dirname -- "$0")/../.." && pwd)
cd "$ROOT" || exit 1
# Worktree root is $RT/wt/W4/ravynos (two levels below $RT); the main
# checkout is $RT/ravynos (one level below $RT).
COORD=$ROOT/../coord
[ -d "$COORD" ] || COORD=$(sh "$ROOT/tools/find-rt.sh" "$ROOT")/coord
slot=""
until { if mkdir "$COORD/bootslot.1" 2>/dev/null; then slot=1;
       elif mkdir "$COORD/bootslot.2" 2>/dev/null; then slot=2; fi
       [ -n "$slot" ]; } do sleep 20; done
echo W4 > "$COORD/bootslot.$slot/owner"
cleanup() { rm -f "$COORD/bootslot.$slot/owner"; rmdir "$COORD/bootslot.$slot" 2>/dev/null || true; }
trap cleanup EXIT INT TERM
echo "W4 final gates: holding boot slot $slot"

FAIL=0
note() { printf 'w4-final: %s\n' "$*"; }
gate() { # label command...
    label=$1; shift
    note "START $label"
    if "$@"; then note "PASS $label"; else note "FAIL $label"; FAIL=1; fi
}

# Item 6: CGWindow key strings host vs guest.
W4_NO_SLOT=1; export W4_NO_SLOT
gate windowinfo-probe sh tools/tests/w4-windowinfo-probe.sh
unset W4_NO_SLOT

# Regression floor (COMMON.md section 4).
gate drawshot        sh tools/tests/drawshot.sh out/W4-drawshot
gate wsdrawshot      sh tools/tests/wsdrawshot.sh out/W4-wsdrawshot
gate multiuser-login sh tools/xnu-boot.sh \
    --serial-expect 'login: ' \
    --serial-input tools/tests/mu-login-serial.txt \
    --stop-on 'MU-LOGIN-OK' \
    --secs 600 --out out/W4-mulogin

# Keep logs/serial/ppm, drop bulky image sidecars (disk discipline).
for d in out/W4-probe out/W4-wininfo out/W4-drawshot out/W4-wsdrawshot out/W4-mulogin; do
    rm -rf "$d/root.img" "$d/vars.fd" "$d/fat" "$d/root" 2>/dev/null || true
done

note "out dirs: out/W4-probe out/W4-wininfo out/W4-drawshot out/W4-wsdrawshot out/W4-mulogin"
[ "$FAIL" -eq 0 ] || { note "FAILED"; exit 1; }
note "ALL W4 FINAL GATES PASSED"
