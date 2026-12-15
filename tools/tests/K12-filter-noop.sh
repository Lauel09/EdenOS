#!/bin/sh
# SPDX-License-Identifier: MPL-2.0
set -eu
K=${1:?usage: K12-filter-noop.sh <kernel> [config-dir] [symbolset...]}
C=${2:-Kernel/xnu/config}
if [ $# -ge 2 ]; then shift 2; else shift; fi
[ $# -gt 0 ] || set -- BSDKernel IOKit Libkern Mach MACFramework Private Unsupported
T=$(mktemp -d "${TMPDIR:-/tmp}/k12-noop.XXXXXX")
trap 'rm -rf "$T"' EXIT INT TERM
nm -g "$K" | awk 'NF==3 && $2 !~ /^[UuIi]$/ {print $3}' | sort -u > "$T/keep"
F=""
for n in "$@"; do F="$F $C/$n.arm64.exports"; done
# shellcheck disable=SC2086
awk -v keepfile="$T/keep" '
    BEGIN { while ((getline l < keepfile) > 0) keep[l] = 1; }
    FILENAME == keepfile { next }
    /^[[:space:]]*$/ || /^#/ { next }
    {
        s = $1
        if (index(s, ":") > 0) { s = substr(s, index(s, ":") + 1); if (s == "") s = $2 }
        else if ($2 == ":") s = $3
        if (s ~ /\*$/) next
        if (!(s in keep)) print s
    }' "$T/keep" $F | sort -u > "$T/missing"
n=$(wc -l < "$T/missing" | tr -d ' ')
echo "K12-filter-noop: symbolsets=$* not-in-kernel=$n"
head -20 "$T/missing"
[ "$n" -eq 0 ]
