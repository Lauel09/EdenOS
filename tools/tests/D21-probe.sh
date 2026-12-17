#!/bin/sh
# SPDX-License-Identifier: MPL-2.0
set -u
unset DEVELOPER_DIR TOOLCHAINS SDKROOT MANPATH xcrun_verbose xcrun_log xcrun_nocache xcrun_debug_platforms \
	XCODE_SELECT_CLT_PREFIX XCODE_SELECT_CLT_URL XCODE_SELECT_CLT_SHA256 XCODE_SELECT_LINK 2>/dev/null
MODE=${1:-host}
REPO=$(CDPATH= cd -- "$(dirname -- "$0")/../.." && pwd -P)
T=$(mktemp -d "${TMPDIR:-/tmp}/d21probe.XXXXXX")
T=$(CDPATH= cd -- "$T" && pwd -P)
trap 'rm -rf "$T"' EXIT
CACHE=$T/cache
FAILS=0
DEV=$T/dev
PREFIX=$T/prefix
LINK=$T/link
LINK2=$T/link2
PREFIX2=$T/prefix2
PREFIX3=$T/prefix3
LINK3=$T/link3
EXES=

say() { echo "D21-$*"; }
check() {
	_tag=$1
	_ok=$2
	if [ "$_ok" = 1 ]; then
		say "CHECK-$_tag PASS"
	else
		say "CHECK-$_tag FAIL"
		FAILS=$((FAILS + 1))
	fi
}
ok() { if "$@"; then echo 1; else echo 0; fi; }
not() { if "$@"; then echo 0; else echo 1; fi; }
check_eq() {
	_tag=$1
	if [ "$2" = "$3" ]; then say "CHECK-$_tag PASS"; else say "CHECK-$_tag FAIL"; FAILS=$((FAILS + 1)); fi
}
check_has() {
	_tag=$1
	case $2 in
	*"$3"*) say "CHECK-$_tag PASS" ;;
	*) say "CHECK-$_tag FAIL"; FAILS=$((FAILS + 1)) ;;
	esac
}
check_ok() {
	_tag=$1
	shift
	if "$@"; then say "CHECK-$_tag PASS"; else say "CHECK-$_tag FAIL"; FAILS=$((FAILS + 1)); fi
}
check_not() {
	_tag=$1
	shift
	if "$@"; then say "CHECK-$_tag FAIL"; FAILS=$((FAILS + 1)); else say "CHECK-$_tag PASS"; fi
}
eq() { [ "$1" = "$2" ] && echo 1 || echo 0; }
has() {
	case $1 in
	*"$2"*) echo 1 ;;
	*) echo 0 ;;
	esac
}
lacks() {
	case $1 in
	*"$2"*) echo 0 ;;
	*) echo 1 ;;
	esac
}
norm_line() {
	_rest=$1
	_res=
	while :; do
		case $_rest in
		*"$T"*)
			_res=$_res${_rest%%"$T"*}'@T@'
			_rest=${_rest#*"$T"}
			;;
		*)
			_res=$_res$_rest
			break
			;;
		esac
	done
	printf '%s' "$_res"
}
norm() {
	while IFS= read -r _l || [ -n "$_l" ]; do
		norm_line "$_l"
		printf '\n'
	done
}

mkexe() { printf '#!/bin/sh\n%s\n' "$2" >"$1"; EXES="$EXES $1"; }

mkclt() {
	_ver=$1
	_kind=$2
	_d=$T/src-$_ver/CommandLineTools
	mkdir -p "$_d/usr/bin" "$_d/SDKs/MacOSX.sdk"
	mkexe "$_d/usr/bin/xcrun" "clt-$_ver"
	if [ "$_kind" = plist ]; then
		printf '<plist><dict><key>Version</key><string>%s</string></dict></plist>\n' "$_ver" >"$_d/SDKs/MacOSX.sdk/SDKSettings.plist"
	else
		printf '{"Version":"%s"}\n' "$_ver" >"$_d/SDKs/MacOSX.sdk/SDKSettings.json"
	fi
	tar -czf "$T/clt-$_ver.tar.gz" -C "$T/src-$_ver" CommandLineTools
}

mkclt_info() {
	_ver=$1
	_d=$T/srci-$_ver/CommandLineTools
	mkdir -p "$_d/usr/bin" "$_d/SDKs/MacOSX.sdk"
	mkexe "$_d/usr/bin/xcrun" "clt-$_ver"
	printf '<plist><dict><key>CFBundleShortVersionString</key><string>%s</string></dict></plist>\n' "$_ver" >"$_d/Info.plist"
	tar -czf "$T/clt-$_ver.tar.gz" -C "$T/srci-$_ver" CommandLineTools
}

fixture() {
	mkdir -p "$DEV/usr/bin" "$DEV/SDKs/MacOSX.sdk" "$DEV/SDKs/MacOSX15.0.sdk" \
		"$DEV/SDKs/MacOSX14.0.sdk" \
		"$DEV/Platforms/MacOSX.platform/Developer/usr/bin" \
		"$DEV/Platforms/MacOSX.platform/Developer/SDKs/MacOSX15.1.sdk/usr/bin" \
		"$DEV/Platforms/iPhoneOS.platform/Developer/SDKs/iPhoneOS18.0.sdk" \
		"$DEV/Platforms/watchOS.platform/Developer/SDKs/watchOS10.0.sdk" \
		"$DEV/Toolchains/Weird.xctoolchain/usr/bin" "$DEV/SDKs/MacOSX13.0.sdk" \
		"$T/dev2/usr/bin" "$T/dev2/Platforms/iPhoneOS.platform/Developer/SDKs/iPhoneOS18.0.sdk" \
		"$T/xcode2/Contents/Developer/usr/bin" \
		"$T/prefix2" \
		"$DEV/Toolchains/XcodeDefault.xctoolchain/usr/bin" "$DEV/Toolchains/Swift.xctoolchain/usr/bin" \
		"$CACHE" "$T/home" "$T/other.sdk/usr/bin" "$PREFIX" "$T/pathbin" "$DEV/usr/bin/dirtool" "$T/plaindir"
	printf '{"CanonicalName":"macosx26.0","Version":"26.0","ProductBuildVersion":"26A1"}\n' >"$DEV/SDKs/MacOSX.sdk/SDKSettings.json"
	printf '{"CanonicalName":"macosx15.0","Version":"15.0","ProductBuildVersion":"15A1"}\n' >"$DEV/SDKs/MacOSX15.0.sdk/SDKSettings.json"
	printf '<plist><dict><key>Version</key><string>14.0</string></dict></plist>\n' >"$DEV/SDKs/MacOSX14.0.sdk/SDKSettings.plist"
	printf '{"CanonicalName":"macosx15.1","Version":"15.1","ProductBuildVersion":"15B1"}\n' >"$DEV/Platforms/MacOSX.platform/Developer/SDKs/MacOSX15.1.sdk/SDKSettings.json"
	printf '{"CanonicalName":"iphoneos18.0","Version":"18.0","ProductBuildVersion":"18A2"}\n' >"$DEV/Platforms/iPhoneOS.platform/Developer/SDKs/iPhoneOS18.0.sdk/SDKSettings.json"
	printf '{"CanonicalName":"macosx26.0","Version":"26.0"}\n' >"$T/other.sdk/SDKSettings.json"
	printf '{"CanonicalName":"watchos10.0","Version":"10.0"}\n' >"$DEV/Platforms/watchOS.platform/Developer/SDKs/watchOS10.0.sdk/SDKSettings.json"
	printf '{"CanonicalName":"macosx13.0"}\n' >"$DEV/SDKs/MacOSX13.0.sdk/SDKSettings.json"
	printf '{"CanonicalName":"iphoneos18.0","Version":"18.0"}\n' >"$T/dev2/Platforms/iPhoneOS.platform/Developer/SDKs/iPhoneOS18.0.sdk/SDKSettings.json"

	printf '<plist><dict><key>CFBundleShortVersionString</key><string>26.0</string></dict></plist>\n' >"$DEV/Platforms/MacOSX.platform/Info.plist"
	printf '<plist><dict><key>CFBundleShortVersionString</key><string>18.0</string></dict></plist>\n' >"$DEV/Platforms/iPhoneOS.platform/Info.plist"
	printf '<plist><dict><key>CFBundleIdentifier</key><string>com.example.swift</string></dict></plist>\n' >"$DEV/Toolchains/Swift.xctoolchain/Info.plist"
	printf '<plist><dict><key>CFBundleIdentifier</key><string>com.apple.dt.toolchain.XcodeDefault</string></dict></plist>\n' >"$DEV/Toolchains/XcodeDefault.xctoolchain/Info.plist"
	printf '<plist><dict><key>CFBundleIdentifier</key><string>com.example.weird</string></dict></plist>\n' >"$DEV/Toolchains/Weird.xctoolchain/Info.plist"
	mkexe "$DEV/usr/bin/xcrun" xcrun
	mkexe "$DEV/usr/bin/envtool" 'echo SDK=$SDKROOT MANPATH=$MANPATH'
	mkexe "$DEV/usr/bin/devtool" devtool
	mkexe "$DEV/usr/bin/argtool" 'printf "<%s>" "$@"'
	mkexe "$DEV/usr/bin/exittool" 'exit 3'
	mkexe "$DEV/usr/bin/sigtool" 'kill -TERM $$'
	printf 'plain\n' >"$DEV/usr/bin/nonexec"
	mkexe "$DEV/Toolchains/XcodeDefault.xctoolchain/usr/bin/tctool" tctool
	mkexe "$DEV/Toolchains/XcodeDefault.xctoolchain/usr/bin/duptool" 'echo tc-dup'
	mkexe "$DEV/usr/bin/duptool" 'echo dev-dup'
	mkexe "$DEV/Toolchains/Swift.xctoolchain/usr/bin/swifttool" swifttool
	mkexe "$DEV/Toolchains/Weird.xctoolchain/usr/bin/weirdtool" weirdtool
	mkexe "$T/xcode2/Contents/Developer/usr/bin/xcrun" 'exit 0'
	mkexe "$T/dev2/usr/bin/xcrun" 'exit 0'
	printf 'x\n' >"$T/plainfile"
	mkexe "$DEV/Platforms/MacOSX.platform/Developer/usr/bin/plattool" plattool
	mkexe "$DEV/Platforms/MacOSX.platform/Developer/SDKs/MacOSX15.1.sdk/usr/bin/platsdktool" platsdktool
	mkexe "$T/other.sdk/usr/bin/othertool" othertool
	mkexe "$T/pathbin/pathtool" pathtool
	mkexe "$T/pathbin/bothtool" 'echo path-both'
	mkexe "$DEV/usr/bin/bothtool" 'echo dev-both'
	mkclt 2.5.0 json
	mkclt 3.0.0 plist
	mkclt 9.9.9 json
	mkclt 4.0.0 json
	mkclt 7.0.0 json
	mkclt 8.0.0 json
	mkclt 8.1.0 json
	mkclt 2.9.0 json
	mkclt 2.10.0 json
	mkclt_info 5.0.0
	mkclt 2.7.0 json
	tar -czf "$T/clt-2.7.0.tgz" -C "$T/src-2.7.0" ./CommandLineTools
	mkclt 2.6.0 json
	mkdir -p "$DEV/SDKs/MacOSX.sdk/usr/bin"
	mkexe "$DEV/SDKs/MacOSX.sdk/usr/bin/dupsdktool" 'echo sdk-dup'
	mkexe "$DEV/Platforms/MacOSX.platform/Developer/usr/bin/dupsdktool" 'echo plat-dup'
	mkexe "$DEV/Platforms/MacOSX.platform/Developer/usr/bin/dupplattool" 'echo plat-dup'
	mkexe "$DEV/usr/bin/dupplattool" 'echo dev-dup'
	mkexe "$DEV/Toolchains/XcodeDefault.xctoolchain/usr/bin/duptctool" 'echo tc-dup'
	mkexe "$DEV/SDKs/MacOSX.sdk/usr/bin/duptctool" 'echo sdk-dup'
	printf 'plain\n' >"$T/notexec"
	mkdir -p "$T/nest/Library/Developer/CommandLineTools/usr/bin" "$T/nest/Library/Developer/CommandLineTools/SDKs/MacOSX.sdk"
	mkexe "$T/nest/Library/Developer/CommandLineTools/usr/bin/xcrun" clt-nested
	printf '{"Version":"6.0.0"}\n' >"$T/nest/Library/Developer/CommandLineTools/SDKs/MacOSX.sdk/SDKSettings.json"
	tar -czf "$T/clt-6.0.0.tar.gz" -C "$T/nest" Library
	mkdir -p "$T/badtree/junk"
	printf 'x\n' >"$T/badtree/junk/file"
	tar -czf "$T/badtree.tar.gz" -C "$T" badtree
	printf 'not an archive\n' >"$T/weird.weird"
	chmod +x $EXES
}

