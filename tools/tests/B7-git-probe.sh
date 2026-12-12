#!/bin/sh
# B7 git differential probe: local-only git operations (no network).
# Host reference: tools/tests/B7-git-probe.host.txt.  In the guest,
# --check compares with the installed reference and prints B7-GIT-OK or
# the diff.  Usage: B7-git-probe.sh [--check]
set -u
LC_ALL=C
LANG=C
export LC_ALL LANG
GIT=${GIT:-git}
HOSTREF=${B7_GIT_HOSTREF:-/usr/local/share/B7/git-probe.host.txt}

W=${TMPDIR:-/tmp}/b7g.$$
rm -rf "$W"
mkdir -p "$W" || exit 1
trap 'rm -rf "$W"' EXIT INT TERM
export HOME="$W/home" GIT_CONFIG_NOSYSTEM=1
mkdir -p "$HOME"

norm() {
    sed -E -e "s|$W|DIR|g" \
        -e 's/[0-9a-f]{40}/HASH/g' -e 's/[0-9a-f]{7,39}/HASH/g' \
        -e 's/^[A-Za-z]{3} [A-Za-z]{3} [0-9]+ [0-9:]+ [0-9]{4} //'
}

compare() {
    awk 'NR==FNR { a[NR]=$0; n=NR; next }
         { if (FNR in a) { if ($0 != a[FNR]) print "CHANGED " FNR ": " a[FNR] " => " $0 }
           else print "EXTRA " $0; seen[FNR]=1 }
         END { for (i=1;i<=n;i++) if (!(i in seen)) print "MISSING " i ": " a[i] }' "$1" "$2"
}

run() {
    $GIT --version 2>&1 | norm
    printf 'init %s\n' "$($GIT -c init.defaultBranch=main init -q "$W/repo" 2>&1; echo rc=$?)"
    printf 'setup %s\n' "$(
        cd "$W/repo" || exit 1
        $GIT config user.email b7@ravyn.os
        $GIT config user.name B7
        printf 'first\n' > a.txt
        $GIT add a.txt
        $GIT commit -q -m first 2>&1
        echo rc=$?
    )"
    printf 'log %s\n' "$(cd "$W/repo" && $GIT log --format='%s' | norm | tr '\n' ' ')"
    printf 'status-clean %s\n' "$(cd "$W/repo" && $GIT status --porcelain | wc -l | tr -d ' ')"
    printf 'show %s\n' "$(cd "$W/repo" && $GIT show HEAD:a.txt | norm)"
    printf 'clone %s\n' "$($GIT clone -q "$W/repo" "$W/clone" 2>&1; echo rc=$?)"
    printf 'clone-log %s\n' "$(cd "$W/clone" && $GIT log --format='%s' | norm | tr '\n' ' ')"
    printf 'clone-show %s\n' "$(cd "$W/clone" && $GIT show HEAD:a.txt | norm)"
    printf 'branch %s\n' "$(cd "$W/clone" && $GIT branch --show-current 2>&1)"
    printf 'rev-parse %s\n' "$(cd "$W/repo" && $GIT rev-parse --is-inside-work-tree 2>&1)"
}

if [ "${1:-}" = --check ]; then
    run > "$W/now.txt" 2>&1
    if [ ! -f "$HOSTREF" ]; then
        echo "B7-GIT-DIFF no host reference at $HOSTREF"
        cat "$W/now.txt"
        exit 1
    fi
    compare "$HOSTREF" "$W/now.txt" > "$W/diff.txt" 2>&1
    if [ -s "$W/diff.txt" ]; then
        echo B7-GIT-DIFF
        cat "$W/diff.txt"
        exit 1
    fi
    echo B7-GIT-OK
else
    run
fi
