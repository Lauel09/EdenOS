#!/bin/sh
# SPDX-License-Identifier: MPL-2.0
# Contributor name: Siddharth Upadhyay
# Contributor email: siddharthu333@gmail.com
# Year: 2027
#
# sync-sdk.sh MIG_HDR SDK... : refresh the kernel headers that
# Developer/EdenOS.sdk carries, and the copies in BSD/include/apple.
#
# SDK is a folder kbuild-xnu.sh installed headers into, one per architecture.
# MIG_HDR is the mig_hdr folder a libsystem_kernel build leaves behind.  Only
# files the SDK already carries are refreshed, plus the private headers those
# include and the MIG headers, which nothing else installs.
set -eu
[ $# -ge 2 ] || { echo "usage: $0 MIG_HDR SDK..." >&2; exit 2; }
REPO=$(cd "$(dirname "$0")/../.." && pwd -P)
DEST=$REPO/Developer/EdenOS.sdk
MIG=$1; shift
n=0

put() {	# put SOURCE RELATIVE_PATH
	cmp -s "$1" "$DEST/$2" && return 0
	mkdir -p "$(dirname "$DEST/$2")"
	cp -f "$1" "$DEST/$2"
	chmod 644 "$DEST/$2"
	n=$((n + 1))
}

list=$(mktemp) tmp=$(mktemp)
trap 'rm -f "$list" "$tmp"' EXIT
git -C "$DEST" ls-files > "$list"
while IFS= read -r f; do
	for s in "$@"; do
		if [ -f "$s/$f" ]; then put "$s/$f" "$f"; break; fi
	done
done < "$list"

# Apple keeps the private half of many headers in NAME_private.h.  A carried
# header that includes one needs it, so bring those in until none is missing.
PH=System/Library/Frameworks/System.framework/Versions/B/PrivateHeaders
while :; do
	old=$n
	grep -rhoE '#[[:space:]]*include[[:space:]]+<[A-Za-z0-9_/]+_private(_[a-z]+)?\.h>' \
	    "$DEST/$PH" "$DEST/usr/include" "$DEST/usr/local/include" |
	    sed 's/.*<\(.*\)>/\1/' | sort -u > "$list"
	while IFS= read -r f; do
		for s in "$@"; do
			for d in $PH usr/local/include; do
				if [ -f "$s/$d/$f" ]; then put "$s/$d/$f" "$d/$f"; fi
			done
		done
	done < "$list"
	[ "$n" -ne "$old" ] || break
done

(cd "$MIG" && find include local/include -type f -name '*.h') > "$list"
while IFS= read -r f; do
	case $f in
	include/*)	# the public copy, without Apple's private parts
		unifdef -t -UPRIVATE -UKERNEL -o "$tmp" "$MIG/$f" || [ $? -eq 1 ]
		put "$tmp" "usr/$f" ;;
	*) put "$MIG/$f" "usr/$f" ;;
	esac
done < "$list"

# BSD/include/apple is searched before the SDK, so an old copy there would hide
# the new header.  It takes the private version where there is one.
B=../../BSD/include/apple
(cd "$REPO/BSD/include/apple" && find . -type f -name '*.h') > "$list"
while IFS= read -r f; do
	f=${f#./}
	for s in "$DEST/System/Library/Frameworks/System.framework/Versions/B/PrivateHeaders" \
	    "$DEST/usr/local/include" "$DEST/usr/include" \
	    "$REPO/Kernel/xnu/libsyscall/wrappers/libproc" \
	    "$REPO/Kernel/xnu/libsyscall/wrappers/spawn"; do
		if [ -f "$s/$f" ]; then put "$s/$f" "$B/$f"; break; fi
	done
done < "$list"
echo "sync-sdk: $n headers updated"
