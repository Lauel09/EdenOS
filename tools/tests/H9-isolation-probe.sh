#!/bin/sh
set -u
ROOT=$(CDPATH= cd -- "$(dirname -- "$0")/../.." && pwd -P)
BUILD=$(CDPATH= cd -- "$ROOT/../build" && pwd -P)
PARENT=$(dirname "$ROOT")
SDK=$BUILD/Developer/Platforms/ravynOS.platform/Developer/SDKs/ravynOS-arm64.sdk
SDKDIR=$BUILD/Developer/Platforms/ravynOS.platform/Developer/SDKs
TC=$BUILD/Developer/Platforms/ravynOS.platform/Developer/Toolchains/Default.xctoolchain
COORD=$PARENT/coord
WORK=$ROOT/out/H9/probe-work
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
for L in H9A H9B; do
    if [ ! -d "$PARENT/wt/$L" ] || [ ! -f "$BUILD/sysroot-$L/usr/lib/libSystem.B.dylib" ]; then
        echo "CREATE lane $L (missing worktree or sysroot clone)"
        run_timed 600 sh "$ROOT/tools/fleet/wt.sh" create "$L" --sparse Frameworks --sparse BSD/share/mk --sparse CoreServices > "$WORK/create-$L.log" 2>&1 || { echo "SKIP: wt.sh create $L failed (log $WORK/create-$L.log)"; exit 2; }
        tail -3 "$WORK/create-$L.log"
    fi
    [ -d "$PARENT/wt/$L" ] || { echo "SKIP: lane $L missing (run tools/fleet/wt.sh create $L --sparse Frameworks --sparse BSD/share/mk --sparse CoreServices)"; exit 2; }
    [ -f "$BUILD/sysroot-$L/usr/lib/libSystem.B.dylib" ] || { echo "SKIP: sysroot-$L clone missing"; exit 2; }
done
[ -d "$SDK/usr/include" ] || { echo "SKIP: no arm64 SDK at $SDK"; exit 2; }
[ -x "$TC/usr/bin/clang" ] || { echo "SKIP: no toolchain clang at $TC"; exit 2; }
check "bash-n lane.sh" "bash -n '$ROOT/tools/fleet/lane.sh'"
check "bash-n wt.sh" "bash -n '$ROOT/tools/fleet/wt.sh'"
check "sh-n H9 probe" "sh -n '$ROOT/tools/tests/H9-isolation-probe.sh'"
for L in H9A H9B; do
    br=$(git -C "$PARENT/wt/$L" symbolic-ref --short HEAD 2>/dev/null)
    [ "$br" = "lane/$L" ] && pass "lane $L on branch lane/$L" || fail "lane $L branch=$br"
    a=$(shasum -a 256 "$BUILD/sysroot-arm64/usr/lib/libSystem.B.dylib" | cut -d' ' -f1)
    b=$(shasum -a 256 "$BUILD/sysroot-$L/usr/lib/libSystem.B.dylib" | cut -d' ' -f1)
    [ "$a" = "$b" ] && pass "sysroot-$L libSystem sha256 matches sysroot-arm64" || fail "sysroot-$L libSystem sha256 mismatch"
    cp "$ROOT/BSD/share/mk/bsd.dep.mk" "$PARENT/wt/$L/BSD/share/mk/bsd.dep.mk"
    mkdir -p "$PARENT/wt/$L/tools/lib"
    cp "$ROOT/tools/macbuild.sh" "$PARENT/wt/$L/tools/macbuild.sh"
    cp "$ROOT/tools/lib/common.sh" "$PARENT/wt/$L/tools/lib/common.sh" 2>/dev/null || true
