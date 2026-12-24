#!/bin/sh
# SPDX-License-Identifier: MPL-2.0
# HB-SKYLIGHT-boot-crash-gate.sh -- STAB-2h single-boot nightly regression gate
# for CoreServices/SkyLightServer & CoreServices/loginwindow boot-time SIGSEGV.
#
# Runs 1 cold arm64 HVF desktop boot via skylight-boot-stress.sh (fitting well
# within the eden-regress.sh 600s timeout), verifies both SkyLightServer and
# loginwindow stay alive with zero SIGSEGV/CORPSE/panic markers, and captures
# any guest DiagnosticReports .ips/.crash files over serial on failure.
set -eu

SCRIPT_DIR=$(CDPATH= cd -- "$(dirname -- "$0")" && pwd -P)
# shellcheck source=tools/tests/lib/gate-common.sh
GATE_REQUIRE_TC=0
. "$SCRIPT_DIR/lib/gate-common.sh"

gate_init "SKYLIGHT-boot-crash" "$@"
[ "$GATE_ARCHES" = "arm64" ] || gate_die "HB-SKYLIGHT-boot-crash-gate runs on --arch arm64 HVF only (got: $GATE_ARCHES)"

STRESS_SCRIPT="$SCRIPT_DIR/skylight-boot-stress.sh"
[ -f "$STRESS_SCRIPT" ] || gate_die "missing stress harness: $STRESS_SCRIPT"

if [ "$GATE_HOST_ONLY" = "1" ]; then
    sh -n "$STRESS_SCRIPT"
    echo "GATE-OK [${GATE_ID}]: host-only syntax check passed"
    exit 0
fi

GATE_OUT_DIR="${SKYLIGHT_GATE_OUT_DIR:-$GATE_BUILD/evidence/stab-2h/gate}"
mkdir -p "$GATE_OUT_DIR"

gate_info "Running single-boot SkyLightServer/loginwindow boot-crash check (arm64 HVF)"
sh "$STRESS_SCRIPT" \
    --arch arm64 \
    --boots 1 \
    --settle "${SKYLIGHT_GATE_SETTLE:-8}" \
    --timeout "${SKYLIGHT_GATE_TIMEOUT:-120}" \
    --out-dir "$GATE_OUT_DIR"

echo "GATE-OK [${GATE_ID}]: arm64 single-boot check clean (0 crashes)"