run_xcrun() {
	PATH=/usr/bin:/bin TMPDIR="$CACHE" DEVELOPER_DIR="$DEV" HOME="$T/home" "$XCRUN" "$@"
}
run_xcrun_tc() {
	_tc=$1
	shift
	PATH=/usr/bin:/bin TMPDIR="$CACHE" DEVELOPER_DIR="$DEV" HOME="$T/home" TOOLCHAINS="$_tc" "$XCRUN" "$@"
}
run_xcrun_sdkroot() {
	_sdk=$1
	shift
	PATH=/usr/bin:/bin TMPDIR="$CACHE" DEVELOPER_DIR="$DEV" HOME="$T/home" SDKROOT="$_sdk" "$XCRUN" "$@"
}
run_xcrun_path() {
	PATH="$T/pathbin:/usr/bin:/bin" TMPDIR="$CACHE" DEVELOPER_DIR="$DEV" HOME="$T/home" "$XCRUN" "$@"
}
run_xcrun_devdir() {
	_d=$1
	shift
	PATH=/usr/bin:/bin TMPDIR="$CACHE" DEVELOPER_DIR="$_d" HOME="$T/home" "$XCRUN" "$@"
}
run_xcs() {
	PATH=/usr/bin:/bin TMPDIR="$CACHE" XCODE_SELECT_CLT_PREFIX="$PREFIX" XCODE_SELECT_LINK="$LINK" "$XCODE_SELECT" "$@"
}
run_xcs_url() {
	PATH=/usr/bin:/bin TMPDIR="$CACHE" XCODE_SELECT_CLT_PREFIX="$PREFIX" XCODE_SELECT_LINK="$LINK" XCODE_SELECT_CLT_URL="$1" "$XCODE_SELECT" --install
}
run_xcs2() {
	PATH=/usr/bin:/bin TMPDIR="$CACHE" XCODE_SELECT_CLT_PREFIX="$PREFIX2" XCODE_SELECT_LINK="$LINK2" "$XCODE_SELECT" "$@"
}
run_xcs_url2() {
	PATH=/usr/bin:/bin TMPDIR="$CACHE" XCODE_SELECT_CLT_PREFIX="$PREFIX2" XCODE_SELECT_LINK="$LINK2" XCODE_SELECT_CLT_URL="$1" "$XCODE_SELECT" --install
}
run_xcs_link() {
	_l=$1
	shift
	PATH=/usr/bin:/bin TMPDIR="$CACHE" XCODE_SELECT_CLT_PREFIX="$PREFIX" XCODE_SELECT_LINK="$_l" "$XCODE_SELECT" "$@"
}
run_xcs_prefix() {
	_p=$1
	_u=$2
	PATH=/usr/bin:/bin TMPDIR="$CACHE" XCODE_SELECT_CLT_PREFIX="$_p" XCODE_SELECT_LINK="$LINK" XCODE_SELECT_CLT_URL="$_u" "$XCODE_SELECT" --install
}
run_xcs_url_sha() {
	PATH=/usr/bin:/bin TMPDIR="$CACHE" XCODE_SELECT_CLT_PREFIX="$PREFIX" XCODE_SELECT_LINK="$LINK" XCODE_SELECT_CLT_URL="$1" XCODE_SELECT_CLT_SHA256="$2" "$XCODE_SELECT" --install
}

db=$CACHE/xcrun_db
sdk=$DEV/SDKs/MacOSX.sdk
key() { echo "$1|$sdk||$DEV|"; }
cache_reset() { rm -rf "$CACHE"; mkdir -p "$CACHE"; }

