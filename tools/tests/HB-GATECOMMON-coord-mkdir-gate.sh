#!/bin/sh
# SPDX-License-Identifier: MPL-2.0
# HB-GATECOMMON-coord-mkdir-gate.sh
# Tier 0 host-only gate (BUILD-AUDIT-515 review finding 1):
# Verifies that gate_init creates $GATE_COORD unconditionally (even when
# GATE_REQUIRE_TC=0 on a clean clone with no ../coord) and that
# gate_acquire_lock and bootslot.N acquisition succeed without deadlocking.
#
# Usage:
#   sh tools/tests/HB-GATECOMMON-coord-mkdir-gate.sh [--host-only] [--arch arm64|amd64|both]

set -eu

SCRIPT_DIR=$(CDPATH= cd -- "$(dirname -- "$0")" && pwd -P)
REPO_ROOT=$(CDPATH= cd -- "$SCRIPT_DIR/../.." && pwd -P)

while [ "$#" -gt 0 ]; do
    case "$1" in
        --host-only) shift ;;
        --arch) [ "$#" -ge 2 ] || exit 1; shift 2 ;;
        --arch=*) shift ;;
        -h|--help)
            echo "Usage: $0 [--host-only] [--arch arm64|amd64|both]"
            exit 0
            ;;
        *)
            echo "GATE-FAIL [GATECOMMON-coord-mkdir]: Unknown argument: $1" >&2
            exit 1
            ;;
    esac
done

SANDBOX=$(mktemp -d "${TMPDIR:-/tmp}/ba515-clean.XXXXXX")
WT_DIR="$SANDBOX/EdenOS"
FAILS=0

cleanup() {
    _rc=$?
    if [ -d "$WT_DIR" ]; then
        git -C "$REPO_ROOT" worktree remove --force "$WT_DIR" >/dev/null 2>&1 || true
    fi
    rm -rf "$SANDBOX"
    exit "$_rc"
}
trap cleanup EXIT INT TERM HUP

echo "=== [GATECOMMON-coord-mkdir] Creating fresh clean worktree (no ../coord) ==="
git -C "$REPO_ROOT" worktree add --detach --no-checkout "$WT_DIR" HEAD >/dev/null 2>&1
git -C "$WT_DIR" checkout HEAD -- tools/tests/lib/gate-common.sh >/dev/null 2>&1

# Overlay the working-tree gate-common.sh under test into the clean worktree.
cp -f "$REPO_ROOT/tools/tests/lib/gate-common.sh" "$WT_DIR/tools/tests/lib/gate-common.sh"

if [ -e "$SANDBOX/coord" ]; then
    echo "CHECK clean_worktree_no_coord: 0"
    FAILS=$((FAILS + 1))
else
    echo "CHECK clean_worktree_no_coord: 1"
fi

# Run gate_init + bootslot mkdir + gate_acquire_lock under GATE_REQUIRE_TC=0
# with a 5s watchdog so an unfixed gate_acquire_lock fails fast instead of hanging.
PROBE_LOG="$SANDBOX/probe.log"
PROBE_RC=0
/usr/bin/python3 - "$WT_DIR" "$SANDBOX" "$PROBE_LOG" <<'PY' || PROBE_RC=$?
import os, subprocess, sys

wt_dir, sandbox, log_path = sys.argv[1:4]
env = os.environ.copy()
for k in ("EDEN_COORD_DIR", "EDEN_BUILDLOCK", "EDEN_BUILD_DIR", "GATE_OUT"):
    env.pop(k, None)
env["GATE_REQUIRE_TC"] = "0"

script = r'''
set -eu
. ./tools/tests/lib/gate-common.sh
gate_init "GATECOMMON-coord-mkdir-probe" --host-only
echo "PROBE_GATE_COORD=$GATE_COORD"
if [ -d "$GATE_COORD" ]; then
    echo "CHECK gate_coord_created: 1"
else
    echo "CHECK gate_coord_created: 0"
    exit 1
fi
if mkdir "$GATE_COORD/bootslot.1" 2>/dev/null; then
    echo "CHECK bootslot_mkdir: 1"
    rmdir "$GATE_COORD/bootslot.1"
else
    echo "CHECK bootslot_mkdir: 0"
    exit 1
fi
gate_acquire_lock
if [ -f "$GATE_LOCK/owner" ]; then
    echo "CHECK gate_acquire_lock: 1"
else
    echo "CHECK gate_acquire_lock: 0"
    exit 1
fi
gate_release_lock
if [ ! -e "$GATE_LOCK" ]; then
    echo "CHECK gate_release_lock: 1"
else
    echo "CHECK gate_release_lock: 0"
    exit 1
fi
'''

with open(log_path, "wb") as lf:
    try:
        p = subprocess.run(
            ["sh", "-c", script],
            cwd=wt_dir,
            env=env,
            stdout=lf,
            stderr=subprocess.STDOUT,
            timeout=5,
        )
        sys.exit(p.returncode)
    except subprocess.TimeoutExpired:
        lf.write(b"CHECK gate_acquire_lock_timeout: 0 (timed out after 5s)\n")
        sys.exit(124)
PY

cat "$PROBE_LOG"
if [ "$PROBE_RC" -ne 0 ]; then
    echo "CHECK clean_clone_gate_init_and_lock: 0 (rc=$PROBE_RC)"
    FAILS=$((FAILS + 1))
else
    echo "CHECK clean_clone_gate_init_and_lock: 1"
fi

# Also verify gate_acquire_lock does not spin forever if EDEN_BUILDLOCK points
# into a nonexistent parent directory.
LOCK_LOG="$SANDBOX/lock-parent.log"
LOCK_RC=0
/usr/bin/python3 - "$WT_DIR" "$SANDBOX" "$LOCK_LOG" <<'PY' || LOCK_RC=$?
import os, subprocess, sys

wt_dir, sandbox, log_path = sys.argv[1:4]
env = os.environ.copy()
for k in ("EDEN_COORD_DIR", "EDEN_BUILD_DIR", "GATE_OUT"):
    env.pop(k, None)
env["GATE_REQUIRE_TC"] = "0"
env["EDEN_BUILDLOCK"] = os.path.join(sandbox, "missing-lock-parent", "buildlock")

script = r'''
set -eu
. ./tools/tests/lib/gate-common.sh
gate_init "GATECOMMON-lock-parent-probe" --host-only
gate_acquire_lock
[ -f "$GATE_LOCK/owner" ]
gate_release_lock
[ ! -e "$GATE_LOCK" ]
'''

with open(log_path, "wb") as lf:
    try:
        p = subprocess.run(
            ["sh", "-c", script],
            cwd=wt_dir,
            env=env,
            stdout=lf,
            stderr=subprocess.STDOUT,
            timeout=5,
        )
        sys.exit(p.returncode)
    except subprocess.TimeoutExpired:
        lf.write(b"TIMEOUT waiting for gate_acquire_lock on missing parent\n")
        sys.exit(124)
PY

if [ "$LOCK_RC" -ne 0 ]; then
    cat "$LOCK_LOG" >&2 || true
    echo "CHECK custom_lock_missing_parent: 0 (rc=$LOCK_RC)"
    FAILS=$((FAILS + 1))
else
    echo "CHECK custom_lock_missing_parent: 1"
fi

echo "CHECK fails: $FAILS"
if [ "$FAILS" -ne 0 ]; then
    echo "HB-GATECOMMON-COORD-MKDIR-GATE-FAIL fails=$FAILS" >&2
    exit 1
fi
echo "HB-GATECOMMON-COORD-MKDIR-GATE-PASS fails=0"
exit 0
