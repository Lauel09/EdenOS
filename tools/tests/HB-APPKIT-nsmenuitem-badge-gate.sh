#!/bin/sh
# SPDX-License-Identifier: MPL-2.0
# Contributor name: EdenOS Contributors
# Contributor email: contributors@edenos.dev
# Year: 2026
# HB-APPKIT-nsmenuitem-badge-gate.sh -- differential gate for NSMenuItem's
# badge and userKeyEquivalent properties. Runs the macOS host oracle and the
# EdenOS arm64 guest probe through gate-runner and compares their CHECK lines.
#
# Usage: sh tools/tests/HB-APPKIT-nsmenuitem-badge-gate.sh [--arch arm64|both] [--host-only]

set -eu

SCRIPT_DIR=$(CDPATH= cd -- "$(dirname -- "$0")" && pwd -P)
GATE_ROOT=$(CDPATH= cd -- "$SCRIPT_DIR/../.." && pwd -P)

ARCH="arm64"
HOST_ONLY=""
OUT=""
while [ "$#" -gt 0 ]; do
    case "$1" in
        --arch)
            [ "$#" -ge 2 ] || { echo "HB-APPKIT-nsmenuitem-badge-gate: --arch needs arm64|both" >&2; exit 2; }
            ARCH="$2"
            shift 2
            ;;
        --arch=*)
            ARCH="${1#--arch=}"
            shift
            ;;
        --host-only)
            HOST_ONLY=1
            shift
            ;;
        --out)
            [ "$#" -ge 2 ] || { echo "HB-APPKIT-nsmenuitem-badge-gate: --out needs a path" >&2; exit 2; }
            OUT="$2"
            shift 2
            ;;
        --out=*)
            OUT="${1#--out=}"
            shift
            ;;
        -h|--help)
            echo "Usage: $0 [--arch arm64|both] [--host-only] [--out DIR]"
            exit 0
            ;;
        *)
            echo "HB-APPKIT-nsmenuitem-badge-gate: unknown argument $1" >&2
            exit 2
            ;;
    esac
done

set -- --arch "$ARCH"
[ -n "$HOST_ONLY" ] && set -- "$@" --host-only
[ -n "$OUT" ] && set -- "$@" --out "$OUT"
exec sh "$GATE_ROOT/tools/tests/lib/gate-runner.sh" "$@" APPKIT-nsmenuitem-badge
