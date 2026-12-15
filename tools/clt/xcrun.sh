#!/bin/sh
# SPDX-License-Identifier: MPL-2.0
# xcrun(1) for ravynOS: locate or run a tool in the active developer directory.
# The developer directory is $DEVELOPER_DIR, else /var/db/xcode_select_link,
# else the Command Line Tools, as on macOS.  Host-pinned by B67-probe.sh.
VERSION=1

DEVDIR=${DEVELOPER_DIR:-}
if [ -z "$DEVDIR" ] && [ -e /var/db/xcode_select_link ]; then
	DEVDIR=$(readlink /var/db/xcode_select_link 2>/dev/null) ||
	    DEVDIR=$(cat /var/db/xcode_select_link 2>/dev/null)
fi
[ -n "$DEVDIR" ] || DEVDIR=/Library/Developer/CommandLineTools

usage() {
	cat >&2 <<'EOF'
Usage: xcrun [options] <tool name> ... arguments ...

Find and execute the named command line tool from the active developer
directory.

The active developer directory can be set using `xcode-select`, or via the
DEVELOPER_DIR environment variable. See the xcrun and xcode-select manual
pages for more information.

Options:
  -h, --help                  show this help message and exit
  --version                   show the xcrun version
  -v, --verbose               show verbose logging output
  --sdk <sdk name>            find the tool for the given SDK name
  --toolchain <name>          find the tool for the given toolchain
  -l, --log                   show commands to be executed (with --run)
  -f, --find                  only find and print the tool path
  -r, --run                   find and execute the tool (the default behavior)
  -n, --no-cache              do not use the lookup cache
  -k, --kill-cache            invalidate all existing cache entries
  --show-sdk-path             show selected SDK install path
  --show-sdk-version          show selected SDK version
  --show-sdk-build-version    show selected SDK build version
  --show-sdk-platform-path    show selected SDK platform path
  --show-sdk-platform-version show selected SDK platform version
  --show-toolchain-path       show selected SDK preferred toolchain path
EOF
}

die() {
	echo "xcrun: error: $1" >&2
	usage
	exit 64
}

if [ -n "${DEVELOPER_DIR:-}" ] && [ ! -x "$DEVDIR/usr/bin/xcrun" ]; then
	echo "xcrun: error: invalid DEVELOPER_DIR path ($DEVDIR), missing xcrun at: $DEVDIR/usr/bin/xcrun" >&2
	exit 1
fi

sdk_version() {
	sed -n 's/.*"Version" *: *"\([0-9.]*\)".*/\1/p' "$1/SDKSettings.json" 2>/dev/null | head -1
}

sdk_build() {
	sed -n 's/.*"ProductBuildVersion" *: *"\([^"]*\)".*/\1/p' "$1/SDKSettings.json" 2>/dev/null | head -1
}

version_gt() {
	echo "$1 $2" | awk '{split($1,a,".");split($2,b,".");for(i=1;i<4;i++){if(a[i]+0>b[i]+0)exit 0;if(a[i]+0<b[i]+0)exit 1}exit 1}'
}

