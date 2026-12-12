#!/bin/sh
set -u
ROOT=$(CDPATH= cd -- "$(dirname -- "$0")/../.." && pwd -P)
BUILD=$(CDPATH= cd -- "$ROOT/../build" && pwd -P)
PARENT=$(dirname "$ROOT")
SDK=$BUILD/Developer/Platforms/ravynOS.platform/Developer/SDKs/ravynOS-arm64.sdk
SDKDIR=$BUILD/Developer/Platforms/ravynOS.platform/Developer/SDKs
TC=$BUILD/Developer/Platforms/ravynOS.platform/Developer/Toolchains/Default.xctoolchain
COORD=$PARENT/coord
WORK=$ROOT/out/H1/probe-work
mkdir -p "$WORK"
FAILS=0
pass() { printf 'PASS %s\n' "$1"; }
fail() { printf 'FAIL %s\n' "$1"; FAILS=$((FAILS + 1)); }
check() { if eval "$2"; then pass "$1"; else fail "$1"; fi; }
mtime() { stat -f %m "$1" 2>/dev/null || echo 0; }
run_timed() {
    _secs=$1; shift
    "$@" & _pid=$!
    _el=0
    while kill -0 $_pid 2>/dev/null; do
        sleep 5; _el=$((_el + 5))
        if [ "$_el" -ge "$_secs" ]; then kill $_pid 2>/dev/null; sleep 2; kill -9 $_pid 2>/dev/null; wait $_pid 2>/dev/null; return 124; fi
    done
    wait $_pid
    return $?
}
for L in H1T1 H1T2; do
    [ -d "$PARENT/wt/$L" ] || { echo "SKIP: lane $L missing (run tools/fleet/wt.sh create $L --sparse Frameworks --sparse BSD/share/mk --sparse CoreServices)"; exit 2; }
    [ -f "$BUILD/sysroot-$L/usr/lib/libSystem.B.dylib" ] || { echo "SKIP: sysroot-$L clone missing"; exit 2; }
done
[ -d "$SDK/usr/include" ] || { echo "SKIP: no arm64 SDK at $SDK"; exit 2; }
[ -x "$TC/usr/bin/clang" ] || { echo "SKIP: no toolchain clang at $TC"; exit 2; }
check "bash-n lane.sh" "bash -n '$ROOT/tools/fleet/lane.sh'"
check "bash-n wt.sh" "bash -n '$ROOT/tools/fleet/wt.sh'"
check "sh-n macbuild.sh" "sh -n '$ROOT/tools/macbuild.sh'"
for L in H1T1 H1T2; do
    br=$(git -C "$PARENT/wt/$L" symbolic-ref --short HEAD 2>/dev/null)
    [ "$br" = "lane/$L" ] && pass "lane $L on branch lane/$L" || fail "lane $L branch=$br"
    a=$(shasum -a 256 "$BUILD/sysroot-arm64/usr/lib/libSystem.B.dylib" | cut -d' ' -f1)
    b=$(shasum -a 256 "$BUILD/sysroot-$L/usr/lib/libSystem.B.dylib" | cut -d' ' -f1)
    [ "$a" = "$b" ] && pass "sysroot-$L libSystem sha256 matches sysroot-arm64" || fail "sysroot-$L libSystem sha256 mismatch"
    cp "$ROOT/BSD/share/mk/bsd.dep.mk" "$PARENT/wt/$L/BSD/share/mk/bsd.dep.mk"
    mkdir -p "$PARENT/wt/$L/tools/lib"
    cp "$ROOT/tools/macbuild.sh" "$PARENT/wt/$L/tools/macbuild.sh"
    cp "$ROOT/tools/lib/common.sh" "$PARENT/wt/$L/tools/lib/common.sh"
    cp "$ROOT/tools/fleet/wt.sh" "$PARENT/wt/$L/tools/fleet-wt.sh" 2>/dev/null || true
