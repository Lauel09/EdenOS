#!/bin/sh
# SPDX-License-Identifier: MPL-2.0
# Contributor name: Siddharth Upadhyay
# Contributor email: siddharthu333@gmail.com
# Year: 2026
#
# Cross-model adversarial PR/commit auditor for EdenOS.
# - Defaults to the OTHER model's CLI (--auditor <claude|agy|gemini|packet-only> overrides).
# - Gives the reviewer ONLY the ticket, diff, changed functions, and cited upstream ranges.
# - Prints exact input size (bytes, lines, est. tokens) and records which model audited.
# - Flags "ticket says port, code is original" as its own finding type.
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

# Ensure common user CLI locations are searchable without hardcoding any username.
PATH="$HOME/.local/bin:/opt/homebrew/bin:/usr/local/bin:$PATH"
export PATH

COMMIT=""
REV_RANGE=""
STAGED=0
AUTHOR=""
AUDITOR=""
MODEL=""
UPSTREAM_SRC=""
TICKET_FILE=""
TICKET_REV=""
OUT_FILE=""
TIMEOUT_S=240
PACKET_ARGS=""

usage() {
    cat <<'EOF'
Usage: sh tools/dev/pr-audit.sh (--commit <rev> | --range <base...head> | --staged) [options]

Options:
  --commit <rev>                Audit a single commit
  --range <base...head>         Audit a commit range / PR diff
  --staged                      Audit staged changes
  --ticket <ID>                 Ticket ID to extract (repeatable; auto-inferred if omitted)
  --ticket-file <relpath>       Explicit ticket/track file relative to repo
  --ticket-rev <rev>            Git rev to read ticket file from (default: <commit>~1 for --commit)
  --upstream-src <dir>          Path to upstream-src (auto-discovered if omitted)
  --extra-context <p:s-e>       Supply reviewer-requested range path:start-end (repeatable)
  --author <claude|gemini|agy>  Author model family (auto-detected from env if omitted)
  --auditor <claude|agy|gemini|packet-only>
                                Override auditor CLI (default: opposite of author model)
  --model <model-id>            Optional explicit model ID passed to auditor CLI
  --timeout <sec>               CLI invocation timeout in seconds (default: 240)
  --out <path>                  Save audit report to path (default: ../build/evidence/audit-*.md)
  -h, --help                    Show this help
EOF
}

append_packet_arg() {
    # Store newline-delimited args safely (no eval)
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
        --author) AUTHOR="$2"; shift 2 ;;
        --auditor) AUDITOR="$2"; shift 2 ;;
        --model) MODEL="$2"; shift 2 ;;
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

# 1. Detect author model family if not specified
if [ -z "$AUTHOR" ]; then
    if [ -n "${CLAUDECODE:-}" ] || [ -n "${CLAUDE_CODE:-}" ] || [ -n "${CLAUDE_CODE_ENTRYPOINT:-}" ]; then
        AUTHOR="claude"
    elif [ -n "${ANTIGRAVITY_CLI:-}" ] || [ -n "${GEMINI_CLI:-}" ] || [ -n "${AGY_SESSION:-}" ] || [ -n "${GOOGLE_GENAI_USE_VERTEXAI:-}" ]; then
        AUTHOR="gemini"
    else
        AUTHOR="unknown"
    fi
fi

# 2. Pick opposite auditor CLI by default, with --auditor override
pick_gemini_cli() {
    if command -v gemini >/dev/null 2>&1; then
        echo "gemini"
    elif command -v agy >/dev/null 2>&1; then
        echo "agy"
    else
        echo ""
    fi
}

if [ -z "$AUDITOR" ]; then
    case "$AUTHOR" in
        claude)
            AUDITOR=$(pick_gemini_cli)
            if [ -z "$AUDITOR" ]; then
                echo "ERROR: author is claude, but neither 'gemini' nor 'agy' CLI was found on PATH. Pass --auditor claude to override." >&2
                exit 2
            fi
            ;;
        gemini|agy)
            if command -v claude >/dev/null 2>&1; then
                AUDITOR="claude"
            else
                echo "ERROR: author is $AUTHOR, but 'claude' CLI was not found on PATH. Pass --auditor agy/gemini to override." >&2
                exit 2
            fi
            ;;
        *)
            if command -v claude >/dev/null 2>&1; then
                AUDITOR="claude"
            else
                AUDITOR=$(pick_gemini_cli)
                [ -z "$AUDITOR" ] && AUDITOR="packet-only"
            fi
            ;;
    esac
fi

if [ "$AUDITOR" != "packet-only" ] && ! command -v "$AUDITOR" >/dev/null 2>&1; then
    echo "ERROR: requested auditor CLI '$AUDITOR' not found on PATH" >&2
    exit 2
fi

# 3. Build minimal context-budgeted audit packet
TMP_DIR=$(mktemp -d "${TMPDIR:-/tmp}/eden-pr-audit.XXXXXX")
trap 'rm -rf "$TMP_DIR"' EXIT INT TERM
PACKET_FILE="$TMP_DIR/packet.txt"
META_FILE="$TMP_DIR/meta.json"
RAW_OUT="$TMP_DIR/auditor-raw.out"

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

