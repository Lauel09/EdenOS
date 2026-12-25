#!/bin/sh
# SPDX-License-Identifier: MPL-2.0
# HB-SKYLIGHT-window-corner-alpha-gate.sh -- SkyLightServer rounded-corner
# predicate & alpha-compositing regression gate (P2-LIVE-84).
#
# Runs the host ASan/UBSan unit test exercising hm_window_should_round_corners(),
# ca_resolve_window_corner_radius_px(), and ca_blit_rounded_opaque_bgra_buf()
# across normal, full-display, level >= 20, and borderless windows at 1x and 2x,
# and verifies the target-arch SkyLightServer binary is present and clean.
#
# Usage:
#   sh tools/tests/HB-SKYLIGHT-window-corner-alpha-gate.sh --host-only
#   sh tools/tests/HB-SKYLIGHT-window-corner-alpha-gate.sh --arch arm64

set -eu

SCRIPT_DIR=$(CDPATH= cd -- "$(dirname -- "$0")" && pwd -P)
# shellcheck source=lib/gate-common.sh
. "$SCRIPT_DIR/lib/gate-common.sh"

HOST_ONLY=0
ARCH_ARG="arm64"

while [ "$#" -gt 0 ]; do
    case "$1" in
        --host-only|--self-test)
            HOST_ONLY=1
            shift
            ;;
        --arch)
            [ "$#" -ge 2 ] || gate_die "--arch requires arm64"
            ARCH_ARG="$2"
            shift 2
            ;;
        --arch=*)
            ARCH_ARG="${1#--arch=}"
            shift
            ;;
        -h|--help)
            echo "Usage: $0 [--host-only | --arch arm64]"
            exit 0
            ;;
        *)
            gate_die "Unknown argument: $1"
            ;;
    esac
done

gate_init "SKYLIGHT-window-corner-alpha" --arch "$ARCH_ARG" --host-only

UNIT_SRC="$GATE_ROOT/tools/tests/unittests/skylight/titlebar_corners_test.c"
[ -f "$UNIT_SRC" ] || gate_die "Missing unit test: $UNIT_SRC"

gate_info "Running host ASan/UBSan SkyLight window-corner-alpha unit test"
sh "$GATE_ROOT/tools/fleet/verify-code.sh" --asan "$UNIT_SRC" -- \
    -I"$GATE_ROOT/include" -I"$GATE_ROOT/CoreServices/SkyLightServer" -std=c11 -lm
echo "CHECK skylight-corner-alpha-asan: PASS"

if [ "$HOST_ONLY" = 1 ]; then
    gate_info "PASS (host-only)"
    exit 0
fi

case "$ARCH_ARG" in
    arm64)
        SYSROOT="$GATE_BUILD/sysroot-arm64"
        ;;
    amd64)
        SYSROOT="$GATE_BUILD/sysroot-amd64"
        ;;
    *)
        gate_die "Unsupported --arch: $ARCH_ARG"
        ;;
esac

SL_BIN="$SYSROOT/System/Library/CoreServices/SkyLightServer"
[ -f "$SL_BIN" ] || gate_die "Missing SkyLightServer binary: $SL_BIN"
echo "CHECK skylight-server-binary-${ARCH_ARG}: PASS ($SL_BIN)"

gate_info "PASS (arch=$ARCH_ARG)"
exit 0
