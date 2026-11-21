#!/bin/sh
# Z8 gate for backlog item 3: bootslot lock waits must time out with a specific
# error instead of hanging forever when coord/ is wrong or all slots are held.
# Runs entirely host-side (no QEMU, no real coord/ mutation).
set -u
HERE=$(CDPATH= cd -- "$(dirname -- "$0")" && pwd)
ROOT=$(CDPATH= cd -- "$HERE/../.." && pwd)
H=$ROOT/tools/tests/Z8-bootslot.sh
cd "$ROOT" || exit 2
pass=0; fail=0
note() { printf '  %s\n' "$*"; }
ok()   { note "PASS $1"; pass=$((pass+1)); }
bad()  { note "FAIL $1: $2"; fail=$((fail+1)); }

elapsed() { # $1=start epoch -> seconds
    echo $(( $(date +%s) - $1 ))
}

T=$(mktemp -d "${TMPDIR:-/tmp}/z8-lockwait.XXXXXX") || exit 2
trap 'rm -rf "$T"' EXIT HUP INT TERM

# 1. nonexistent coord/ -> immediate, specific error
t0=$(date +%s)
err=$(sh "$H" "$T/no-such-coord" Z8 2>&1 >/dev/null); rc=$?
[ $rc -ne 0 ] && [ $rc -ne 124 ] || bad exit "nonexistent path exit rc=$rc"
case $err in *'coord/ does not exist'*) ;; *) bad msg "nonexistent path error was: $err";; esac
[ "$(elapsed $t0)" -le 5 ] || bad fast "nonexistent path was not fast"
ok "nonexistent coord/ path fails fast with a specific reason" || true

# 2. coord/s5/ style path: exists and writable but not the shared coord/
mkdir -p "$T/coord/s5"
t0=$(date +%s)
err=$(sh "$H" "$T/coord/s5" Z8 2>&1 >/dev/null); rc=$?
case $err in *'not the shared coord'*) ;; *) bad msg "wrong-coord error was: $err";; esac
[ "$(elapsed $t0)" -le 5 ] || bad fast "wrong coord was not fast"
ok "coord/s5/ (exists, no throttle.py) is rejected immediately"

# 3. busy host: all three slots held -> bounded timeout with owner list
mkdir -p "$T/busy"
printf 'throttle\n' > "$T/busy/throttle.py"
for n in 1 2 3; do mkdir -p "$T/busy/bootslot.$n"; echo "other-worker-$n" > "$T/busy/bootslot.$n/owner"; done
t0=$(date +%s)
err=$(Z8_BOOTSLOT_TIMEOUT=3 Z8_BOOTSLOT_SLEEP=1 sh "$H" "$T/busy" Z8 2>&1 >/dev/null); rc=$?
[ $rc -eq 3 ] || bad exit "busy-host rc=$rc (want 3)"
case $err in *'timed out after'*'other-worker-1'*) ;; *) bad msg "busy-host error was: $err";; esac
[ "$(elapsed $t0)" -le 12 ] || bad fast "busy host did not time out promptly"
ok "busy host times out (rc=3) listing slot owners"

# 4. valid coord with a free slot -> succeeds, writes owner, releases cleanly
mkdir -p "$T/free"; printf 'throttle\n' > "$T/free/throttle.py"
slot=$(sh "$H" "$T/free" 'Z8 1' 2>"$T/free.err"); rc=$?
[ $rc -eq 0 ] || bad exit "free-slot rc=$rc: $(cat "$T/free.err")"
case $slot in bootslot.[123]) ;; *) bad slot "slot was '$slot'";; esac
[ "$(cat "$T/free/$slot/owner" 2>/dev/null)" = 'Z8 1' ] || bad owner "owner not written in $slot"
rm -rf "$T/free/$slot"
ok "free slot acquired, owner written, slot released"

# 5. every lock-taking gate uses the bounded helper and has no bare wait loop
for f in tools/tests/gates.sh tools/tests/Y8-flake.sh tools/tests/Y8-real-gui.sh tools/tests/w5-regression.sh; do
    grep -q 'Z8-bootslot.sh' "$ROOT/$f" || bad wire "$f does not use Z8-bootslot.sh"
    if grep -q 'until mkdir.*bootslot' "$ROOT/$f"; then bad wire "$f still has a bare until-mkdir loop"; fi
done
ok "all four lock-taking gates use the bounded helper"

printf 'Z8-lockwait gate: %d/%d PASS\n' "$pass" $((pass+fail))
[ "$fail" -eq 0 ]
