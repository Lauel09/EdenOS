#!/bin/sh
# W6: fsck_hfs links only after dfalib built libdfa.a.
#
# Regression probe for the wrong-node dependency edge: ${PROG} was
# ordered after the dfalib subdir, but the actual link job is
# ${PROG_FULL} (fsck_hfs.full), so under -j it linked before dfalib
# finished ("ld: library not found for -ldfa") and the parent make
# then killed the still-building dfalib sub-make.
#
# Deletes libdfa.a, fsck_hfs.full and the installed binary, runs
# the real BSD stage, then asserts the library, the linked binary
# in the objdir + sysroot, and a -ldfa-clean log. A later-component
# stage failure does not fail this probe; its exit is reported.
# Exit: 0 = asserts pass, 1 = an assert failed, 2 = missing prereqs.
set -u
ROOT=$(CDPATH= cd -- "$(dirname -- "$0")/../.." && pwd -P)
BUILD=$(CDPATH= cd -- "$ROOT/../build" && pwd -P)
SDK=$BUILD/Developer/Platforms/ravynOS.platform/Developer/SDKs/ravynOS.sdk
OBJ=$BUILD$ROOT/BSD/sbin/fsck_hfs
LOG=$BUILD/build-bsd-fsckprobe.log

[ -d "$SDK/usr/include" ] || { echo "SKIP: no built SDK at $SDK (run tools/macbuild.sh --stage Developer)"; exit 2; }
[ -d "$OBJ/dfalib" ] || { echo "SKIP: no fsck_hfs objdir at $OBJ (run a BSD build first)"; exit 2; }

rm -f "$OBJ/dfalib/libdfa.a" "$OBJ/fsck_hfs.full" "$OBJ/fsck_hfs" \
      "$BUILD/sysroot/sbin/fsck_hfs"

"$ROOT/tools/macbuild.sh" --stage BSD --log "$LOG" >"$OBJ/w6-fsck-run.out" 2>&1
STAGE_RC=$?
echo "BSD stage exit: $STAGE_RC (later-component failures do not fail this probe)"

FAILS=0
check_file() {
    if [ -f "$1" ]; then echo "PASS: $1 exists"; else echo "FAIL: $1 missing"; FAILS=$((FAILS+1)); fi
}
check_file "$OBJ/dfalib/libdfa.a"
check_file "$OBJ/fsck_hfs.full"
check_file "$BUILD/sysroot/sbin/fsck_hfs"
if grep -q "library not found for -ldfa" "$LOG"; then
    echo "FAIL: stage log still contains -ldfa not-found error"; FAILS=$((FAILS+1))
else
    echo "PASS: no -ldfa not-found error in stage log"
fi
if [ -e "$ROOT/BSD/sbin/fsck_hfs/dfalib/libdfa.a" ]; then
    echo "FAIL: build products leaked into the dfalib source tree"; FAILS=$((FAILS+1))
else
    echo "PASS: dfalib source tree clean"
fi

if [ "$FAILS" -eq 0 ]; then echo "w6-build-fsck-hfs: PASS"; exit 0; fi
echo "w6-build-fsck-hfs: FAIL ($FAILS checks)"
exit 1