resolve_sdk() {
	_name=$1
	case $_name in
	macosx)
		_best=
		_bestv=
		for _d in "$DEVDIR"/SDKs/*.sdk; do
			[ -d "$_d" ] || continue
			_v=$(sdk_version "$_d")
			if [ -z "$_bestv" ] || version_gt "$_v" "$_bestv"; then
				_best=$_d
				_bestv=$_v
			fi
		done
		[ -n "$_best" ] && { SDK=$_best; return 0; }
		;;
	macosx[0-9]*)
		_want=${_name#macosx}
		for _d in "$DEVDIR"/SDKs/*.sdk; do
			[ -d "$_d" ] || continue
			[ "$(sdk_version "$_d")" = "$_want" ] && { SDK=$_d; return 0; }
		done
		;;
	esac
	return 1
}

sdkname=
find=
action=
while [ $# -gt 0 ]; do
	case $1 in
	-h|--help) usage; exit 0 ;;
	--version) echo "xcrun version $VERSION."; exit 0 ;;
	--sdk)
		[ $# -ge 2 ] || die "argument to '--sdk' is missing"
		sdkname=$2
		shift
		;;
	--toolchain)
		[ $# -ge 2 ] || die "argument to '--toolchain' is missing"
		shift
		;;
	-v|--verbose|-n|--no-cache|-k|--kill-cache|-l|--log|-r|--run) ;;
	-f|--find) find=1 ;;
	--show-sdk-path|--show-sdk-version|--show-sdk-build-version|\
	--show-sdk-platform-path|--show-sdk-platform-version|--show-toolchain-path)
		action=$1
		;;
	-*) die "unrecognized option: $1" ;;
	*) break ;;
	esac
	shift
done

if [ -n "$sdkname" ]; then
	resolve_sdk "$sdkname" || {
		echo "xcrun: error: SDK \"$sdkname\" cannot be located" >&2
		echo "xcrun: error: unable to lookup item 'Path' in SDK '$sdkname'" >&2
		exit 1
	}
elif [ -n "${SDKROOT:-}" ]; then
	SDK=$SDKROOT
else
	SDK=
	for _d in "$DEVDIR"/SDKs/*.sdk; do
		[ -d "$_d" ] || continue
		_v=$(sdk_version "$_d")
		if [ -z "$SDK" ] || version_gt "$_v" "$_sdkv"; then
			SDK=$_d
			_sdkv=$_v
		fi
	done
	[ -n "$SDK" ] || SDK=$DEVDIR/SDKs/MacOSX.sdk
fi

if [ -n "$action" ]; then
	[ $# -eq 0 ] || die "unexpected trailing argument '$1' with --show-sdk option"
	case $action in
	--show-sdk-path) echo "$SDK" ;;
	--show-sdk-version)
		_v=$(sdk_version "$SDK")
		if [ -z "$_v" ]; then
			echo "xcrun: error: unable to read SDK settings for '$SDK'" >&2
			echo "xcrun: error: unable to lookup item 'SDKVersion' in SDK '$SDK'" >&2
			exit 1
		fi
		echo "$_v"
		;;
	--show-sdk-build-version)
		_v=$(sdk_build "$SDK")
		if [ -z "$_v" ]; then
			echo "xcrun: error: unable to lookup item 'ProductBuildVersion' in SDK '$SDK'" >&2
			exit 1
		fi
		echo "$_v"
		;;
	--show-sdk-platform-path|--show-sdk-platform-version)
		_item=PlatformPath
		[ "$action" = --show-sdk-platform-version ] && _item=PlatformVersion
		if [ -d "$DEVDIR/Platforms/MacOSX.platform" ]; then
			if [ "$_item" = PlatformPath ]; then
				echo "$DEVDIR/Platforms/MacOSX.platform"
			else
				sed -n 's/.*<key>CFBundleShortVersionString<\/key>.*<string>\([^<]*\)<\/string>.*/\1/p' \
				    "$DEVDIR/Platforms/MacOSX.platform/Info.plist" 2>/dev/null | head -1
			fi
		else
			echo "xcrun: error: unable to lookup item '$_item' from command line tools installation" >&2
			echo "xcrun: error: unable to lookup item '$_item' in SDK '$SDK'" >&2
			exit 1
		fi
		;;
	--show-toolchain-path)
		echo "$DEVDIR/Toolchains/XcodeDefault.xctoolchain"
		;;
	esac
	exit 0
fi

[ $# -ge 1 ] || { usage; exit 64; }
t=$1
shift
p=
for _p in "$DEVDIR/usr/bin/$t" "$DEVDIR/usr/lib/$t" "$DEVDIR/usr/libexec/$t"; do
	[ -e "$_p" ] && { p=$_p; break; }
done
[ -n "$p" ] || [ "$t" = xcrun ] || p=$(command -v "$t" 2>/dev/null)
if [ -z "$p" ]; then
	echo "xcrun: error: unable to find utility \"$t\", not a developer tool or in PATH" >&2
	exit 72
fi
if [ -n "$find" ]; then
	echo "$p"
else
	SDKROOT=$SDK
	export SDKROOT
	exec "$p" "$@"
fi
