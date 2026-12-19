#!/bin/sh
# SPDX-License-Identifier: MPL-2.0
# run-desktop-qemu.sh -- Backwards-compatible wrapper delegating to
# tools/qemu/eden-desktop.sh (P7-GM2).
#
# Preserves legacy flags (--arch arm64|amd64, --reuse-img) and forwards all
# additional eden-desktop.sh flags unchanged.

set -eu

SCRIPT_DIR=$(CDPATH= cd -- "$(dirname -- "$0")" && pwd -P)
exec sh "$SCRIPT_DIR/qemu/eden-desktop.sh" "$@"
