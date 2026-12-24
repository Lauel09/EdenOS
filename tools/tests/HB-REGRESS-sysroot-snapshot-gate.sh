#!/bin/sh
# SPDX-License-Identifier: MPL-2.0
# HB-REGRESS-sysroot-snapshot-gate.sh
# Host-only verification gate for STAB-2l (eden-regress.sh APFS CoW sysroot
# snapshot isolation + between-gate /tmp hygiene). Zero VM boots.
#
# Asserts:
#   (a) eden-regress.sh resolves its build sysroot from an APFS CoW snapshot
#       (/tmp/eden-slot-sysroots/nightly-*/sysroot-arm64) created via
#       tools/fleet/slot-sysroot.sh, exports EDEN_REGRESS_SYSROOT (and
#       GATE_SYSROOT_ARM64) to child gates instead of ../build/sysroot-arm64,
#       and cleans the snapshot in an EXIT trap.
#   (b) No sysroot-amd64 snapshot or env var is created/accessed when --arch arm64.
#   (c) Stale /tmp/eden-gate-* and /tmp/eden-regress-logs* dirs older than this
#       run are cleaned between gates while active sibling dirs are preserved.
#   (d) A simulated concurrent rebuild mutating/truncating/unlinking a probe file
#       in canonical ATS.framework mid-run (plus a snapshot-local ATS write) does
#       not cause ENOENT in the child gate and does not leak back to canonical.
#
# Usage:
#   sh tools/tests/HB-REGRESS-sysroot-snapshot-gate.sh [--arch arm64] [--host-only]
set -eu

SCRIPT_DIR=$(CDPATH= cd -- "$(dirname -- "$0")" && pwd -P)
REPO=$(CDPATH= cd -- "$SCRIPT_DIR/../.." && pwd -P)
_BUILD_RAW="${EDEN_BUILD_DIR:-$REPO/../build}"
BUILD_DIR=$(CDPATH= cd -- "$_BUILD_RAW" 2>/dev/null && pwd -P || printf '%s' "$_BUILD_RAW")

while [ $# -gt 0 ]; do
    case "$1" in
        --arch) shift 2 ;;
        --arch=*) shift ;;
        --host-only) shift ;;
        -h|--help)
            echo "Usage: sh tools/tests/HB-REGRESS-sysroot-snapshot-gate.sh [--arch arm64] [--host-only]"
            exit 0
            ;;
        *)
            echo "GATE-FAIL [STAB-2l-sysroot-snapshot]: unknown argument '$1'" >&2
            exit 2
            ;;
    esac
done

REGRESS="$REPO/tools/tests/eden-regress.sh"
SLOT_SYSROOT="$REPO/tools/fleet/slot-sysroot.sh"
CANON_ARM64="$BUILD_DIR/sysroot-arm64"
ATS_REL="System/Library/Frameworks/ApplicationServices.framework/Versions/A/Frameworks/ATS.framework"
CANON_ATS="$CANON_ARM64/$ATS_REL"
SLOT_ROOT="${EDEN_SLOT_SYSROOT_DIR:-/tmp/eden-slot-sysroots}"
TMP_ROOT="${EDEN_REGRESS_TMP_ROOT:-/tmp}"

[ -f "$REGRESS" ] || { echo "GATE-FAIL [STAB-2l]: missing $REGRESS" >&2; exit 1; }
[ -f "$SLOT_SYSROOT" ] || { echo "GATE-FAIL [STAB-2l]: missing $SLOT_SYSROOT" >&2; exit 1; }
[ -d "$CANON_ARM64" ] || { echo "GATE-FAIL [STAB-2l]: missing canonical sysroot $CANON_ARM64" >&2; exit 1; }
[ -d "$CANON_ATS" ] || { echo "GATE-FAIL [STAB-2l]: missing ATS.framework dir $CANON_ATS" >&2; exit 1; }

RUN_TAG="stab2l-$$"
WORK_DIR=$(mktemp -d "$TMP_ROOT/eden-stab2l-work.XXXXXX")
RUN_LOG_DIR="$WORK_DIR/regress-logs"
STATE_DIR="$WORK_DIR/state"
mkdir -p "$RUN_LOG_DIR" "$STATE_DIR"

PROBE_NAME=".stab-2l-ats-probe-$$"
SNAP_LOCAL_NAME=".stab-2l-snap-local-$$"
CANON_PROBE="$CANON_ATS/$PROBE_NAME"
CANON_SNAP_LOCAL="$CANON_ATS/$SNAP_LOCAL_NAME"

STALE_GATE_DIR="$TMP_ROOT/eden-gate-STAB-2l-stale-$$"
STALE_LOG_DIR="$TMP_ROOT/eden-regress-logs-STAB-2l-stale-$$"
ACTIVE_GATE_DIR="$TMP_ROOT/eden-gate-STAB-2l-active-$$"

