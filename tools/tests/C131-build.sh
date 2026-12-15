#!/bin/bash
# SPDX-License-Identifier: MPL-2.0
set -eu
ROOT=$(CDPATH= cd -- "$(dirname -- "$0")/../.." && pwd -P)
if [ -d "$ROOT/../../build/Developer" ]; then
    BASE=$(CDPATH= cd -- "$ROOT/../../build" && pwd -P)
else
    BASE=$(CDPATH= cd -- "$ROOT/../build" && pwd -P)
fi
COORD=$(CDPATH= cd -- "$BASE/../coord" && pwd -P)
MAIN=$(CDPATH= cd -- "$(git -C "$ROOT" rev-parse --git-common-dir | sed 's|/\.git$||')" && pwd -P)
OUT="$MAIN/out/C131"
SYSROOT_DIR="$BASE/sysroot-C131"
export MAKEOBJDIRPREFIX="$BASE/out/arm64-obj-C131"
mkdir -p "$OUT" "$SYSROOT_DIR/usr/local/share/C131" "$SYSROOT_DIR/usr/local/share/C83" "$SYSROOT_DIR/usr/local/bin"

xcrun clang -O1 -Wall -Wno-deprecated-declarations -Wno-unused-parameter \
    -o "$OUT/C131probe-host" "$ROOT/tools/tests/C131-probe.c"
timeout 60 "$OUT/C131probe-host" > "$OUT/host1.txt" 2>/dev/null
timeout 60 "$OUT/C131probe-host" > "$OUT/host2.txt" 2>/dev/null
if ! diff -q "$OUT/host1.txt" "$OUT/host2.txt" >/dev/null; then
    echo "C131-build: FAIL nondeterministic host output"
    diff "$OUT/host1.txt" "$OUT/host2.txt" | head -20
    exit 1
fi
if ! diff -q "$ROOT/tools/tests/C131-probe.host.txt" "$OUT/host1.txt" >/dev/null; then
    echo "C131-build: FAIL host output differs from golden"
    diff "$ROOT/tools/tests/C131-probe.host.txt" "$OUT/host1.txt" | head -20
    exit 1
fi
echo "C131-build: host golden PASS ($(wc -l < "$ROOT/tools/tests/C131-probe.host.txt" | tr -d ' ') lines)"

xcrun clang -O1 -Wall -Wno-deprecated-declarations -Wno-unused-parameter \
    -arch arm64 -mmacosx-version-min=11.0 \
    -o "$SYSROOT_DIR/usr/local/share/C131/C131probe" "$ROOT/tools/tests/C131-probe.c"
cp -f "$ROOT/tools/tests/C131-probe.host.txt" "$SYSROOT_DIR/usr/local/share/C131/C131-golden.txt"
cat > "$SYSROOT_DIR/usr/local/bin/C131-gate" <<'GATEEOF'
#!/bin/sh
/usr/local/share/C131/C131probe --check /usr/local/share/C131/C131-golden.txt /dev/null > /tmp/c131.out 2>&1
cat /tmp/c131.out
if grep -q "^C131-CHECK PASS" /tmp/c131.out; then
  echo "C131-GATE PASS"
else
  echo "C131-GATE FAIL"
fi
GATEEOF
chmod +x "$SYSROOT_DIR/usr/local/bin/C131-gate"

xcrun clang -O1 -Wall -Wno-deprecated-declarations -Wno-unused-parameter \
    -arch arm64 -mmacosx-version-min=11.0 \
    -o "$SYSROOT_DIR/usr/local/share/C83/C83probe" "$ROOT/tools/tests/C83-probe.c"
cp -f "$ROOT/tools/tests/C83-probe.host.txt" "$SYSROOT_DIR/usr/local/share/C83/C83-golden.txt"
cp -f "$ROOT/tools/tests/C83-probe.variants.txt" "$SYSROOT_DIR/usr/local/share/C83/C83-variants.txt"
cat > "$SYSROOT_DIR/usr/local/bin/C83-gate" <<'GATEEOF'
#!/bin/sh
/usr/local/share/C83/C83probe --check /usr/local/share/C83/C83-golden.txt /usr/local/share/C83/C83-variants.txt > /tmp/c83.out 2>&1
cat /tmp/c83.out
if grep -q "^C83-CHECK PASS" /tmp/c83.out; then
  echo "C83-GATE PASS"
else
  echo "C83-GATE FAIL"
fi
GATEEOF
chmod +x "$SYSROOT_DIR/usr/local/bin/C83-gate"
cp -f "$ROOT/tools/tests/C131-c83gate.sh" "$SYSROOT_DIR/usr/local/bin/C131-c83gate"
cp -f "$ROOT/tools/tests/C131-c83cmp.awk" "$SYSROOT_DIR/usr/local/share/C131/C131-c83cmp.awk"
chmod +x "$SYSROOT_DIR/usr/local/bin/C131-c83gate"

for f in usr/local/share/C131/C131probe usr/local/share/C131/C131-golden.txt usr/local/bin/C131-gate usr/local/share/C83/C83probe usr/local/share/C83/C83-golden.txt usr/local/share/C83/C83-variants.txt usr/local/bin/C83-gate usr/local/bin/C131-c83gate usr/local/share/C131/C131-c83cmp.awk; do
    printf 'ARTIFACT %s %s\n' "$f" "$(shasum -a 256 "$SYSROOT_DIR/$f" | awk '{print $1}')"
done
echo "C131-build: PASS"
