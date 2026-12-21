#!/bin/bash
set -u
LANE=$1; PROMPT_FILE=$2; LOG=$3
FLEET=${FLEET:-$(CDPATH= cd -- "$(dirname -- "$0")" && pwd)}
TRIES=${LANE_TRIES:-20}; START_S=${LANE_START_S:-180}
STALL_S=${LANE_STALL_S:-1200}; TOOL_STALL_S=${LANE_TOOL_STALL_S:-3600}
CTX_MAX=160000
PROG="$FLEET/progress/$LANE.md"; mkdir -p "$FLEET/progress"
STICKY=""
DB=${OPENCODE_DB:-$HOME/.local/share/opencode/opencode.db}
TITLE="eden-lane-$LANE"
[ "$LANE" = COORD ] && [ -s "$FLEET/coord.engine" ] && exec "$FLEET/coord-claude.sh" "$@"
cd "${LANE_DIR:-.}" || exit 2
mkdir -p "$FLEET/cooldown"; touch "$LOG"

log() { echo "[lane.sh $LANE $(date '+%H:%M:%S')] $*" >> "$LOG"; }
q() { sqlite3 "file:$DB?mode=ro" "$1" 2>/dev/null; }
key() { echo "$1" | tr '/' '_'; }
if [ "${LANE_WORKTREE:-1}" = 1 ]; then
    _wt_parent=${EDEN_PARENT:-$(CDPATH= cd -- "$(dirname -- "${LANE_DIR:-$FLEET/../eden-os}")" && pwd -P)}
    LANE_WORKTREE_DIR=${LANE_WORKTREE_DIR:-$_wt_parent/wt/$LANE}
    export LANE_WORKTREE=1 EDEN_LANE=$LANE LANE_WORKTREE_DIR
    export SYSROOT="$_wt_parent/build/sysroot-$LANE"
    export SYSROOT_DIR=$SYSROOT
    export EDEN_BUILD_DIR=${EDEN_BUILD_DIR:-$_wt_parent/build}
    export MAKEOBJDIRPREFIX=${MAKEOBJDIRPREFIX:-$EDEN_BUILD_DIR/out/arm64-obj-$LANE}
    export CCACHE_DIR=${CCACHE_DIR:-$EDEN_BUILD_DIR/ccache}
    export CCACHE_BASEDIR=${CCACHE_BASEDIR:-$_wt_parent}
    export CCACHE_NOHASHDIR=${CCACHE_NOHASHDIR:-1}
    export CCACHE_SLOPPINESS=${CCACHE_SLOPPINESS:-time_macros,include_file_mtime,pch_defines,file_stat_matches}
    export CCACHE_MAXSIZE=${CCACHE_MAXSIZE:-20G}
    mkdir -p "$MAKEOBJDIRPREFIX"
    if [ -d "$LANE_WORKTREE_DIR" ]; then cd "$LANE_WORKTREE_DIR" || exit 2; else log "LANE_WORKTREE=1 but $LANE_WORKTREE_DIR missing; run: sh tools/fleet/wt.sh create $LANE (staying in $(pwd))"; fi
    log "worktree mode: cwd=$(pwd) SYSROOT=$SYSROOT MAKEOBJDIRPREFIX=$MAKEOBJDIRPREFIX"
    unset _wt_parent
fi
[ "${LANE_ENGINE:-opencode}" = agy ] && FLEET="$FLEET" exec "$FLEET/lane-agy.sh" "$LANE" "$PROMPT_FILE" "$LOG"

