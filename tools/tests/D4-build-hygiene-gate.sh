#!/bin/bash
# D4 step 0 gate: the CommonCrypto build helper must leave NO new file in the
# source directory.  All products (objects, libcommonCrypto.a/.dylib) land in
# ${.OBJDIR}, which the helper pins under the private build clone.
set -u
HERE=$(CDPATH= cd -- "$(dirname -- "$0")" && pwd)
ROOT=$(CDPATH= cd -- "$(dirname -- "$0")/../.." && pwd)
CC=$ROOT/Libraries/Libsystem/CommonCrypto
cd "$ROOT" || exit 1

# Snapshot tracked modifications; only *new* (untracked) files are a failure.
before=$(git status --short --untracked-files=all -- "$CC" | grep '^??' | sort || true)

sh "$HERE/X4-build-commoncrypto.sh" > out/D4-build-hygiene-build.log 2>&1 || {
    echo "D4-BUILD-HYGIENE-GATE: FAIL helper (see out/D4-build-hygiene-build.log)"
    tail -30 out/D4-build-hygiene-build.log
    exit 1
}

after=$(git status --short --untracked-files=all -- "$CC" | grep '^??' | sort || true)
if [ "$before" != "$after" ]; then
    echo "D4-BUILD-HYGIENE-GATE: FAIL new in-source products:"
    printf '%s\n' "$before" > out/D4-hygiene-before.txt
    printf '%s\n' "$after" > out/D4-hygiene-after.txt
    diff -u out/D4-hygiene-before.txt out/D4-hygiene-after.txt || true
    exit 1
fi
# A clean tree must also have no products at all unless they were present before.
if [ -f "$CC/libcommonCrypto.dylib" ] || [ -f "$CC/libcommonCrypto.a" ]; then
    echo "D4-BUILD-HYGIENE-GATE: FAIL product in source dir"
    exit 1
fi
obj=$(cd "$ROOT" && env -u SUBDIR bmake -V ROOT_BINARY_DIR 2>/dev/null)/obj/CommonCrypto
[ -f "$obj/libcommonCrypto.dylib" ] || {
    echo "D4-BUILD-HYGIENE-GATE: FAIL no dylib in $obj"
    exit 1
}
echo "D4-BUILD-HYGIENE-GATE: PASS (no new in-source products; dylib in objdir)"
