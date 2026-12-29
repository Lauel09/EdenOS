#!/bin/sh
# SPDX-License-Identifier: MPL-2.0
# gui-evidence.sh -- Content-addressed proof that UI code passed HB-GUI-interact-gate.sh.
#
# A pass records the git blob of every watched file it was built from. The hooks accept a
# commit only if one pass covers all of its watched blobs, so evidence can be neither stale
# nor claimed by hand, and checking it is instant.
#
#   gui   UI code            needs a full gate pass (build + live desktop at 2x; --all-scales adds 1x)
#   build existing headers   need at least a --build-only pass (every UI consumer compiles)
#
# While the user marker ../build/gui-gate/paused exists in the main checkout, UI code needs only
# a --build-only pass: the user checks the live desktop by hand. Delete that file to require the
# full gate again. Old markers inside tracks are ignored. Track/* commits and pushes may always
# use --build-only; check `covers` before merging to require a full pass for the PR or batch.
#
# A branch whose UI code and existing headers are exactly those of the main it includes has
# nothing of its own to prove, so merging main into it needs no pass. A branch with UI changes
# of its own still needs one for the merged result.
#
# Usage:
#   gui-evidence.sh snapshot                      print "<blob> <path>" for the working tree
#   gui-evidence.sh record <gui|build> <snapshot> store a pass (called by the gate only)
#   gui-evidence.sh has <gui|build> <snapshot>    exit 0 if this exact tree already passed
#   gui-evidence.sh on-main <snapshot>            exit 0 if main holds these UI sources
#   gui-evidence.sh check-staged                  pre-commit
#   gui-evidence.sh check-range [--ref RREF] <old> <new>  pre-push
#   gui-evidence.sh covers <ref> | <old> <new>    full-gate proof for a PR or batch before merge
set -eu

ROOT=$(git rev-parse --show-toplevel)
cd "$ROOT"
COMMON=$(cd "$(git rev-parse --git-common-dir)" && pwd -P)
MAIN=$(cd "$COMMON/.." && pwd -P)
TOP=$(cd "$MAIN/.." && pwd -P)
MAIN_BUILD="$MAIN/../build"
# tracks have their own ../build; other worktrees share the one of the main checkout
BUILD="$ROOT/../build"
[ -d "$BUILD" ] || BUILD="$MAIN/../build"
STORE="${EDEN_GUI_EVIDENCE_DIR:-$BUILD/gui-gate/passed}"
# only the marker in the main checkout counts; old markers inside tracks are ignored
PAUSED="$MAIN_BUILD/gui-gate/paused"
GATE="sh tools/tests/HB-GUI-interact-gate.sh --arch arm64"

GUI_DIRS="CoreServices/SkyLightServer CoreServices/Dock CoreServices/SystemUIServer
CoreServices/SystemSettings CoreServices/loginwindow Frameworks/AppKit Frameworks/CoreText
Frameworks/SkyLight
Kernel/IOKitUser/hid.subproj Kernel/Extensions/IOHIDFamily Kernel/Extensions/EdenVirtIOHID
Kernel/Extensions/IOVirtIOGPU Kernel/Extensions/EdenIntelHDA include/eden/HarmonyMetrics.h
SystemLibrary/LaunchDaemons/com.apple.WindowServer.plist
tools/qemu/eden-desktop.sh tools/tests/HB-GUI-interact-gate.sh
tools/tests/desktop-e2e/gui_interact_driver.py tools/tests/desktop-e2e/gui_probes.py
tools/tests/desktop-e2e/panic_capture.py tools/tests/desktop-e2e/build-gui-probes.sh
tools/tests/desktop-e2e/guest_agent.c"
GUI_RE="^($(printf '%s' "$GUI_DIRS" | tr '\n ' '||' | sed 's/\./\\./g'))(/|\$)"
HDR_RE='^(Frameworks|PrivateFrameworks|include/eden)/.*\.(h|hpp)$'
SKIP_RE='\.(md|txt)$|(^|/)buildstamp\.h$'

