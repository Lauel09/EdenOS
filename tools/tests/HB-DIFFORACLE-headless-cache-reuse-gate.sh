#!/bin/sh
# SPDX-License-Identifier: MPL-2.0
# HB-DIFFORACLE-headless-cache-reuse-gate.sh
# Host-only tier0 gate for STAB-2j default host-oracle cache reuse in headless runs.
#
# Verifies:
#   (a) oracle-cache-warmup.sh refuses to run outside Aqua and fills N entries in Aqua
#   (b) headless diff-oracle.sh run-host WITHOUT --cache-key reuses the warmed entry PASS
#       and fails loudly with HOST-ORACLE-CACHE MISS key=<derived> on cache miss
#   (c) tampering with the derived cache file or probe hash still fails loudly
#
# Usage:
#   sh tools/tests/HB-DIFFORACLE-headless-cache-reuse-gate.sh [--host-only]
set -eu

SCRIPT_DIR=$(CDPATH= cd -- "$(dirname -- "$0")" && pwd -P)
GATE_REQUIRE_TC=0
. "$SCRIPT_DIR/lib/gate-common.sh"

GATE_OUT_DEFAULT="/tmp/eden-gate-DIFFORACLE-headless-cache-reuse"
GATE_OUT="${GATE_OUT:-$GATE_OUT_DEFAULT}"
gate_init "DIFFORACLE-headless-cache-reuse" "$@"

ORACLE="$GATE_ROOT/tools/tests/diff-oracle.sh"
WARMUP="$GATE_ROOT/tools/tests/oracle-cache-warmup.sh"
REGRESS="$GATE_ROOT/tools/tests/eden-regress.sh"
COREMIDI_PROBE="$GATE_ROOT/tools/tests/apitests/coremidi/coremidi_parity_test.c"
UTTYPE_PROBE="$GATE_ROOT/tools/tests/apitests/uniformtypeidentifiers/app_shared_uttype_test.m"
HOST_SDK=$(xcrun --show-sdk-path)

[ -f "$ORACLE" ] || gate_die "Missing diff-oracle.sh: $ORACLE"
[ -f "$WARMUP" ] || gate_die "Missing oracle-cache-warmup.sh: $WARMUP"
[ -f "$REGRESS" ] || gate_die "Missing eden-regress.sh: $REGRESS"
[ -f "$COREMIDI_PROBE" ] || gate_die "Missing CoreMIDI probe: $COREMIDI_PROBE"
[ -f "$UTTYPE_PROBE" ] || gate_die "Missing UTTYPE probe: $UTTYPE_PROBE"

FAILS=0
emit_check() {
    _key="$1"
    _val="$2"
    echo "CHECK ${_key}: ${_val}"
    if [ "$_val" != "1" ]; then
        FAILS=$((FAILS + 1))
    fi
}

WORK_DIR="$GATE_OUT/work"
TEST_CACHE="$WORK_DIR/oracle-cache"
rm -rf "$WORK_DIR"
mkdir -p "$WORK_DIR" "$TEST_CACHE"

SYNTH_A="$WORK_DIR/synth_a.c"
SYNTH_B="$WORK_DIR/synth_b.c"
SYNTH_MISS="$WORK_DIR/synth_miss.c"

cat > "$SYNTH_A" <<'EOF'
#include <stdio.h>
int main(void) {
    printf("CHECK synth_a.one: 101\n");
    printf("CHECK synth_a.two: ready\n");
    return 0;
}
EOF

cat > "$SYNTH_B" <<'EOF'
#include <stdio.h>
int main(void) {
    printf("CHECK synth_b.val: 202\n");
    return 0;
}
EOF

cat > "$SYNTH_MISS" <<'EOF'
#include <stdio.h>
int main(void) {
    printf("CHECK synth_miss.val: 303\n");
    return 0;
}
EOF

TEST_LIST="$WORK_DIR/warmup.list"
cat > "$TEST_LIST" <<EOF
SYNTH-A | $SYNTH_A | -std=c11
SYNTH-B | $SYNTH_B | -std=c11
APP-FF-COREMIDI-1 | tools/tests/apitests/coremidi/coremidi_parity_test.c | -std=c11 -fblocks -Wall -Wextra -Wno-deprecated-declarations -isysroot @HOST_SDK@ -framework CoreMIDI -framework CoreFoundation
EOF

