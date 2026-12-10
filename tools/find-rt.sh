#!/bin/sh
# Print the workspace root (the directory holding coord/) for a ravynos tree,
# whether it is the main checkout ($RT/ravynos) or a sprint worktree
# ($RT/wt/<ID>/ravynos).  Usage: tools/find-rt.sh [TREE]
d=$(CDPATH= cd -- "${1:-$(dirname -- "$0")/..}" && pwd) || exit 1
while [ "$d" != / ]; do
    [ -d "$d/coord" ] && { echo "$d"; exit 0; }
    d=$(dirname -- "$d")
done
echo "find-rt: no coord/ above ${1:-.}" >&2
exit 1
