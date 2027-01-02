#!/bin/sh
# SPDX-License-Identifier: MPL-2.0
# gui-programs.sh -- Keeps the desktop programs in ../build/sysroot-<arch> in step with main.
#
# HB-GUI-interact-gate.sh builds in a private sysroot, normally before the commit exists. It
# saves the programs that it tested; they are copied to the shared sysroot once main holds
# exactly the sources they were built from (at the end of the gate, or in post-commit).
#
# Usage:
#   gui-programs.sh [--arch arm64|amd64] save <snapshot> <sysroot>
#   gui-programs.sh [--arch arm64|amd64] promote
#   gui-programs.sh [--arch arm64|amd64] stale <sysroot> [image]
set -eu

ARCH="${EDEN_ARCH:-arm64}"
while [ $# -gt 0 ]; do
    case "$1" in
        --arch)   [ $# -ge 2 ] || { echo "gui-programs: --arch requires a value" >&2; exit 2; }; ARCH="$2"; shift 2 ;;
        --arch=*) ARCH="${1#*=}"; shift ;;
        *)        break ;;
    esac
done
case "$ARCH" in
    arm64|amd64) ;;
    x86_64) ARCH="amd64" ;;
    *) echo "gui-programs: unsupported arch '$ARCH' (expected arm64|amd64)" >&2; exit 2 ;;
esac

ROOT=$(CDPATH= cd -- "$(dirname -- "$0")/.." && pwd -P)
COMMON=$(cd -- "$(git -C "$ROOT" rev-parse --git-common-dir)" && pwd -P)
MAIN=$(cd -- "$COMMON/.." && pwd -P)
TOP=$(cd -- "$MAIN/.." && pwd -P)
BUILD="${EDEN_BUILD_DIR:-$(CDPATH= cd -- "$ROOT/../build" && pwd -P)}"
W="${EDEN_GUI_GATE_DIR:-$BUILD/gui-gate}"
SHARED="${EDEN_GUI_SHARED_SYSROOT:-$BUILD/sysroot-$ARCH}"
EV="$ROOT/tools/gui-evidence.sh"
cd "$ROOT"

