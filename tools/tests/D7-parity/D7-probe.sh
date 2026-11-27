#!/bin/sh
# D7 parity probe -- runs the SAME per-tool check lists on the host and in the
# guest.  Reads every <tool>.txt in $D7_CHECKDIR (lines: name<TAB>command),
# runs each command with sh -c in $D7_FXDIR, and prints one line per check:
#
#   D7P:<tool>:<check>:<rc>:<output>      (embedded newlines collapsed to '|')
#   D7PDONE
#
# $D7_FXDIR is replaced with <FX> in the output so absolute-path results
# (pwd, realpath, error messages) compare between host and guest.  The typed
# command that invokes this script never contains the marker (COMMON.md 4).
D7_FXDIR=${D7_FXDIR:-/usr/local/bin/d7fx}
D7_CHECKDIR=${D7_CHECKDIR:-/usr/local/bin/d7checks}
cd "$D7_FXDIR" || { echo 'D7P:ERR:cd:1:'; echo D7PDONE; exit 1; }

for list in "$D7_CHECKDIR"/*.txt; do
    [ -f "$list" ] || continue
    tool=$(basename "$list" .txt)
    while IFS="$(printf '\t')" read -r name cmd; do
        [ -n "$name" ] || continue
        case $name in \#*) continue ;; esac
        o=$(eval "$cmd" 2>&1); rc=$?
        o=$(printf '%s' "$o" | tr '\n' '|' | tr '\r' '|')
        # Hide host/guest-specific paths: the fixture dir and this script's
        # own path (which appears in shell-generated error messages).
        o=$(printf '%s' "$o" | sed "s|$D7_FXDIR|<FX>|g; s|$0|<PROBE>|g")
        printf 'D7P:%s:%s:%d:%s\n' "$tool" "$name" "$rc" "$o"
    done < "$list"
done
printf 'D7PDONE\n'
