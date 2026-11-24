#!/bin/sh
# C8 cross-lane patch gate: C8-setlocale.patch must apply cleanly to the
# current ravyn Libc copy (C4 owns it; C8 never edits it in place).
set -u
HERE=$(CDPATH= cd -- "$(dirname -- "$0")" && pwd)
ROOT=$(CDPATH= cd -- "$(dirname -- "$0")/../.." && pwd)
cd "$ROOT" || exit 2
TMP=$(mktemp -d "${TMPDIR:-/tmp}/c8patch.XXXXXX")
trap 'rm -rf "$TMP"' EXIT HUP INT TERM
mkdir -p "$TMP/a/Libraries/Libsystem/libsystem_c/locale/FreeBSD"
cp Libraries/Libsystem/libsystem_c/locale/FreeBSD/setlocale.c \
    "$TMP/a/Libraries/Libsystem/libsystem_c/locale/FreeBSD/setlocale.c"
if patch --dry-run -p1 -d "$TMP/a" < "$HERE/C8-setlocale.patch" \
        > "$TMP/patch.log" 2>&1; then
    echo "C8-PATCH-GATE: PASS (applies cleanly to setlocale.c)"
else
    echo "C8-PATCH-GATE: FAIL" >&2
    cat "$TMP/patch.log" >&2
    exit 1
fi