# ---------------------------------------------------------------------------
# (a) Warm-up refuses outside Aqua and fills N=3 entries in Aqua
# ---------------------------------------------------------------------------
gate_info "(a) Checking oracle-cache-warmup.sh Aqua enforcement and population"
_refuse_headless=0
_refuse_log="$WORK_DIR/warmup_headless.log"
if ! EDEN_ORACLE_FORCE_HEADLESS=1 sh "$WARMUP" --cache-dir "$TEST_CACHE" --list "$TEST_LIST" >"$_refuse_log" 2>&1; then
    if grep -q "REFUSED" "$_refuse_log"; then
        _refuse_headless=1
    fi
fi
emit_check "warmup_refuses_headless" "$_refuse_headless"

_warmup_ok=0
_warmup_log="$WORK_DIR/warmup_aqua.log"
if gate_is_aqua_session && sh "$WARMUP" --cache-dir "$TEST_CACHE" --list "$TEST_LIST" >"$_warmup_log" 2>&1; then
    _ok_lines=$(grep -c '^WARM .*: OK$' "$_warmup_log" || true)
    if [ "$_ok_lines" -eq 3 ] \
        && [ -f "$TEST_CACHE/SYNTH-A.log" ] \
        && [ -f "$TEST_CACHE/SYNTH-B.log" ] \
        && [ -f "$TEST_CACHE/APP-FF-COREMIDI-1.log" ]; then
        _warmup_ok=1
    fi
fi
emit_check "warmup_aqua_fills_entries" "$_warmup_ok"

# ---------------------------------------------------------------------------
# (b) Headless run-host WITHOUT --cache-key reuses warmed entries & fails on miss
# ---------------------------------------------------------------------------
gate_info "(b) Checking headless default-key reuse and loud miss"
KEY_A=$(sh "$ORACLE" cache-key "$SYNTH_A" -- -std=c11)
KEY_B=$(sh "$ORACLE" cache-key "$SYNTH_B" -- -std=c11)
KEY_MISS=$(sh "$ORACLE" cache-key "$SYNTH_MISS" -- -std=c11)
KEY_MIDI=$(sh "$ORACLE" cache-key "$COREMIDI_PROBE" -- \
    -std=c11 -fblocks -Wall -Wextra -Wno-deprecated-declarations \
    -isysroot "$HOST_SDK" -framework CoreMIDI -framework CoreFoundation)

_reuse_synth=0
_synth_out="$WORK_DIR/synth_a_headless.out"
_synth_run="$WORK_DIR/synth_a_headless.run.log"
if EDEN_ORACLE_FORCE_HEADLESS=1 EDEN_ORACLE_CACHE_DIR="$TEST_CACHE" \
    sh "$ORACLE" run-host "$SYNTH_A" "$_synth_out" -- -std=c11 >"$_synth_run" 2>&1; then
    if grep -q "DIFF-ORACLE \[host-cache\]: reused $KEY_A" "$_synth_run" \
        && cmp -s "$TEST_CACHE/SYNTH-A.log" "$_synth_out"; then
        _reuse_synth=1
    fi
fi
emit_check "headless_default_reuse_synth" "$_reuse_synth"

_reuse_midi=0
_midi_out="$WORK_DIR/coremidi_headless.out"
_midi_run="$WORK_DIR/coremidi_headless.run.log"
if EDEN_ORACLE_FORCE_HEADLESS=1 EDEN_ORACLE_CACHE_DIR="$TEST_CACHE" \
    sh "$ORACLE" run-host "$COREMIDI_PROBE" "$_midi_out" -- \
    -std=c11 -fblocks -Wall -Wextra -Wno-deprecated-declarations \
    -isysroot "$HOST_SDK" -framework CoreMIDI -framework CoreFoundation >"$_midi_run" 2>&1; then
    if grep -q "DIFF-ORACLE \[host-cache\]: reused $KEY_MIDI" "$_midi_run" \
        && cmp -s "$TEST_CACHE/APP-FF-COREMIDI-1.log" "$_midi_out"; then
        _reuse_midi=1
    fi
fi
emit_check "headless_default_reuse_coremidi" "$_reuse_midi"

_miss_loud=0
_miss_err="$WORK_DIR/miss.err"
if ! EDEN_ORACLE_FORCE_HEADLESS=1 EDEN_ORACLE_CACHE_DIR="$TEST_CACHE" \
    sh "$ORACLE" run-host "$SYNTH_MISS" "$WORK_DIR/miss.out" -- -std=c11 >"$WORK_DIR/miss.stdout" 2>"$_miss_err"; then
    if grep -q "HOST-ORACLE-CACHE MISS key=$KEY_MISS" "$_miss_err"; then
        _miss_loud=1
    fi