done
echo "COPY-INFLIGHT bsd.dep.mk macbuild.sh copied into H1T1/H1T2 (uncommitted diff, by design)"
acquire_lock() {
    _dl=$(( $(date +%s) + 900 ))
    until mkdir "$COORD/buildlock" 2>/dev/null; do
        [ "$(date +%s)" -lt "$_dl" ] || { echo "FAIL buildlock busy >900s"; exit 1; }
        sleep 2
    done
    printf 'H1 %s H1-harness-probe\n' "$$" > "$COORD/buildlock/owner"
    trap 'rm -rf "$COORD/buildlock"' EXIT INT TERM
}
build_cg() {
    L=$1
    WT=$PARENT/wt/$L
    OBJROOT=$BUILD/out/arm64-obj-$L
    mkdir -p "$OBJROOT/tools"
    printf '#!/bin/sh\nunset MACOSX_DEPLOYMENT_TARGET\nexec "%s/usr/bin/clang" --target=aarch64-apple-darwin "$@"\n' "$TC" > "$OBJROOT/tools/clang-arm64"
    printf '#!/bin/sh\nunset MACOSX_DEPLOYMENT_TARGET\nexec "%s/usr/bin/clang++" --target=aarch64-apple-darwin "$@"\n' "$TC" > "$OBJROOT/tools/clang++-arm64"
    chmod +x "$OBJROOT/tools/clang-arm64" "$OBJROOT/tools/clang++-arm64"
    export MAKESYSPATH=$WT/BSD/share/mk MAKEOBJDIRPREFIX=$OBJROOT CC=$OBJROOT/tools/clang-arm64 CXX=$OBJROOT/tools/clang++-arm64
    run_timed 900 bmake -C "$WT/Frameworks/CoreGraphics" -j2 TARGET_ARCH=arm64 MK_AUTO_OBJ=yes MKOBJDIRS=auto MAKEOBJDIRPREFIX=$OBJROOT \
        SYSROOT_DIR=$BUILD/sysroot-$L RAVYN_SDKROOT=$SDKDIR/ravynOS-arm64-$L.sdk ROOT_BINARY_DIR=$BUILD \
        ROOT_SOURCE_DIR=$WT SRCTOP=$WT SRCROOT=$WT OBJTOP=$BUILD \
        TOOLCHAIN=$TC TOOLS=$TC/usr/bin AR=$TC/usr/bin/ar RANLIB=$TC/usr/bin/ranlib LD=$TC/usr/bin/ld64 \
        NM=$TC/usr/bin/nm STRIP=$TC/usr/bin/strip LIPO=$TC/usr/bin/lipo \
        > "$WORK/build-$L.log" 2>&1
}
acquire_lock
for L in H1T1 H1T2; do
    SDKL=$SDKDIR/ravynOS-arm64-$L.sdk
    if [ ! -d "$SDKL/usr/include" ]; then
        cp -cR "$SDK" "$SDKL" || cp -R "$SDK" "$SDKL"
        a=$(shasum -a 256 "$SDK/usr/include/stdio.h" 2>/dev/null | cut -d' ' -f1)
        b=$(shasum -a 256 "$SDKL/usr/include/stdio.h" 2>/dev/null | cut -d' ' -f1)
        [ "$a" = "$b" ] && pass "per-lane SDK clone ravynOS-arm64-$L.sdk" || fail "per-lane SDK clone $L verify"
    else
        pass "per-lane SDK present ravynOS-arm64-$L.sdk"
    fi
done
SHARED_CG=$BUILD/sysroot-arm64/System/Library/Frameworks/CoreGraphics.framework/Versions/A/CoreGraphics
shared_before=$(mtime "$SHARED_CG")
build_start=$(date +%s)
build_cg H1T1 & p1=$!
build_cg H1T2 & p2=$!
wait $p1; r1=$?
wait $p2; r2=$?
[ "$r1" -eq 0 ] && pass "H1T1 CoreGraphics build" || fail "H1T1 CoreGraphics build rc=$r1 (log $WORK/build-H1T1.log)"
[ "$r2" -eq 0 ] && pass "H1T2 CoreGraphics build (parallel)" || fail "H1T2 CoreGraphics build rc=$r2 (log $WORK/build-H1T2.log)"
for L in H1T1 H1T2; do
    f=$BUILD/sysroot-$L/System/Library/Frameworks/CoreGraphics.framework/Versions/A/CoreGraphics
    [ -f "$f" ] && [ "$(mtime "$f")" -ge "$build_start" ] && pass "sysroot-$L CoreGraphics installed by parallel build" || fail "sysroot-$L CoreGraphics missing/stale"