xcrun_checks() {
	out=$(run_xcrun --show-sdk-path 2>&1 | norm)
	check_eq xcrun-default-sdk "$out" "@T@/dev/SDKs/MacOSX.sdk"
	out=$(run_xcrun --sdk macosx --show-sdk-path 2>&1 | norm)
	check_eq xcrun-sdk-bare "$out" "@T@/dev/SDKs/MacOSX.sdk"
	out=$(run_xcrun --sdk macosx15.0 --show-sdk-path 2>&1 | norm)
	check_eq xcrun-sdk-exact "$out" "@T@/dev/SDKs/MacOSX15.0.sdk"
	out=$(run_xcrun --sdk macosx15.1 --show-sdk-path 2>&1 | norm)
	check_eq xcrun-platform-sdk-path "$out" "@T@/dev/Platforms/MacOSX.platform/Developer/SDKs/MacOSX15.1.sdk"
	out=$(run_xcrun --sdk macosx15.1 --show-sdk-platform-path 2>&1 | norm)
	check_eq xcrun-platform-sdk-platform "$out" "@T@/dev/Platforms/MacOSX.platform"
	out=$(run_xcrun --sdk macosx15.1 --show-sdk-version 2>&1 | norm)
	check_eq xcrun-platform-sdk-version "$out" "15.1"
	out=$(run_xcrun --sdk macosx15.1 --show-sdk-build-version 2>&1 | norm)
	check_eq xcrun-platform-sdk-build "$out" "15B1"
	out=$(run_xcrun --sdk iphoneos18.0 --show-sdk-platform-path 2>&1 | norm)
	check_eq xcrun-iphone-platform "$out" "@T@/dev/Platforms/iPhoneOS.platform"
	out=$(run_xcrun --sdk iphoneos18.0 --show-sdk-platform-version 2>&1 | norm)
	check_eq xcrun-iphone-platform-version "$out" "18.0"
	out=$(run_xcrun --sdk iphoneos18.0 --show-sdk-path 2>&1 | norm)
	out=$(run_xcrun_sdkroot "$DEV/Platforms/MacOSX.platform/Developer/SDKs/MacOSX15.1.sdk" --show-sdk-platform-path 2>&1 | norm)
	check_eq xcrun-sdkroot-platform "$out" "@T@/dev/Platforms/MacOSX.platform"
	run_xcrun --sdk macosx15 --show-sdk-path >"$T/o" 2>&1
	rc=$?
	out=$(norm <"$T/o")
	check_eq xcrun-sdk-no-prefix-rc "$rc" 1
	check_has xcrun-sdk-no-prefix-msg "$out" 'xcrun: error: SDK "macosx15" cannot be located'
	check_has xcrun-sdk-no-prefix-lookup "$out" "unable to lookup item 'Path' in SDK 'macosx15'"
	out=$(run_xcrun --sdk "$T/other.sdk" --show-sdk-path 2>&1 | norm)
	check_eq xcrun-sdk-path "$out" "@T@/other.sdk"
	out=$(run_xcrun --sdk "$T/other.sdk" --show-sdk-version 2>&1 | norm)
	check_eq xcrun-sdk-path-version "$out" "26.0"
	out=$(run_xcrun_sdkroot macosx15.0 --show-sdk-path 2>&1 | norm)
	check_eq xcrun-sdkroot-name "$out" "@T@/dev/SDKs/MacOSX15.0.sdk"
	out=$(run_xcrun_sdkroot /nonexistent --show-sdk-path 2>&1 | norm)
	check_has xcrun-sdkroot-path "$out" "/nonexistent"
	check_has xcrun-sdkroot-path-warn "$out" "Failed to open property list '/nonexistent/SDKSettings.plist'"
	out=$(run_xcrun --sdk macosx26.0 --show-sdk-version 2>&1 | norm)
	check_eq xcrun-sdk-version "$out" "26.0"
	out=$(run_xcrun --sdk macosx15.0 --show-sdk-build-version 2>&1 | norm)
	check_eq xcrun-sdk-build "$out" "15A1"
	out=$(run_xcrun --sdk macosx14.0 --show-sdk-version 2>&1 | norm)
	check_eq xcrun-sdk-plist-version "$out" "14.0"
	out=$(run_xcrun --sdk macosx --show-sdk-platform-path 2>&1 | norm)
	check_eq xcrun-platform "$out" "@T@/dev/Platforms/MacOSX.platform"
	out=$(run_xcrun_tc com.example.swift -f swifttool 2>&1 | norm)
	check_eq xcrun-toolchain-id "$out" "@T@/dev/Toolchains/Swift.xctoolchain/usr/bin/swifttool"
	out=$(run_xcrun --toolchain Swift -f swifttool 2>&1 | norm)
	check_eq xcrun-toolchain-name "$out" "@T@/dev/Toolchains/Swift.xctoolchain/usr/bin/swifttool"
	out=$(run_xcrun --toolchain com.apple.dt.toolchain.XcodeDefault -f tctool 2>&1 | norm)
	check_eq xcrun-toolchain-default-id "$out" "@T@/dev/Toolchains/XcodeDefault.xctoolchain/usr/bin/tctool"
	out=$(run_xcrun --toolchain bogus -f devtool 2>&1 | norm)
	check_eq xcrun-toolchain-bogus-tool "$out" "@T@/dev/usr/bin/devtool"
	out=$(run_xcrun duptool 2>&1 | norm)
	check_eq xcrun-toolchain-precedence "$out" "tc-dup"
	out=$(run_xcrun --toolchain bogus duptool 2>&1 | norm)
	check_eq xcrun-devdir-fallback "$out" "dev-dup"
	out=$(run_xcrun --sdk "$T/plaindir" --show-sdk-path 2>&1 | norm)
	check_has xcrun-plain-sdk-path "$out" "@T@/plaindir"
	run_xcrun --sdk "$T/plaindir" --show-sdk-version >"$T/o" 2>&1
	rc=$?
	out=$(norm <"$T/o")
	check_eq xcrun-plain-sdk-version-rc "$rc" 1
	check_has xcrun-plain-sdk-version-msg "$out" "unable to lookup item 'SDKVersion'"
	out=$(run_xcrun --toolchain bogus --show-toolchain-path 2>&1 | norm)
	check_eq xcrun-toolchain-bogus-display "$out" "@T@/dev/Toolchains/XcodeDefault.xctoolchain"
	out=$(run_xcrun --toolchain Swift --show-toolchain-path 2>&1 | norm)
	check_eq xcrun-toolchain-show "$out" "@T@/dev/Toolchains/Swift.xctoolchain"
	out=$(run_xcrun --show-toolchain-path 2>&1 | norm)
	check_eq xcrun-toolchain-default-show "$out" "@T@/dev/Toolchains/XcodeDefault.xctoolchain"
	out=$(run_xcrun envtool 2>&1 | norm)
	check_eq xcrun-manpath "$out" "SDK=@T@/dev/SDKs/MacOSX.sdk MANPATH=@T@/dev/SDKs/MacOSX.sdk/usr/share/man:@T@/dev/usr/share/man:@T@/dev/Toolchains/XcodeDefault.xctoolchain/usr/share/man:"
	out=$(run_xcrun -f /bin/sh 2>&1 | norm)
	check_eq xcrun-abs-path "$out" "/bin/sh"
	run_xcrun -f "$T/notexec" >"$T/o" 2>&1
	rc=$?
	out=$(norm <"$T/o")
	check_eq xcrun-nonexec-rc "$rc" 72
	check_has xcrun-nonexec-msg "$out" 'unable to find utility'
	run_xcrun -f dirtool >"$T/o" 2>&1
	rc=$?
	out=$(norm <"$T/o")
	check_eq xcrun-dir-rc "$rc" 72
	check_has xcrun-dir-msg "$out" 'unable to find utility "dirtool"'
	run_xcrun -f nonexec >"$T/o" 2>&1
	rc=$?
	check_eq xcrun-nonexec-file-rc "$rc" 72
	out=$(run_xcrun --sdk macosx15.1 -f platsdktool 2>&1 | norm)
	check_eq xcrun-platform-sdk-tool "$out" "@T@/dev/Platforms/MacOSX.platform/Developer/SDKs/MacOSX15.1.sdk/usr/bin/platsdktool"
	out=$(run_xcrun_path -f pathtool 2>&1 | norm)
	check_eq xcrun-path-fallback "$out" "@T@/pathbin/pathtool"
	out=$(run_xcrun_path -f bothtool 2>&1 | norm)
	check_eq xcrun-devdir-before-path "$out" "@T@/dev/usr/bin/bothtool"
	out=$(run_xcrun_path bothtool 2>&1 | norm)
	check_eq xcrun-devdir-before-path-run "$out" "dev-both"
	out=$(run_xcrun --toolchain bogus envtool 2>&1 | norm)
	check_eq xcrun-manpath-no-toolchain "$out" "SDK=@T@/dev/SDKs/MacOSX.sdk MANPATH=@T@/dev/SDKs/MacOSX.sdk/usr/share/man:@T@/dev/usr/share/man:"
	out=$(run_xcrun --sdk "$T/plaindir" envtool 2>&1 | norm)
	check_has xcrun-sdkroot-plain "$out" "SDK=@T@/plaindir "
	out=$(run_xcrun argtool a b "c d" 2>&1 | norm)
	check_eq xcrun-exec-args "$out" "<a><b><c d>"
	run_xcrun exittool >/dev/null 2>&1
	check_eq xcrun-exec-exit "$?" 3
	run_xcrun sigtool >/dev/null 2>&1
	check_eq xcrun-exec-signal "$?" 143
	run_xcrun -l argtool x >"$T/o" 2>"$T/e"
	rc=$?
	out=$(norm <"$T/o")
	err=$(norm <"$T/e")
	check_eq xcrun-log-rc "$rc" 0
	check_eq xcrun-log-out "$out" "<x>"
	check_has xcrun-log-sdk "$err" "SDKROOT=@T@/dev/SDKs/MacOSX.sdk"
	check_has xcrun-log-tool "$err" "@T@/dev/usr/bin/argtool x"
	out=$(run_xcrun -f -r argtool x 2>&1 | norm)
	check_eq xcrun-run-overrides-find "$out" "<x>"
	cache_reset
	out=$(run_xcrun -f devtool 2>&1 | norm)
	check_eq xcrun-cache-first "$out" "@T@/dev/usr/bin/devtool"
	check_ok xcrun-cache-entry grep -F -q "$(key devtool)	$DEV/usr/bin/devtool" "$db"
	printf '%s\t%s\n' "$(key devtool)" "$T/notexec" >"$db"
	out=$(run_xcrun -f devtool 2>&1 | norm)
	check_eq xcrun-cache-stale "$out" "@T@/dev/usr/bin/devtool"
	printf '%s\t%s\n' "$(key devtool)" "$T/pathbin/pathtool" >"$db"
	out=$(run_xcrun -n -f devtool 2>&1 | norm)
	check_eq xcrun-nocache-read "$out" "@T@/dev/usr/bin/devtool"
	check_ok xcrun-nocache-keep grep -F -q "$(key devtool)	$T/pathbin/pathtool" "$db"
	cache_reset
	run_xcrun -n -f devtool >/dev/null 2>&1
	check_ok xcrun-nocache-no-write test ! -e "$db"
	printf '%s\t%s\n%s\t%s\n' "$(key devtool)" "$DEV/usr/bin/devtool" "$(key plattool)" "$DEV/Platforms/MacOSX.platform/Developer/usr/bin/plattool" >"$db"
	out=$(run_xcrun -k -f devtool 2>&1 | norm)
	check_eq xcrun-killcache-tool "$out" "@T@/dev/usr/bin/devtool"
	check_ok xcrun-killcache-dropped grep -F -q "$(key devtool)" "$db"
	check_not xcrun-killcache-cleared grep -F -q "$(key plattool)" "$db"
	cache_reset
	out=$(run_xcrun -v -f devtool 2>&1 | norm)
	check_has xcrun-verbose-tool "$out" "@T@/dev/usr/bin/devtool"
	check_has xcrun-verbose-key "$out" "xcrun: note: database key is: devtool|@T@/dev/SDKs/MacOSX.sdk||@T@/dev|"
	check_has xcrun-verbose-search "$out" "xcrun: note: searching '@T@/dev/SDKs/MacOSX.sdk/usr/bin' for 'devtool'"
	cache_reset
	out=$(run_xcrun -v --sdk macosx15.0 -f devtool 2>&1 | norm)
	check_has xcrun-cache-key-sdk "$out" "devtool|@T@/dev/SDKs/MacOSX15.0.sdk||@T@/dev|"
	cache_reset
	out=$(run_xcrun_tc Swift -v -f swifttool 2>&1 | norm)
	check_has xcrun-cache-key-toolchain "$out" "swifttool|@T@/dev/SDKs/MacOSX.sdk|Swift|@T@/dev|"
	cache_reset
	run_xcrun -k -f devtool >/dev/null 2>&1
	check_eq xcrun-killcache-nofile "$?" 0
	run_xcrun_devdir "$T/nope-dev" --show-sdk-path >"$T/o" 2>&1
	rc=$?
	out=$(norm <"$T/o")
	check_eq xcrun-devdir-missing-rc "$rc" 1
	check_has xcrun-devdir-missing-msg "$out" "missing DEVELOPER_DIR path: @T@/nope-dev"
	run_xcrun_devdir "$T/plaindir" --show-sdk-path >"$T/o" 2>&1
	rc=$?
	out=$(norm <"$T/o")
	check_eq xcrun-devdir-invalid-rc "$rc" 1
	check_has xcrun-devdir-invalid-msg "$out" "invalid DEVELOPER_DIR path (@T@/plaindir), missing xcrun at: @T@/plaindir/usr/bin/xcrun"
	run_xcrun_devdir "$T/plaindir/" --show-sdk-path >"$T/o" 2>&1
	rc=$?
	out=$(norm <"$T/o")
	check_eq xcrun-devdir-slash-rc "$rc" 1
	check_has xcrun-devdir-slash-msg "$out" "invalid DEVELOPER_DIR path (@T@/plaindir/), missing xcrun at: @T@/plaindir/usr/bin/xcrun"
	check xcrun-devdir-slash-nodouble "$(lacks "$out" "@T@/plaindir//usr")"

	run_xcrun -k >"$T/o" 2>"$T/e"
	rc=$?
	check_eq xcrun-kill-only-rc "$rc" 0
	check_eq xcrun-kill-only-quiet "$(norm <"$T/o")$(norm <"$T/e")" ""
	out=$(run_xcrun -k --show-sdk-path 2>&1 | norm)
	check_eq xcrun-kill-action "$out" "@T@/dev/SDKs/MacOSX.sdk"
	run_xcrun -f xcrun >"$T/o" 2>&1
	rc=$?
	out=$(norm <"$T/o")
	check_eq xcrun-self-rc "$rc" 72
	check_has xcrun-self-msg "$out" 'unable to find utility "xcrun"'
	out=$(run_xcrun --sdk "$T/gone.sdk" -f devtool 2>&1 | norm)
	check_eq xcrun-bad-sdk-path-tool "$out" "@T@/dev/usr/bin/devtool"
	out=$(run_xcrun --sdk bogusname -f devtool 2>&1 | norm)
	check_has xcrun-bad-sdk-name-tool "$out" 'SDK "bogusname" cannot be located'
	check_has xcrun-bad-sdk-name-tool-found "$out" "@T@/dev/usr/bin/devtool"
	out=$(run_xcrun_sdkroot "$T/gone.sdk" --show-sdk-path 2>&1 | norm)
	check_has xcrun-sdkroot-path-plist "$out" "Failed to open property list '@T@/gone.sdk/SDKSettings.plist'"
	check_has xcrun-sdkroot-path-print "$out" "@T@/gone.sdk"
	out=$(run_xcrun_sdkroot bogusname --show-sdk-path 2>&1 | norm)
	check_has xcrun-sdkroot-name-msg "$out" 'SDK "bogusname" cannot be located'
	check_has xcrun-sdkroot-name-lookup "$out" "unable to lookup item 'Path' in SDK 'bogusname'"
	out=$(run_xcrun_sdkroot bogusname -f devtool 2>&1 | norm)
	check_has xcrun-sdkroot-name-tool-msg "$out" 'SDK "bogusname" cannot be located'
	check_has xcrun-sdkroot-name-tool-found "$out" "@T@/dev/usr/bin/devtool"
	out=$(run_xcrun_sdkroot macosx14.0 --sdk macosx15.0 --show-sdk-path 2>&1 | norm)
	check_eq xcrun-sdk-arg-wins "$out" "@T@/dev/SDKs/MacOSX15.0.sdk"
	out=$(run_xcrun --sdk "$DEV/Platforms/MacOSX.platform/Developer/SDKs/MacOSX15.1.sdk/" --show-sdk-path 2>&1 | norm)
	check_eq xcrun-sdk-trailing-slash "$out" "@T@/dev/Platforms/MacOSX.platform/Developer/SDKs/MacOSX15.1.sdk/"
	out=$(run_xcrun --sdk macosx26.0 --show-sdk-platform-version 2>&1 | norm)
	check_eq xcrun-platform-fallback-version "$out" "26.0"
	run_xcrun --sdk watchos10.0 --show-sdk-platform-version >"$T/o" 2>&1
	rc=$?
	out=$(norm <"$T/o")
	check_eq xcrun-platform-noplist-rc "$rc" 1
	check_has xcrun-platform-noplist-msg "$out" "unable to lookup item 'PlatformVersion' from command line tools installation"
	out=$(run_xcrun --toolchain com.example.weird -f weirdtool 2>&1 | norm)
	check_eq xcrun-toolchain-weird-id "$out" "@T@/dev/Toolchains/Weird.xctoolchain/usr/bin/weirdtool"
	out=$(run_xcrun --toolchain com.example.weird --show-toolchain-path 2>&1 | norm)
	check_eq xcrun-toolchain-weird-show "$out" "@T@/dev/Toolchains/Weird.xctoolchain"
	out=$(run_xcrun --toolchain Swift.xctoolchain -f swifttool 2>&1 | norm)
	check_eq xcrun-toolchain-suffix "$out" "@T@/dev/Toolchains/Swift.xctoolchain/usr/bin/swifttool"
	out=$(run_xcrun_tc 'Swift.xctoolchain,bogus' -f swifttool 2>&1 | norm)
	check_eq xcrun-toolchain-comma "$out" "@T@/dev/Toolchains/Swift.xctoolchain/usr/bin/swifttool"
	out=$(run_xcrun --toolchain com.apple.dt.toolchain.XcodeDefault envtool 2>&1 | norm)
	check_has xcrun-manpath-toolchain-id "$out" "XcodeDefault.xctoolchain/usr/share/man:"
	cache_reset
	out=$(run_xcrun_tc Swift -v -f swifttool 2>&1 | norm)
	check_has xcrun-cache-key-env-toolchain "$out" "swifttool|@T@/dev/SDKs/MacOSX.sdk|Swift|@T@/dev|"
	out=$(run_xcrun --sdk macosx13.0 --show-sdk-version 2>&1 | norm)
	check_has xcrun-sdk-version-missing "$out" "unable to read SDK settings"
	out=$(run_xcrun --sdk macosx13.0 --show-sdk-build-version 2>&1 | norm)
	check_has xcrun-sdk-build-missing "$out" "unable to lookup item 'ProductBuildVersion'"
	out=$(run_xcrun_devdir "$DEV/" --show-sdk-path 2>&1 | norm)
	check_eq xcrun-devdir-slash "$out" "@T@/dev/SDKs/MacOSX.sdk"
	out=$(run_xcrun_devdir "$T/dev2" --show-sdk-path 2>&1 | norm)
	check_has xcrun-default-not-iphone "$out" "@T@/dev2/SDKs/MacOSX.sdk"
	check xcrun-default-not-iphone2 "$(lacks "$out" iphoneos)"
	run_xcrun -l argtool "a b" "c'd" >/dev/null 2>"$T/e"
	check_has xcrun-log-quote-space "$(norm <"$T/e")" "'a b'"
	check_has xcrun-log-quote-squote "$(norm <"$T/e")" "'c'\\''d'"
	run_xcrun >"$T/o" 2>"$T/e"
	rc=$?
	check_eq xcrun-noargs-rc "$rc" 64
	check_has xcrun-noargs-usage "$(norm <"$T/e")" "Usage: xcrun [options]"
	check_eq xcrun-noargs-stdout "$(norm <"$T/o")" ""
	run_xcrun -h >"$T/o" 2>"$T/e"
	rc=$?
	check_eq xcrun-help-rc "$rc" 0
	check_has xcrun-help-usage "$(norm <"$T/e")" "Usage: xcrun [options]"
	check_eq xcrun-help-stdout "$(norm <"$T/o")" ""
	out=$(run_xcrun --version 2>&1 | norm)
	check_eq xcrun-version "$out" "xcrun version 1."
	run_xcrun -z >"$T/o" 2>&1
	rc=$?
	check_eq xcrun-badopt-rc "$rc" 64
	check_has xcrun-badopt-msg "$(norm <"$T/o")" "unrecognized option: -z"
	run_xcrun --sdk=macosx --show-sdk-path >"$T/o" 2>&1
	rc=$?
	check_eq xcrun-eqopt-rc "$rc" 64
	check_has xcrun-eqopt-msg "$(norm <"$T/o")" "unrecognized option: --sdk=macosx"
	run_xcrun --sdk >"$T/o" 2>&1
	rc=$?
	check_eq xcrun-missingval-rc "$rc" 64
	check_has xcrun-missingval-msg "$(norm <"$T/o")" "argument to '--sdk' is missing"
	run_xcrun --show-sdk-path extra >"$T/o" 2>&1
	rc=$?
	check_eq xcrun-trailing-rc "$rc" 64
	check_has xcrun-trailing-msg "$(norm <"$T/o")" "unexpected trailing argument 'extra' with --show-sdk option"
	run_xcrun -f >"$T/o" 2>&1
	rc=$?
	check_eq xcrun-f-notool-rc "$rc" 64
	check_has xcrun-f-notool-msg "$(norm <"$T/o")" "no utility name specified"
	out=$(run_xcrun --show-sdk-path --show-sdk-version 2>&1 | norm)
	check_eq xcrun-action-last-version "$out" "26.0"
	out=$(run_xcrun --show-sdk-version --show-sdk-path 2>&1 | norm)
	check_eq xcrun-action-last-path "$out" "@T@/dev/SDKs/MacOSX.sdk"
	out=$(run_xcrun -r -f devtool 2>&1 | norm)
	check_eq xcrun-find-last "$out" "@T@/dev/usr/bin/devtool"
	out=$(run_xcrun -f -r argtool ok 2>&1 | norm)
	check_eq xcrun-run-last "$out" "<ok>"
	out=$(run_xcrun -l -f argtool ok 2>&1 | norm)
	check_eq xcrun-log-find-quiet "$out" "@T@/dev/usr/bin/argtool"
	out=$(run_xcrun argtool --sdk macosx 2>&1 | norm)
	check_eq xcrun-tool-args-passthrough "$out" "<--sdk><macosx>"
	out=$(run_xcrun -f -- devtool 2>&1 | norm)
	check_eq xcrun-dashdash-find "$out" "@T@/dev/usr/bin/devtool"
	run_xcrun -- -f >"$T/o" 2>&1
	rc=$?
	out=$(norm <"$T/o")
	check_eq xcrun-dashdash-tool-rc "$rc" 72
	check_has xcrun-dashdash-tool-msg "$out" 'unable to find utility "-f", not a developer tool or in PATH'
	out=$(run_xcrun -f dupsdktool 2>&1 | norm)
	check_eq xcrun-precedence-sdk "$out" "@T@/dev/SDKs/MacOSX.sdk/usr/bin/dupsdktool"
	out=$(run_xcrun -f dupplattool 2>&1 | norm)
	check_eq xcrun-precedence-platform "$out" "@T@/dev/Platforms/MacOSX.platform/Developer/usr/bin/dupplattool"
	out=$(run_xcrun -f duptctool 2>&1 | norm)
	check_eq xcrun-precedence-toolchain "$out" "@T@/dev/Toolchains/XcodeDefault.xctoolchain/usr/bin/duptctool"
	cache_reset
	printf 'keep\n' >"$CACHE/keep"
	run_xcrun -f devtool >/dev/null 2>&1
	check_ok xcrun-killcache-db-exists test -f "$db"
	run_xcrun -k >/dev/null 2>&1
	check_ok xcrun-killcache-keeps-others test -f "$CACHE/keep"
	check_ok xcrun-killcache-db-gone test ! -e "$db"
}

