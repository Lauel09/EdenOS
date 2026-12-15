#!/bin/sh
# SPDX-License-Identifier: MPL-2.0
# F120 survey build/install (temporary during survey phase).
set -eu
ROOT=$(CDPATH= cd -- "$(dirname -- "$0")/../../.." && pwd -P)
BUILD=$(CDPATH= cd -- "$ROOT/../../build" && pwd -P)
COORD=$(CDPATH= cd -- "$ROOT/../../coord" && pwd -P)
SYSROOT=${SYSROOT:-$BUILD/sysroot-F120}
OBJDIR=${OBJDIR:-$BUILD/out/arm64-obj-F120}
BASE_SDK=$BUILD/Developer/Platforms/ravynOS.platform/Developer/SDKs/ravynOS-arm64.sdk
LANE_SDK=$OBJDIR/sdk/ravynOS-arm64.sdk
TC=$BUILD/Developer/Platforms/ravynOS.platform/Developer/Toolchains/Default.xctoolchain
OUT=$ROOT/out/F120
MIN=10.15
SRC=$ROOT/tools/tests/F120-probe

mkdir -p "$OUT/host/bin" "$OBJDIR/tools" "$OBJDIR/sdk" "$SYSROOT/usr/local/bin" "$SYSROOT/usr/local/share"

echo "F120-survey: host build + golden"
clang -O1 -I "$ROOT/tools/tests/F84-probe" -o "$OUT/host/bin/f120-survey" "$SRC/survey.m" \
    -framework ImageIO -framework CoreGraphics -framework CoreFoundation
"$OUT/host/bin/f120-survey" > "$OUT/survey-host1.txt" 2>&1
"$OUT/host/bin/f120-survey" > "$OUT/survey-host2.txt" 2>&1
diff -q "$OUT/survey-host1.txt" "$OUT/survey-host2.txt"
grep '^F120S ' "$OUT/survey-host1.txt" > "$OUT/survey-golden.txt"
echo "golden checks: $(wc -l < "$OUT/survey-golden.txt")"

echo "F120-incprobe: host build + golden"
clang -O1 -I "$ROOT/tools/tests/F84-probe" -o "$OUT/host/bin/f120-incprobe" "$SRC/F120-incprobe.m" \
    -framework ImageIO -framework CoreGraphics -framework CoreFoundation
"$OUT/host/bin/f120-incprobe" > "$OUT/incprobe-host1.txt" 2>&1
"$OUT/host/bin/f120-incprobe" > "$OUT/incprobe-host2.txt" 2>&1
diff -q "$OUT/incprobe-host1.txt" "$OUT/incprobe-host2.txt"
cp "$OUT/incprobe-host1.txt" "$OUT/incprobe-golden.txt"
echo "incprobe checks: $(wc -l < "$OUT/incprobe-golden.txt")"

[ -x "$TC/usr/bin/clang" ] || { echo "F120-survey: SKIP toolchain missing" >&2; exit 2; }
[ -d "$LANE_SDK" ] || cp -cR "$BASE_SDK" "$LANE_SDK"

lock_acquire() {
    _deadline=$(( $(date +%s) + 1800 ))
    until mkdir "$COORD/buildlock" 2>/dev/null; do
        [ "$(date +%s)" -ge "$_deadline" ] && { echo "F120-survey: buildlock busy" >&2; return 1; }
        sleep 5
    done
    printf 'F120 %s survey build\n' "$$" > "$COORD/buildlock/owner"
}
lock_release() { rm -rf "$COORD/buildlock"; }
trap 'lock_release 2>/dev/null || true' EXIT INT TERM

echo "F120-survey: guest build"
lock_acquire
"$TC/usr/bin/clang" --target=aarch64-apple-darwin -O1 -x objective-c -mmacos-version-min=$MIN --sysroot="$LANE_SDK" \
    -I"$ROOT/Frameworks" -I"$LANE_SDK/usr/include" -I"$ROOT/tools/tests/F84-probe" \
    -F"$SYSROOT/System/Library/Frameworks" \
    -o "$SYSROOT/usr/local/bin/f120-survey" "$SRC/survey.m" \
    -framework ImageIO -framework CoreGraphics -framework CoreFoundation -lobjc -lSystem
