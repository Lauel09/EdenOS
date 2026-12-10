#!/bin/sh
# D7 step 0 gate: w3-build.sh and B3-build-mandoc.sh work in a fresh worktree.
# Runs from either the main tree or wt/<ID>/ravynos.
set -eu
ROOT=$(CDPATH= cd -- "$(dirname -- "$0")/../.." && pwd)
cd "$ROOT"
TMP=$(mktemp -d "${TMPDIR:-/tmp}/d7-hyg.XXXXXX")
trap 'touch "$ROOT/contrib/mandoc/config.h" 2>/dev/null || :; rm -rf "$TMP"' EXIT

# --- w3-build.sh: every variable in the export block reaches bmake ---------
mkdir -p "$TMP/bin"
cat > "$TMP/bin/bmake" <<'EOS'
#!/bin/sh
env | sort > "$D7_ENV_OUT"
exit 0
EOS
chmod +x "$TMP/bin/bmake"
export D7_ENV_OUT="$TMP/env.txt"
PATH="$TMP/bin:$PATH" sh tools/tests/w3-build.sh BSD/bin/cat > "$TMP/w3.log" 2>&1 || {
    echo "FAIL: w3-build.sh exited nonzero"; tail -20 "$TMP/w3.log"; exit 1; }
for v in ROOT_SOURCE_DIR ROOT_BINARY_DIR SYSROOT_DIR RAVYN_SDKROOT \
         MACOS_VERSION_MIN MK_SYSROOT SYSROOT MK_TESTS CFLAGS_LAST \
         MACHINE MACHINE_ARCH MACHINE_CPUARCH TARGET_ARCH TOOLCHAIN TOOLS \
         LD MAKEOBJDIRPREFIX; do
    grep -q "^$v=" "$TMP/env.txt" || {
        echo "FAIL: w3-build.sh did not export $v to bmake"; exit 1; }
done
grep -q '^CFLAGS_LAST=.*-Wno-incompatible-sysroot' "$TMP/env.txt" || {
    echo "FAIL: CFLAGS_LAST lost its value in the export block"; exit 1; }
echo "PASS: w3-build.sh exports all 17 variables to bmake"

# --- B3-build-mandoc.sh: staleness check passes with a checkout-old config.h -
# In a fresh worktree git can check out configure after config.h, so config.h
# is older than the Makefile rule's prerequisite and "exit 1" fires.
touch -t 200001010000 contrib/mandoc/config.h
bash tools/tests/B3-build-mandoc.sh > "$TMP/b3.log" 2>&1 || {
    echo "FAIL: B3-build-mandoc.sh failed with a stale config.h"; tail -20 "$TMP/b3.log"; exit 1; }
touch contrib/mandoc/config.h
grep -q 'B3-build-mandoc: installed' "$TMP/b3.log" || {
    echo "FAIL: B3-build-mandoc.sh did not report an install"; exit 1; }
[ -x "$ROOT/../build/sysroot/usr/bin/mandoc" ] || {
    echo "FAIL: mandoc not installed in sysroot"; exit 1; }
echo "PASS: B3-build-mandoc.sh builds with a checkout-old config.h"
echo "D7-build-hygiene: ALL PASS"
