#!/bin/bash
set -u
LANE=$1; PROMPT_FILE=$2; LOG=$3
FLEET=${FLEET:-$(CDPATH= cd -- "$(dirname -- "$0")" && pwd)}
MODEL=$(sed -n '1p' "$FLEET/coord.engine" 2>/dev/null); MODEL=${MODEL:-sonnet}
EVERY=${COORD_CLAUDE_EVERY_S:-1800}; MAXRUN=${COORD_CLAUDE_MAX_S:-1800}
STAMP="$FLEET/logs/COORD.claude.stamp"
cd "${LANE_DIR:-$FLEET/../eden-os}" || exit 2
log() { echo "[coord-claude $(date '+%H:%M:%S')] $*" >> "$LOG"; }
last=$(python3 -c 'import os,sys; p=sys.argv[1]; print(int(os.path.getmtime(p)) if os.path.exists(p) else 0)' "$STAMP" 2>/dev/null || echo 0); now=$(date +%s)
fresh=$(find "$FLEET/done" "$FLEET/reports" "$FLEET/test-results" -type f -newer "$STAMP" 2>/dev/null | head -1)
[ ! -f "$STAMP" ] && fresh=first
if [ -z "$fresh" ] && [ $((now - last)) -lt "$EVERY" ]; then
    log "skip: no lane change since last run, $((now - last))s < ${EVERY}s"; echo "EXIT 0" >> "$LOG"; exit 0
fi
touch "$STAMP"
log "run on claude $MODEL (trigger: ${fresh:-interval})"
claude -p "$(cat "$FLEET/preamble.txt" 2>/dev/null; echo; cat "$PROMPT_FILE")" --model "$MODEL" \
    --permission-mode acceptEdits --allowedTools "Bash,Read,Edit,Write,Glob,Grep" \
    --output-format text >> "$LOG" 2>&1 &
PID=$!; t0=$(date +%s)
while kill -0 "$PID" 2>/dev/null; do
    sleep 10
    if [ $(( $(date +%s) - t0 )) -gt "$MAXRUN" ]; then
        log "timeout ${MAXRUN}s; killing"; pkill -TERM -P "$PID" 2>/dev/null; kill -TERM "$PID" 2>/dev/null; sleep 5; kill -KILL "$PID" 2>/dev/null
    fi
done
wait "$PID"; rc=$?
log "claude exited rc=$rc"
echo "EXIT $rc" >> "$LOG"; exit "$rc"
