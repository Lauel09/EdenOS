#!/bin/bash
set -u
FLEET=$(cd "$(dirname "$0")" && pwd)
OUT="$FLEET/../eden-os/out"
KEEP_LADDERS=${KEEP_LADDERS:-8}
KEEP_SMALL=${KEEP_SMALL:-20}
DRY=${DRY:-0}
log() { echo "[clean $(date +%H:%M:%S)] $*" >> "$FLEET/clean.log"; }
rmv() { if [ "$DRY" = 1 ]; then echo "would rm $1"; else rm -rf -- "$1"; log "rm $1"; fi; }

running=$(for f in "$FLEET"/running/*.pid; do [ -f "$f" ] && basename "$f" .pid; done)
keep_globs=$(grep -v -E '^\s*(#|$)' "$FLEET/keep.txt" 2>/dev/null)

protected() {
    local n=$1 l g
    for l in $running; do [ "$l" = BULKTEST ] && continue; case "$n" in *"$l"*) return 0;; esac; done
    for g in $keep_globs; do case "$n" in $g) return 0;; esac; done
    return 1
}


protected_keep() {
    local n=$1 g
    for g in $keep_globs; do case "$n" in $g) return 0;; esac; done
    return 1
}

IMG_AGE=${IMG_AGE_MIN:-60}
if [ -d "$OUT" ]; then
    openimg=$(lsof -Fn 2>/dev/null | sed -n 's/^n//p' | grep -E '\.img$' | sort -u)
    find "$OUT" -type f \( -name 'gate*.img' -o -name 'ladder*.img' \) -mmin +"$IMG_AGE" 2>/dev/null |
    while read -r f; do
        printf '%s\n' "$openimg" | grep -qxF "$f" && continue
        hit=0; for c in $(printf %s "${f#"$OUT"/}" | tr / " "); do protected_keep "$c" && hit=1; done
        [ "$hit" = 1 ] || rmv "$f"
    done
fi

B="$OUT/arm64-bulktest"
if [ -d "$B" ]; then
    cd "$B" || exit 0
    ls -td -- */ 2>/dev/null | sed 's:/$::' | tail -n +$((KEEP_LADDERS + 1)) | while read -r d; do
        protected "$d" || rmv "$B/$d"; done
    for pat in 'idle-poll*.log' 'cycle*.log' 'cycle*-runner.py'; do
        ls -t -- $pat 2>/dev/null | tail -n +$((KEEP_SMALL + 1)) | while read -r f; do
            protected "$f" || rmv "$B/$f"; done
    done
fi

[ -d "$OUT" ] && find "$OUT" -maxdepth 1 -mindepth 1 -name 'arm64-*' ! -name arm64-bulktest -mmin +720 2>/dev/null |
while read -r p; do
    n=$(basename "$p")
    case "$n" in arm64-A*|arm64-X*|arm64-*.log|arm64-*.asm) ;; *) continue;; esac
    protected "$n" || rmv "$p"
done

find "$FLEET/logs" -maxdepth 1 -type f -mtime +2 2>/dev/null | while read -r f; do
    protected "$(basename "$f")" || rmv "$f"; done
exit 0
