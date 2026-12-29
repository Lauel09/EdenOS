#!/bin/sh
# Run an ISO under QEMU with a window, for manual inspection.
#
# Usage: bootview.sh <image.iso>
#
# Environment:
#   BOOTVIEW_MEM  guest RAM (default 2G)

set -eu

ISO=${1:?usage: bootview.sh <image.iso>}
MEM=${BOOTVIEW_MEM:-2G}

SCRIPT_DIR=$(CDPATH= cd -- "$(dirname -- "$0")" && pwd -P)
ROOT=$(CDPATH= cd -- "$SCRIPT_DIR/.." && pwd -P)
. "$ROOT/tools/lib/qemu.sh"
eden_qemu_select amd64
exec "$EDEN_QEMU_BIN" -m "$MEM" -cdrom "$ISO" -serial stdio
