#!/bin/sh
# SPDX-License-Identifier: MPL-2.0
# Launch Raven (EverMind-AI/Raven) as EdenOS's Meta-COORD planner wired to
# tools/fleet/fleet-mcp.py and OpenCode's free Zen models.
#
# Usage:
#   tools/fleet/raven-coord.sh "Summarize live fleet status and PD1-PD3 progress"
#   tools/fleet/raven-coord.sh --tui      # interactive Raven TUI
#   tools/fleet/raven-coord.sh --web      # Raven WebUI (trajectory waterfall)
#   tools/fleet/raven-coord.sh --status   # Raven status check
set -eu
ROOT=$(CDPATH= cd -- "$(dirname -- "$0")/../.." && pwd -P)
PARENT=$(dirname "$ROOT")
RAVEN_DIR=${RAVEN_DIR:-$PARENT/raven-planner}
export RAVEN_HOME=${RAVEN_HOME:-$PARENT/raven-home}
export EDEN_REPO="$ROOT"
export FLEET=${FLEET:-$PARENT/fleet}
RAVEN_BIN="$RAVEN_DIR/.venv/bin/raven"

[ -x "$RAVEN_BIN" ] || { echo "raven-coord: missing $RAVEN_BIN (run uv sync in $RAVEN_DIR)" >&2; exit 2; }

case "${1:-}" in
    --tui)    shift; exec "$RAVEN_BIN" tui "$@" ;;
    --web)    shift; exec "$RAVEN_BIN" web "$@" ;;
    --status) shift; exec "$RAVEN_BIN" status "$@" ;;
    "")       echo "usage: $0 <prompt> | --tui | --web | --status" >&2; exit 2 ;;
    *)        exec "$RAVEN_BIN" agent -m "$*" ;;
esac
