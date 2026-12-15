#!/bin/sh
# SPDX-License-Identifier: MPL-2.0
# B63 request helper: print the req-block artifact lines (path sha256) for
# every file B63 stages into the lane sysroot.
set -eu
ROOT=$(CDPATH= cd -- "$(dirname -- "$0")/../.." && pwd -P)
case "$ROOT" in
*/wt/*) PARENT=$(dirname "$(dirname "$ROOT")") ;;
*) PARENT=$(dirname "$ROOT") ;;
esac
if [ -d "$PARENT/build/Developer" ]; then BUILD=$PARENT/build
else BUILD=$PARENT/../build; fi
LANE=$(basename "$ROOT")
SYSROOT=${SYSROOT_DIR:-$BUILD/sysroot-$LANE}
TMP=$(mktemp -d "${TMPDIR:-/tmp}/b63req.XXXXXX")
trap 'rm -rf "$TMP"' EXIT

CLT=$SYSROOT/Library/Developer/CommandLineTools
[ -d "$CLT" ] || { echo "B63-req-list: no CLT in $SYSROOT" >&2; exit 1; }

{
	find "$CLT" -mindepth 1 \( -type f -o -type l \) | sed "s|^$SYSROOT/||"
	for f in usr/bin/clang usr/bin/cc usr/bin/xcrun usr/bin/ld usr/bin/ar usr/bin/ranlib \
	    usr/bin/nm usr/bin/strip usr/bin/dsymutil usr/bin/make usr/bin/gmake \
	    usr/bin/install \
	    usr/local/bin/B63-runas usr/local/bin/B63-confstr usr/local/bin/B63-probe.sh \
	    usr/local/bin/bash usr/local/bin/B1-netprobe \
	    usr/local/lib/libcurl.4.dylib usr/local/lib/libpcre2-8.0.dylib \
	    usr/local/lib/libintl.8.dylib usr/local/lib/libzstd.1.dylib \
	    usr/local/lib/libssl.3.dylib usr/local/lib/libcrypto.3.dylib \
	    usr/lib/libexpat.1.dylib usr/lib/libffi.dylib \
	    usr/bin/curl usr/sbin/chown usr/bin/chgrp private/etc/ssl/cert.pem \
	    usr/bin/nice; do
		[ -e "$SYSROOT/$f" ] || { echo "B63-req-list: missing $f" >&2; exit 1; }
		echo "$f"
	done
	find "$SYSROOT/usr/local/share/B63" -mindepth 1 \( -type f -o -type l \) | sed "s|^$SYSROOT/||"
} | LC_ALL=C sort -u > "$TMP/paths"

while IFS= read -r p; do
	case $p in
	*' '*|*'	'*) echo "B63-req-list: path with space: $p" >&2; exit 1 ;;
	esac
	if [ -L "$SYSROOT/$p" ] && [ -d "$SYSROOT/$p" ]; then
		echo "B63-req-list: symlink to a directory: $p" >&2
		exit 1
	fi
done < "$TMP/paths"

sed "s|^|$SYSROOT/|" "$TMP/paths" | xargs -n 100 shasum -a 256 > "$TMP/shas"
awk '{sha=$1; sub(/^[^ ]*  /, ""); print $0" "sha}' "$TMP/shas" | \
    sed "s|^$SYSROOT/||" | LC_ALL=C sort | \
    while IFS= read -r l; do printf '  %s\n' "$l"; done