chmod 755 "$SYSROOT/usr/local/bin/f120-survey"
cp "$OUT/survey-golden.txt" "$SYSROOT/usr/local/share/f120-survey-golden.txt"
chmod 644 "$SYSROOT/usr/local/share/f120-survey-golden.txt"
cat > "$SYSROOT/usr/local/bin/F120-survey-gate" <<'GATE'
#!/bin/sh
probe=${PROBE:-/usr/local/bin/f120-survey}
gold=${GOLD:-/usr/local/share/f120-survey-golden.txt}
act=/tmp/f120-survey-act.$$
trap 'rm -f "$act"' EXIT INT TERM
[ -x "$probe" ] && [ -f "$gold" ] || { echo "F120S-GATE FAIL missing probe or golden"; exit 1; }
"$probe" 2>/dev/null | grep '^F120S ' > "$act" || true
if diff -q "$gold" "$act" >/dev/null 2>&1; then
    echo "F120S-GATE DONE diffs=0 checks=$(wc -l < "$gold")"
else
    echo "F120S-GATE DONE diffs=$(diff "$gold" "$act" | grep -c '^[<>]') checks=$(wc -l < "$gold")"
    awk '
      { if ($2=="MARK") { m=$3; if (!(m in seen)) { seen[m]=1; order[++n]=m } }
        if (FILENAME==gold) G[m SUBSEP $0]++
        else A[m SUBSEP $0]++ }
      END {
        for (i=1;i<=n;i++) {
          m=order[i]; miss=0; extra=0; ex=""
          for (k in G) { split(k,p,SUBSEP); if (p[1]!=m) continue; d=G[k]-A[k]; if (d>0) { miss+=d; if (ex=="") ex=substr(p[2],7) } }
          for (k in A) { split(k,p,SUBSEP); if (p[1]!=m) continue; d=A[k]-G[k]; if (d>0) { extra+=d; if (ex=="") ex=substr(p[2],7) } }
          if (miss+extra > 0) printf "F120S S %s miss=%d extra=%d ex=%s\n", m, miss, extra, ex
        }
      }' gold="$gold" "$gold" "$act"
    diff -u "$gold" "$act" | sed -n '3,1200p'
fi
GATE
chmod 755 "$SYSROOT/usr/local/bin/F120-survey-gate"
"$TC/usr/bin/clang" --target=aarch64-apple-darwin -O1 -x objective-c -mmacos-version-min=$MIN --sysroot="$LANE_SDK" \
    -I"$ROOT/Frameworks" -I"$LANE_SDK/usr/include" -I"$ROOT/tools/tests/F84-probe" \
    -F"$SYSROOT/System/Library/Frameworks" \
    -o "$SYSROOT/usr/local/bin/f120-incprobe" "$SRC/F120-incprobe.m" \
    -framework ImageIO -framework CoreGraphics -framework CoreFoundation -lobjc -lSystem
chmod 755 "$SYSROOT/usr/local/bin/f120-incprobe"
cp "$OUT/incprobe-golden.txt" "$SYSROOT/usr/local/share/f120-incprobe-golden.txt"
chmod 644 "$SYSROOT/usr/local/share/f120-incprobe-golden.txt"
cat > "$SYSROOT/usr/local/bin/F120-incgate" <<'GATE'
#!/bin/sh
probe=${PROBE:-/usr/local/bin/f120-incprobe}
gold=${GOLD:-/usr/local/share/f120-incprobe-golden.txt}
act=/tmp/f120-inc-act.$$
trap 'rm -f "$act"' EXIT INT TERM
[ -x "$probe" ] && [ -f "$gold" ] || { echo "F120I-GATE FAIL missing probe or golden"; exit 1; }
"$probe" 2>/dev/null > "$act" || true
if diff -q "$gold" "$act" >/dev/null 2>&1; then
    echo "F120I-GATE PASS checks=$(wc -l < "$gold")"
else
    echo "F120I-GATE FAIL diffs=$(diff "$gold" "$act" | grep -c '^[<>]') checks=$(wc -l < "$gold")"
    diff -u "$gold" "$act" | sed -n '3,200p'
    exit 1
fi
GATE
chmod 755 "$SYSROOT/usr/local/bin/F120-incgate"
lock_release
trap - EXIT INT TERM
echo "F120-survey: artifacts"
shasum -a 256 "$SYSROOT/usr/local/bin/f120-survey" "$SYSROOT/usr/local/share/f120-survey-golden.txt" "$SYSROOT/usr/local/bin/F120-survey-gate"
echo "F120-survey: PASS"