fi
emit_check "headless_default_miss_fails_loudly" "$_miss_loud"

# ---------------------------------------------------------------------------
# (c) Tampering with derived cache log or probe hash still fails loudly
# ---------------------------------------------------------------------------
gate_info "(c) Checking tamper and stale-hash rejection on derived cache entries"
sed 's/101/999/' "$TEST_CACHE/$KEY_A.log" > "$WORK_DIR/tampered.log"
mv -f "$WORK_DIR/tampered.log" "$TEST_CACHE/$KEY_A.log"

_tamper_loud=0
_tamper_err="$WORK_DIR/tamper.err"
if ! EDEN_ORACLE_FORCE_HEADLESS=1 EDEN_ORACLE_CACHE_DIR="$TEST_CACHE" \
    sh "$ORACLE" run-host "$SYNTH_A" "$WORK_DIR/tamper.out" -- -std=c11 >"$WORK_DIR/tamper.stdout" 2>"$_tamper_err"; then
    if grep -q "HOST-ORACLE-CACHE CORRUPT for $KEY_A" "$_tamper_err"; then
        _tamper_loud=1
    fi
fi
emit_check "headless_default_tamper_fails_loudly" "$_tamper_loud"

printf '0000000000000000000000000000000000000000000000000000000000000000\n' > "$TEST_CACHE/$KEY_B.sha"
_stale_loud=0
_stale_err="$WORK_DIR/stale.err"
if ! EDEN_ORACLE_FORCE_HEADLESS=1 EDEN_ORACLE_CACHE_DIR="$TEST_CACHE" \
    sh "$ORACLE" run-host "$SYNTH_B" "$WORK_DIR/stale.out" -- -std=c11 >"$WORK_DIR/stale.stdout" 2>"$_stale_err"; then
    if grep -q "HOST-ORACLE-CACHE STALE for $KEY_B" "$_stale_err"; then
        _stale_loud=1
    fi
fi
emit_check "headless_default_stale_fails_loudly" "$_stale_loud"

# ---------------------------------------------------------------------------
# (d) Default warm-up covers all 17 STAB-2j oracles (including APP-SHARED-UTTYPE-1)
# ---------------------------------------------------------------------------
gate_info "(d) Checking default oracle-cache-warmup.sh reports 17/17 in Aqua"
FULL_CACHE="$WORK_DIR/full-oracle-cache"
mkdir -p "$FULL_CACHE"
_warmup_17_ok=0
_warmup_17_log="$WORK_DIR/warmup_17.log"
if gate_is_aqua_session && EDEN_ORACLE_WARMUP_LIST="" sh "$WARMUP" --cache-dir "$FULL_CACHE" >"$_warmup_17_log" 2>&1; then
    _ok17=$(grep -c '^WARM .*: OK$' "$_warmup_17_log" || true)
    if [ "$_ok17" -eq 17 ] \
        && grep -q "^WARMUP-SUMMARY: ok=17 fail=0 total=17 " "$_warmup_17_log" \
        && grep -q "^WARM APP-SHARED-UTTYPE-1: OK$" "$_warmup_17_log" \
        && [ -f "$FULL_CACHE/APP-SHARED-UTTYPE-1.log" ] \
        && [ -f "$FULL_CACHE/APP-SHARED-UTTYPE-1.sha" ]; then
        _warmup_17_ok=1
    fi
fi
emit_check "warmup_default_17_of_17" "$_warmup_17_ok"

# ---------------------------------------------------------------------------
# (e) eden-regress.sh warm-up phase runs in Aqua and skips cleanly headless
# ---------------------------------------------------------------------------
gate_info "(e) Checking eden-regress.sh warm-up phase in Aqua vs headless"
EMPTY_MANIFEST="$WORK_DIR/empty-regress.manifest"
printf '# empty manifest for warm-up phase verification\n' > "$EMPTY_MANIFEST"

REGRESS_AQUA_CACHE="$WORK_DIR/regress-aqua-cache"
REGRESS_HEADLESS_CACHE="$WORK_DIR/regress-headless-cache"
mkdir -p "$REGRESS_AQUA_CACHE" "$REGRESS_HEADLESS_CACHE"