cleanup() {
    rm -f "$CANON_PROBE" "$CANON_SNAP_LOCAL" 2>/dev/null || true
    rm -rf "$STALE_GATE_DIR" "$STALE_LOG_DIR" "$ACTIVE_GATE_DIR" "$WORK_DIR" 2>/dev/null || true
}
trap cleanup EXIT INT TERM

FAILS=0
emit_check() {
    _key="$1"
    _val="$2"
    echo "CHECK ${_key}: ${_val}"
    if [ "$_val" != "1" ]; then
        FAILS=$((FAILS + 1))
    fi
}

echo "=== [STAB-2l-sysroot-snapshot] Host-only sysroot snapshot & /tmp hygiene gate ==="

# Plant canonical ATS probe file BEFORE eden-regress.sh starts so snapshot clones it.
printf 'STAB_2L_INTACT_PAYLOAD_%s\n' "$$" > "$CANON_PROBE"

# Plant stale dirs (old mtime) and an active sibling dir (live PID + fresh mtime).
mkdir -p "$STALE_GATE_DIR" "$STALE_LOG_DIR" "$ACTIVE_GATE_DIR"
printf 'stale-gate\n' > "$STALE_GATE_DIR/old.img"
printf 'stale-log\n' > "$STALE_LOG_DIR/old.log"
printf '%s\n' "$$" > "$ACTIVE_GATE_DIR/.eden-regress.pid"
printf 'active-gate\n' > "$ACTIVE_GATE_DIR/live.img"
touch -t 202001010000 "$STALE_GATE_DIR/old.img" "$STALE_GATE_DIR"
touch -t 202001010000 "$STALE_LOG_DIR/old.log" "$STALE_LOG_DIR"

# Create a tiny 2-gate probe script and manifest.
PROBE_SCRIPT="$WORK_DIR/probe-gate.sh"
cat > "$PROBE_SCRIPT" <<'EOF'
#!/bin/sh
set -eu
STAGE="$1"
STATE_DIR="$STAB2L_STATE_DIR"
CANON_ARM64="$STAB2L_CANON_ARM64"
ATS_REL="$STAB2L_ATS_REL"
PROBE_NAME="$STAB2L_PROBE_NAME"
SNAP_LOCAL_NAME="$STAB2L_SNAP_LOCAL_NAME"
STALE_GATE_DIR="$STAB2L_STALE_GATE_DIR"
STALE_LOG_DIR="$STAB2L_STALE_LOG_DIR"
ACTIVE_GATE_DIR="$STAB2L_ACTIVE_GATE_DIR"

SNAP_SYSROOT="${EDEN_REGRESS_SYSROOT:-}"
SNAP_ARM64="${GATE_SYSROOT_ARM64:-}"
SNAP_AMD64="${GATE_SYSROOT_AMD64:-}"
SNAP_ID="${EDEN_REGRESS_SNAPSHOT_ID:-}"

if [ "$STAGE" = "gate1" ]; then
    {
        printf 'EDEN_REGRESS_SYSROOT=%s\n' "$SNAP_SYSROOT"
        printf 'GATE_SYSROOT_ARM64=%s\n' "$SNAP_ARM64"
        printf 'GATE_SYSROOT_AMD64=%s\n' "$SNAP_AMD64"
        printf 'EDEN_REGRESS_SNAPSHOT_ID=%s\n' "$SNAP_ID"
        printf 'GATE_OUT=%s\n' "${GATE_OUT:-}"
    } > "$STATE_DIR/gate1.env"

    if [ -n "$SNAP_SYSROOT" ] && [ -d "$SNAP_SYSROOT" ]; then
        printf '1\n' > "$STATE_DIR/snap_exists_midrun"
        _snap_parent=$(dirname "$SNAP_SYSROOT")
        printf '%s\n' "$_snap_parent" > "$STATE_DIR/snap_parent"
        if [ -e "$_snap_parent/sysroot-amd64" ]; then
            printf '1\n' > "$STATE_DIR/amd64_exists_midrun"
        else
            printf '0\n' > "$STATE_DIR/amd64_exists_midrun"
        fi
    else
        printf '0\n' > "$STATE_DIR/snap_exists_midrun"
        printf 'unknown\n' > "$STATE_DIR/amd64_exists_midrun"
    fi

    if [ -n "${GATE_OUT:-}" ]; then
        mkdir -p "$GATE_OUT"
        printf 'gate1-tmp\n' > "$GATE_OUT/gate1_scratch.img"
    fi

    # Concurrent rebuild simulation:
    # 1) Mutate/unlink/truncate the canonical ATS probe file mid-run.
    # 2) Append/truncate a scratch probe file inside the snapshot's ATS path tree.
    # 3) Verify child gate reading snapshot ATS probe never sees ENOENT.
    _canon_probe="$CANON_ARM64/$ATS_REL/$PROBE_NAME"
    _snap_probe="$SNAP_SYSROOT/$ATS_REL/$PROBE_NAME"
    _snap_local="$SNAP_SYSROOT/$ATS_REL/$SNAP_LOCAL_NAME"

    rm -f "$_canon_probe"
    : > "$_canon_probe"
    printf 'CONCURRENT_REBUILD_TRUNCATED\n' >> "$_canon_probe"

    if [ -n "$SNAP_SYSROOT" ] && [ -d "$SNAP_SYSROOT/$ATS_REL" ]; then
        printf 'snap-append\n' >> "$_snap_local"
        : > "$_snap_local"
        printf 'snap-rewritten\n' >> "$_snap_local"
    fi

    if [ -n "$SNAP_SYSROOT" ] && [ -f "$_snap_probe" ]; then
        cat "$_snap_probe" > "$STATE_DIR/gate1_probe_read"
    else
        printf 'ENOENT\n' > "$STATE_DIR/gate1_probe_read"
    fi