INPUT_SUMMARY=$(python3 -c '
import json, sys
m = json.load(open(sys.argv[1]))
tids = ",".join(m.get("ticket_ids") or []) or "auto"
print("{} bytes ({} lines, ~{} est. tokens) | target={} | files={} | tickets={}".format(
    m["bytes"], m["lines"], m["est_tokens"], m["target"], m["changed_files"], tids
))
' "$META_FILE")

TARGET_SAFE=$(printf '%s' "${COMMIT:-${REV_RANGE:-staged}}" | tr '/:. ' '____')
TS=$(date +%Y%m%d-%H%M%S)
if [ -z "$OUT_FILE" ]; then
    mkdir -p "$DEFAULT_BUILD/evidence"
    OUT_FILE="$DEFAULT_BUILD/evidence/pr-audit-${TARGET_SAFE}-${TS}.md"
else
    mkdir -p "$(dirname -- "$OUT_FILE")"
fi

echo "=== PR AUDIT ==="
echo "Author model: $AUTHOR"
echo "Auditor CLI:  $AUDITOR"
echo "Input size:   $INPUT_SUMMARY"

if [ "$AUDITOR" = "packet-only" ]; then
    cp "$PACKET_FILE" "$OUT_FILE"
    echo "Packet saved: $OUT_FILE (packet-only mode; no model invoked)"
    exit 0
fi

# 4. Invoke chosen auditor CLI in fresh, zero-tool print mode & capture exact model ID
CLI_VER=$("$AUDITOR" --version 2>&1 | head -n 1 || echo "unknown")
AUDITED_MODEL="unknown"
AUDIT_TEXT=""

case "$AUDITOR" in
    claude)
        set -- claude -p --tools "" --no-session-persistence --output-format json
        [ -n "$MODEL" ] && set -- "$@" --model "$MODEL"
        if ! "$@" < "$PACKET_FILE" > "$RAW_OUT" 2>"$TMP_DIR/auditor.err"; then
            echo "ERROR: claude CLI failed:" >&2
            cat "$TMP_DIR/auditor.err" >&2
            exit 1
        fi
        AUDITED_MODEL=$(python3 -c '
import json, sys
d = json.load(open(sys.argv[1]))
mu = d.get("modelUsage") or {}
if isinstance(mu, dict) and mu:
    print(", ".join(sorted(mu.keys())))
else:
    print(d.get("model") or "claude-default")
' "$RAW_OUT" 2>/dev/null || echo "claude-default")
        AUDIT_TEXT=$(python3 -c '
import json, sys
d = json.load(open(sys.argv[1]))
print(d.get("result") or "")
' "$RAW_OUT" 2>/dev/null || cat "$RAW_OUT")
        ;;
    agy)
        set -- agy -p --disable-slash-commands --output-format json
        [ -n "$MODEL" ] && set -- "$@" --model "$MODEL"
        if ! "$@" < "$PACKET_FILE" > "$RAW_OUT" 2>"$TMP_DIR/auditor.err"; then
            echo "ERROR: agy CLI failed:" >&2
            cat "$TMP_DIR/auditor.err" >&2
            exit 1
        fi
        AUDITED_MODEL=$(python3 -c '
import json, sys
d = json.load(open(sys.argv[1]))
print(d.get("model") or d.get("modelName") or "agy-default")
' "$RAW_OUT" 2>/dev/null || echo "${MODEL:-agy-default}")
        AUDIT_TEXT=$(python3 -c '
import json, sys
d = json.load(open(sys.argv[1]))
print(d.get("result") or d.get("response") or d.get("text") or "")
' "$RAW_OUT" 2>/dev/null || cat "$RAW_OUT")
        ;;
    gemini)
        set -- gemini -p ""
        [ -n "$MODEL" ] && set -- "$@" --model "$MODEL"
        if ! "$@" < "$PACKET_FILE" > "$RAW_OUT" 2>"$TMP_DIR/auditor.err"; then
            echo "ERROR: gemini CLI failed:" >&2
            cat "$TMP_DIR/auditor.err" >&2
            exit 1
        fi
        AUDITED_MODEL="${MODEL:-gemini-default}"
        AUDIT_TEXT=$(cat "$RAW_OUT")
        ;;
    *)
        echo "ERROR: unsupported --auditor '$AUDITOR' (use claude, agy, gemini, or packet-only)" >&2
        exit 2
        ;;
esac

echo "Auditor model: $AUDITED_MODEL ($CLI_VER)"

{
    echo "# PR Audit Report"
    echo ""
    echo "- **Target:** ${COMMIT:-${REV_RANGE:-staged}}"
    echo "- **Author model:** $AUTHOR"
    echo "- **Auditor CLI:** $AUDITOR ($CLI_VER)"
    echo "- **Auditor model:** $AUDITED_MODEL"
    echo "- **Input size:** $INPUT_SUMMARY"
    echo "- **Timestamp:** $(date -u +%Y-%m-%dT%H:%M:%SZ)"
    echo ""
    echo "---"
    echo ""
    printf '%s\n' "$AUDIT_TEXT"
} > "$OUT_FILE"

echo "Report saved: $OUT_FILE"
echo "---"
printf '%s\n' "$AUDIT_TEXT"

if printf '%s\n' "$AUDIT_TEXT" | grep -q '^VERDICT:[[:space:]]*FAIL'; then
    exit 1
fi
exit 0