_regress_aqua_ok=0
_regress_aqua_log="$WORK_DIR/regress_aqua.log"
if gate_is_aqua_session && EDEN_REGRESS_MANIFEST="$EMPTY_MANIFEST" \
    EDEN_ORACLE_CACHE_DIR="$REGRESS_AQUA_CACHE" \
    EDEN_ORACLE_WARMUP_LIST="$TEST_LIST" \
    sh "$REGRESS" --tier tier0 --arch arm64 --log-dir "$WORK_DIR/regress-aqua-logs" >"$_regress_aqua_log" 2>&1; then
    if grep -q "^WARM: OK " "$_regress_aqua_log" \
        && [ -f "$REGRESS_AQUA_CACHE/SYNTH-A.log" ] \
        && [ -f "$REGRESS_AQUA_CACHE/APP-FF-COREMIDI-1.log" ]; then
        _regress_aqua_ok=1
    fi
fi
emit_check "regress_warmup_runs_in_aqua" "$_regress_aqua_ok"

_regress_headless_ok=0
_regress_headless_log="$WORK_DIR/regress_headless.log"
if EDEN_ORACLE_FORCE_HEADLESS=1 \
    EDEN_REGRESS_MANIFEST="$EMPTY_MANIFEST" \
    EDEN_ORACLE_CACHE_DIR="$REGRESS_HEADLESS_CACHE" \
    sh "$REGRESS" --tier tier0 --arch arm64 --log-dir "$WORK_DIR/regress-headless-logs" >"$_regress_headless_log" 2>&1; then
    if grep -q "^WARM: SKIP (headless)$" "$_regress_headless_log" \
        && ! grep -q "^WARM: OK" "$_regress_headless_log" \
        && [ ! -f "$REGRESS_HEADLESS_CACHE/APP-FF-COREMIDI-1.log" ]; then
        _regress_headless_ok=1
    fi
fi
emit_check "regress_warmup_skips_headless" "$_regress_headless_ok"

# ---------------------------------------------------------------------------
# (f) Real headless consumer reuse for APP-SHARED-UTTYPE-1 key (explicit + derived)
# ---------------------------------------------------------------------------
gate_info "(f) Checking real headless consumer reuse for APP-SHARED-UTTYPE-1"
KEY_UTTYPE=$(sh "$ORACLE" cache-key "$UTTYPE_PROBE" -- \
    -fobjc-arc -Wall -Wextra -Werror -isysroot "$HOST_SDK" -framework Foundation -framework UniformTypeIdentifiers)
_uttype_reuse_ok=0
_uttype_key_out="$WORK_DIR/uttype_headless_key.out"
_uttype_key_run="$WORK_DIR/uttype_headless_key.run.log"
_uttype_der_out="$WORK_DIR/uttype_headless_derived.out"
_uttype_der_run="$WORK_DIR/uttype_headless_derived.run.log"
if ( EDEN_ORACLE_FORCE_HEADLESS=1 EDEN_ORACLE_CACHE_DIR="$FULL_CACHE" \
    gate_diff_host_cached "APP-SHARED-UTTYPE-1" "$UTTYPE_PROBE" "$_uttype_key_out" -- \
    -fobjc-arc -Wall -Wextra -Werror -isysroot "$HOST_SDK" -framework Foundation -framework UniformTypeIdentifiers \
    >"$_uttype_key_run" 2>&1 ) \
    && grep -q "DIFF-ORACLE \[host-cache\]: reused APP-SHARED-UTTYPE-1" "$_uttype_key_run" \
    && cmp -s "$FULL_CACHE/APP-SHARED-UTTYPE-1.log" "$_uttype_key_out" \
    && EDEN_ORACLE_FORCE_HEADLESS=1 EDEN_ORACLE_CACHE_DIR="$FULL_CACHE" \
        sh "$ORACLE" run-host "$UTTYPE_PROBE" "$_uttype_der_out" -- \
        -fobjc-arc -Wall -Wextra -Werror -isysroot "$HOST_SDK" -framework Foundation -framework UniformTypeIdentifiers \
        >"$_uttype_der_run" 2>&1 \
    && grep -q "DIFF-ORACLE \[host-cache\]: reused $KEY_UTTYPE" "$_uttype_der_run" \
    && cmp -s "$FULL_CACHE/APP-SHARED-UTTYPE-1.log" "$_uttype_der_out"; then
    _uttype_reuse_ok=1
fi
emit_check "headless_consumer_reuse_uttype_1" "$_uttype_reuse_ok"

echo "FAILS=$FAILS"
[ "$FAILS" -eq 0 ] || gate_die "DIFFORACLE headless cache reuse checks failed (FAILS=$FAILS)"
gate_info "HOST-ONLY PASS"