gui_only() { grep -E "$GUI_RE" | grep -vE "$SKIP_RE" || true; }
hdr_only() { grep -E "$HDR_RE" | grep -vE "$GUI_RE|$SKIP_RE" || true; }

snapshot() {
    git ls-files -co --exclude-standard -- $GUI_DIRS Frameworks PrivateFrameworks include/eden |
        sort -u | grep -E "$GUI_RE|$HDR_RE" | grep -vE "$SKIP_RE" |
        while IFS= read -r f; do [ -f "$f" ] && [ ! -L "$f" ] && printf '%s\n' "$f"; done > "$1.p" || true
    git hash-object --stdin-paths < "$1.p" | paste -d' ' - "$1.p" > "$1"
    rm -f "$1.p"
}

# Prints the wanted lines ("<blob> <path>", or "- <path>" for a deletion) that the best
# matching pass does not cover; prints nothing when one pass covers them all.
uncovered() {
    python3 - "$1" "$STORE" $2 <<'PY'
import glob, os, sys
want = [l.rstrip("\n").split(" ", 1) for l in open(sys.argv[1]) if l.strip()]
best = None
passes = [p for lvl in sys.argv[3:] for p in glob.glob(os.path.join(sys.argv[2], lvl, "*"))]
for p in sorted(passes, key=os.path.getmtime, reverse=True):
    have = dict(reversed(l.rstrip("\n").split(" ", 1)) for l in open(p))
    miss = [f for b, f in want if (f in have if b == "-" else have.get(f) != b)]
    if best is None or len(miss) < len(best):
        best = miss
    if not miss:
        break
print("\n".join([f for _, f in want] if best is None else best))
PY
}

# stdin: "<status> <blob> <path>"
check() {
    allow_build=0
    [ "${1:-}" != --allow-build ] || allow_build=1
    T=$(mktemp -d "${TMPDIR:-/tmp}/gui-evidence.XXXXXX")
    trap 'rm -rf "$T"' EXIT
    cat > "$T/all"
    # A deleted file needs proof too: it must have been absent from the tested tree.
    awk '{b=$2; if ($1=="D") b="-"; $1="";$2=""; sub(/^ +/,""); print b" "$0}' "$T/all" > "$T/want"
    awk '$1!="A"{$1="";$2=""; sub(/^ +/,""); print}' "$T/all" | hdr_only > "$T/hdr"
    cut -d' ' -f2- "$T/want" | gui_only > "$T/gui"
    awk 'NR==FNR{k[$0]=1;next} {p=$0; sub(/^[^ ]+ /,"",p)} p in k' "$T/gui" "$T/want" > "$T/wgui"
    awk 'NR==FNR{k[$0]=1;next} {p=$0; sub(/^[^ ]+ /,"",p)} p in k' "$T/hdr" "$T/want" > "$T/whdr"
    rc=0
    LEVELS="gui" HOW="(about 2 min): $GATE"
    if [ -f "$PAUSED" ] || [ "$allow_build" = 1 ]; then
        LEVELS="gui build" HOW="(under 1 min): $GATE --build-only"
    fi
    if [ -s "$T/wgui" ]; then
        M=$(uncovered "$T/wgui" "$LEVELS")
        [ -z "$M" ] || { rc=1; printf 'No desktop-gate pass covers this UI code:\n%s\nRun %s\n' "$M" "$HOW" >&2; }
    fi
    if [ -s "$T/whdr" ]; then
        M=$(uncovered "$T/whdr" "gui build")
        [ -z "$M" ] || { rc=1; printf 'No build of the UI programs covers these headers:\n%s\nRun (under 1 min): %s --build-only\n' "$M" "$GATE" >&2; }
    fi
    return $rc
}

