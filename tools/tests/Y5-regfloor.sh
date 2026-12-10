#!/bin/sh
# Y5 regression floor: drawshot, wsdrawshot and a multi-user login boot, all
# under one shared bootslot lock, using the private build/sysroot.
set -u
HERE=$(CDPATH= cd -- "$(dirname -- "$0")" && pwd)
ROOT=$(CDPATH= cd -- "$HERE/../.." && pwd)
COORD=$(sh "$ROOT/tools/find-rt.sh" "$ROOT")/coord
cd "$ROOT" || exit 2

SLOT=""
cleanup() {
    if [ -n "$SLOT" ]; then
        rm -f "$COORD/$SLOT/owner"; rmdir "$COORD/$SLOT" 2>/dev/null || true
    fi
    for o in out/Y5-drawshot out/Y5-wsdrawshot out/Y5-mulogin; do
        rm -rf "$ROOT/$o/root.img" "$ROOT/$o/vars.fd" "$ROOT/$o/fat" "$ROOT/$o/root" 2>/dev/null || true
    done
}
trap cleanup EXIT HUP INT TERM

until mkdir "$COORD/bootslot.1" 2>/dev/null \
   || mkdir "$COORD/bootslot.2" 2>/dev/null \
   || mkdir "$COORD/bootslot.3" 2>/dev/null; do sleep 20; done
for n in 1 2 3; do
    if [ ! -f "$COORD/bootslot.$n/owner" ] 2>/dev/null; then
        SLOT=bootslot.$n; echo "Y5 $(date +%s)" > "$COORD/$SLOT/owner"; break
    fi
done
[ -n "$SLOT" ] || { echo "Y5-regfloor: no free slot" >&2; exit 2; }

rc=0
sh tools/tests/drawshot.sh out/Y5-drawshot || rc=1
sh tools/tests/wsdrawshot.sh out/Y5-wsdrawshot || rc=1
sh tools/xnu-boot.sh --fast --serial-expect 'login: ' \
    --serial-input tools/tests/mu-login-serial.txt \
    --stop-on '^MU-SHELL-LATE-56' --secs 600 \
    --out out/Y5-mulogin > out/Y5-mulogin-run.log 2>&1 || rc=1
grep -a -q 'MU-SHELL-LATE-56' out/Y5-mulogin/serial.log || rc=1
echo "Y5-REGFLOOR: $([ $rc -eq 0 ] && echo PASS || echo FAIL)"
exit $rc
