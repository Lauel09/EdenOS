#!/bin/sh
# SPDX-License-Identifier: MPL-2.0
set -u
ROOT=$(CDPATH= cd -- "$(dirname -- "$0")/../.." && pwd -P)
BASE=
for b in "$ROOT/../build" "$ROOT/../../build"; do
    if [ -d "$b/sysroot-arm64-good" ]; then BASE=$(CDPATH= cd -- "$b" && pwd -P); break; fi
done
[ -n "$BASE" ] || { echo "C61-probe-build: FAIL no build tree" >&2; exit 2; }
SYSROOT=${SYSROOT:-$BASE/sysroot-C61}
OUT=$ROOT/out/C61
UPDATE=0
for a in "$@"; do
    case $a in
    --update-golden) UPDATE=1 ;;
    *) echo "C61-probe-build: unknown arg $a" >&2; exit 5 ;;
    esac
done
mkdir -p "$OUT/host" || exit 2
cd "$ROOT" || exit 2
echo "C61-probe-build: host compile probe+check"
xcrun clang -arch arm64 -O1 -Wall -Wextra -Wno-unused-parameter -Itools/tests \
    -o "$OUT/host/C61probe" tools/tests/C61-probe.c 2> "$OUT/host/C61probe.build.log" || {
    cat "$OUT/host/C61probe.build.log"; exit 1; }
xcrun clang -arch arm64 -O1 -Wall -Wextra -Wno-unused-parameter \
    -o "$OUT/host/C61check" tools/tests/C61-check.c 2> "$OUT/host/C61check.build.log" || {
    cat "$OUT/host/C61check.build.log"; exit 1; }
echo "C61-probe-build: host run x2"
"$OUT/host/C61probe" > "$OUT/host/run1.txt" 2>&1
"$OUT/host/C61probe" > "$OUT/host/run2.txt" 2>&1
if ! diff -q "$OUT/host/run1.txt" "$OUT/host/run2.txt" >/dev/null; then
    echo "C61-probe-build: FAIL nondeterministic host output"
    diff "$OUT/host/run1.txt" "$OUT/host/run2.txt" | head -20
    exit 1
fi
if [ "$UPDATE" = 1 ]; then
    cp -f "$OUT/host/run1.txt" "tools/tests/C61-probe.host.txt"
    echo "C61-probe-build: golden updated ($(wc -l < tools/tests/C61-probe.host.txt | tr -d ' ') lines)"
elif [ -f "tools/tests/C61-probe.host.txt" ]; then
    if ! diff -q "tools/tests/C61-probe.host.txt" "$OUT/host/run1.txt" >/dev/null; then
        echo "C61-probe-build: golden DIFFERS from host output"
        diff "tools/tests/C61-probe.host.txt" "$OUT/host/run1.txt" | head -20
        exit 1
    fi
    echo "C61-probe-build: golden matches"
fi
mkdir -p "$SYSROOT/usr/local/bin" "$SYSROOT/usr/local/share/C61"
cp -f "$OUT/host/C61probe" "$SYSROOT/usr/local/share/C61/C61probe"
cp -f "$OUT/host/C61check" "$SYSROOT/usr/local/share/C61/C61check"
cp -f "tools/tests/C61-probe.host.txt" "$SYSROOT/usr/local/share/C61/"
cat > "$SYSROOT/usr/local/bin/C61-gate" <<'GATEEOF'
#!/bin/sh
OUT=/tmp/c61probe.out
/usr/local/share/C61/C61probe > "$OUT" 2>&1
cat "$OUT"
/usr/local/share/C61/C61check /usr/local/share/C61/C61-probe.host.txt "$OUT"
RC=$?
if grep -q "C61-DONE" "$OUT" && [ "$RC" = 0 ]; then
  echo "C61-GATE PASS"
else
  echo "C61-GATE FAIL"
fi
GATEEOF
chmod +x "$SYSROOT/usr/local/bin/C61-gate"
for f in usr/lib/system/libsystem_m.dylib usr/local/share/C61/C61probe usr/local/share/C61/C61check usr/local/share/C61/C61-probe.host.txt usr/local/bin/C61-gate; do
    printf 'ARTIFACT %s %s\n' "$f" "$(shasum -a 256 "$SYSROOT/$f" | awk '{print $1}')"
done
echo "C61-probe-build: OK"