# Only what shapes the programs counts: not the test scripts, nor other people's new headers.
on_main() {
    T=$(mktemp -d "${TMPDIR:-/tmp}/gui-evidence.XXXXXX")
    trap 'rm -rf "$T"' EXIT
    git ls-tree -r main -- $GUI_DIRS Frameworks PrivateFrameworks include/eden |
        awk -F'\t' '{split($1,a," "); if (a[1] ~ /^100/) print a[3]" "$2}' > "$T/tree"
    python3 - "$1" "$T/tree" "$GUI_RE" "$HDR_RE" "$SKIP_RE" <<'PY'
import re, sys
gui, hdr, skip = map(re.compile, sys.argv[3:6])
def load(p):
    d = dict(reversed(l.rstrip("\n").split(" ", 1)) for l in open(p))
    return {f: b for f, b in d.items() if not skip.search(f) and not f.startswith("tools/")}
have, main = load(sys.argv[1]), load(sys.argv[2])
ok = all(have.get(f) == b for f, b in main.items() if gui.search(f) or hdr.search(f))
sys.exit(0 if ok and all(f in main for f in have if gui.search(f)) else 1)
PY
}

# same_ui_as_main <--cached|commit> <commit>...: true if that tree has the UI code and the
# existing headers of the newest main commit that one of the listed commits includes.
same_ui_as_main() {
    tree=$1
    shift
    for c in "$@"; do
        base=$(git merge-base origin/main "$c" 2>/dev/null) || continue
        if [ "$tree" = --cached ]; then
            diff=$(git diff --cached --raw --no-renames --no-abbrev "$base") || continue
        else
            diff=$(git diff --raw --no-renames --no-abbrev "$base" "$tree") || continue
        fi
        own=$(printf '%s\n' "$diff" | cut -f2- | gui_only
              printf '%s\n' "$diff" | awk -F'\t' '$1 !~ /A$/' | cut -f2- | hdr_only)
        [ -n "$own" ] || return 0
    done
    return 1
}

