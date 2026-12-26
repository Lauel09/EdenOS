#!/bin/sh
# SPDX-License-Identifier: MPL-2.0
# Contributor name: Siddharth Upadhyay
# Contributor email: siddharthu333@gmail.com
# Year: 2026
#
# Independent PR/commit auditor for EdenOS.
# - Gives the reviewer ONLY the ticket, diff, changed functions, and cited upstream ranges.
# - Reads the review command from the local EDEN_REVIEW_CMD environment variable
#   (reads the packet on stdin, prints plain text on stdout, runs in an empty temp dir).
# - If EDEN_REVIEW_CMD is unset, saves the packet, prints NOT REVIEWED, and exits 2.
# - Enforces --timeout (stops the review process group and exits 2 on expiry).
# - Exit codes: 0 = explicit VERDICT: PASS with no unreviewed cut diff parts,
#               1 = explicit VERDICT: FAIL,
#               2 = NOT REVIEWED or INCOMPLETE (NEED_MORE_CONTEXT, empty/refusal/missing/
#                   conflicting verdict, unreviewed cut diff blocking PASS, timeout, or CLI error).
set -eu

SCRIPT_DIR=$(CDPATH= cd -- "$(dirname -- "$0")" && pwd)
REPO_ROOT=$(git -C "$SCRIPT_DIR" rev-parse --show-toplevel 2>/dev/null || (CDPATH= cd -- "$SCRIPT_DIR/../.." && pwd))
if [ -d "$REPO_ROOT/../build" ]; then
    DEFAULT_BUILD=$(CDPATH= cd -- "$REPO_ROOT/../build" && pwd)
elif [ -d "$REPO_ROOT/../../build" ]; then
    DEFAULT_BUILD=$(CDPATH= cd -- "$REPO_ROOT/../../build" && pwd)
else
    DEFAULT_BUILD=$(CDPATH= cd -- "$REPO_ROOT/.." && pwd)/build
fi

COMMIT=""
REV_RANGE=""
STAGED=0
UPSTREAM_SRC=""
TICKET_FILE=""
TICKET_REV=""
OUT_FILE=""
TIMEOUT_S=240
PACKET_ARGS=""

usage() {
    cat <<'EOF'
Usage: sh tools/dev/pr-audit.sh (--commit <rev> | --range <base...head> | --staged) [options]

Environment:
  EDEN_REVIEW_CMD               Local review command (not committed to the repository).
                                Reads the audit packet on stdin and prints the review
                                as plain text on stdout. Executed in an empty temporary
                                directory. The command MUST run without tools or inside
                                a sandbox, because the packet contains untrusted text.
                                If unset, the packet is saved, NOT REVIEWED is printed,
                                and the script exits 2.

Options:
  --commit <rev>                Audit a single commit
  --range <base...head>         Audit a commit range / PR diff
  --staged                      Audit staged changes
  --ticket <ID>                 Ticket ID to extract (repeatable; auto-inferred if omitted)
  --ticket-file <relpath>       Explicit ticket/track file relative to repo
  --ticket-rev <rev>            Git rev to read ticket file from (default: <commit>~1 for --commit)
  --upstream-src <dir>          Path to upstream-src (auto-discovered if omitted)
  --extra-context <p:s-e>       Supply reviewer-requested or cut range path:start-end (repeatable)
  --timeout <sec>               Command timeout in seconds (default: 240; kills process & exits 2)
  --out <path>                  Save report (or packet if NOT REVIEWED) to path
  -h, --help                    Show this help
EOF
}

append_packet_arg() {
    if [ -n "$PACKET_ARGS" ]; then
        PACKET_ARGS="$PACKET_ARGS
$1"
    else
        PACKET_ARGS="$1"
    fi
}

while [ "$#" -gt 0 ]; do
    case "$1" in
        --commit) COMMIT="$2"; shift 2 ;;
        --range) REV_RANGE="$2"; shift 2 ;;
        --staged) STAGED=1; shift ;;
        --ticket) append_packet_arg "--ticket"; append_packet_arg "$2"; shift 2 ;;
        --ticket-file) TICKET_FILE="$2"; shift 2 ;;
        --ticket-rev) TICKET_REV="$2"; shift 2 ;;
        --upstream-src) UPSTREAM_SRC="$2"; shift 2 ;;
        --extra-context) append_packet_arg "--extra-context"; append_packet_arg "$2"; shift 2 ;;
        --timeout) TIMEOUT_S="$2"; shift 2 ;;
        --out) OUT_FILE="$2"; shift 2 ;;
        -h|--help) usage; exit 0 ;;
        *) echo "ERROR: unknown option: $1" >&2; usage >&2; exit 2 ;;
    esac
done

