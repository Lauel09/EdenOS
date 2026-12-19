#!/bin/sh
# SPDX-License-Identifier: MPL-2.0
# Gate: compare the guest corpus output against the host golden and write the PASS marker.
# Usage: gate.sh [--arch arm64|amd64|both] [guest.txt]
set -u
HERE=$(CDPATH= cd -- "$(dirname -- "$0")" && pwd)
ARCH=arm64
GUEST=
while [ $# -gt 0 ]; do
	case "$1" in
	--arch) ARCH=$2; shift 2 ;;
	--arch=*) ARCH=${1#--arch=}; shift ;;
	*) GUEST=$1; shift ;;
	esac
done
[ "$ARCH" = x86_64 ] && ARCH=amd64

check_one() {
	a=$1
	g=$2
	if [ "$a" = amd64 ]; then
		host_gold="$HERE/corpus.host.amd64.txt"
		mark="$HERE/../CORPUS-CLI-100-AMD64-PASS"
	else
		host_gold="$HERE/corpus.host.txt"
		mark="$HERE/../CORPUS-CLI-100-PASS"
	fi
	[ -f "$host_gold" ] || { echo "CORPUS-CLI-100 ($a) FAIL: missing host golden $host_gold"; return 1; }
	[ -f "$g" ] || { echo "CORPUS-CLI-100 ($a) FAIL: missing guest output $g"; return 1; }
	out=$(python3 "$HERE/compare.py" "$host_gold" "$g")
	printf '%s\n' "$out" | grep -E '^(DIFF|MISSING|SUMMARY)'
	sum=$(printf '%s\n' "$out" | grep '^SUMMARY' || true)
	case "$sum" in
	*" diff=0 missing=0 "*)
		echo "CORPUS-CLI-100 ($a) PASS: $sum" > "$mark"
		echo "wrote $mark ($sum)"
		return 0
		;;
	*)
		echo "CORPUS-CLI-100 ($a) FAIL: ${sum:-no summary}"
		return 1
		;;
	esac
}

case "$ARCH" in
arm64)
	check_one arm64 "${GUEST:-$HERE/corpus.guest.txt}"
	;;
amd64)
	check_one amd64 "${GUEST:-$HERE/corpus.guest.amd64.txt}"
	;;
both)
	rc=0
	check_one arm64 "$HERE/corpus.guest.txt" || rc=1
	check_one amd64 "$HERE/corpus.guest.amd64.txt" || rc=1
	exit $rc
	;;
*)
	echo "usage: gate.sh [--arch arm64|amd64|both] [guest.txt]" >&2
	exit 2
	;;
esac