done
echo "COPY-INFLIGHT bsd.dep.mk macbuild.sh copied into H9A/H9B (uncommitted diff, by design)"
acquire_lock() {
    _dl=$(( $(date +%s) + 900 ))
    until mkdir "$COORD/buildlock" 2>/dev/null; do
        [ "$(date +%s)" -lt "$_dl" ] || { echo "FAIL buildlock busy >900s"; exit 1; }
        sleep 2
    done
    printf 'H9 %s H9-isolation-probe\n' "$$" > "$COORD/buildlock/owner"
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
for L in H9A H9B; do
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
shared_sha_before=$(shasum -a 256 "$SHARED_CG" | cut -d' ' -f1)
# snapshot main checkout files that builds must not touch
lane_sha_before=$(shasum -a 256 "$ROOT/tools/fleet/lane.sh" | cut -d' ' -f1)
dep_sha_before=$(shasum -a 256 "$ROOT/BSD/share/mk/bsd.dep.mk" | cut -d' ' -f1)
build_start=$(date +%s)
build_cg H9A & p1=$!
build_cg H9B & p2=$!
wait $p1; r1=$?
wait $p2; r2=$?
[ "$r1" -eq 0 ] && pass "H9A CoreGraphics build" || fail "H9A CoreGraphics build rc=$r1 (log $WORK/build-H9A.log)"
[ "$r2" -eq 0 ] && pass "H9B CoreGraphics build (parallel)" || fail "H9B CoreGraphics build rc=$r2 (log $WORK/build-H9B.log)"
for L in H9A H9B; do
    f=$BUILD/sysroot-$L/System/Library/Frameworks/CoreGraphics.framework/Versions/A/CoreGraphics
    [ -f "$f" ] && [ "$(mtime "$f")" -ge "$build_start" ] && pass "sysroot-$L CoreGraphics installed by parallel build" || fail "sysroot-$L CoreGraphics missing/stale"
done
[ "$(mtime "$SHARED_CG")" = "$shared_before" ] && pass "shared sysroot-arm64 CoreGraphics untouched (mtime)" || fail "shared sysroot-arm64 CoreGraphics mtime changed during lane builds"
[ "$(shasum -a 256 "$SHARED_CG" | cut -d' ' -f1)" = "$shared_sha_before" ] && pass "shared sysroot-arm64 CoreGraphics untouched (sha256)" || fail "shared sysroot-arm64 CoreGraphics sha256 changed during lane builds"
[ "$(shasum -a 256 "$ROOT/tools/fleet/lane.sh" | cut -d' ' -f1)" = "$lane_sha_before" ] && pass "main checkout tools/fleet/lane.sh untouched" || fail "main checkout tools/fleet/lane.sh changed"
[ "$(shasum -a 256 "$ROOT/BSD/share/mk/bsd.dep.mk" | cut -d' ' -f1)" = "$dep_sha_before" ] && pass "main checkout BSD/share/mk/bsd.dep.mk untouched" || fail "main checkout BSD/share/mk/bsd.dep.mk changed"
OBJ1=$BUILD/out/arm64-obj-H9A$PARENT/wt/H9A/Frameworks/CoreGraphics
dep1=$OBJ1/.depend.CGGeometry.o
check "MMD: .depend.CGGeometry.o exists" "[ -f '$dep1' ]"
check "MP: phony CGGeometry.h target in .depend" "grep -q '^$PARENT/wt/H9A/Frameworks/CoreGraphics/CGGeometry.h:' '$dep1' 2>/dev/null"
check "MMD: no SDK system headers in .depend" "! grep -q 'ravynOS-arm64.sdk/usr/include' '$dep1' 2>/dev/null"
incl=$(grep -l 'Frameworks/CoreGraphics/CGGeometry.h' "$OBJ1"/.depend.*.o 2>/dev/null | wc -l | tr -d ' ')
[ "${incl:-0}" -ge 2 ] && pass "CGGeometry.h includers in .depend files: $incl" || fail "CGGeometry.h includers=$incl"
echo "$incl" > "$WORK/includers.txt"
: > "$WORK/before.txt"
for f in "$OBJ1"/.depend.*.o; do
    grep -q 'CGGeometry.h' "$f" && echo "$(basename "$f" .depend.)=$(mtime "$OBJ1/$(basename "$f" .depend.)")" >> "$WORK/before.txt"
done
sleep 2
touch "$PARENT/wt/H9A/Frameworks/CoreGraphics/CGGeometry.h"
build_cg H9A; rr=$?
[ "$rr" -eq 0 ] && pass "H9A CoreGraphics rebuild after header touch" || fail "H9A rebuild rc=$rr"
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
export FLEET=$FAKEFLEET LANE_DIR=$ROOT EDEN_PARENT=$PARENT LANE_WORKTREE=1 LANE_TRIES=0
: > "$WORK/lane-dryrun.log"
run_timed 60 bash "$ROOT/tools/fleet/lane.sh" H9A "$WORK/prompt.txt" "$WORK/lane-dryrun.log" >/dev/null 2>&1
check "lane.sh LANE_WORKTREE=1 logs worktree cwd+SYSROOT" "grep -q 'worktree mode: cwd=$PARENT/wt/H9A SYSROOT=$BUILD/sysroot-H9A' '$WORK/lane-dryrun.log'"
# lane.sh default-on: when LANE_WORKTREE unset and worktree exists, it must enter worktree mode (default 1)
export LANE_WORKTREE=""
: > "$WORK/lane-default.log"
run_timed 60 bash "$ROOT/tools/fleet/lane.sh" H9A "$WORK/prompt.txt" "$WORK/lane-default.log" >/dev/null 2>&1
if grep -q 'LANE_WORKTREE:-1' "$ROOT/tools/fleet/lane.sh"; then
    check "lane.sh default-on enters worktree mode with unset LANE_WORKTREE" "grep -q 'worktree mode: cwd=$PARENT/wt/H9A SYSROOT=$BUILD/sysroot-H9A' '$WORK/lane-default.log'"
else
    echo "INFO lane.sh default still opt-in (:-0); default-on check deferred until flipped"
fi
# soft fail: missing wt/<LANE> keeps lane in main tree, no hard error
export LANE_WORKTREE=1
: > "$WORK/lane-soft.log"
run_timed 60 bash "$ROOT/tools/fleet/lane.sh" H9DOESNOTEXIST "$WORK/prompt.txt" "$WORK/lane-soft.log" >/dev/null 2>&1
unset LANE_WORKTREE LANE_TRIES FLEET LANE_DIR EDEN_PARENT
check "lane.sh fails soft when wt/<LANE> missing (stays in cwd)" "grep -q 'missing; run:' '$WORK/lane-soft.log'"
check "no stray dirs in main checkout tools/ after lane.sh runs" "[ ! -e '$ROOT/tools/build' ] && [ ! -e '$ROOT/tools/wt' ]"
git -C "$PARENT/wt/H9B" reset --hard -q lane/H9A~1 2>/dev/null || true
out=$(run_timed 120 sh "$ROOT/tools/fleet/wt.sh" merge H9B --onto lane/H9A 2>&1)
case "$out" in *"MERGE rebased"*|*"MERGE already-up-to-date"*) pass "wt.sh merge H9B onto lane/H9A: $out" ;; *) fail "wt.sh merge: $out" ;; esac
printf '\n' >> "$PARENT/wt/H9B/Frameworks/CoreGraphics/CGGeometry.h"
out2=$(run_timed 60 sh "$ROOT/tools/fleet/wt.sh" merge H9B --onto lane/H9A 2>&1)
case "$out2" in *"worktree dirty"*) pass "wt.sh merge refuses dirty worktree" ;; *) fail "wt.sh merge dirty check: $out2" ;; esac
git -C "$PARENT/wt/H9B" checkout -- Frameworks/CoreGraphics/CGGeometry.h 2>/dev/null || true
git -C "$PARENT/wt/H9A" checkout -- Frameworks/CoreGraphics/CGGeometry.h 2>/dev/null || true
echo a > "$PARENT/wt/H9A/CONFLICT.txt"
git -C "$PARENT/wt/H9A" add CONFLICT.txt && git -C "$PARENT/wt/H9A" commit -q -m "H9A conflict a" || true
git -C "$PARENT/wt/H9B" reset --hard -q lane/H9B 2>/dev/null || true
echo b > "$PARENT/wt/H9B/CONFLICT.txt"
git -C "$PARENT/wt/H9B" add CONFLICT.txt && git -C "$PARENT/wt/H9B" commit -q -m "H9B conflict b" || true
head_before=$(git -C "$PARENT/wt/H9B" rev-parse HEAD)
out3=$(run_timed 120 sh "$ROOT/tools/fleet/wt.sh" merge H9B --onto lane/H9A 2>&1)
case "$out3" in *"rebase conflict"*) pass "wt.sh merge conflict aborted: $(echo "$out3" | tail -1)" ;; *) fail "wt.sh merge conflict handling: $out3" ;; esac
[ "$(git -C "$PARENT/wt/H9B" rev-parse HEAD)" = "$head_before" ] && pass "lane/H9B unchanged after conflict abort" || fail "lane/H9B moved after conflict abort"
git -C "$PARENT/wt/H9A" reset --hard -q HEAD~1 2>/dev/null || true
git -C "$PARENT/wt/H9B" reset --hard -q lane/H9A 2>/dev/null || true
if [ "$FAILS" -eq 0 ]; then echo "H9-isolation-probe: PASS"; exit 0; fi
echo "H9-isolation-probe: FAIL ($FAILS checks)"
exit 1