elif [ "$STAGE" = "gate2" ]; then
    # Between-gate hygiene assertions observed at start of gate2.
    _g1_out=$(awk -F= '$1=="GATE_OUT"{print $2}' "$STATE_DIR/gate1.env" 2>/dev/null || true)
    if [ -n "$_g1_out" ] && [ ! -e "$_g1_out" ]; then
        printf '1\n' > "$STATE_DIR/gate1_out_cleaned_between"
    else
        printf '0\n' > "$STATE_DIR/gate1_out_cleaned_between"
    fi

    if [ ! -e "$STALE_GATE_DIR" ] && [ ! -e "$STALE_LOG_DIR" ]; then
        printf '1\n' > "$STATE_DIR/stale_cleaned_between"
    else
        printf '0\n' > "$STATE_DIR/stale_cleaned_between"
    fi

    if [ -d "$ACTIVE_GATE_DIR" ] && [ -f "$ACTIVE_GATE_DIR/live.img" ]; then
        printf '1\n' > "$STATE_DIR/active_preserved_between"
    else
        printf '0\n' > "$STATE_DIR/active_preserved_between"
    fi

    _snap_probe="$SNAP_SYSROOT/$ATS_REL/$PROBE_NAME"
    if [ -n "$SNAP_SYSROOT" ] && [ -f "$_snap_probe" ]; then
        cat "$_snap_probe" > "$STATE_DIR/gate2_probe_read"
    else
        printf 'ENOENT\n' > "$STATE_DIR/gate2_probe_read"
    fi
fi
EOF
chmod +x "$PROBE_SCRIPT"

TINY_MANIFEST="$WORK_DIR/tiny-manifest.txt"
cat > "$TINY_MANIFEST" <<EOF
tier1 | STAB-2l-PROBE-1 | arm64 | sh "$PROBE_SCRIPT" gate1
tier1 | STAB-2l-PROBE-2 | arm64 | sh "$PROBE_SCRIPT" gate2
EOF

RUNNER_OUT="$WORK_DIR/runner.stdout"
set +e
EDEN_REGRESS_MANIFEST="$TINY_MANIFEST" \
EDEN_SLOT_SYSROOT_DIR="$SLOT_ROOT" \
EDEN_REGRESS_TMP_ROOT="$TMP_ROOT" \
STAB2L_STATE_DIR="$STATE_DIR" \
STAB2L_CANON_ARM64="$CANON_ARM64" \
STAB2L_ATS_REL="$ATS_REL" \
STAB2L_PROBE_NAME="$PROBE_NAME" \
STAB2L_SNAP_LOCAL_NAME="$SNAP_LOCAL_NAME" \
STAB2L_STALE_GATE_DIR="$STALE_GATE_DIR" \
STAB2L_STALE_LOG_DIR="$STALE_LOG_DIR" \
STAB2L_ACTIVE_GATE_DIR="$ACTIVE_GATE_DIR" \
    sh "$REGRESS" --tier tier1 --arch arm64 --filter STAB-2l-PROBE --log-dir "$RUN_LOG_DIR" \
    >"$RUNNER_OUT" 2>&1
RUNNER_RC=$?
set -e

echo "--- eden-regress.sh output ---"
cat "$RUNNER_OUT"
echo "--- end eden-regress.sh output (rc=$RUNNER_RC) ---"

