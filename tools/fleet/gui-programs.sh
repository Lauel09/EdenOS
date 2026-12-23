#!/bin/sh
# SPDX-License-Identifier: MPL-2.0
# gui-programs.sh -- Keeps the desktop programs in ../build/sysroot-arm64 in step with main.
#
# HB-GUI-interact-gate.sh builds in a private sysroot, normally before the commit exists. It
# saves the programs that it tested; they are copied to the shared sysroot once main holds
# exactly the sources they were built from (at the end of the gate, or in post-commit).
#
# Usage:
#   gui-programs.sh save <snapshot> <sysroot>   keep the programs of a gate pass (gate only)
#   gui-programs.sh promote                     copy the newest pass that matches main
#   gui-programs.sh stale <sysroot> [image]     name programs older than their source
set -eu

ROOT=$(CDPATH= cd -- "$(dirname -- "$0")/../.." && pwd -P)
BUILD=$(CDPATH= cd -- "$ROOT/../build" && pwd -P)
W="${EDEN_GUI_GATE_DIR:-$BUILD/gui-gate}"
SHARED="${EDEN_GUI_SHARED_SYSROOT:-$BUILD/sysroot-arm64}"
EV="$ROOT/tools/fleet/gui-evidence.sh"
cd "$ROOT"

# name|binary|all installed paths (;)|sources (;)
programs() {
    cat <<'LIST'
SkyLightServer|System/Library/CoreServices/SkyLightServer|System/Library/CoreServices/SkyLightServer;usr/local/bin/SkyLightServer;System/Library/LaunchDaemons/com.apple.WindowServer.plist|CoreServices/SkyLightServer;include/eden/HarmonyMetrics.h
Dock|System/Library/CoreServices/Dock.app/Contents/MacOS/Dock|System/Library/CoreServices/Dock.app;System/Library/LaunchAgents/com.apple.Dock.agent.plist|CoreServices/Dock;CoreServices/SkyLightServer/CARenderProto.h;include/eden/HarmonyMetrics.h
SystemUIServer|System/Library/CoreServices/SystemUIServer|System/Library/CoreServices/SystemUIServer;System/Library/LaunchAgents/com.apple.SystemUIServer.plist|CoreServices/SystemUIServer;CoreServices/SkyLightServer/CARenderProto.h;include/eden/HarmonyMetrics.h
System Settings|System/Applications/System Settings.app/Contents/MacOS/System Settings|System/Applications/System Settings.app|CoreServices/SystemSettings;include/eden/HarmonyMetrics.h
AppKit|System/Library/Frameworks/AppKit.framework/Versions/C/AppKit|System/Library/Frameworks/AppKit.framework|Frameworks/AppKit;Frameworks/CoreText/KTFont.h;include/eden/HarmonyMetrics.h
CoreText|System/Library/Frameworks/CoreText.framework/Versions/A/CoreText|System/Library/Frameworks/CoreText.framework|Frameworks/CoreText
hidd|usr/libexec/hidd|usr/libexec/hidd|Kernel/Extensions/IOHIDFamily/hidd;Kernel/IOKitUser/hid.subproj/*.h
LIST
}
lines() { printf '%s\n' "$1" | tr ';' '\n'; }
mtime() { stat -f %m "$1" 2>/dev/null || stat -c %Y "$1"; }
when() { date -r "$1" '+%d %b %H:%M' 2>/dev/null || date -d "@$1" '+%d %b %H:%M'; }
not_code() { grep -vE '\.(md|txt)$|(^|/)buildstamp\.h$|(^|/)tests/' || true; }
# git_src ARGS... : run git with the program's sources ($src) as pathspecs
git_src() {
    _ifs=$IFS
    IFS=';'
    set -f
    # shellcheck disable=SC2086 # split on ';'
    set -- "$@" -- $src
    set +f
    IFS=$_ifs
    git "$@"
}

# Replaces files one by one, so that a reader never sees half a file.
install_path() { # FROM TO PATH
    (cd "$1" && find "$3" \( -type f -o -type l \)) | while IFS= read -r f; do
        mkdir -p "$2/$(dirname -- "$f")"
        rm -f "$2/$f.new.$$"
        cp -pP "$1/$f" "$2/$f.new.$$"
        # -h: do not follow an existing link to a directory
        mv -fh "$2/$f.new.$$" "$2/$f"
    done
}

save() { # SNAPSHOT SYSROOT
    N=$(git hash-object "$1")
    D="$W/products/$N"
    rm -rf "$D.tmp"
    mkdir -p "$D.tmp/root"
    programs | while IFS='|' read -r _name _bin paths _src; do
        lines "$paths" | while IFS= read -r p; do
            mkdir -p "$D.tmp/root/$(dirname -- "$p")"
            cp -cRp "$2/$p" "$D.tmp/root/$p"
        done
    done
    cp "$1" "$D.tmp/snapshot"
    rm -rf "$D"
    mv "$D.tmp" "$D"
    ls -t "$W/products" | tail -n +6 | while IFS= read -r o; do rm -rf "${W:?}/products/${o:?}"; done
}

promote() {
    [ -d "$W/products" ] && [ -d "$SHARED" ] || return 0
    D=""
    for n in $(ls -t "$W/products"); do
        [ -f "$W/products/$n/snapshot" ] || continue
        if sh "$EV" on-main "$W/products/$n/snapshot"; then
            D="$W/products/$n"
            break
        fi
    done
    [ -n "$D" ] || { echo "gui-programs: no saved gate pass matches main; shared sysroot unchanged"; return 0; }
    L="$W/promote.lock"
    until mkdir "$L" 2>/dev/null; do
        p=$(cat "$L/pid" 2>/dev/null || true)
        if [ -n "$p" ] && ! kill -0 "$p" 2>/dev/null; then rm -rf "${L:?}"; continue; fi
        sleep 1
    done
    trap 'rm -rf "${L:?}"' EXIT
    trap 'exit 130' INT TERM HUP
    echo $$ > "$L/pid"
    programs | while IFS='|' read -r name bin paths src; do
        ct=$(git_src log -1 --format=%ct main)
        have=0
        [ ! -f "$SHARED/$bin" ] || have=$(mtime "$SHARED/$bin")
        if [ "$have" -ge "${ct:-0}" ]; then
            echo "gui-programs: kept $name (built $(when "$have"), after its last commit)"
            continue
        fi
        lines "$paths" | while IFS= read -r p; do install_path "$D/root" "$SHARED" "$p"; done
        # Tested before the commit, so it can look older than the commit that it matches.
        [ "$(mtime "$SHARED/$bin")" -ge "$ct" ] || touch -t "$(date -r "$ct" +%Y%m%d%H%M.%S)" "$SHARED/$bin"
        echo "gui-programs: updated $name in $SHARED"
    done
}

stale() { # SYSROOT [IMAGE]
    programs | while IFS='|' read -r name bin _paths src; do
        [ -f "$1/$bin" ] || continue
        built=$(mtime "$1/$bin")
        newer=$(git_src ls-files -co --exclude-standard | not_code | while IFS= read -r f; do
            [ ! "$f" -nt "$1/$bin" ] || printf '%s\n' "$f"
        done)
        if [ -n "$newer" ]; then
            # A checkout touches files without changing them: for clean files trust the commit time.
            edited=$(git_src status --porcelain --no-renames -uall | cut -c4- | tr -d '"')
            why=$(printf '%s\n' "$newer" | while IFS= read -r f; do
                if ! printf '%s\n' "$edited" | grep -qxF -- "$f"; then
                    [ "$(git log -1 --format=%ct -- "$f")" -gt "$built" ] || continue
                fi
                printf '%s\n' "$f"
                break
            done)
            if [ -n "$why" ]; then
                echo "$name (built $(when "$built")) is older than its source $why"
                continue
            fi
        fi
        if [ -n "${2:-}" ] && [ "$1/$bin" -nt "$2" ]; then
            echo "$name in the cached disk image is older than the sysroot's; run without --reuse-img"
        fi
    done
}

case "${1:-}" in
    save) [ $# = 3 ] || exit 2; save "$2" "$3" ;;
    promote) promote ;;
    stale) [ $# -ge 2 ] || exit 2; stale "$2" "${3:-}" ;;
    *) sed -n '2,12p' "$0" >&2; exit 2 ;;
esac