xcode_select_checks() {
	out=$(run_xcs -v 2>&1 | norm)
	check_eq xcs-version "$out" "xcode-select version 1."
	run_xcs -h >"$T/o" 2>&1
	check_has xcs-help "$(norm <"$T/o")" "Usage: xcode-select [options]"
	run_xcs >"$T/o" 2>&1
	rc=$?
	out=$(norm <"$T/o")
	check_eq xcs-no-option-rc "$rc" 1
	check_has xcs-no-option-msg "$out" "no command option given"
	run_xcs --bogus >"$T/o" 2>&1
	rc=$?
	out=$(norm <"$T/o")
	check_eq xcs-bad-option-rc "$rc" 1
	check_has xcs-bad-option-msg "$out" "invalid argument '--bogus'"
	run_xcs -s >"$T/o" 2>&1
	rc=$?
	out=$(norm <"$T/o")
	check_eq xcs-missing-arg-rc "$rc" 1
	check_has xcs-missing-arg-msg "$out" "missing argument to '-s'"
	run_xcs -p -v >"$T/o" 2>&1
	rc=$?
	out=$(norm <"$T/o")
	check_eq xcs-multi-rc "$rc" 1
	check_has xcs-multi-msg "$out" "cannot execute multiple actions"
	out=$(PATH=/usr/bin:/bin XCODE_SELECT_LINK="$LINK" DEVELOPER_DIR="$DEV/" "$XCODE_SELECT" -p 2>&1 | norm)
	check_eq xcs-print-devdir "$out" "@T@/dev"
	out=$(PATH=/usr/bin:/bin XCODE_SELECT_LINK="$LINK" DEVELOPER_DIR="$T/plaindir/" "$XCODE_SELECT" -p 2>&1 | norm)
	check_eq xcs-print-devdir-raw "$out" "@T@/plaindir/"
	run_xcs -s "$DEV" >"$T/o" 2>&1
	rc=$?
	check_eq xcs-switch-rc "$rc" 0
	check_ok xcs-switch-link test -L "$LINK"
	check_ok xcs-switch-target test "$(readlink "$LINK")" = "$DEV"
	out=$(run_xcs -p 2>&1 | norm)
	check_eq xcs-print-link "$out" "@T@/dev"
	mkdir -p "$T/xcode/Contents/Developer"
	run_xcs -s "$T/xcode" >/dev/null 2>&1
	check_ok xcs-switch-xcode test "$(readlink "$LINK")" = "$T/xcode/Contents/Developer"
	out=$(PATH=/usr/bin:/bin XCODE_SELECT_LINK="$LINK" DEVELOPER_DIR="$T/dev2" "$XCODE_SELECT" -p 2>&1 | norm)
	check_eq xcs-print-devdir-wins "$out" "@T@/dev2"
	run_xcs -s "$T/nope" >"$T/o" 2>&1
	rc=$?
	out=$(norm <"$T/o")
	check_eq xcs-switch-invalid-rc "$rc" 1
	check_has xcs-switch-invalid-msg "$out" "invalid developer directory '@T@/nope'"
	check_ok xcs-switch-invalid-kept test "$(readlink "$LINK")" = "$T/xcode/Contents/Developer"
	run_xcs -s "" >"$T/o" 2>&1
	rc=$?
	out=$(norm <"$T/o")
	check_eq xcs-switch-empty-rc "$rc" 1
	check_has xcs-switch-empty-msg "$out" "invalid developer directory ''"
	run_xcs -s "$T/notexec" >"$T/o" 2>&1
	rc=$?
	out=$(norm <"$T/o")
	check_eq xcs-switch-file-rc "$rc" 1
	check_has xcs-switch-file-msg "$out" "invalid developer directory '@T@/notexec'"
	run_xcs -s "$DEV" >/dev/null 2>&1
	run_xcs -r >"$T/o" 2>&1
	rc=$?
	check_eq xcs-reset-rc "$rc" 0
	check_ok xcs-reset-removed test ! -e "$LINK"
	printf '%s\n' "$T/somewhere" >"$LINK"
	out=$(run_xcs -p 2>&1 | norm)
	check_eq xcs-print-file "$out" "@T@/somewhere"
	rm -f "$LINK"
	ln -s "$T/gone" "$LINK"
	out=$(run_xcs -p 2>&1 | norm)
	check_eq xcs-print-dangling "$out" "@T@/gone"
	rm -f "$LINK"
	run_xcs -r >"$T/o" 2>&1
	check_eq xcs-reset-absent-rc "$?" 0
	PATH=/usr/bin:/bin XCODE_SELECT_CLT_PREFIX="$PREFIX" XCODE_SELECT_LINK="$T/new/dir/link" "$XCODE_SELECT" -s "$DEV" >"$T/o" 2>&1
	check_eq xcs-switch-mkdir-rc "$?" 0
	check_ok xcs-switch-mkdir-link test -L "$T/new/dir/link"

	out=$(run_xcs_url "$T/clt-2.5.0.tar.gz" 2>&1 | norm)
	check_eq xcs-install-json "$out" "xcode-select: installed Command Line Tools 2.5.0 at @T@/prefix/CommandLineTools-2.5.0"
	out=$(run_xcs_url "$T/clt-3.0.0.tar.gz" 2>&1 | norm)
	check_has xcs-install-plist "$out" "installed Command Line Tools 3.0.0"
	out=$(run_xcs_url "$T/clt-3.0.0.tar.gz" 2>&1 | norm)
	check_has xcs-reinstall-note "$out" "already installed"
	n=$(ls "$PREFIX" | grep -c '^CommandLineTools-3.0.0$')
	check_eq xcs-reinstall-single "$n" 1
	out=$(run_xcs --list 2>&1 | norm)
	check_has xcs-list-active "$out" "3.0.0 @T@/prefix/CommandLineTools-3.0.0 (active)"
	out=$(run_xcs --switch-version 2.5.0 2>&1 | norm)
	check_eq xcs-switch-version "$out" "xcode-select: switched to Command Line Tools 2.5.0"
	out=$(run_xcs --list 2>&1 | norm)
	check_has xcs-switch-active "$out" "2.5.0 @T@/prefix/CommandLineTools-2.5.0 (active)"
	out=$(run_xcs_url "$T/clt-3.0.0.tar.gz" 2>&1 | norm)
	check_has xcs-reinstall-activates "$out" "already installed"
	out=$(run_xcs --list 2>&1 | norm)
	check_has xcs-reinstall-active "$out" "3.0.0 @T@/prefix/CommandLineTools-3.0.0 (active)"
	out=$(run_xcs --switch-version latest 2>&1 | norm)
	check_eq xcs-switch-latest "$out" "xcode-select: switched to Command Line Tools 3.0.0"
	run_xcs --switch-version 1.0.0 >"$T/o" 2>&1
	rc=$?
	out=$(norm <"$T/o")
	check_eq xcs-switch-missing-rc "$rc" 1
	check_has xcs-switch-missing-msg "$out" "version '1.0.0' is not installed"
	if command -v shasum >/dev/null 2>&1; then
		sha=$(shasum -a 256 "$T/clt-9.9.9.tar.gz" | awk '{print $1}')
	elif command -v sha256sum >/dev/null 2>&1; then
		sha=$(sha256sum "$T/clt-9.9.9.tar.gz" | awk '{print $1}')
	else
		sha=
	fi
	if [ -n "$sha" ]; then
		run_xcs_url_sha "$T/clt-9.9.9.tar.gz" deadbeef >"$T/o" 2>&1
		rc=$?
		out=$(norm <"$T/o")
		check xcs-sha-mismatch-rc "$(eq "$rc" 1)"
		check xcs-sha-mismatch-msg "$(has "$out" "checksum mismatch")"
		check xcs-sha-mismatch-nodir "$(ok test ! -e "$PREFIX/CommandLineTools-9.9.9")"
		out=$(run_xcs_url_sha "$T/clt-9.9.9.tar.gz" "$sha" 2>&1 | norm)
		check xcs-sha-ok "$(has "$out" "installed Command Line Tools 9.9.9")"
	fi
	out=$(run_xcs_url "$T/src-4.0.0/CommandLineTools" 2>&1 | norm)
	check_eq xcs-install-dir "$out" "xcode-select: installed Command Line Tools 4.0.0 at @T@/prefix/CommandLineTools-4.0.0"
	out=$(run_xcs_url "$T/clt-5.0.0.tar.gz" 2>&1 | norm)
	check_has xcs-install-infoplist "$out" "installed Command Line Tools 5.0.0"
	out=$(run_xcs_url "$T/clt-6.0.0.tar.gz" 2>&1 | norm)
	check_has xcs-install-nested "$out" "installed Command Line Tools 6.0.0"
	out=$(run_xcs_url "file://$T/clt-7.0.0.tar.gz" 2>&1 | norm)
	check_has xcs-install-fileurl "$out" "installed Command Line Tools 7.0.0"
	run_xcs --install >"$T/o" 2>&1
	rc=$?
	out=$(norm <"$T/o")
	check_eq xcs-install-already-rc "$rc" 1
	check_has xcs-install-already-note "$out" "Command line tools are already installed"
	rm -rf "$PREFIX/CommandLineTools"
	run_xcs --install >"$T/o" 2>&1
	rc=$?
	out=$(norm <"$T/o")
	check_eq xcs-install-none-rc "$rc" 1
	check_has xcs-install-none-msg "$out" "no Command Line Tools archive configured"
	run_xcs_url "$T/weird.weird" >"$T/o" 2>&1
	rc=$?
	out=$(norm <"$T/o")
	check_eq xcs-install-weird-rc "$rc" 1
	check_has xcs-install-weird-msg "$out" "unsupported archive format"
	run_xcs_url "$T/badtree.tar.gz" >"$T/o" 2>&1
	rc=$?
	out=$(norm <"$T/o")
	check_eq xcs-install-badtree-rc "$rc" 1
	check_has xcs-install-badtree-msg "$out" "no CommandLineTools tree"
	left=$(ls -a "$PREFIX" 2>/dev/null | grep -c '^\.CommandLineTools')
	check_eq xcs-no-staging-leftovers "$left" 0

	rm -rf "$PREFIX2"
	out=$(run_xcs2 --list 2>&1 | norm)
	check_has xcs-list-empty "$out" "no Command Line Tools versions installed"
	run_xcs2 --switch-version latest >"$T/o" 2>&1
	rc=$?
	out=$(norm <"$T/o")
	check_eq xcs-switchlatest-empty-rc "$rc" 1
	check_has xcs-switchlatest-empty-msg "$out" "no Command Line Tools versions installed"
	mkdir -p "$PREFIX2"
	run_xcs_url2 "$T/src-2.9.0/CommandLineTools" >/dev/null 2>&1
	run_xcs_url2 "$T/src-2.10.0/CommandLineTools" >/dev/null 2>&1
	first=$(run_xcs2 --list 2>&1 | head -1 | norm)
	check_has xcs-list-numeric-first "$first" "2.9.0"
	out=$(run_xcs2 --switch-version latest 2>&1 | norm)
	check_eq xcs-switchlatest-numeric "$out" "xcode-select: switched to Command Line Tools 2.10.0"
	mkdir -p "$PREFIX/.CommandLineTools-8.0.0.new/junk"
	out=$(run_xcs_url "$T/src-8.0.0/CommandLineTools" 2>&1 | norm)
	check_has xcs-install-stale-stage "$out" "installed Command Line Tools 8.0.0"
	check_ok xcs-install-stale-stage-gone test ! -e "$PREFIX/.CommandLineTools-8.0.0.new"
	rm -f "$PREFIX/CommandLineTools"
	mkdir -p "$PREFIX/CommandLineTools"
	run_xcs_url "$T/src-8.1.0/CommandLineTools" >"$T/o" 2>&1
	rc=$?
	out=$(norm <"$T/o")
	check_eq xcs-install-activate-fail-rc "$rc" 1
	check_has xcs-install-activate-fail-msg "$out" "not a versioned install"
	check_ok xcs-install-activate-fail-clean test ! -e "$PREFIX/CommandLineTools-8.1.0"
	run_xcs --switch-version 8.0.0 >"$T/o" 2>&1
	rc=$?
	out=$(norm <"$T/o")
	check_eq xcs-switch-dir-rc "$rc" 1
	check_has xcs-switch-dir-msg "$out" "not a versioned install"
	rmdir "$PREFIX/CommandLineTools"
	run_xcs -s "$DEV/" >/dev/null 2>&1
	check_ok xcs-switch-trailing-slash test "$(readlink "$LINK")" = "$DEV"
	run_xcs -s "$T/xcode2/Contents/Developer" >/dev/null 2>&1
	check_ok xcs-switch-contents-dev test "$(readlink "$LINK")" = "$T/xcode2/Contents/Developer"
	rm -f "$LINK"
	printf '%s\n' "$T/somewhere" >"$LINK"
	run_xcs -r >/dev/null 2>&1
	check_eq xcs-reset-file-rc "$?" 0
	check_ok xcs-reset-file-removed test ! -e "$LINK"
	mkdir -p "$T/rmdir"
	run_xcs_link "$T/rmdir" -r >"$T/o" 2>&1
	rc=$?
	out=$(norm <"$T/o")
	check_eq xcs-reset-dir-rc "$rc" 1
	check_has xcs-reset-dir-msg "$out" "is a directory"
	check_ok xcs-reset-dir-kept test -d "$T/rmdir"
	run_xcs_link "$T/plainfile/link" -s "$DEV" >"$T/o" 2>&1
	rc=$?
	out=$(norm <"$T/o")
	check_eq xcs-switch-linkfail-rc "$rc" 1
	check_has xcs-switch-linkfail-msg "$out" "cannot create @T@/plainfile/link:"
	printf 'x\n' >"$T/prefixfile"
	run_xcs_prefix "$T/prefixfile" "$T/src-8.0.0/CommandLineTools" >"$T/o" 2>&1
	rc=$?
	out=$(norm <"$T/o")
	check_eq xcs-install-prefixfail-rc "$rc" 1
	check_has xcs-install-prefixfail-msg "$out" "cannot stage"
	out=$(PATH=/usr/bin:/bin XCODE_SELECT_LINK="$LINK" DEVELOPER_DIR="$T/nodir" "$XCODE_SELECT" -p 2>&1 | norm)
	check_eq xcs-print-devdir-missing "$out" "@T@/nodir"
	out=$(run_xcs_url "$T/clt-2.7.0.tgz" 2>&1 | norm)
	check_eq xcs-install-tgz "$out" "xcode-select: installed Command Line Tools 2.7.0 at @T@/prefix/CommandLineTools-2.7.0"
	printf 'x\n' >"$PREFIX/CommandLineTools-2.6.0"
	run_xcs_url "$T/clt-2.6.0.tar.gz" >"$T/o" 2>&1
	rc=$?
	out=$(norm <"$T/o")
	check_eq xcs-install-destfile-rc "$rc" 1
	check_has xcs-install-destfile-msg "$out" "cannot install into"
	check_ok xcs-install-destfile-kept test -f "$PREFIX/CommandLineTools-2.6.0"
	check_ok xcs-install-destfile-nostage test ! -e "$PREFIX/.CommandLineTools-2.6.0.new"
	if [ -n "$sha" ]; then
		up=$(echo "$sha" | tr 'a-f' 'A-F')
		out=$(run_xcs_url_sha "$T/clt-9.9.9.tar.gz" "$up" 2>&1 | norm)
		check_has xcs-sha-uppercase "$out" "already installed"
	fi
	run_xcs --switch-version 2.5 >"$T/o" 2>&1
	rc=$?
	out=$(norm <"$T/o")
	check_eq xcs-switch-exact-rc "$rc" 1
	check_has xcs-switch-exact-msg "$out" "version '2.5' is not installed"
	run_xcs --switch-version "../CommandLineTools-2.5.0" >"$T/o" 2>&1
	rc=$?
	out=$(norm <"$T/o")
	check_eq xcs-switch-dotdot-rc "$rc" 1
	check_has xcs-switch-dotdot-msg "$out" "not installed"
	rm -f "$PREFIX/CommandLineTools"
	printf 'x\n' >"$PREFIX/CommandLineTools"
	out=$(run_xcs --switch-version 2.5.0 2>&1 | norm)
	check_eq xcs-switch-file "$out" "xcode-select: switched to Command Line Tools 2.5.0"
	check_ok xcs-switch-file-link test -L "$PREFIX/CommandLineTools"
	rm -rf "$PREFIX2/CommandLineTools"
	mkdir -p "$PREFIX2/CommandLineTools"
	out=$(run_xcs2 --list 2>&1 | norm)
	check xcs-list-plaindir "$(lacks "$out" "(active)")"
	mkdir -p "$PREFIX/CommandLineTools-../evil"
	run_xcs --switch-version "../evil" >"$T/o" 2>&1
	rc=$?
	out=$(norm <"$T/o")
	check_eq xcs-switch-traversal-rc "$rc" 1
	check_has xcs-switch-traversal-msg "$out" "not installed"
	rm -rf "$PREFIX/CommandLineTools-.."
}

