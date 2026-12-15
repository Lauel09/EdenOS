#!/bin/sh
# SPDX-License-Identifier: MPL-2.0
# xcrun(1) for ravynOS: locate a tool in the active developer directory.
# The developer directory is $DEVELOPER_DIR, else /var/db/xcode_select_link,
# else the Command Line Tools, as on macOS.  Host-pinned by B63-probe.sh.
DEVDIR=${DEVELOPER_DIR:-}
if [ -z "$DEVDIR" ] && [ -e /var/db/xcode_select_link ]; then
	DEVDIR=$(readlink /var/db/xcode_select_link 2>/dev/null) ||
	    DEVDIR=$(cat /var/db/xcode_select_link 2>/dev/null)
fi
[ -n "$DEVDIR" ] || DEVDIR=/Library/Developer/CommandLineTools
SDK=$DEVDIR/SDKs/MacOSX.sdk

sdk_version() {
	sed -n 's/.*"Version" *: *"\([0-9.]*\)".*/\1/p' "$SDK/SDKSettings.json" 2>/dev/null | head -1
}

while [ $# -gt 0 ]; do
	case $1 in
	--sdk|-s)
		[ $# -ge 2 ] || { echo "xcrun: error: missing argument for $1" >&2; exit 64; }
		SDK=$DEVDIR/SDKs/$2.sdk
		shift 2
		;;
	*) break ;;
	esac
done

case ${1:-} in
--show-sdk-path)
	echo "$SDK"
	exit 0
	;;
--show-sdk-version|--show-sdk-platform-version)
	sdk_version
	exit 0
	;;
--show-sdk-build-version)
	sed -n 's/.*"ProductBuildVersion" *: *"\([^"]*\)".*/\1/p' "$SDK/SDKSettings.json" 2>/dev/null | head -1
	exit 0
	;;
--show-sdk-platform-path)
	echo "$DEVDIR/Platforms/MacOSX.platform"
	exit 0
	;;
--find|-f)
	shift
	while [ $# -gt 0 ]; do
		case $1 in
		--sdk|-s) shift 2 ;;
		*) break ;;
		esac
	done
	[ $# -ge 1 ] || { echo "xcrun: error: --find requires an argument" >&2; exit 64; }
	for p in "$DEVDIR/usr/bin/$1" "$DEVDIR/usr/lib/$1" "$DEVDIR/usr/libexec/$1"; do
		[ -e "$p" ] && { echo "$p"; exit 0; }
	done
	if _p=$(command -v "$1" 2>/dev/null); then echo "$_p"; exit 0; fi
	echo "xcrun: error: unable to find utility \"$1\", not a developer tool or in PATH" >&2
	exit 72
	;;
--run)
	shift
	;;
--version)
	echo "xcrun version 1."
	exit 0
	;;
'')
	echo "xcrun: error: no command given" >&2
	exit 64
	;;
esac

t=$1
shift
[ -x "$DEVDIR/usr/bin/$t" ] && exec "$DEVDIR/usr/bin/$t" "$@"
echo "xcrun: error: unable to find utility \"$t\", not a developer tool or in PATH" >&2
exit 72