# name|binary|all installed paths (;)|sources (;)
programs() {
    cat <<'LIST'
SkyLightServer|System/Library/CoreServices/SkyLightServer|System/Library/CoreServices/SkyLightServer;usr/local/bin/SkyLightServer;System/Library/LaunchDaemons/com.apple.WindowServer.plist|CoreServices/SkyLightServer;SystemLibrary/LaunchDaemons/com.apple.WindowServer.plist;include/eden/HarmonyMetrics.h;include/eden/EdenDisplayVBlank.h
Dock|System/Library/CoreServices/Dock.app/Contents/MacOS/Dock|System/Library/CoreServices/Dock.app;System/Library/LaunchAgents/com.apple.Dock.agent.plist|CoreServices/Dock;CoreServices/SkyLightServer/CARenderProto.h;include/eden/HarmonyMetrics.h
SystemUIServer|System/Library/CoreServices/SystemUIServer|System/Library/CoreServices/SystemUIServer;System/Library/LaunchAgents/com.apple.SystemUIServer.plist|CoreServices/SystemUIServer;CoreServices/SkyLightServer/CARenderProto.h;include/eden/HarmonyMetrics.h
System Settings|System/Applications/System Settings.app/Contents/MacOS/System Settings|System/Applications/System Settings.app|CoreServices/SystemSettings;include/eden/HarmonyMetrics.h
AppKit|System/Library/Frameworks/AppKit.framework/Versions/C/AppKit|System/Library/Frameworks/AppKit.framework|Frameworks/AppKit;Frameworks/CoreText/KTFont.h;include/eden/HarmonyMetrics.h
CoreText|System/Library/Frameworks/CoreText.framework/Versions/A/CoreText|System/Library/Frameworks/CoreText.framework|Frameworks/CoreText
hidd|usr/libexec/hidd|usr/libexec/hidd|Kernel/Extensions/IOHIDFamily/hidd;Kernel/IOKitUser/hid.subproj/*.h
LIST
}
lines() { printf '%s\n' "$1" | tr ';' '\n'; }
mtime() { python3 -c 'import os, sys; print(int(os.stat(sys.argv[1]).st_mtime))' "$1"; }
when() { python3 -c 'import sys, time; print(time.strftime("%d %b %H:%M", time.localtime(int(sys.argv[1]))))' "$1"; }
touch_epoch() { python3 -c 'import os, sys; t = int(sys.argv[1]); os.utime(sys.argv[2], (t, t))' "$1" "$2"; }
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
        # Do not follow an existing symlink to a directory (BSD -h, GNU -T).
        mv -fh "$2/$f.new.$$" "$2/$f" 2>/dev/null || mv -fT "$2/$f.new.$$" "$2/$f" 2>/dev/null || { rm -f "$2/$f"; mv -f "$2/$f.new.$$" "$2/$f"; }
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
            cp -cRp "$2/$p" "$D.tmp/root/$p" 2>/dev/null || cp -Rp "$2/$p" "$D.tmp/root/$p"
        done
    done
    cp "$1" "$D.tmp/snapshot"
    rm -rf "$D"
    mv "$D.tmp" "$D"
    ls -t "$W/products" | tail -n +6 | while IFS= read -r o; do rm -rf "${W:?}/products/${o:?}"; done
}

product_dirs() {
    if [ "$ROOT" = "$MAIN" ]; then
        # After a pull main has no products of its own; the full gate ran in a track.
        ls -td "$W"/products/* "$TOP"/tracks/*/build/gui-gate/products/* 2>/dev/null |
            sed 's:/$::' || true
    else
        ls -td "$W"/products/* 2>/dev/null | sed 's:/$::' || true
    fi
}

# Match each program to the newest saved product whose watched sources for that program are
# exactly main's. A product from a track is used only when the sources match main exactly.
promote() {
    [ -d "$SHARED" ] || return 0
    CANDIDATES=$(product_dirs)
    SEL=$(mktemp "${TMPDIR:-/tmp}/gui-programs.XXXXXX")
    PROGS="${SEL}.progs"
    programs > "$PROGS"
    # shellcheck disable=SC2086
    python3 - "$ROOT" main "$SEL" "$PROGS" $CANDIDATES <<'PY'
import fnmatch, os, re, subprocess, sys
repo, mainref, outpath, progfile = sys.argv[1:5]
dirs = sys.argv[5:]
skip = re.compile(r'\.(md|txt)$|(^|/)buildstamp\.h$')
raw = subprocess.run(["git", "-C", repo, "ls-tree", "-r", "-z", mainref],
                     capture_output=True, check=True).stdout
mainmap = {}
for rec in raw.split(b"\0"):
    if not rec:
        continue
    meta, rawpath = rec.split(b"\t", 1)
    parts = meta.split(b" ")
    if len(parts) < 3:
        continue
    mode = parts[0].decode()
    if not mode.startswith("100"):
        continue
    path = rawpath.decode("utf-8", "surrogateescape")
    if skip.search(path):
        continue
    mainmap[path] = parts[2].decode()
def matches(path, pats):
    for pat in pats:
        if any(ch in pat for ch in "*?["):
            if fnmatch.fnmatchcase(path, pat):
                return True
        elif path == pat or path.startswith(pat.rstrip("/") + "/"):
            return True
    return False
progs = []
for line in open(progfile):
    line = line.rstrip("\n")
    if not line:
        continue
    name, _bin, _paths, src = line.split("|")
    progs.append((name, [p for p in src.split(";") if p]))
with open(outpath, "w") as out:
    for name, pats in progs:
        want = {p: b for p, b in mainmap.items() if matches(p, pats)}
        chosen = "-"
        for d in dirs:
            snap = os.path.join(d, "snapshot")
            if not os.path.isfile(snap):
                continue
            try:
                have = dict(reversed(l.rstrip("\n").split(" ", 1))
                            for l in open(snap) if l.strip())
            except OSError:
                continue
            have_src = {p: b for p, b in have.items() if matches(p, pats)}
            if have_src == want:
                chosen = d
                break
        out.write(f"{name}\t{chosen}\n")
PY
    L="$W/promote.lock"
    mkdir -p "$W"
    until mkdir "$L" 2>/dev/null; do
        p=$(cat "$L/pid" 2>/dev/null || true)
        if [ -n "$p" ] && ! kill -0 "$p" 2>/dev/null; then rm -rf "${L:?}"; continue; fi
        sleep 1
    done
    trap 'rm -rf "${L:?}"; rm -f "${SEL:?}" "${PROGS:?}"' EXIT
    trap 'exit 130' INT TERM HUP
    echo $$ > "$L/pid"
    OUTDATED=""
    while IFS='|' read -r name bin paths src; do
        D=$(awk -F '\t' -v n="$name" '$1 == n { print $2; exit }' "$SEL")
        ct=$(git_src log -1 --format=%ct main)
        have=0
        [ ! -f "$SHARED/$bin" ] || have=$(mtime "$SHARED/$bin")
        if [ "$have" -ge "${ct:-0}" ]; then
            echo "gui-programs: kept $name (built $(when "$have"), after its last commit)"
            continue
        fi
        if [ -z "$D" ] || [ "$D" = "-" ]; then
            OUTDATED="${OUTDATED:+$OUTDATED, }$name"
            continue
        fi
        lines "$paths" | while IFS= read -r p; do install_path "$D/root" "$SHARED" "$p"; done
        # Tested before the commit, so it can look older than the commit that it matches.
        [ "$(mtime "$SHARED/$bin")" -ge "$ct" ] || touch_epoch "$ct" "$SHARED/$bin"
        echo "gui-programs: updated $name in $SHARED"
    done < "$PROGS"
    [ -z "$OUTDATED" ] || echo "gui-programs: out of date: $OUTDATED"
}

stale() { # SYSROOT [IMAGE]
    programs | while IFS='|' read -r name bin _paths src; do
        [ -f "$1/$bin" ] || continue
        built=$(mtime "$1/$bin")
        # Fast path: one git log per program instead of per-file fork/exec.
        # Only check dirty/untracked files separately.
        why=""
        edited=$(git_src status --porcelain --no-renames -uall | cut -c4- | tr -d '"' | not_code)
        if [ -n "$edited" ]; then
            why=$(printf '%s\n' "$edited" | while IFS= read -r f; do
                [ -e "$f" ] && [ "$f" -nt "$1/$bin" ] || continue
                printf '%s\n' "$f"
                break
            done)
        fi
        if [ -z "$why" ]; then
            last_ct=$(git_src log -1 --format=%ct 2>/dev/null || echo 0)
            if [ "${last_ct:-0}" -gt "$built" ]; then
                why=$(git_src log -1 --name-only --format= 2>/dev/null | not_code | head -n 1)
            fi
        fi
        if [ -n "$why" ]; then
            echo "$name (built $(when "$built")) is older than its source $why"
            continue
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
