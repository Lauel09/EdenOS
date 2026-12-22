#!/bin/bash
# Self-running EdenOS worker fleet supervisor.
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
file_mtime() { [ -e "$1" ] || { echo 0; return; }; python3 -c 'import os,sys; print(int(os.path.getmtime(sys.argv[1])))' "$1" 2>/dev/null || echo 0; }
is_shared_lane() { case "$1" in COORD|BULKTEST*) return 0 ;; *) return 1 ;; esac; }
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
            if [ -f "$FLEET/done/$lane.env" ]; then
                cp "$FLEET/done/$lane.env" "$FLEET/queue/.$lane.env.tmp" && mv -f "$FLEET/queue/.$lane.env.tmp" "$FLEET/queue/$lane.env"
            fi
            cp "$FLEET/done/$lane.$st.txt" "$FLEET/queue/.$lane.txt.tmp" && mv -f "$FLEET/queue/.$lane.txt.tmp" "$FLEET/queue/$lane.txt"
            rm -f "$FLEET/logs/$lane.log.sid"; say "lane $lane requeued (persistent)"
        fi
    done
    nowc=$(date +%s)
    if [ ! -f "$FLEET/stop" ] && [ ! -f "$FLEET/running/COORD.pid" ] && [ ! -f "$FLEET/queue/COORD.txt" ] \
       && [ $((nowc - LAST_COORD)) -ge "${COORD_GAP_S:-600}" ] \
       && { [ "$ENDED" = 1 ] || { [ "$n" -lt "$MAX" ] && ! ls "$FLEET"/queue/*.txt >/dev/null 2>&1; } || [ $((nowc - LAST_COORD)) -ge "${COORD_EVERY_S:-3600}" ]; }; then
        ENDED=0; LAST_COORD=$nowc; rm -f "$FLEET/logs/COORD.log.sid"
        printf 'LANE_WORKTREE=0\nLANE_TOOL_STALL_S=3600\nLANE_MODELS_FILE=%s\n' "$FLEET/models-coord.txt" > "$FLEET/running/.COORD.env.tmp"
        mv -f "$FLEET/running/.COORD.env.tmp" "$FLEET/running/COORD.env"
        cp "$FLEET/coord.txt" "$FLEET/running/.COORD.txt.tmp" && mv -f "$FLEET/running/.COORD.txt.tmp" "$FLEET/running/COORD.txt"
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
        case "$lane" in .*|*.tmp) continue ;; esac
        if [ -f "$(pidf "$lane")" ] && kill -0 "$(cat "$(pidf "$lane")" 2>/dev/null)" 2>/dev/null; then
            rm -f "$f" "$FLEET/queue/$lane.env"
            say "lane $lane already running, dropped duplicate queue entry"
            continue
        fi
        if [ ! -f "$FLEET/queue/$lane.env" ]; then
            fage=$(( $(date +%s) - $(file_mtime "$f") ))
            [ "$fage" -lt "${QUEUE_ENV_GRACE_S:-30}" ] && continue
        fi
        rm -f "$FLEET/running/$lane.env"
        if [ -f "$FLEET/queue/$lane.env" ]; then
            mv -f "$FLEET/queue/$lane.env" "$FLEET/running/$lane.env"
        else
            : > "$FLEET/running/$lane.env"
        fi
        if ! is_shared_lane "$lane" && ! grep -qx 'LANE_SHARED_TREE=1' "$FLEET/running/$lane.env" 2>/dev/null; then
            grep -v '^LANE_WORKTREE=' "$FLEET/running/$lane.env" > "$FLEET/running/.$lane.env.tmp" 2>/dev/null || : > "$FLEET/running/.$lane.env.tmp"
            printf 'LANE_WORKTREE=1\n' >> "$FLEET/running/.$lane.env.tmp"
            mv -f "$FLEET/running/.$lane.env.tmp" "$FLEET/running/$lane.env"
            wt_parent=${EDEN_PARENT:-$(CDPATH= cd -- "$(dirname -- "$LANE_DIR")" && pwd -P)}
            if [ ! -d "$wt_parent/wt/$lane" ] && [ -f "$LANE_DIR/tools/fleet/wt.sh" ]; then
                if ! sh "$LANE_DIR/tools/fleet/wt.sh" create "$lane" --from HEAD --sparse auto >> "$FLEET/logs/$lane.log" 2>&1; then
                    mv -f "$FLEET/running/$lane.env" "$FLEET/done/$lane.env" 2>/dev/null || true
                    mv -f "$f" "$FLEET/done/$lane.failed.txt" 2>/dev/null || true
                    say "lane $lane aborted (wt.sh create failed)"
                    continue
                fi
            fi
        fi
        mv -f "$f" "$FLEET/running/$lane.txt"
        (
            [ -f "$FLEET/running/$lane.env" ] && set -a && . "$FLEET/running/$lane.env" && set +a
            exec "$FLEET/lane.sh" "$lane" "$FLEET/running/$lane.txt" "$FLEET/logs/$lane.log"
        ) &
        echo $! > "$(pidf "$lane")"; n=$((n + 1))
        say "lane $lane started"
        sleep "${QUEUE_START_SLEEP_S:-15}"
    done
    if [ -f "$FLEET/stop" ] && [ "$n" -eq 0 ]; then say "stop file present, all lanes finished"; exit 0; fi
    sleep "${FLEET_LOOP_SLEEP_S:-20}"
done