done
[ "$(mtime "$SHARED_CG")" = "$shared_before" ] && pass "shared sysroot-arm64 CoreGraphics untouched" || fail "shared sysroot-arm64 CoreGraphics changed during lane builds"
OBJ1=$BUILD/out/arm64-obj-H1T1$PARENT/wt/H1T1/Frameworks/CoreGraphics
dep1=$OBJ1/.depend.CGGeometry.o
check "MMD: .depend.CGGeometry.o exists" "[ -f '$dep1' ]"
check "MP: phony CGGeometry.h target in .depend" "grep -q '^$PARENT/wt/H1T1/Frameworks/CoreGraphics/CGGeometry.h:' '$dep1' 2>/dev/null"
check "MMD: no SDK system headers in .depend" "! grep -q 'ravynOS-arm64.sdk/usr/include' '$dep1' 2>/dev/null"
incl=$(grep -l 'Frameworks/CoreGraphics/CGGeometry.h' "$OBJ1"/.depend.*.o 2>/dev/null | wc -l | tr -d ' ')
[ "${incl:-0}" -ge 2 ] && pass "CGGeometry.h includers in .depend files: $incl" || fail "CGGeometry.h includers=$incl"
echo "$incl" > "$WORK/includers.txt"
: > "$WORK/before.txt"
for f in "$OBJ1"/.depend.*.o; do
    grep -q 'CGGeometry.h' "$f" && echo "$(basename "$f" .depend.)=$(mtime "$OBJ1/$(basename "$f" .depend.)")" >> "$WORK/before.txt"
done
sleep 2
touch "$PARENT/wt/H1T1/Frameworks/CoreGraphics/CGGeometry.h"
build_cg H1T1; rr=$?
[ "$rr" -eq 0 ] && pass "H1T1 CoreGraphics rebuild after header touch" || fail "H1T1 rebuild rc=$rr"
rebuilt=0; total=0
while IFS='=' read -r obj before; do
    total=$((total + 1))
    after=$(mtime "$OBJ1/$obj")
    [ "$after" -gt "${before:-0}" ] && rebuilt=$((rebuilt + 1))
done < "$WORK/before.txt"
[ "$rebuilt" -eq "$total" ] && [ "$total" -ge 2 ] && pass "header touch rebuilt all $total dependents" || fail "header touch rebuilt $rebuilt/$total dependents"
rm -rf "$COORD/buildlock"; trap - EXIT
FAKEFLEET=$WORK/fakefleet
mkdir -p "$FAKEFLEET"
printf 'prompt\n' > "$WORK/prompt.txt"
export FLEET=$FAKEFLEET LANE_DIR=$ROOT LANE_WORKTREE=1 LANE_TRIES=0
run_timed 60 bash "$ROOT/tools/fleet/lane.sh" H1T1 "$WORK/prompt.txt" "$WORK/lane-dryrun.log" >/dev/null 2>&1
unset FLEET LANE_DIR LANE_WORKTREE LANE_TRIES
check "lane.sh LANE_WORKTREE block logs worktree cwd+SYSROOT" "grep -q 'worktree mode: cwd=$PARENT/wt/H1T1 SYSROOT=$BUILD/sysroot-H1T1' '$WORK/lane-dryrun.log'"
git -C "$PARENT/wt/H1T2" reset --hard -q lane/H1T1~1 2>/dev/null || true
out=$(run_timed 120 sh "$ROOT/tools/fleet/wt.sh" merge H1T2 --onto lane/H1T1 2>&1)
case "$out" in *"MERGE rebased"*|*"MERGE already-up-to-date"*) pass "wt.sh merge H1T2 onto lane/H1T1: $out" ;; *) fail "wt.sh merge: $out" ;; esac
printf '\n' >> "$PARENT/wt/H1T2/Frameworks/CoreGraphics/CGGeometry.h"
out2=$(run_timed 60 sh "$ROOT/tools/fleet/wt.sh" merge H1T2 --onto lane/H1T1 2>&1)
case "$out2" in *"worktree dirty"*) pass "wt.sh merge refuses dirty worktree" ;; *) fail "wt.sh merge dirty check: $out2" ;; esac
git -C "$PARENT/wt/H1T2" checkout -- Frameworks/CoreGraphics/CGGeometry.h 2>/dev/null || true
if [ "$FAILS" -eq 0 ]; then echo "H1-harness-probe: PASS"; exit 0; fi
echo "H1-harness-probe: FAIL ($FAILS checks)"
exit 1
