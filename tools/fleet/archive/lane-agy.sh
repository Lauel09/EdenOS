#!/bin/bash
# agy engine for a fleet lane (lane.sh execs this when LANE_ENGINE=agy).
# cwd and lane env (worktree, SYSROOT, MAKEOBJDIRPREFIX) are already set by lane.sh.
# One agy conversation per lane, resumed by id between turns; keeps the lane
# working until LANE_AGY_UNTIL (epoch) / LANE_MIN_S, falls back to the
# opencode engine on quota errors.
set -u
LANE=$1; PROMPT_FILE=$2; LOG=$3
FLEET=${FLEET:-$(CDPATH= cd -- "$(dirname -- "$0")" && pwd)}
E=$(CDPATH= cd -- "$FLEET/.." && pwd)
MODEL=${LANE_AGY_MODEL:-gemini-4-hydrogen-high}
TURN_S=${LANE_AGY_TURN_S:-5400}
UNTIL=${LANE_AGY_UNTIL:-0}
MIN_S=${LANE_MIN_S:-0}
MAX_TURNS=${LANE_AGY_MAX_TURNS:-40}
PROG="$FLEET/progress/$LANE.md"
touch "$LOG"
log() { echo "[lane-agy $LANE $(date '+%H:%M:%S')] $*" >> "$LOG"; }
CID=$(cat "$LOG.agy-cid" 2>/dev/null || true)
UNATT="UNATTENDED FLEET LANE $LANE (engine agy, model $MODEL): you run non-interactively; nobody answers questions. Never ask for confirmation or wait for a reply: decide and act. Run long jobs in the background and poll them. Keep $PROG updated after every meaningful step."
NUDGE="Continue lane $LANE now. Re-read $PROG and ../fleet/test-results/$LANE.md, take the next concrete step and keep working; do not stop to summarise or ask anything. Write the final report only when your task's gate is met."
start=$(date +%s); turns=0; fails=0
log "start model=$MODEL cwd=$(pwd) until=$UNTIL cid=${CID:-new}"
while :; do
    if [ -z "$CID" ]; then
        msg="$UNATT
$(cat "$FLEET/preamble.txt" 2>/dev/null)
$(cat "$PROMPT_FILE")
$(cat "$LOG.cont" 2>/dev/null)"
        set --
    else
        msg="$NUDGE"
        set -- --conversation "$CID"
    fi
    log "turn $((turns + 1)) ${CID:+resume $CID}"
    out=$(nice -n 10 agy -p "$msg" "$@" --model "$MODEL" --mode auto \
        --add-dir "$E/fleet" --add-dir "$E/build" --add-dir "$E/coord" --add-dir "$E/eden-os/out" \
        --output-format json --print-timeout "${TURN_S}s" 2>>"$LOG")
    rc=$?
    printf '%s\n' "$out" | tail -c 3000 >> "$LOG"
    read -r cid status <<EOF2
$(printf '%s' "$out" | python3 -c '
import json,sys
cid=st=""
for l in sys.stdin.read().splitlines():
    try: d=json.loads(l)
    except Exception: continue
    cid=d.get("conversation_id") or cid; st=d.get("status") or st
print(cid or "-", st or "-")' 2>/dev/null)
EOF2
    [ -n "${cid:-}" ] && [ "$cid" != - ] && { CID=$cid; echo "$CID" > "$LOG.agy-cid"; }
    if [ "$rc" != 0 ] || [ "${status:-}" != SUCCESS ]; then
        case "$out$(tail -c 2000 "$LOG")" in *[Qq]uota*|*RESOURCE_EXHAUSTED*|*[Rr]ate\ limit*|*429*)
            log "quota/rate limit on $MODEL; falling back to opencode engine"
            LANE_ENGINE=opencode exec "$FLEET/lane.sh" "$LANE" "$PROMPT_FILE" "$LOG" ;;
        esac
        fails=$((fails + 1)); log "turn failed rc=$rc status=${status:-?} ($fails/5)"
        [ "$fails" -ge 5 ] && { echo "EXIT 1" >> "$LOG"; exit 1; }
        sleep $((fails * 30)); continue
    fi
    fails=0; turns=$((turns + 1)); now=$(date +%s)
    [ -f "$FLEET/progress/$LANE.done-ok" ] && { log "done-ok marker; finished"; echo "EXIT 0" >> "$LOG"; exit 0; }
    [ -f "$FLEET/stop" ] && { log "stop file; finished"; echo "EXIT 0" >> "$LOG"; exit 0; }
    if [ "$turns" -lt "$MAX_TURNS" ] && { [ "$now" -lt "$UNTIL" ] || [ $((now - start)) -lt "$MIN_S" ]; }; then
        sleep 5; continue
    fi
    log "finished after $turns turns, $((now - start))s"; echo "EXIT 0" >> "$LOG"; exit 0
done
