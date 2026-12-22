#!/bin/sh
# D5-hostbin/stage.sh -- copy the host-built Apple-SDK binaries into the guest
# staging sysroot UNCHANGED (no relink, no ravyn SDK).  xnu-boot.sh stages
# usr/local/bin and Applications into the image.
set -u
HERE=$(CDPATH= cd -- "$(dirname -- "$0")" && pwd)
ROOT=$(CDPATH= cd -- "$(dirname -- "$0")/../../.." && pwd)
SYSROOT=${SYSROOT_DIR:-$ROOT/../build/sysroot}
BIN="$HERE/bin"

[ -d "$SYSROOT" ] || { echo "D5-stage: no sysroot at $SYSROOT" >&2; exit 1; }
[ -d "$BIN" ] || { echo "D5-stage: run build.sh first" >&2; exit 1; }
mkdir -p "$SYSROOT/usr/local/bin" "$SYSROOT/Applications"

n=0
while read -r name src def link; do
    case "$name" in ''|\#*) continue ;; esac
    [ "$name" = d5_appkit ] && continue
    cp -f "$BIN/$name" "$SYSROOT/usr/local/bin/$name" || exit 1
    chmod 755 "$SYSROOT/usr/local/bin/$name"
    n=$((n + 1))
done < "$HERE/manifest.txt"

rm -rf "$SYSROOT/Applications/D5HostApp.app"
cp -R "$BIN/D5HostApp.app" "$SYSROOT/Applications/D5HostApp.app"
# xnu-boot.sh stages usr/local/bin into the image but not arbitrary
# Applications; stage the same unmodified binary there as well (Y9 does the
# same) so single-user serial can launch it.  The .app bundle is staged for
# the Info.plist / bundle identity.
cp -f "$BIN/d5_appkit" "$SYSROOT/usr/local/bin/d5_appkit"
chmod 755 "$SYSROOT/usr/local/bin/d5_appkit"
n=$((n + 1))

# A host-linked AppKit binary names .../Versions/C/AppKit.  Apple's installed
# framework has that symlink; the ravyn build only makes Versions/A.  Add it
# in the staging sysroot for the test.  A permanent fix belongs to the AppKit
# owner (cross-lane request), not to D5.
AK="$SYSROOT/System/Library/Frameworks/AppKit.framework/Versions"
if [ -d "$AK/A" ] && [ ! -e "$AK/C" ]; then
    ln -s A "$AK/C"
    echo "D5-stage: test-only AppKit Versions/C -> A shim"
fi

# Stretch: 24 unmodified /usr/bin tools from the host, copied at test time
# only (their bytes are never committed).  Every one has an x86_64 slice and
# is audit-clean against the guest sysroot.  Drop stale copies from earlier
# runs (e.g. wc, whose x86_64 slice needs the absent libxo.dylib) first.
for old in basename dirname printf wc tr head cut sed rev true false sort uniq fold paste \
    seq jot tee awk getconf cksum od nl expand diff; do
    rm -f "$SYSROOT/usr/local/bin/$old"
done
while read -r tag hbin expected cmd; do
    case "$tag" in ''|\#*) continue ;; esac
    dst="$SYSROOT/usr/local/bin/$(basename "$hbin")"
    cp -f "$hbin" "$dst" || exit 1
    chmod 755 "$dst"
    n=$((n + 1))
done < "$HERE/usrbin.txt"

echo "D5-stage: staged $n host-built binaries into $SYSROOT"
echo "D5-stage: PASS"
