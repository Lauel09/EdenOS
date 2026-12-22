#!/bin/sh
# E3 regression floor (COMMON.md §4): drawshot, wsdrawshot, multi-user login.
# E3-named out dirs avoid colliding with other workers; each boot takes and
# releases one shared bootslot, in the foreground, with a wall-clock cap.
set -u
ROOT=$(CDPATH= cd -- "$(dirname -- "$0")/../.." && pwd)
RT=$(CDPATH= cd -- "$ROOT/../../.." && pwd)
COORD=$RT/coord
cd "$ROOT" || exit 1

# --no-build gates in this worktree need the untracked loader artifact.
[ -f "$ROOT/tools/bootloader/BOOTX64.EFI" ] || \
    cp -f "$RT/ravynos/tools/bootloader/BOOTX64.EFI" \
          "$ROOT/tools/bootloader/BOOTX64.EFI" || \
    { echo 'E3-regfloor: no BOOTX64.EFI' >&2; exit 1; }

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
    waited=0
    while :; do
        for n in 1 2 3; do
            if mkdir "$COORD/bootslot.$n" 2>/dev/null; then
                SLOT=bootslot.$n; break
            fi
        done
        [ -n "$SLOT" ] && break
        [ "$waited" -lt 1800 ] || { echo 'E3-regfloor: no bootslot in 1800s' >&2; exit 1; }
        sleep 20; waited=$((waited + 20))
    done
    printf 'E3 %s %s regfloor\n' "$$" "$(date +%s)" > "$COORD/$SLOT/owner"
    echo "E3-regfloor: took $SLOT"
}
run_capped() {
    cap=$1; shift
    if command -v timeout >/dev/null 2>&1; then
        timeout -k 10 "$cap" "$@"
    else
        "$@"
    fi
}

free=$(df -g "$ROOT" | awk 'NR==2{print $4}')
[ "${free:-0}" -ge 10 ] || { echo "E3-regfloor: disk low (${free} GB)" >&2; exit 1; }

FAIL=0
# drawshot.sh pins '^DRAW-EXIT=0'; the guest's serial echo occasionally glues
# the shell echo onto that line ("echoDRAW-EXIT=0"), a known console flake.
# Retry once with a fresh out dir, then report the specific observed logs.
take_slot
draw_rc=0
run_capped 900 sh tools/tests/drawshot.sh out/E3-reg-drawshot \
    > out/E3-reg-drawshot-run.log 2>&1 || draw_rc=$?
release
if [ "$draw_rc" -ne 0 ]; then
    take_slot
    draw_rc=0
    run_capped 900 sh tools/tests/drawshot.sh out/E3-reg-drawshot-retry \
        > out/E3-reg-drawshot-retry-run.log 2>&1 || draw_rc=$?
    release
fi
if [ "$draw_rc" -eq 0 ]; then
    echo 'E3-regfloor: drawshot PASS (out/E3-reg-drawshot)'
else
    echo 'E3-regfloor: drawshot FAIL twice (out/E3-reg-drawshot-run.log, out/E3-reg-drawshot-retry-run.log)' >&2; FAIL=1
fi

take_slot
if run_capped 900 sh tools/tests/wsdrawshot.sh out/E3-reg-wsdrawshot \
        > out/E3-reg-wsdrawshot-run.log 2>&1; then
    echo 'E3-regfloor: wsdrawshot PASS (out/E3-reg-wsdrawshot)'
else
    echo 'E3-regfloor: wsdrawshot FAIL (see out/E3-reg-wsdrawshot-run.log)' >&2; FAIL=1
fi
release

take_slot
if run_capped 900 tools/xnu-boot.sh --no-build --fast \
        --serial-expect 'login: ' \
        --serial-input tools/tests/mu-login-serial.txt \
        --secs 600 --out out/E3-reg-mulogin > out/E3-reg-mulogin-run.log 2>&1 &&
   grep -aq 'MU-SHELL-LATE-56' out/E3-reg-mulogin/serial.log; then
    echo 'E3-regfloor: mu-login PASS (out/E3-reg-mulogin)'
else
    echo 'E3-regfloor: mu-login FAIL (see out/E3-reg-mulogin-run.log)' >&2; FAIL=1
fi
release

find out -mindepth 2 -maxdepth 3 \( -name root.img -o -name vars.fd -o -name fat -o -name root \) \
    -path 'out/E3-reg-*/*' -exec rm -rf {} + 2>/dev/null || true
[ "$FAIL" = 0 ] || { echo 'E3-regfloor: FAILED' >&2; exit 1; }
echo 'E3-regfloor: PASS (drawshot + wsdrawshot + mu-login)'