fixture_d21() {
	mkdir -p "$DEV/SDKs/MacOSX15.0.sdk/usr/bin" "$DEV/Platforms/MacOSX.platform/Developer/SDKs/MacOSX15.1.sdk/usr/bin" \
		"$DEV/Platforms/MacOSX.platform/Developer/SDKs/MacOSX15.0.sdk" "$T/relbin" \
		"$T/movedir1" "$T/movedir2" "$T/linkparent-real" "$T/prefix3real" "$T/devsym-target/usr/bin" "$T/subdir"
	printf '{"CanonicalName":"macosx15.0","Version":"15.0"}\n' >"$DEV/Platforms/MacOSX.platform/Developer/SDKs/MacOSX15.0.sdk/SDKSettings.json"
	mkexe "$DEV/SDKs/MacOSX15.0.sdk/usr/bin/sdk15tool" 'echo sdk15'
	printf 'x\n' >"$DEV/SDKs/MacOSX.sdk/usr/bin/fallbacktool"
	mkexe "$DEV/usr/bin/fallbacktool" 'echo dev-fallback'
	mkexe "$DEV/Platforms/MacOSX.platform/Developer/SDKs/MacOSX15.1.sdk/usr/bin/platboth" 'echo sdk-platboth'
	mkexe "$DEV/Platforms/MacOSX.platform/Developer/usr/bin/platboth" 'echo dev-platboth'
	mkexe "$DEV/usr/bin/symtool" 'echo sym'
	ln -sfn argtool "$DEV/usr/bin/symlinktool"
	ln -sfn "$T/gone-target" "$DEV/usr/bin/brokenlink"
	ln -sfn "$T/plaindir" "$DEV/usr/bin/dirlink"
	mkexe "$T/relbin/reltool" 'echo rel'
	mkexe "$T/cwdtool" 'echo cwd'
	mkexe "$T/movedir1/movetool" 'echo moved1'
	mkexe "$T/movedir2/movetool" 'echo moved2'
	mkexe "$T/devsym-target/usr/bin/xcrun" 'exit 0'
	ln -sfn "$T/linkparent-real" "$T/linkparent"
	ln -sfn "$T/prefix3real" "$T/prefix3"
	ln -sfn "$T/devsym-target" "$T/devsym"
	mkclt 11.0.0 json
	mkclt 12.0.0 json
	mkclt 13.0.0 json
	mkclt 14.0.0 json
	cp "$T/clt-11.0.0.tar.gz" "$T/clt-11.0.0.tar.gz?q=1"
	printf 'not an archive\n' >"$T/bad.tar.gz"
	chmod +x $EXES
}

