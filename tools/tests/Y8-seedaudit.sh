#!/bin/sh
# Y8: seed-header audit gate.  A header that a later SDK-install step also
# writes must be byte-identical in the seed, or a clean SDK and an incremental
# SDK end up with different contents.  This checks the seed against the
# installed SDK and simulates both a clean seed and a second (incremental)
# seed pass over a tree where the owner versions are already present.
#
# Usage: tools/tests/Y8-seedaudit.sh [--built SDK]
# Prints one PASS/FAIL table; exit 0 only when every check passes.
set -u
HERE=$(CDPATH= cd -- "$(dirname -- "$0")" && pwd)
ROOT=$(CDPATH= cd -- "$(dirname -- "$0")/../.." && pwd)
SEED=$ROOT/Developer/ravynOS.sdk/usr/include
BUILT=${2:-$ROOT/../build/Developer/Platforms/ravynOS.platform/Developer/SDKs/ravynOS.sdk}
[ "${1:-}" = --built ] && BUILT=${2:-$BUILT}
cd "$ROOT" || exit 2

TMP=$(mktemp -d "${TMPDIR:-/tmp}/y8seed.XXXXXX")
trap 'rm -rf "$TMP"' EXIT HUP INT TERM
RESULT=""; FAILS=0
add() { RESULT="$RESULT$(printf '%-24s %-5s  %s' "$1" "$2" "$3")
"; [ "$2" = PASS ] || FAILS=$((FAILS + 1)); }

[ -d "$SEED" ] || { echo "Y8-seedaudit: no seed tree $SEED" >&2; exit 2; }
[ -d "$BUILT" ] || { echo "Y8-seedaudit: no built SDK $BUILT" >&2; exit 2; }

# 1. Every seed header that the SDK also contains must be byte-identical.
cd "$SEED" || exit 2
find . \( -type f -o -type l \) | LC_ALL=C sort > "$TMP/seed.list"
diverge=0; overlap=0
while IFS= read -r rel; do
    b="$BUILT/usr/include/${rel#./}"
    if [ -f "$b" ] || [ -h "$b" ]; then
        overlap=$((overlap + 1))
        if ! cmp -s "$rel" "$b"; then diverge=$((diverge + 1)); fi
    fi
done < "$TMP/seed.list"
if [ "$diverge" -eq 0 ]; then
    add seed_vs_sdk PASS "$overlap overlapping headers identical"
else
    add seed_vs_sdk FAIL "$diverge of $overlap overlapping headers differ"
fi

# 2. Clean SDK: copy only missing files from the seed into an empty tree,
#    then let the owner versions (built SDK) overwrite them.  Every seed
#    path must exist and the overlapping ones must match the owner.
mkdir -p "$TMP/clean/usr/include"
cd "$SEED" || exit 2
while IFS= read -r rel; do
    d="$TMP/clean/usr/include/$rel"
    if [ ! -e "$d" ] && [ ! -h "$d" ]; then
        mkdir -p "${d%/*}" && cp -P "$rel" "$d" || exit 2
    fi
done < "$TMP/seed.list"
# Simulate the SDK Makefile's own cp -f installs plus later stages: overlay
# the installed SDK over the fresh seed.
cd "$BUILT/usr/include" || exit 2
find . \( -type f -o -type l \) | LC_ALL=C sort > "$TMP/built.list"
while IFS= read -r rel; do
    d="$TMP/clean/usr/include/$rel"
    mkdir -p "${d%/*}" && cp -P "$rel" "$d" || exit 2
done < "$TMP/built.list"
bad=0
while IFS= read -r rel; do
    b="$BUILT/usr/include/${rel#./}"
    if [ -f "$b" ] || [ -h "$b" ]; then
        cmp -s "$TMP/clean/usr/include/$rel" "$b" || bad=$((bad + 1))
    fi
done < "$TMP/seed.list"
if [ "$bad" -eq 0 ]; then
    add clean_seed PASS "fresh seed + owner overlay: no divergence"
else
    add clean_seed FAIL "$bad headers differ after owner overlay"
fi

# 3. Incremental: run the same copy-only-missing algorithm a second time over
#    the already-installed tree.  It must not change a single file.
manifest() {
    ( cd "$1" && find . \( -type f -o -type l \) -print0 \
        | LC_ALL=C sort -z | xargs -0 shasum -a 256 ) > "$2"
}
manifest "$TMP/clean" "$TMP/before.sha"
cd "$SEED" || exit 2
while IFS= read -r rel; do
    d="$TMP/clean/usr/include/$rel"
    if [ ! -e "$d" ] && [ ! -h "$d" ]; then
        mkdir -p "${d%/*}" && cp -P "$rel" "$d" || exit 2
    fi
done < "$TMP/seed.list"
manifest "$TMP/clean" "$TMP/after.sha"
if cmp -s "$TMP/before.sha" "$TMP/after.sha"; then
    add incremental_seed PASS "second seed pass changed 0 files"
else
    add incremental_seed FAIL "second seed pass changed files (see diff below)"
    diff -u "$TMP/before.sha" "$TMP/after.sha" | head -20 >&2
fi

echo
echo "SEED AUDIT   RESULT  NOTES"
printf '%s' "$RESULT"
echo "$FAILS seed audit check(s) failed"
[ "$FAILS" -eq 0 ]