# Stores that may hold a full gate pass: the current build, the main build, and tracks that
# ran the gate for a PR or a batch.
stores() {
    if [ -n "${EDEN_GUI_EVIDENCE_DIR:-}" ]; then
        printf '%s\n' "$EDEN_GUI_EVIDENCE_DIR"
        return
    fi
    seen="|"
    for d in "$BUILD/gui-gate/passed" "$MAIN_BUILD/gui-gate/passed" "$TOP"/tracks/*/build/gui-gate/passed; do
        [ -d "$d" ] || continue
        case "$seen" in *"|$d|"*) continue ;; esac
        seen="$seen$d|"
        printf '%s\n' "$d"
    done
}

# covers <ref> | <old> <new>: require one full gui pass covering every UI code and shared-header
# change in the PR (or the batch range). Exits 0 only for a full pass, never a --build-only pass.
covers() {
    [ $# -ge 1 ] || return 2
    if [ $# -eq 1 ]; then
        base=$(git merge-base origin/main "$1" 2>/dev/null) || {
            echo "gui-evidence: no merge-base with origin/main for $1" >&2
            return 1
        }
        new=$1
        if same_ui_as_main "$new" "$new"; then
            echo "Full desktop gate not needed: no UI changes against origin/main in $new"
            return 0
        fi
    else
        base=$1
        new=$2
    fi
    T=$(mktemp -d "${TMPDIR:-/tmp}/gui-evidence.XXXXXX")
    trap 'rm -rf "$T"' EXIT
    git diff --raw --no-renames --no-abbrev "$base" "$new" | raw > "$T/raw"
    awk '{b=$2; if ($1 ~ /^D/) b="-"; $1="";$2=""; sub(/^ +/,""); print b" "$0}' "$T/raw" > "$T/all"
    cut -d' ' -f2- "$T/all" | gui_only > "$T/gui"
    awk 'NR==FNR{k[$0]=1;next} {p=$0; sub(/^[^ ]+ /,"",p)} p in k' "$T/gui" "$T/all" > "$T/wgui"
    awk '$1 !~ /^A$/ {sub(/^[^ ]+ [^ ]+ /,""); print}' "$T/raw" | hdr_only > "$T/hdr"
    awk 'NR==FNR{k[$0]=1;next} {p=$0; sub(/^[^ ]+ /,"",p)} p in k' "$T/hdr" "$T/all" > "$T/whdr"
    cat "$T/wgui" "$T/whdr" > "$T/want"
    if [ ! -s "$T/want" ]; then
        echo "Full desktop gate not needed: no UI or shared-header changes in $base..$new"
        return 0
    fi
    stores > "$T/stores"
    python3 - "$T/want" "$T/stores" "$base" "$new" <<'PY'
import glob, os, sys
want = [l.rstrip("\n").split(" ", 1) for l in open(sys.argv[1]) if l.strip()]
stores = [l.strip() for l in open(sys.argv[2]) if l.strip()]
base, new = sys.argv[3], sys.argv[4]
passes = []
for store in stores:
    for p in glob.glob(os.path.join(store, "gui", "*")):
        passes.append((os.path.getmtime(p), p))
passes.sort(reverse=True)
best_missing = None
found = None
for _, p in passes:
    try:
        have = dict(reversed(l.rstrip("\n").split(" ", 1)) for l in open(p) if l.strip())
    except OSError:
        continue
    miss = []
    for b, f in want:
        if b == "-":
            if f in have:
                miss.append(f)
        elif have.get(f) != b:
            miss.append(f)
    if not miss:
        found = p
        break
    if best_missing is None or len(miss) < len(best_missing):
        best_missing = miss
if found:
    print(f"Full desktop-gate pass covers {base}..{new}: {found}")
    sys.exit(0)
if not passes:
    print(f"No full desktop-gate pass found for {base}..{new}", file=sys.stderr)
else:
    print(f"No full desktop-gate pass covers {base}..{new}; closest pass misses:", file=sys.stderr)
    for f in best_missing or []:
        print(f"  {f}", file=sys.stderr)
sys.exit(1)
PY
}

raw() { awk -F'\t' '{split($1,a," "); print a[5], a[4], $2}'; }

case "${1:-}" in
    snapshot) T=$(mktemp "${TMPDIR:-/tmp}/gui-snap.XXXXXX"); snapshot "$T"; cat "$T"; rm -f "$T" ;;
    record)
        mkdir -p "$STORE/$2"
        N=$(git hash-object "$3")
        cp "$3" "$STORE/$2/.$N.tmp" && mv -f "$STORE/$2/.$N.tmp" "$STORE/$2/$N"
        ls -t "$STORE/$2" | tail -n +201 | while IFS= read -r o; do rm -f "$STORE/$2/$o"; done
        ;;
    has) [ -f "$STORE/$2/$(git hash-object "$3")" ] ;;
    on-main) on_main "$2" ;;
    check-staged)
        shift
        branch=$(git symbolic-ref --short -q HEAD || true)
        [ "${1:-}" != --branch ] || branch="${2:-}"
        # shellcheck disable=SC2046
        ! same_ui_as_main --cached HEAD $(git rev-parse -q --verify MERGE_HEAD || true) || exit 0
        flag=""
        case "$branch" in track/*) flag="--allow-build" ;; esac
        # shellcheck disable=SC2086
        git diff --cached --raw --no-renames --no-abbrev | raw | check $flag ;;
    check-range)
        shift
        rref=""
        if [ "${1:-}" = --ref ]; then rref="${2:-}"; shift 2; fi
        old=$1 new=$2
        ! same_ui_as_main "$new" "$new" || exit 0
        flag=""
        case "$rref" in refs/heads/track/*) flag="--allow-build" ;; esac
        [ -n "$flag" ] || case "$(git symbolic-ref --short -q HEAD || true)" in track/*) flag="--allow-build" ;; esac
        # shellcheck disable=SC2086
        git diff --raw --no-renames --no-abbrev "$old" "$new" | raw | check $flag ;;
    covers) shift; covers "$@" ;;
    *) sed -n '2,28p' "$0" >&2; exit 2 ;;
esac