fixture_d21_extra() {
	mkdir -p "$T/xcode3/Contents/Developer" "$T/contents-only/Contents" "$T/noexec/usr/bin" \
		"$T/xcdir/usr/bin/xcrun" "$T/xdangling/usr/bin"
	printf 'x\n' >"$T/noexec/usr/bin/xcrun"
	printf 'x\n' >"$T/xdfile"
	ln -sfn "$T/gone-target" "$T/dangling"
	ln -sfn "$T/gone-target" "$T/xdangling/usr/bin/xcrun"
}

run_xcrun_full() {
	_cwd=$1
	_path=$2
	_tmp=$3
	shift 3
	( cd "$_cwd" && PATH="$_path" TMPDIR="$_tmp" DEVELOPER_DIR="$DEV" HOME="$T/home" "$@" )
}

run_xcrun_envv() {
	_k=$1
	_v=$2
	shift 2
	PATH=/usr/bin:/bin TMPDIR="$CACHE" DEVELOPER_DIR="$DEV" HOME="$T/home" env "$_k=$_v" "$XCRUN" "$@"
}

run_xcrun_tmp() {
	_t=$1
	shift
	PATH=/usr/bin:/bin TMPDIR="$_t" DEVELOPER_DIR="$DEV" HOME="$T/home" "$XCRUN" "$@"
}

run_xcs3() {
	PATH=/usr/bin:/bin TMPDIR="$CACHE" XCODE_SELECT_CLT_PREFIX="$PREFIX3" XCODE_SELECT_LINK="$LINK3" "$XCODE_SELECT" "$@"
}

run_xcs3_url() {
	PATH=/usr/bin:/bin TMPDIR="$CACHE" XCODE_SELECT_CLT_PREFIX="$PREFIX3" XCODE_SELECT_LINK="$LINK3" XCODE_SELECT_CLT_URL="$1" "$XCODE_SELECT" --install
}

leftovers() {
	ls -a "$1" 2>/dev/null | grep -c '^xcode-select'
}

xcrun_d21_checks() {
	cache_reset
	out=$(run_xcrun_sdkroot "" --show-sdk-path 2>&1 | norm)
	check_eq d21-sdkroot-empty "$out" "@T@/dev/SDKs/MacOSX.sdk"
	out=$(run_xcrun_full "$T" /usr/bin:/bin "$CACHE" env SDKROOT=MacOSX15.0.sdk "$XCRUN" --show-sdk-path 2>&1 | norm)
	check_has d21-sdkroot-rel-name-msg "$out" 'SDK "MacOSX15.0.sdk" cannot be located'
	check_has d21-sdkroot-rel-name-plist "$out" "Failed to open property list '@T@/MacOSX15.0.sdk/SDKSettings.plist'"
	check_has d21-sdkroot-rel-name-lookup "$out" "unable to lookup item 'Path' in SDK 'MacOSX15.0.sdk'"
	out=$(run_xcrun_full "$T" /usr/bin:/bin "$CACHE" env SDKROOT=MacOSX15.0.sdk "$XCRUN" -f devtool 2>&1 | norm)
	check_has d21-sdkroot-rel-name-tool-msg "$out" 'SDK "MacOSX15.0.sdk" cannot be located'
	check_has d21-sdkroot-rel-name-tool "$out" "@T@/dev/usr/bin/devtool"
	out=$(run_xcrun_full "$T" /usr/bin:/bin "$CACHE" env SDKROOT=. "$XCRUN" --show-sdk-path 2>&1 | norm)
	check_has d21-sdkroot-dot-msg "$out" 'SDK "." cannot be located'
	check_has d21-sdkroot-dot-plist "$out" "Failed to open property list '@T@/SDKSettings.plist'"
	out=$(run_xcrun_full "$T" /usr/bin:/bin "$CACHE" env SDKROOT=SDKs/MacOSX.sdk "$XCRUN" -f devtool 2>&1 | norm)
	check_has d21-sdkroot-rel-slash-msg "$out" 'SDK "SDKs/MacOSX.sdk" cannot be located'
	check_has d21-sdkroot-rel-slash-tool "$out" "@T@/dev/usr/bin/devtool"
	out=$(run_xcrun_sdkroot "$DEV/SDKs/MacOSX.sdk/" --show-sdk-path 2>&1 | norm)
	check_eq d21-sdkroot-trailing-slash "$out" "@T@/dev/SDKs/MacOSX.sdk/"
	out=$(run_xcrun_sdkroot "$DEV/SDKs/MacOSX15.0.sdk" --sdk bogusname -f sdk15tool 2>&1)
	rc=$?
	out=$(printf '%s\n' "$out" | norm)
	check_eq d21-sdkroot-not-fallback-rc "$rc" 72
	check_has d21-sdkroot-not-fallback-msg "$out" 'SDK "bogusname" cannot be located'
	check_not d21-sdkroot-not-fallback-tool grep -F -q "sdk15tool" "$T/o" 2>/dev/null
	check d21-sdkroot-not-fallback-lacks "$(lacks "$out" "@T@/dev/SDKs/MacOSX15.0.sdk/usr/bin/sdk15tool")"
	out=$(run_xcrun --sdk "" --show-sdk-path 2>&1 | norm)
	check_eq d21-sdk-flag-empty "$out" "@T@/dev/SDKs/MacOSX.sdk"
	out=$(run_xcrun_full "$T" /usr/bin:/bin "$CACHE" "$XCRUN" --sdk SDKs/MacOSX.sdk --show-sdk-path 2>&1 | norm)
	check_has d21-sdk-flag-relative-msg "$out" 'SDK "SDKs/MacOSX.sdk" cannot be located'
	check_has d21-sdk-flag-relative-lookup "$out" "unable to lookup item 'Path' in SDK 'SDKs/MacOSX.sdk'"
	out=$(run_xcrun_full "$T" /usr/bin:/bin "$CACHE" "$XCRUN" --sdk . --show-sdk-path 2>&1 | norm)
	check_has d21-sdk-flag-dot-msg "$out" 'SDK "." cannot be located'
	out=$(run_xcrun --sdk macosx15.0/ --show-sdk-path 2>&1 | norm)
	check_has d21-sdk-flag-trailing-name-msg "$out" 'SDK "macosx15.0/" cannot be located'
	out=$(run_xcrun --sdk "$T/plainfile" --show-sdk-path 2>&1 | norm)
	check_has d21-sdk-flag-abs-file-plist "$out" "Failed to open property list '@T@/plainfile/SDKSettings.plist'"
	check_has d21-sdk-flag-abs-file-print "$out" "@T@/plainfile"
	out=$(run_xcrun --sdk "$T/other.sdk/" --show-sdk-version 2>&1 | norm)
	check_eq d21-sdk-flag-abs-trailing "$out" "26.0"
	out=$(run_xcrun --sdk macosx15.0 --show-sdk-path 2>&1 | norm)
	check_eq d21-sdk-dup-canonical "$out" "@T@/dev/SDKs/MacOSX15.0.sdk"
	out=$(run_xcrun --sdk MacOSX --show-sdk-path 2>&1 | norm)
	check_has d21-sdk-name-case-msg "$out" 'SDK "MacOSX" cannot be located'
	out=$(run_xcrun --sdk "$DEV/Platforms/MacOSX.platform/Developer/SDKs/MacOSX15.1.sdk/" --show-sdk-platform-path 2>&1 | norm)
	check_eq d21-sdk-platform-trailing "$out" "@T@/dev/Platforms/MacOSX.platform"

	out=$(run_xcrun -f symlinktool 2>&1 | norm)
	check_eq d21-tool-symlink "$out" "@T@/dev/usr/bin/symlinktool"
	run_xcrun -f brokenlink >"$T/o" 2>&1
	rc=$?
	check_eq d21-tool-brokenlink-rc "$rc" 72
	run_xcrun -f dirlink >"$T/o" 2>&1
	check_eq d21-tool-dirlink-rc "$?" 72
	out=$(run_xcrun -f fallbacktool 2>&1 | norm)
	check_eq d21-tool-sdk-nonexec-fallback "$out" "@T@/dev/usr/bin/fallbacktool"
	out=$(run_xcrun --sdk macosx15.1 -f platboth 2>&1 | norm)
	check_eq d21-tool-sdk-before-platform "$out" "@T@/dev/Platforms/MacOSX.platform/Developer/SDKs/MacOSX15.1.sdk/usr/bin/platboth"
	out=$(run_xcrun_full "$T" "relbin:/usr/bin:/bin" "$CACHE" "$XCRUN" -f reltool 2>&1 | norm)
	check_has d21-tool-path-relative-msg "$out" 'unable to find utility "reltool"'
	out=$(run_xcrun_full "$T" ":/usr/bin:/bin" "$CACHE" "$XCRUN" -f cwdtool 2>&1 | norm)
	check_has d21-tool-path-empty-msg "$out" 'unable to find utility "cwdtool"'
	out=$(run_xcrun_full "$T" "$T/relbin:/usr/bin:/bin" "$CACHE" "$XCRUN" -f reltool 2>&1 | norm)
	check_eq d21-tool-path-abs "$out" "@T@/relbin/reltool"
	cache_reset
	out=$(run_xcrun_full "$T" "$T/movedir1:/usr/bin:/bin" "$CACHE" "$XCRUN" -f movetool 2>&1 | norm)
	check_eq d21-tool-cache-first-path "$out" "@T@/movedir1/movetool"
	out=$(run_xcrun_full "$T" "$T/movedir2:/usr/bin:/bin" "$CACHE" "$XCRUN" -f movetool 2>&1 | norm)
	check_eq d21-tool-cache-ignores-path "$out" "@T@/movedir1/movetool"

	cache_reset
	run_xcrun -f devtool >/dev/null 2>&1
	got=$(norm <"$db")
	want=$(printf '%s\t%s\n' "$(key devtool)" "$DEV/usr/bin/devtool" | norm)
	check_eq d21-cache-file-exact "$got" "$want"
	run_xcrun -f argtool >/dev/null 2>&1
	got=$(norm <"$db")
	want=$(printf '%s\t%s\n%s\t%s\n' "$(key devtool)" "$DEV/usr/bin/devtool" "$(key argtool)" "$DEV/usr/bin/argtool" | norm)
	check_eq d21-cache-file-two "$got" "$want"
	printf '%s\t%s\n%s\t%s\n' "$(key devtool)" "$DEV/usr/bin/devtool" "$(key plattool)" "$DEV/Platforms/MacOSX.platform/Developer/usr/bin/plattool" >"$db"
	run_xcrun -f devtool >/dev/null 2>&1
	got=$(norm <"$db")
	want=$(printf '%s\t%s\n%s\t%s\n' "$(key devtool)" "$DEV/usr/bin/devtool" "$(key plattool)" "$DEV/Platforms/MacOSX.platform/Developer/usr/bin/plattool" | norm)
	check_eq d21-cache-file-replace-order "$got" "$want"
	printf 'junk-no-tab\n%s\t%s\n' "$(key devtool)" "$DEV/usr/bin/devtool" >"$db"
	run_xcrun -f devtool >/dev/null 2>&1
	got=$(norm <"$db")
	want=$(printf 'junk-no-tab\n%s\t%s\n' "$(key devtool)" "$DEV/usr/bin/devtool" | norm)
	check_eq d21-cache-malformed-kept "$got" "$want"
	printf '%s\t%s\n%s\t%s\n%s\t%s\n' "$(key devtool)" "$DEV/usr/bin/devtool" "$(key devtool)" "$T/pathbin/pathtool" "$(key plattool)" "$DEV/Platforms/MacOSX.platform/Developer/usr/bin/plattool" >"$db"
	run_xcrun -f devtool >/dev/null 2>&1
	got=$(norm <"$db")
	want=$(printf '%s\t%s\n%s\t%s\n%s\t%s\n' "$(key devtool)" "$DEV/usr/bin/devtool" "$(key devtool)" "$T/pathbin/pathtool" "$(key plattool)" "$DEV/Platforms/MacOSX.platform/Developer/usr/bin/plattool" | norm)
	check_eq d21-cache-dup-key "$got" "$want"
	printf '%s\t%s\n' "$(key devtool)" "$T/plaindir" >"$db"
	out=$(run_xcrun -f devtool 2>&1 | norm)
	check_eq d21-cache-entry-dir-tool "$out" "@T@/dev/usr/bin/devtool"
	check_ok d21-cache-entry-dir-replaced grep -F -q "$(key devtool)	$DEV/usr/bin/devtool" "$db"
	check_not d21-cache-entry-dir-gone grep -F -q "plaindir" "$db"
	printf '%s\t%s\n' "$(key devtool)" "$T/notexec" >"$db"
	run_xcrun -f devtool >/dev/null 2>&1
	check_ok d21-cache-stale-replaced grep -F -q "$(key devtool)	$DEV/usr/bin/devtool" "$db"
	check_not d21-cache-stale-gone grep -F -q "notexec" "$db"
	cache_reset
	run_xcrun_envv xcrun_nocache 1 -f devtool >/dev/null 2>&1
	check_ok d21-cache-nocache-env test ! -e "$db"
	out=$(run_xcrun_envv xcrun_verbose 1 -f devtool 2>&1 | norm)
	check_has d21-cache-verbose-env "$out" "xcrun: note: database key is:"
	run_xcrun_envv xcrun_log 1 argtool x >"$T/o" 2>"$T/e"
	check_eq d21-cache-log-env-out "$(norm <"$T/o")" "<x>"
	check_has d21-cache-log-env-err "$(norm <"$T/e")" "SDKROOT="
	cache_reset
	run_xcrun -f /bin/sh >/dev/null 2>&1
	check_ok d21-cache-abs-tool-no-write test ! -e "$db"
	run_xcrun -f xcrun >/dev/null 2>&1
	check_ok d21-cache-self-no-write test ! -e "$db"
	rm -rf "$T/gone"
	out=$(run_xcrun_tmp "$T/gone" -f devtool 2>&1 | norm)
	check_eq d21-cache-missing-tmpdir "$out" "@T@/dev/usr/bin/devtool"
	run_xcrun_tmp "$T/gone" -k >/dev/null 2>&1
	check_eq d21-cache-missing-tmpdir-kill "$?" 0
	cache_reset
	out=$(run_xcrun_tmp "$CACHE/" -v -f devtool 2>&1 | norm)
	check_has d21-cache-tmpdir-slash "$out" "xcrun_db = '@T@/cache/xcrun_db'"
	out=$(run_xcrun_tmp "" -n -v -f devtool 2>&1 | norm)
	check_has d21-cache-empty-tmpdir "$out" "xcrun_db = '/tmp/xcrun_db'"
	cache_reset
	out=$(run_xcrun_sdkroot "$DEV/SDKs/MacOSX.sdk/" -v -f devtool 2>&1 | norm)
	check_has d21-cache-key-sdkroot-trailing "$out" "database key is: devtool|@T@/dev/SDKs/MacOSX.sdk/||@T@/dev|"
	cache_reset
	out=$(run_xcrun --toolchain Swift.xctoolchain -v -f swifttool 2>&1 | norm)
	check_has d21-cache-key-toolchain-suffix "$out" "database key is: swifttool|@T@/dev/SDKs/MacOSX.sdk|Swift.xctoolchain|@T@/dev|"
	cache_reset
	out=$(run_xcrun_tc "Swift,bogus" -v -f swifttool 2>&1 | norm)
	check_has d21-cache-key-toolchain-comma "$out" "database key is: swifttool|@T@/dev/SDKs/MacOSX.sdk|Swift,bogus|@T@/dev|"
	cache_reset
	out=$(run_xcrun_devdir "$DEV/" -v -f devtool 2>&1 | norm)
	check_has d21-cache-key-devdir-slash "$out" "database key is: devtool|@T@/dev/SDKs/MacOSX.sdk||@T@/dev/|"
	cache_reset
	run_xcrun -f devtool >/dev/null 2>&1
	run_xcrun --sdk macosx15.0 -k -f devtool >/dev/null 2>&1
	got=$(norm <"$db")
	want=$(printf '%s\t%s\n' "devtool|$DEV/SDKs/MacOSX15.0.sdk||$DEV|" "$DEV/usr/bin/devtool" | norm)
	check_eq d21-cache-kill-sdk "$got" "$want"
	cache_reset
	run_xcrun -f devtool >/dev/null 2>&1
	run_xcrun -k -f nosuchtool >/dev/null 2>&1
	check_ok d21-cache-kill-miss-removes test ! -e "$db"
}

