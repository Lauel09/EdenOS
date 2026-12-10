#!/bin/sh
# C7 backlog item 1 gate (host-side half): the new default is qcow2 + per-drive
# snapshot, --raw restores the old writable raw path, and every older flag is
# still accepted.  No QEMU, no bootslot -- image-only runs only.
#   The boot half of item 1 is Y4-regfloor.sh + A4-reuse/A4-phase + B4-qcow-gate.
set -u
HERE=$(CDPATH= cd -- "$(dirname -- "$0")" && pwd)
ROOT=$(CDPATH= cd -- "$(dirname -- "$0")/../.." && pwd)
cd "$ROOT" || exit 2
pass=0; fail=0
ok()  { printf '  PASS %s\n' "$1"; pass=$((pass+1)); }
bad() { printf '  FAIL %s: %s\n' "$1" "$2"; fail=$((fail+1)); }
clean() { rm -rf out/C7-def-* out/C7-base.qcow2 out/C7-base.qcow2.stamp; }
trap clean EXIT HUP INT TERM
clean

run() { # $1 = out dir, rest = extra flags
    d=$1; shift
    tools/xnu-boot.sh --image-only --out "$d" "$@" > "$d.run.log" 2>&1
}

echo 'C7 default-image gate (host-side)'
# No image flags: the default must be qcow2.
run out/C7-def-default --qcow2-file out/C7-base.qcow2
h=out/C7-def-default/host.log
grep -q 'root drive format=qcow2 file=out/C7-base.qcow2' "$h" && \
    ok 'default boots from qcow2' || bad 'default qcow2' "$(tail -3 "$h")"
[ -s out/C7-base.qcow2 ] && ok 'default produced qcow2 base' || bad 'default base' 'missing'

# Explicit old flags keep working and mean the same thing as the default.
run out/C7-def-explicit --qcow2 --snapshot --qcow2-file out/C7-base.qcow2
grep -q 'root drive format=qcow2' out/C7-def-explicit/host.log && \
    ok 'explicit --qcow2 --snapshot still works' || bad 'explicit flags' 'no qcow2 drive'

# --raw opts all the way back out, even after an explicit enable in the env.
XNU_BOOT_QCOW2=1 XNU_BOOT_SNAPSHOT=1 \
    run out/C7-def-raw --raw --qcow2-file out/C7-def-raw/root.qcow2
h=out/C7-def-raw/host.log
if grep -q 'root drive format=qcow2' "$h"; then
    bad '--raw opt-out' 'still selected qcow2'
else
    ok '--raw opt-out selects raw HFS'
fi
[ -f out/C7-def-raw/root.qcow2 ] && bad '--raw opt-out' 'still converted qcow2' || \
    ok '--raw opt-out skipped conversion'

# Env opt-out (for scripts that cannot add a flag) agrees with --raw.
XNU_BOOT_RAW=1 run out/C7-def-env --qcow2-file out/C7-def-env/root.qcow2
if grep -q 'root drive format=qcow2' out/C7-def-env/host.log; then
    bad 'XNU_BOOT_RAW=1 opt-out' 'still selected qcow2'
else
    ok 'XNU_BOOT_RAW=1 opt-out selects raw HFS'
fi

# Every pre-C7 flag still parses; --no-reuse-image forces a fresh image.
run out/C7-def-flags --no-reuse-image --reuse-image --no-reuse-image --quick-input \
    --phase-table --pcores --raw --qcow2 --snapshot
grep -q 'IMAGE-ONLY:' out/C7-def-flags/host.log && ok 'old flags still accepted' || \
    bad 'old flags' 'image-only did not finish'

printf 'C7-default gate: %d/%d PASS\n' "$pass" $((pass+fail))
[ "$fail" -eq 0 ]