# Parse observed gate1 environment
OBS_SYSROOT=""
OBS_GATE_ARM64=""
OBS_GATE_AMD64=""
OBS_SNAP_ID=""
if [ -f "$STATE_DIR/gate1.env" ]; then
    OBS_SYSROOT=$(awk -F= '$1=="EDEN_REGRESS_SYSROOT"{print $2}' "$STATE_DIR/gate1.env" || true)
    OBS_GATE_ARM64=$(awk -F= '$1=="GATE_SYSROOT_ARM64"{print $2}' "$STATE_DIR/gate1.env" || true)
    OBS_GATE_AMD64=$(awk -F= '$1=="GATE_SYSROOT_AMD64"{print $2}' "$STATE_DIR/gate1.env" || true)
    OBS_SNAP_ID=$(awk -F= '$1=="EDEN_REGRESS_SNAPSHOT_ID"{print $2}' "$STATE_DIR/gate1.env" || true)
fi

# (a) Snapshot sysroot resolution, non-canonical path, and EXIT trap cleanup
_a_resolved=0
case "$OBS_SYSROOT" in
    "$SLOT_ROOT"/nightly-*/sysroot-arm64)
        if [ "$OBS_SYSROOT" != "$CANON_ARM64" ] && [ "$OBS_GATE_ARM64" = "$OBS_SYSROOT" ] \
            && [ "$(cat "$STATE_DIR/snap_exists_midrun" 2>/dev/null || echo 0)" = "1" ]; then
            _a_resolved=1
        fi
        ;;
esac
emit_check "a_snapshot_sysroot_resolved" "$_a_resolved"

_a_cleaned=0
if [ "$_a_resolved" = "1" ] && [ -f "$STATE_DIR/snap_parent" ]; then
    _snap_parent=$(cat "$STATE_DIR/snap_parent")
    if [ ! -e "$OBS_SYSROOT" ] && [ ! -e "$_snap_parent" ]; then
        _a_cleaned=1
    fi
fi
emit_check "a_snapshot_cleaned_on_exit" "$_a_cleaned"

# (b) No sysroot-amd64 creation or env export when --arch arm64
_b_no_amd64=0
if [ "$_a_resolved" = "1" ] \
    && [ -z "$OBS_GATE_AMD64" ] \
    && [ "$(cat "$STATE_DIR/amd64_exists_midrun" 2>/dev/null || echo 1)" = "0" ] \
    && ! grep -q "sysroot-amd64" "$RUNNER_OUT"; then
    _b_no_amd64=1
fi
emit_check "b_no_amd64_when_arm64" "$_b_no_amd64"

# (c) Between-gate /tmp hygiene: stale dirs cleaned, per-gate dir cleaned, active dir preserved
_c_stale_between=0
if [ "$(cat "$STATE_DIR/stale_cleaned_between" 2>/dev/null || echo 0)" = "1" ] \
    && [ ! -e "$STALE_GATE_DIR" ] \
    && [ ! -e "$STALE_LOG_DIR" ]; then
    _c_stale_between=1
fi
emit_check "c_stale_tmp_cleaned_between_gates" "$_c_stale_between"

_c_gate_out_between=0
if [ "$(cat "$STATE_DIR/gate1_out_cleaned_between" 2>/dev/null || echo 0)" = "1" ]; then
    _c_gate_out_between=1
fi
emit_check "c_own_gate_out_cleaned_between_gates" "$_c_gate_out_between"

_c_active_kept=0
if [ "$(cat "$STATE_DIR/active_preserved_between" 2>/dev/null || echo 0)" = "1" ] \
    && [ -d "$ACTIVE_GATE_DIR" ] && [ -f "$ACTIVE_GATE_DIR/live.img" ]; then
    _c_active_kept=1
fi
emit_check "c_active_sibling_preserved" "$_c_active_kept"

# (d) Concurrent rebuild probe: zero ENOENT, original payload intact, no leak back to canonical
EXPECTED_PAYLOAD="STAB_2L_INTACT_PAYLOAD_$$"
_g1_read=$(cat "$STATE_DIR/gate1_probe_read" 2>/dev/null || echo "MISSING")
_g2_read=$(cat "$STATE_DIR/gate2_probe_read" 2>/dev/null || echo "MISSING")
_d_concurrent=0
if [ "$_g1_read" = "$EXPECTED_PAYLOAD" ] \
    && [ "$_g2_read" = "$EXPECTED_PAYLOAD" ] \
    && [ ! -e "$CANON_SNAP_LOCAL" ]; then
    _d_concurrent=1
fi
emit_check "d_concurrent_rebuild_no_enoent" "$_d_concurrent"

_runner_ok=0
if [ "$RUNNER_RC" -eq 0 ] && grep -q "passed=2/2 failed=0" "$RUNNER_OUT"; then
    _runner_ok=1
fi
emit_check "runner_exit_pass_2of2" "$_runner_ok"

echo "FAILS=$FAILS"
if [ "$FAILS" -ne 0 ]; then
    echo "GATE-FAIL [STAB-2l-sysroot-snapshot]: $FAILS check(s) failed" >&2
    exit 1
fi
echo "STAB-2l-SYSROOT-SNAPSHOT-GATE: PASS (snapshot_id=$OBS_SNAP_ID)"