xcs_d21_checks() {
	rm -rf "$PREFIX2"
	mkdir -p "$PREFIX2"
	for v in 2.10.0 2.9.0 10.0 9.0 1.0 beta 1.0.1; do
		mkdir -p "$PREFIX2/CommandLineTools-$v/usr/bin"
	done
	out=$(run_xcs2 --list 2>&1 | norm)
	want=$(printf '%s\n' \
		"beta @T@/prefix2/CommandLineTools-beta" \
		"1.0 @T@/prefix2/CommandLineTools-1.0" \
		"1.0.1 @T@/prefix2/CommandLineTools-1.0.1" \
		"2.9.0 @T@/prefix2/CommandLineTools-2.9.0" \
		"2.10.0 @T@/prefix2/CommandLineTools-2.10.0" \
		"9.0 @T@/prefix2/CommandLineTools-9.0" \
		"10.0 @T@/prefix2/CommandLineTools-10.0" | norm)
	check_eq d21-xcs-list-order "$out" "$want"
	ln -sfn "$PREFIX2/CommandLineTools-2.9.0" "$PREFIX2/CommandLineTools"
	out=$(run_xcs2 --list 2>&1 | norm)
	check_has d21-xcs-list-active "$out" "2.9.0 @T@/prefix2/CommandLineTools-2.9.0 (active)"
	ln -sfn "$PREFIX/CommandLineTools-2.5.0" "$PREFIX2/CommandLineTools"
	out=$(run_xcs2 --list 2>&1 | norm)
	check d21-xcs-list-active-outside "$(lacks "$out" "(active)")"
	ln -sfn "$PREFIX2/gone" "$PREFIX2/CommandLineTools"
	out=$(run_xcs2 --list 2>&1 | norm)
	check d21-xcs-list-active-dangling "$(lacks "$out" "(active)")"
	out=$(run_xcs2 --switch-version latest 2>&1 | norm)
	check_eq d21-xcs-switch-latest-mixed "$out" "xcode-select: switched to Command Line Tools 10.0"
	printf 'x\n' >"$PREFIX2/CommandLineTools-3.3.3"
	run_xcs2 --switch-version 3.3.3 >"$T/o" 2>&1
	rc=$?
	out=$(norm <"$T/o")
	check_eq d21-xcs-switch-file-rc "$rc" 1
	check_has d21-xcs-switch-file-msg "$out" "version '3.3.3' is not installed"
	ln -sfn "$PREFIX2/CommandLineTools-9.0" "$PREFIX2/CommandLineTools"
	out=$(run_xcs2 --switch-version 10.0 2>&1 | norm)
	check_eq d21-xcs-switch-symlink "$out" "xcode-select: switched to Command Line Tools 10.0"
	check_ok d21-xcs-switch-symlink-target test "$(readlink "$PREFIX2/CommandLineTools")" = "$PREFIX2/CommandLineTools-10.0"
	ln -sfn "$PREFIX2/gone" "$PREFIX2/CommandLineTools"
	out=$(run_xcs2 --switch-version 9.0 2>&1 | norm)
	check_eq d21-xcs-switch-dangling "$out" "xcode-select: switched to Command Line Tools 9.0"
	check_ok d21-xcs-switch-dangling-target test "$(readlink "$PREFIX2/CommandLineTools")" = "$PREFIX2/CommandLineTools-9.0"

	run_xcs_url "$T/nonexistent.tar.gz" >"$T/o" 2>&1
	rc=$?
	out=$(norm <"$T/o")
	check_eq d21-xcs-install-missing-rc "$rc" 1
	check_has d21-xcs-install-missing-msg "$out" "cannot read archive"
	check_eq d21-xcs-install-missing-tmp "$(leftovers "$CACHE")" 0
	run_xcs_url "$T/bad.tar.gz" >"$T/o" 2>&1
	rc=$?
	out=$(norm <"$T/o")
	check_eq d21-xcs-install-bad-rc "$rc" 1
	check_has d21-xcs-install-bad-msg "$out" "tar failed"
	check_eq d21-xcs-install-bad-tmp "$(leftovers "$CACHE")" 0
	out=$(run_xcs_url "$T/clt-11.0.0.tar.gz?q=1" 2>&1 | norm)
	check_eq d21-xcs-install-query "$out" "xcode-select: installed Command Line Tools 11.0.0 at @T@/prefix/CommandLineTools-11.0.0"
	if command -v shasum >/dev/null 2>&1; then
		sha=$(shasum -a 256 "$T/clt-12.0.0.tar.gz" | awk '{print $1}')
	elif command -v sha256sum >/dev/null 2>&1; then
		sha=$(sha256sum "$T/clt-12.0.0.tar.gz" | awk '{print $1}')
	fi
	if [ -n "${sha:-}" ]; then
		out=$(run_xcs_url_sha "$T/clt-12.0.0.tar.gz" " $sha " 2>&1 | norm)
		check_has d21-xcs-install-sha-space "$out" "installed Command Line Tools 12.0.0"
	fi
	out=$(run_xcs_url_sha "$T/src-13.0.0/CommandLineTools" deadbeef 2>&1 | norm)
	check_has d21-xcs-install-sha-dir "$out" "installed Command Line Tools 13.0.0"
	out=$(run_xcs_url_sha "$T/clt-14.0.0.tar.gz" "" 2>&1 | norm)
	check_has d21-xcs-install-sha-empty "$out" "installed Command Line Tools 14.0.0"

	rm -rf "$PREFIX3" "$T/prefix3real"
	mkdir -p "$T/prefix3real"
	ln -sfn "$T/prefix3real" "$T/prefix3"
	out=$(run_xcs3_url "$T/src-2.7.0/CommandLineTools" 2>&1 | norm)
	check_eq d21-xcs-install-prefix-symlink "$out" "xcode-select: installed Command Line Tools 2.7.0 at @T@/prefix3/CommandLineTools-2.7.0"
	check_ok d21-xcs-install-prefix-symlink-real test -d "$T/prefix3real/CommandLineTools-2.7.0"
	run_xcs_link "$T/linkparent/link" -s "$DEV" >"$T/o" 2>&1
	check_eq d21-xcs-switch-linkparent-rc "$?" 0
	check_ok d21-xcs-switch-linkparent-target test "$(readlink "$T/linkparent-real/link")" = "$DEV"
	run_xcs_link "$T/subdir" -s "$DEV" >"$T/o" 2>&1
	rc=$?
	out=$(norm <"$T/o")
	check_eq d21-xcs-switch-linkdir-rc "$rc" 1
	check_has d21-xcs-switch-linkdir-msg "$out" "cannot create @T@/subdir:"
	ln -sfn "$T/gone-link" "$T/danglinglink"
	run_xcs_link "$T/danglinglink" -s "$DEV" >"$T/o" 2>&1
	check_eq d21-xcs-switch-dangling-rc "$?" 0
	check_ok d21-xcs-switch-dangling-target test "$(readlink "$T/danglinglink")" = "$DEV"
	run_xcs -s "$T/devsym" >"$T/o" 2>&1
	check_ok d21-xcs-switch-destsym test "$(readlink "$LINK")" = "$T/devsym"
	ln -sfn "$T/gone" "$LINK"
	run_xcs -r >"$T/o" 2>&1
	check_eq d21-xcs-reset-dangling-rc "$?" 0
	check_ok d21-xcs-reset-dangling-gone test ! -e "$LINK" && test ! -L "$LINK"
	ln -sfn "$PREFIX/CommandLineTools-3.0.0" "$PREFIX/CommandLineTools"
	out=$(run_xcs_url "$T/clt-8.1.0.tar.gz" 2>&1 | norm)
	check_has d21-xcs-install-activate-symlink "$out" "installed Command Line Tools 8.1.0"
	check_ok d21-xcs-install-activate-symlink-target test "$(readlink "$PREFIX/CommandLineTools")" = "$PREFIX/CommandLineTools-8.1.0"
	printf '%s\n' "$T/somewhere" >"$LINK"
	out=$(run_xcs -p 2>&1 | norm)
	check_eq d21-xcs-print-file "$out" "@T@/somewhere"
	printf '%s\nsecond\n\n' "$T/somewhere" >"$LINK"
	out=$(run_xcs -p 2>&1 | norm)
	check_eq d21-xcs-print-multiline "$out" "@T@/somewhere
second"
	if [ "$(id -u)" != 0 ]; then
		mkdir -p "$T/roprefix"
		chmod 500 "$T/roprefix"
		run_xcs_prefix "$T/roprefix" "$T/src-2.5.0/CommandLineTools" >"$T/o" 2>&1
		rc=$?
		out=$(norm <"$T/o")
		check_eq d21-xcs-perm-prefix-rc "$rc" 1
		check_has d21-xcs-perm-prefix-msg "$out" "cannot stage"
		chmod 700 "$T/roprefix"
		mkdir -p "$T/rolink"
		chmod 500 "$T/rolink"
		run_xcs_link "$T/rolink/link" -s "$DEV" >"$T/o" 2>&1
		rc=$?
		out=$(norm <"$T/o")
		check_eq d21-xcs-perm-link-rc "$rc" 1
		check_has d21-xcs-perm-link-msg "$out" "cannot create"
		chmod 700 "$T/rolink"
		cache_reset
		run_xcrun -f devtool >/dev/null 2>&1
		chmod 000 "$db"
		out=$(run_xcrun -f devtool 2>&1 | norm)
		check_eq d21-xcrun-perm-cache "$out" "@T@/dev/usr/bin/devtool"
		chmod 600 "$db"
	else
		say SKIP-permission-checks-as-root
	fi
}