pick_model() {
    local now m until
    now=$(date +%s)
    while read -r m; do
        case "$m" in ''|\#*) continue ;; esac
        until=$(cat "$FLEET/cooldown/$(key "$m")" 2>/dev/null || echo 0)
        [ "$now" -ge "${until:-0}" ] && { echo "$m"; return 0; }
    done < "${LANE_MODELS_FILE:-$FLEET/models.txt}"
    return 1
}
earliest_cooldown() {
    local best=0 f v
    for f in "$FLEET"/cooldown/*; do
        [ -f "$f" ] || continue; v=$(cat "$f")
        { [ "$best" = 0 ] || [ "$v" -lt "$best" ]; } && best=$v
    done
    echo "$best"
}
cool() { echo $(( $(date +%s) + $2 )) > "$FLEET/cooldown/$(key "$1")"; log "model $1 cooling for $2s ($3)"; }
model_error_cooldown() {
    case "$1" in
        *'has been deprecated'*) echo 2592000 ;;
        *'usage limit reached'*) echo 3600 ;;
        *'Model is unavailable'*|*'Upstream request failed'*) echo 1800 ;;
        *'rate limit'*|*'Rate limit'*|*' 429'*|*'Too Many Requests'*) echo 600 ;;
        *) echo 0 ;;
    esac
}
has_children() { [ -n "$(pgrep -P "$1")" ]; }
finished() {
    [ -n "$SID" ] || return 1
    local fin open
    fin=$(q "select json_extract(data,'\$.finish') from session_message where session_id='$SID' and type='assistant' order by seq desc limit 1")
    open=$(q "select count(*) from session_part where session_id='$SID' and type='tool' and json_extract(data,'\$.state.status') in ('running','pending')")
    [ "$fin" = stop ] && [ "${open:-1}" = 0 ]
}
ctx_window() {
    sqlite3 "file:$DB?mode=ro" "select value from kv where key='models-dev:v2:catalog'" 2>/dev/null | M="$1" python3 -c '
import json,os,sys
try:
    m=os.environ["M"].split("#")[0]; prov,mid=m.split("/",1)
    d=json.loads(json.load(sys.stdin)["body"])
    print(int(d[prov]["models"][mid]["limit"]["context"]))
except Exception: print(0)'
}
ctx_cap() {
    [ -n "${LANE_CTX_MAX:-}" ] && { echo "$LANE_CTX_MAX"; return; }
    local w; w=$(ctx_window "$1")
    if [ "${w:-0}" -gt 0 ]; then python3 -c "print(int($w*${LANE_CTX_FRAC:-0.65}))"; else echo 160000; fi
}
ctx_tokens() {
    q "select coalesce(json_extract(data,'\$.tokens.input'),0)+coalesce(json_extract(data,'\$.tokens.cache.read'),0)+coalesce(json_extract(data,'\$.tokens.cache.write'),0) from session_message where session_id='$SID' and type='assistant' order by seq desc limit 1"
}
tool_running() {
    [ "$(q "select count(*) from (select data from session_message where session_id='$SID' and type='assistant' order by seq desc limit 1) m, json_each(m.data,'\$.content') t where json_extract(t.value,'\$.type')='tool' and json_extract(t.value,'\$.state.status') in ('running','pending')")" != 0 ]
}
handoff() {
    q "select group_concat(json_extract(t.value,'\$.text'),char(10)) from (select data from session_message where session_id='$1' and type='assistant' order by seq desc limit 6) m, json_each(m.data,'\$.content') t where json_extract(t.value,'\$.type')='text'" | tail -c 3000
}
find_sid() { q "select id from session_v2 where title='$TITLE' and time_created>=$T0 order by time_created desc limit 1"; }

reset_ctx() {
    { echo; echo "CONTINUATION: this lane already ran in an earlier session that hit its context limit and was replaced by you (fresh context). Do NOT restart from scratch. Read your progress notes $PROG, git status/diff and the files/logs they name, then continue from where it stopped and finish the task, including the final report. Last words of the previous session:"; handoff "$SID"; } > "$LOG.cont"
    STICKY=$MODEL; SID=""; rm -f "$LOG.sid"; T0=$(( $(date +%s) * 1000 ))
}
T0=$(( $(date +%s) * 1000 ))
SID=$(cat "$LOG.sid" 2>/dev/null || true)
[ -n "$SID" ] && T0=0
NICE=""
if [ "${LANE_ROLE:-}" != bulktest ]; then
    export CMAKE_BUILD_PARALLEL_LEVEL=${CMAKE_BUILD_PARALLEL_LEVEL:-2}
    [ "${LANE_NICE:-1}" = 1 ] && command -v taskpolicy >/dev/null && NICE="taskpolicy -b"
fi
fails=0; runs=0; nudges=0; NUDGE=0; LANE_T_START=$(date +%s)
while [ "$fails" -lt "$TRIES" ] && [ "$runs" -lt 400 ]; do
    runs=$((runs + 1))
    if [ -n "$STICKY" ]; then MODEL=$STICKY; STICKY=""
    elif ! MODEL=$(pick_model); then
        wake=$(earliest_cooldown); wait_s=$(( wake - $(date +%s) )); [ "$wait_s" -lt 30 ] && wait_s=30
        log "all models cooling; sleeping ${wait_s}s"
        sleep "$wait_s"; continue
    fi
    [ -z "$SID" ] && SID=$(find_sid)
    [ "$NUDGE" = 1 ] && [ -z "$SID" ] && NUDGE=0
    mark=$(wc -c < "$LOG" 2>/dev/null || echo 0)
    if [ -n "$SID" ]; then
        log "run $runs (fails $fails/$TRIES): resume $SID on $MODEL"
        $NICE opencode run --standalone --auto -m "$MODEL" -s "$SID" \
            "$(cat "$(dirname "$0")/preamble.txt" 2>/dev/null) $( [ "$NUDGE" = 1 ] && echo "STAY ALIVE: you ended this lane before its end condition (read your lane prompt: the MUST NOT end clause). Do not end now: continue the next item of your goal, poll your fleet/test-results file in a background loop, fix what results show. Only if the goal is truly met and verified, create fleet/progress/$LANE.done-ok with one line of evidence, then end." || echo "You were interrupted (hang, crash or model switch) and restarted, possibly as a different model.") Check what was already done (git status/diff, files written, your earlier messages), then continue the original task to completion and write the final report." >> "$LOG" 2>&1 &
    else
        log "run $runs (fails $fails/$TRIES): fresh start on $MODEL"
        $NICE opencode run --standalone --auto -m "$MODEL" --title "$TITLE" "$(cat "$(dirname "$0")/preamble.txt" 2>/dev/null; cat "$PROMPT_FILE"; cat "$LOG.cont" 2>/dev/null)" >> "$LOG" 2>&1 &
    fi
    PID=$!; begin=$(date +%s); hung=""; NUDGE=0
    CTX_MAX=$(ctx_cap "$MODEL"); [ "$runs" -le 1 ] && log "context retire threshold $CTX_MAX on $MODEL"
    while kill -0 "$PID" 2>/dev/null; do
        sleep 10; now=$(date +%s)
        if [ -z "$SID" ]; then
            SID=$(find_sid); [ -n "$SID" ] && echo "$SID" > "$LOG.sid"
        fi
        if [ -z "$SID" ]; then
            [ $((now - begin)) -gt "$START_S" ] && { hung="no session after ${START_S}s"; break; }
            continue
        fi
        upd=$(q "select time_updated/1000 from session_v2 where id='$SID'")
        [ -z "$upd" ] && continue
        [ "$upd" -lt "$begin" ] && upd=$begin
        if [ $((now - upd)) -gt "$STALL_S" ] && ! has_children "$PID"; then hung="idle ${STALL_S}s, no tool running"; break; fi
        if [ $((now - upd)) -gt "$TOOL_STALL_S" ]; then hung="tool stuck ${TOOL_STALL_S}s"; break; fi
        ctx=$(ctx_tokens); if [ "${ctx:-0}" -gt "$CTX_MAX" ] && ! tool_running; then hung=ctx; break; fi
    done
    if [ "$hung" = ctx ]; then
        log "context ${ctx} > ${CTX_MAX} on $MODEL; fresh session, same model"
        pkill -TERM -P "$PID" 2>/dev/null; kill -TERM "$PID" 2>/dev/null; sleep 5; kill -KILL "$PID" 2>/dev/null
        reset_ctx; continue
    fi
    if [ -n "$hung" ]; then
        log "HANG ($hung) on $MODEL; killing $PID"
        pkill -TERM -P "$PID" 2>/dev/null; kill -TERM "$PID" 2>/dev/null; sleep 5; kill -KILL "$PID" 2>/dev/null
        fails=$((fails + 1)); sleep $(( fails < 6 ? fails * 5 : 30 )); continue
    fi
    wait "$PID"; rc=$?
    if [ "$rc" -eq 0 ] && finished; then
        if [ $(( $(date +%s) - LANE_T_START )) -lt "${LANE_MIN_S:-0}" ] && [ "$nudges" -lt "${LANE_MAX_NUDGES:-3}" ] && [ ! -f "$FLEET/progress/$LANE.done-ok" ]; then
            nudges=$((nudges + 1)); NUDGE=1
            log "ended after $(( $(date +%s) - LANE_T_START ))s < LANE_MIN_S=${LANE_MIN_S}; nudge $nudges/${LANE_MAX_NUDGES:-3}, resuming"
            continue
        fi
        log "finished on $MODEL"; echo "EXIT 0" >> "$LOG"; exit 0
    fi
    out=$(tail -c +"$((mark + 1))" "$LOG" | tail -c 6000)
    case "$out" in *'context length'*|*'context window'*|*'maximum context'*|*'prompt is too long'*|*'ContextOverflow'*|*'context_length_exceeded'*)
        log "context overflow on $MODEL; fresh session, same model"; reset_ctx; continue ;; esac
    cd_s=$(model_error_cooldown "$out")
    if [ "$cd_s" -gt 0 ]; then
        cool "$MODEL" "$cd_s" "$(echo "$out" | grep -m1 -E 'Error' | sed 's/\x1b\[[0-9;]*m//g' | cut -c1-80)"
        continue
    fi
    log "run ended rc=$rc without finishing on $MODEL"
    fails=$((fails + 1)); sleep $(( fails < 6 ? fails * 5 : 30 ))
done
log "gave up (fails $fails, runs $runs)"
echo "EXIT 1" >> "$LOG"; exit 1