MODE_COUNT=0
[ -n "$COMMIT" ] && MODE_COUNT=$((MODE_COUNT + 1))
[ -n "$REV_RANGE" ] && MODE_COUNT=$((MODE_COUNT + 1))
[ "$STAGED" -eq 1 ] && MODE_COUNT=$((MODE_COUNT + 1))
if [ "$MODE_COUNT" -ne 1 ]; then
    echo "ERROR: specify exactly one of --commit, --range, or --staged" >&2
    usage >&2
    exit 2
fi

# 1. Build bounded review packet (ticket + diff + changed functions + cited upstream ranges)
TMP_DIR=$(mktemp -d "${TMPDIR:-/tmp}/pr-audit.XXXXXX")
trap 'rm -rf "$TMP_DIR"' EXIT INT TERM
PACKET_FILE="$TMP_DIR/packet.md"
META_FILE="$TMP_DIR/meta.json"
RAW_OUT="$TMP_DIR/raw.out"
ERR_OUT="$TMP_DIR/raw.err"
JAIL_DIR="$TMP_DIR/jail"
mkdir -p "$JAIL_DIR"

set -- python3 "$SCRIPT_DIR/pr_audit_packet.py" --repo "$REPO_ROOT" --out "$PACKET_FILE" --meta-json "$META_FILE"
[ -n "$COMMIT" ] && set -- "$@" --commit "$COMMIT"
[ -n "$REV_RANGE" ] && set -- "$@" --range "$REV_RANGE"
[ "$STAGED" -eq 1 ] && set -- "$@" --staged
[ -n "$TICKET_FILE" ] && set -- "$@" --ticket-file "$TICKET_FILE"
[ -n "$TICKET_REV" ] && set -- "$@" --ticket-rev "$TICKET_REV"
[ -n "$UPSTREAM_SRC" ] && set -- "$@" --upstream-src "$UPSTREAM_SRC"
if [ -n "$PACKET_ARGS" ]; then
    OLD_IFS="$IFS"
    IFS='
'
    for _pa in $PACKET_ARGS; do
        set -- "$@" "$_pa"
    done
    IFS="$OLD_IFS"
fi

"$@"

TICKET_LABEL=$(python3 -c '
import json, sys
m = json.load(open(sys.argv[1]))
print(", ".join(m.get("ticket_ids") or []) or "none")
' "$META_FILE")

INPUT_SUMMARY=$(python3 -c '
import json, sys
m = json.load(open(sys.argv[1]))
cut_n = len(m.get("unreviewed_ranges") or [])
extra = " | unreviewed_cut={}".format(cut_n) if cut_n else ""
print("{} bytes ({} lines, ~{} est. tokens) | files={}{}".format(
    m["bytes"], m["lines"], m["est_tokens"], m["changed_files"], extra
))
' "$META_FILE")

TARGET_LABEL="${COMMIT:-${REV_RANGE:-staged}}"
TARGET_SAFE=$(printf '%s' "$TARGET_LABEL" | tr '/:. ' '____')
TS=$(date +%Y%m%d-%H%M%S)
if [ -z "$OUT_FILE" ]; then
    mkdir -p "$DEFAULT_BUILD/evidence"
    OUT_FILE="$DEFAULT_BUILD/evidence/pr-audit-${TARGET_SAFE}-${TS}.md"
else
    mkdir -p "$(dirname -- "$OUT_FILE")"
fi

echo "=== PR AUDIT ==="
echo "Target:      $TARGET_LABEL"
echo "Ticket:      $TICKET_LABEL"
echo "Input size:  $INPUT_SUMMARY"

# 2. Require locally configured EDEN_REVIEW_CMD; otherwise save packet and exit 2
REVIEW_CMD=$(printf '%s' "${EDEN_REVIEW_CMD:-}" | sed 's/^[[:space:]]*//;s/[[:space:]]*$//')
if [ -z "$REVIEW_CMD" ]; then
    cp "$PACKET_FILE" "$OUT_FILE"
    echo "Packet:      $OUT_FILE"
    echo "NOT REVIEWED: EDEN_REVIEW_CMD is not set"
    exit 2
fi

# 3. Invoke EDEN_REVIEW_CMD in an empty temporary directory with strict --timeout
if ! python3 "$SCRIPT_DIR/pr_audit_verify.py" run \
    --timeout "$TIMEOUT_S" \
    --stdin-file "$PACKET_FILE" \
    --stdout-file "$RAW_OUT" \
    --stderr-file "$ERR_OUT" \
    --cwd "$JAIL_DIR" \
    -- sh -c "$REVIEW_CMD"; then
    exit 2
fi

# 4. Strictly verify verdict, cut-diff completeness, and exact finding quotes
exec python3 "$SCRIPT_DIR/pr_audit_verify.py" verify \
    --repo "$REPO_ROOT" \
    --meta-json "$META_FILE" \
    --raw-out "$RAW_OUT" \
    --target "$TARGET_LABEL" \
    --ticket "$TICKET_LABEL" \
    --input-summary "$INPUT_SUMMARY" \
    --out "$OUT_FILE"