xcrun_d21_devdir_checks() {
	run_xcrun_devdir "$T/xcode3" --show-sdk-path >"$T/o" 2>&1
	rc=$?
	check_eq d21-devdir-xcode-rc "$rc" 1
	check_has d21-devdir-xcode-msg "$(norm <"$T/o")" "invalid DEVELOPER_DIR path (@T@/xcode3/Contents/Developer), missing xcrun at: @T@/xcode3/Contents/Developer/usr/bin/xcrun"
	run_xcrun_devdir "$T/contents-only" --show-sdk-path >"$T/o" 2>&1
	rc=$?
	check_eq d21-devdir-contents-rc "$rc" 1
	check_has d21-devdir-contents-msg "$(norm <"$T/o")" "invalid DEVELOPER_DIR path (@T@/contents-only), missing xcrun at: @T@/contents-only/usr/bin/xcrun"
	run_xcrun_devdir "$T/xdfile" --show-sdk-path >"$T/o" 2>&1
	rc=$?
	check_eq d21-devdir-file-rc "$rc" 1
	check_eq d21-devdir-file-msg "$(norm <"$T/o")" "xcrun: error: unable to exec Xcode native xcrun (Not a directory)."
	run_xcrun_devdir "$T/dangling" --show-sdk-path >"$T/o" 2>&1
	rc=$?
	check_eq d21-devdir-dangling-rc "$rc" 1
	check_eq d21-devdir-dangling-msg "$(norm <"$T/o")" "xcrun: error: missing DEVELOPER_DIR path: @T@/dangling"
	run_xcrun_devdir "$T/noexec" --show-sdk-path >"$T/o" 2>&1
	rc=$?
	check_eq d21-devdir-noexec-rc "$rc" 1
	check_eq d21-devdir-noexec-msg "$(norm <"$T/o")" "xcrun: error: unable to exec Xcode native xcrun (Permission denied)."
	run_xcrun_devdir "$T/xcdir" --show-sdk-path >"$T/o" 2>&1
	rc=$?
	check_eq d21-devdir-xcdir-rc "$rc" 1
	check_eq d21-devdir-xcdir-msg "$(norm <"$T/o")" "xcrun: error: unable to exec Xcode native xcrun (Permission denied)."
	run_xcrun_devdir "$T/xdangling" --show-sdk-path >"$T/o" 2>&1
	rc=$?
	check_eq d21-devdir-xdangling-rc "$rc" 1
	check_has d21-devdir-xdangling-msg "$(norm <"$T/o")" "invalid DEVELOPER_DIR path (@T@/xdangling), missing xcrun at: @T@/xdangling/usr/bin/xcrun"
}

xcrun_d21_cli_checks() {
	out=$(run_xcrun --sdk --show-sdk-path 2>&1 | norm)
	check_has d21-sdk-eats-option "$out" "no utility name specified"
	out=$(run_xcrun --toolchain --sdk macosx --show-sdk-path 2>&1 | norm)
	check_has d21-toolchain-eats-option "$out" 'unable to find utility "macosx"'
	out=$(run_xcrun --version extra 2>&1 | norm)
	check_eq d21-version-extra "$out" "xcrun version 1."
	run_xcrun -h extra >"$T/o" 2>&1
	rc=$?
	check_eq d21-help-extra-rc "$rc" 0
	check_has d21-help-extra-usage "$(norm <"$T/o")" "Usage: xcrun [options]"
	run_xcrun -fn clang >"$T/o" 2>&1
	rc=$?
	check_eq d21-bundle-short-rc "$rc" 64
	check_has d21-bundle-short-msg "$(norm <"$T/o")" "unrecognized option: -fn"
	run_xcrun --sdk= --show-sdk-path >"$T/o" 2>&1
	rc=$?
	check_eq d21-sdk-empty-eq-rc "$rc" 64
	check_has d21-sdk-empty-eq-msg "$(norm <"$T/o")" "unrecognized option: --sdk="
	run_xcrun -k extra >"$T/o" 2>&1
	rc=$?
	check_eq d21-killcache-tool-rc "$rc" 72
	check_has d21-killcache-tool-msg "$(norm <"$T/o")" 'unable to find utility "extra"'
}

xcode_select_d21_cli_checks() {
	run_xcs -p extra >"$T/o" 2>&1
	rc=$?
	check_eq d21-xcs-print-extra-rc "$rc" 1
	check_has d21-xcs-print-extra-msg "$(norm <"$T/o")" "invalid argument 'extra'"
	run_xcs -v extra >"$T/o" 2>&1
	rc=$?
	check_eq d21-xcs-version-extra-rc "$rc" 1
	check_has d21-xcs-version-extra-msg "$(norm <"$T/o")" "invalid argument 'extra'"
	run_xcs -s "$DEV" b >"$T/o" 2>&1
	rc=$?
	check_eq d21-xcs-switch-extra-rc "$rc" 1
	check_has d21-xcs-switch-extra-msg "$(norm <"$T/o")" "invalid argument 'b'"
	run_xcs -p -r >"$T/o" 2>&1
	rc=$?
	check_eq d21-xcs-multi-print-reset-rc "$rc" 1
	check_has d21-xcs-multi-print-reset-msg "$(norm <"$T/o")" "cannot execute multiple actions"
	run_xcs --print-path --version >"$T/o" 2>&1
	rc=$?
	check_eq d21-xcs-multi-print-version-rc "$rc" 1
	check_has d21-xcs-multi-print-version-msg "$(norm <"$T/o")" "cannot execute multiple actions"
	run_xcs -x >"$T/o" 2>&1
	rc=$?
	check_eq d21-xcs-bad-short-rc "$rc" 1
	check_has d21-xcs-bad-short-msg "$(norm <"$T/o")" "invalid argument '-x'"
	run_xcs --install extra >"$T/o" 2>&1
	rc=$?
	check_eq d21-xcs-install-extra-rc "$rc" 1
	check_has d21-xcs-install-extra-msg "$(norm <"$T/o")" "invalid argument 'extra'"
	run_xcs -- >"$T/o" 2>&1
	rc=$?
	check_eq d21-xcs-dashdash-rc "$rc" 1
	check_has d21-xcs-dashdash-msg "$(norm <"$T/o")" "invalid argument '--'"
	run_xcs -- -p >"$T/o" 2>&1
	rc=$?
	check_eq d21-xcs-dashdash-first-rc "$rc" 1
	check_has d21-xcs-dashdash-first-msg "$(norm <"$T/o")" "invalid argument '--'"
	run_xcs -p -- >"$T/o" 2>&1
	rc=$?
	check_eq d21-xcs-dashdash-after-rc "$rc" 1
	check_has d21-xcs-dashdash-after-msg "$(norm <"$T/o")" "invalid argument '--'"
	run_xcs -s -- >"$T/o" 2>&1
	rc=$?
	check_eq d21-xcs-dashdash-value-rc "$rc" 1 1
	check_has d21-xcs-dashdash-value-msg "$(norm <"$T/o")" "invalid developer directory '--'"
	run_xcs -s -- foo >"$T/o" 2>&1
	rc=$?
	check_eq d21-xcs-dashdash-value-extra-rc "$rc" 1
	check_has d21-xcs-dashdash-value-extra-msg "$(norm <"$T/o")" "invalid argument 'foo'"
}

case $MODE in
host)
	XCRUN=${XCRUN:-}
	XCODE_SELECT=${XCODE_SELECT:-}
	if [ -z "$XCRUN" ]; then
		XCRUN=$(sh "$REPO/tools/clt/denim-xcrun.sh" "$T/build/xcrun" 2>"$T/xcrun-build.log" | tail -1)
	fi
	if [ -z "$XCODE_SELECT" ]; then
		XCODE_SELECT=$(sh "$REPO/tools/clt/denim-xcode-select.sh" "$T/build/xcode-select" 2>"$T/xcode-select-build.log" | tail -1)
	fi
	[ -x "$XCRUN" ] || { say NOTE xcrun-build-failed; sed -n '1,5p' "$T/xcrun-build.log" 2>/dev/null; exit 1; }
	[ -x "$XCODE_SELECT" ] || { say NOTE xcode-select-build-failed; sed -n '1,5p' "$T/xcode-select-build.log" 2>/dev/null; exit 1; }
	;;
guest)
	XCRUN=${XCRUN:-/usr/bin/xcrun}
	XCODE_SELECT=${XCODE_SELECT:-/usr/bin/xcode-select}
	[ -x "$XCRUN" ] || { say NOTE missing-xcrun; exit 1; }
	[ -x "$XCODE_SELECT" ] || { say NOTE missing-xcode-select; exit 1; }
	;;
*)
	echo "usage: $0 [host|guest]" >&2
	exit 2
	;;
esac

fixture
fixture_d21
fixture_d21_extra
times >"$T/t0"
start_s=$(date +%s)
xcrun_checks
xcode_select_checks
xcrun_d21_checks
xcs_d21_checks
xcrun_d21_devdir_checks
xcrun_d21_cli_checks
xcode_select_d21_cli_checks
times >"$T/t1"
end_s=$(date +%s)
cpu_of() { awk '{for(i=1;i<=NF;i++){split($i,a,"m"); s+=a[1]*60000+a[2]*1000}} END{printf "%d", s}' "$1"; }
cpu_ms=$(( $(cpu_of "$T/t1") - $(cpu_of "$T/t0") ))
say "elapsed $((end_s - start_s))s wall, ${cpu_ms}ms cpu"
if [ "$MODE" = host ] && [ "$cpu_ms" -ge 6000 ]; then
	say "CHECK-cpu-budget FAIL (${cpu_ms}ms)"
	FAILS=$((FAILS + 1))
fi
if [ "$FAILS" -eq 0 ]; then
	say GATE-OK
else
	say "GATE-FAIL checks=$FAILS"
	exit 1
fi
