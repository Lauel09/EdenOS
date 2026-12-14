#!/bin/bash
set -u
FLEET=$(CDPATH= cd -- "$(dirname -- "$0")" && pwd); export FLEET
export PATH="$FLEET/bin:$PATH" TARGET_ARCH=arm64 MACBUILD_TARGET_ARCH=arm64
export BOOT_SLOTS=${BOOT_SLOTS:-"1 2 3"}
export XDG_CONFIG_HOME="$FLEET/oc-xdg" OPENCODE_DISABLE_FILEWATCHER=1
if [ -z "${LANE_DIR:-}" ]; then
    if [ -d "$FLEET/../EdenOS" ]; then LANE_DIR="$FLEET/../EdenOS"; else LANE_DIR="$FLEET/../eden-os"; fi
fi
export LANE_DIR
MAX=${FLEET_MAX:-6}; ENDED=0; LAST_COORD=0
mkdir -p "$FLEET/queue" "$FLEET/logs" "$FLEET/done" "$FLEET/running"
say() { echo "[fleet $(date '+%H:%M:%S')] $*" | tee -a "$FLEET/fleet.log"; }
pidf() { echo "$FLEET/running/$1.pid"; }
trap 'say "stopping"; kill $CLEANER 2>/dev/null; for f in "$FLEET"/running/*.pid; do [ -f "$f" ] && { p=$(cat "$f"); pkill -TERM -P "$p"; kill "$p"; }; done 2>/dev/null; exit 0' INT TERM
say "start (max $MAX, repo $LANE_DIR)"
( while sleep 1800; do "$FLEET/clean.sh"; done ) &
CLEANER=$!
while true; do
    n=0
    for f in "$FLEET"/running/*.pid; do
        [ -f "$f" ] || continue
        lane=$(basename "$f" .pid); p=$(cat "$f")
        if kill -0 "$p" 2>/dev/null; then n=$((n + 1)); continue; fi
        rc=$(tail -1 "$FLEET/logs/$lane.log" 2>/dev/null | sed -n 's/^EXIT //p')
        st=$([ "$rc" = 0 ] && echo done || echo failed)
        mv "$FLEET/running/$lane.txt" "$FLEET/done/$lane.$st.txt" 2>/dev/null
        [ -f "$FLEET/running/$lane.env" ] && mv "$FLEET/running/$lane.env" "$FLEET/done/$lane.env"
        rm -f "$f"
        say "lane $lane $st (EXIT ${rc:-none})"; "$FLEET/clean.sh"
        [ "$lane" != COORD ] && ENDED=1
        if grep -qx "$lane" "$FLEET/persistent.txt" 2>/dev/null && [ ! -f "$FLEET/stop" ]; then
            cp "$FLEET/done/$lane.$st.txt" "$FLEET/queue/$lane.txt"
            [ -f "$FLEET/done/$lane.env" ] && cp "$FLEET/done/$lane.env" "$FLEET/queue/$lane.env"
            rm -f "$FLEET/logs/$lane.log.sid"; say "lane $lane requeued (persistent)"
        fi
    done
    nowc=$(date +%s)
    if [ ! -f "$FLEET/stop" ] && [ ! -f "$FLEET/running/COORD.pid" ] && [ ! -f "$FLEET/queue/COORD.txt" ] \
       && [ $((nowc - LAST_COORD)) -ge "${COORD_GAP_S:-600}" ] \
       && { [ "$ENDED" = 1 ] || { [ "$n" -lt "$MAX" ] && ! ls "$FLEET"/queue/*.txt >/dev/null 2>&1; } || [ $((nowc - LAST_COORD)) -ge "${COORD_EVERY_S:-3600}" ]; }; then
        ENDED=0; LAST_COORD=$nowc; rm -f "$FLEET/logs/COORD.log.sid"
        cp "$FLEET/coord.txt" "$FLEET/running/COORD.txt"
        printf 'LANE_WORKTREE=0\nLANE_TOOL_STALL_S=3600\nLANE_MODELS_FILE=%s\n' "$FLEET/models-coord.txt" > "$FLEET/running/COORD.env"
        (
            set -a; . "$FLEET/running/COORD.env"; set +a
            exec "$FLEET/lane.sh" COORD "$FLEET/running/COORD.txt" "$FLEET/logs/COORD.log"
        ) &
        echo $! > "$(pidf COORD)"; say "lane COORD started"
    fi
    [ -s "$FLEET/max" ] && MAX=$(cat "$FLEET/max")
    [ -f "$FLEET/stop" ] && MAX=0
    for f in "$FLEET"/queue/*.txt; do
        [ -f "$f" ] || continue
        [ "$n" -ge "$MAX" ] && break
        lane=$(basename "$f" .txt)
        mv "$f" "$FLEET/running/$lane.txt"
        [ -f "$FLEET/queue/$lane.env" ] && mv "$FLEET/queue/$lane.env" "$FLEET/running/$lane.env"
        (
            [ -f "$FLEET/running/$lane.env" ] && set -a && . "$FLEET/running/$lane.env" && set +a
            exec "$FLEET/lane.sh" "$lane" "$FLEET/running/$lane.txt" "$FLEET/logs/$lane.log"
        ) &
        echo $! > "$(pidf "$lane")"; n=$((n + 1))
        say "lane $lane started"
        sleep 15
    done
    if [ -f "$FLEET/stop" ] && [ "$n" -eq 0 ]; then say "stop file present, all lanes finished"; exit 0; fi
    sleep 20
done
