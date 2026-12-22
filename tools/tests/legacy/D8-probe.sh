#!/bin/sh
# SPDX-License-Identifier: MPL-2.0
set -u
MODE=${1:-host}
REPO=$(CDPATH= cd -- "$(dirname -- "$0")/../.." && pwd -P)
T=$(mktemp -d "${TMPDIR:-/tmp}/d8probe.XXXXXX")
trap 'rm -rf "$T"' EXIT
CACHE=$T/cache
FAILS=0

say() { echo "D8-$*"; }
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
eq() { [ "$1" = "$2" ] && echo 1 || echo 0; }
has() {
	case $1 in
	*"$2"*) echo 1 ;;
	*) echo 0 ;;
	esac
}
norm() { sed "s|$T|@T@|g"; }

DEV=$T/dev
SDK=$DEV/SDKs/MacOSX.sdk
PLAT=$DEV/Platforms/MacOSX.platform
TC=$DEV/Toolchains/XcodeDefault.xctoolchain
CUSTOM=$DEV/Toolchains/My.xctoolchain
OTHER=$T/other.sdk
PREFIX=$T/prefix

mkexe() { printf '#!/bin/sh\necho %s\n' "$2" >"$1"; chmod +x "$1"; }

fixture() {
	mkdir -p "$DEV/usr/bin" "$SDK/usr/bin" "$PLAT/Developer/usr/bin" "$TC/usr/bin" "$CUSTOM/usr/bin" "$CACHE" "$T/home"
	printf '{"Version":"13.0","ProductBuildVersion":"13A100"}\n' >"$SDK/SDKSettings.json"
	printf '<plist><key>CFBundleShortVersionString</key><string>13.0</string></plist>\n' >"$PLAT/Info.plist"
	mkexe "$DEV/usr/bin/xcrun" xcrun
	mkexe "$DEV/usr/bin/devtool" devtool
	mkexe "$DEV/usr/bin/dualtool" devdir-dual
	mkexe "$DEV/usr/bin/envtool" 'SDK=$SDKROOT'
	mkexe "$SDK/usr/bin/sdktool" sdktool
	mkexe "$SDK/usr/bin/dualtool" sdk-dual
	mkexe "$PLAT/Developer/usr/bin/plattool" plattool
	mkexe "$TC/usr/bin/tctool" tctool
	mkexe "$TC/usr/bin/dualtool" toolchain-dual
	mkexe "$CUSTOM/usr/bin/mytool" mytool
	printf 'not executable\n' >"$DEV/usr/bin/notexec"
	mkdir -p "$T/home"
}

run_xcrun() {
	env -i PATH=/usr/bin:/bin TMPDIR="$CACHE" DEVELOPER_DIR="$DEV" HOME="$T/home" "$XCRUN" "$@"
}
run_xcrun_tc() {
	env -i PATH=/usr/bin:/bin TMPDIR="$CACHE" DEVELOPER_DIR="$DEV" HOME="$T/home" TOOLCHAINS=My "$XCRUN" "$@"
}
run_xcrun_sdkroot() {
	env -i PATH=/usr/bin:/bin TMPDIR="$CACHE" DEVELOPER_DIR="$DEV" HOME="$T/home" SDKROOT="$OTHER" "$XCRUN" "$@"
}
run_xcs() {
	env -i PATH=/usr/bin:/bin TMPDIR="$CACHE" XCODE_SELECT_CLT_PREFIX="$PREFIX" "$XCODE_SELECT" "$@"
}
run_xcs_url() {
	env -i PATH=/usr/bin:/bin TMPDIR="$CACHE" XCODE_SELECT_CLT_PREFIX="$PREFIX" XCODE_SELECT_CLT_URL="$1" "$XCODE_SELECT" --install
}

mkclt() {
	_ver=$1
	_d=$T/src-$_ver/CommandLineTools
	mkdir -p "$_d/usr/bin" "$_d/SDKs/MacOSX.sdk"
	mkexe "$_d/usr/bin/xcrun" "clt-$_ver"
	printf '{"Version":"%s"}\n' "$_ver" >"$_d/SDKs/MacOSX.sdk/SDKSettings.json"
	tar -czf "$T/clt-$_ver.tar.gz" -C "$T/src-$_ver" CommandLineTools
}

xcrun_checks() {
	out=$(run_xcrun -f devtool 2>&1 | norm)
	check xcrun-devtool "$(eq "$out" "@T@/dev/usr/bin/devtool")"

	out=$(run_xcrun -f sdktool 2>&1 | norm)
	check xcrun-sdk-before-devdir "$(eq "$out" "@T@/dev/SDKs/MacOSX.sdk/usr/bin/sdktool")"

	out=$(run_xcrun -f tctool 2>&1 | norm)
	check xcrun-toolchain-default "$(eq "$out" "@T@/dev/Toolchains/XcodeDefault.xctoolchain/usr/bin/tctool")"

	out=$(run_xcrun --toolchain My -f mytool 2>&1 | norm)
	check xcrun-toolchain-flag "$(eq "$out" "@T@/dev/Toolchains/My.xctoolchain/usr/bin/mytool")"

	out=$(run_xcrun_tc -f mytool 2>&1 | norm)
	check xcrun-toolchain-env "$(eq "$out" "@T@/dev/Toolchains/My.xctoolchain/usr/bin/mytool")"

	out=$(run_xcrun -f plattool 2>&1 | norm)
	check xcrun-platform "$(eq "$out" "@T@/dev/Platforms/MacOSX.platform/Developer/usr/bin/plattool")"

	out=$(run_xcrun -f dualtool 2>&1 | norm)
	check xcrun-toolchain-first "$(eq "$out" "@T@/dev/Toolchains/XcodeDefault.xctoolchain/usr/bin/dualtool")"

	out=$(run_xcrun -f sh 2>&1 | norm)
	check xcrun-path-fallback "$(eq "$out" "/bin/sh")"

	run_xcrun -f notexec >"$T/o" 2>&1
	rc=$?
	out=$(norm <"$T/o")
	check xcrun-nonexec-rc "$(eq "$rc" 72)"
	check xcrun-nonexec-msg "$(has "$out" 'unable to find utility "notexec"')"

	rm -rf "$CACHE"
	mkdir -p "$CACHE"
	out=$(run_xcrun -v -f sdktool 2>&1 | norm)
	check xcrun-trace-env "$(has "$out" "xcrun: note: SDKROOT = '@T@/dev/SDKs/MacOSX.sdk'")"
	check xcrun-trace-devdir "$(has "$out" "xcrun: note: DEVELOPER_DIR = '@T@/dev'")"
	check xcrun-trace-db "$(has "$out" "xcrun: note: xcrun_db = '@T@/cache/xcrun_db'")"
	check xcrun-trace-key "$(has "$out" "xcrun: note: database key is: sdktool|")"
	check xcrun-trace-search "$(has "$out" "xcrun: note: searching '@T@/dev/SDKs/MacOSX.sdk/usr/bin' for 'sdktool'")"
	check xcrun-cache-file "$(ok test -s "$CACHE/xcrun_db")"
	check xcrun-cache-entry "$(ok grep -q 'sdktool|' "$CACHE/xcrun_db")"

	out=$(run_xcrun -v -f sdktool 2>&1 | norm)
	check xcrun-cache-hit "$(has "$out" "xcrun: note: lookup resolved in '@T@/cache/xcrun_db' : '@T@/dev/SDKs/MacOSX.sdk/usr/bin/sdktool'")"

	rm -rf "$CACHE"
	mkdir -p "$CACHE"
	run_xcrun -n -f devtool >/dev/null 2>&1
	check xcrun-no-cache "$(ok test ! -e "$CACHE/xcrun_db")"

	printf 'junk|key\t/nonexistent\n' >"$CACHE/xcrun_db"
	run_xcrun -k -f devtool >/dev/null 2>&1
	check xcrun-kill-cache "$(ok test -z "$(grep junk "$CACHE/xcrun_db" 2>/dev/null)")"

	printf 'devtool|%s|%s|%s|\t%s\n' "$SDK" "$TC" "$DEV" "$DEV/usr/bin/notexec" >"$CACHE/xcrun_db"
	out=$(run_xcrun -v -f devtool 2>&1 | norm)
	check xcrun-stale-cache-ignored "$(has "$out" "@T@/dev/usr/bin/devtool")"

	out=$(run_xcrun --show-sdk-path 2>&1 | norm)
	check xcrun-show-sdk-path "$(eq "$out" "@T@/dev/SDKs/MacOSX.sdk")"
	out=$(run_xcrun --show-sdk-version 2>&1 | norm)
	check xcrun-show-sdk-version "$(eq "$out" "13.0")"
	out=$(run_xcrun --show-sdk-build-version 2>&1 | norm)
	check xcrun-show-sdk-build "$(eq "$out" "13A100")"
	out=$(run_xcrun --show-sdk-platform-path 2>&1 | norm)
	check xcrun-show-platform-path "$(eq "$out" "@T@/dev/Platforms/MacOSX.platform")"
	out=$(run_xcrun --show-sdk-platform-version 2>&1 | norm)
	check xcrun-show-platform-version "$(eq "$out" "13.0")"
	out=$(run_xcrun --show-toolchain-path 2>&1 | norm)
	check xcrun-show-toolchain "$(eq "$out" "@T@/dev/Toolchains/XcodeDefault.xctoolchain")"

	out=$(run_xcrun_sdkroot --show-sdk-path 2>&1 | norm)
	check xcrun-sdkroot-env "$(eq "$out" "@T@/other.sdk")"
	out=$(run_xcrun_sdkroot --sdk macosx --show-sdk-path 2>&1 | norm)
	check xcrun-sdk-flag-beats-sdkroot "$(eq "$out" "@T@/dev/SDKs/MacOSX.sdk")"

	out=$(run_xcrun envtool 2>&1 | norm)
	check xcrun-sdkroot-propagation "$(eq "$out" "SDK=@T@/dev/SDKs/MacOSX.sdk")"

	out=$(run_xcrun --version 2>&1)
	check xcrun-version "$(eq "$out" "xcrun version 1.")"
}

xcode_select_checks() {
	out=$(env -i PATH=/usr/bin:/bin DEVELOPER_DIR="$DEV" "$XCODE_SELECT" -p 2>&1 | norm)
	check xcs-print-path "$(eq "$out" "@T@/dev")"

	out=$(run_xcs -v 2>&1)
	check xcs-version "$(eq "$out" "xcode-select version 1.")"

	run_xcs -s /nonexistent >"$T/o" 2>&1
	rc=$?
	out=$(norm <"$T/o")
	check xcs-switch-invalid-rc "$(eq "$rc" 1)"
	check xcs-switch-invalid-msg "$(has "$out" "invalid developer directory '/nonexistent'")"

	run_xcs --install >"$T/o" 2>&1
	rc=$?
	out=$(norm <"$T/o")
	check xcs-install-no-url-rc "$(eq "$rc" 1)"
	check xcs-install-no-url-msg "$(has "$out" "no Command Line Tools archive configured")"

	rm -rf "$PREFIX"
	mkdir -p "$PREFIX"
	out=$(run_xcs --list 2>&1 | norm)
	check xcs-list-empty "$(has "$out" "no Command Line Tools versions installed")"

	mkclt 1.2.3
	out=$(run_xcs_url "$T/clt-1.2.3.tar.gz" 2>&1 | norm)
	check xcs-install-123 "$(eq "$out" "xcode-select: installed Command Line Tools 1.2.3 at @T@/prefix/CommandLineTools-1.2.3")"
	check xcs-install-tree "$(ok test -x "$PREFIX/CommandLineTools-1.2.3/usr/bin/xcrun")"
	check xcs-install-link "$(eq "$(readlink "$PREFIX/CommandLineTools")" "$PREFIX/CommandLineTools-1.2.3")"

	mkclt 2.0.0
	out=$(run_xcs_url "$T/clt-2.0.0.tar.gz" 2>&1 | norm)
	check xcs-install-200 "$(eq "$out" "xcode-select: installed Command Line Tools 2.0.0 at @T@/prefix/CommandLineTools-2.0.0")"

	out=$(run_xcs --list 2>&1 | norm)
	expected="1.2.3 @T@/prefix/CommandLineTools-1.2.3
2.0.0 @T@/prefix/CommandLineTools-2.0.0 (active)"
	check xcs-list-two "$(eq "$out" "$expected")"

	out=$(run_xcs --switch-version 1.2.3 2>&1 | norm)
	check xcs-switch-version "$(eq "$out" "xcode-select: switched to Command Line Tools 1.2.3")"
	check xcs-switch-link "$(eq "$(readlink "$PREFIX/CommandLineTools")" "$PREFIX/CommandLineTools-1.2.3")"
	out=$(run_xcs --list 2>&1 | norm)
	check xcs-list-active "$(has "$out" "1.2.3 @T@/prefix/CommandLineTools-1.2.3 (active)")"

	run_xcs --switch-version 9.9.9 >"$T/o" 2>&1
	rc=$?
	out=$(norm <"$T/o")
	check xcs-switch-missing-rc "$(eq "$rc" 1)"
	check xcs-switch-missing-msg "$(has "$out" "version '9.9.9' is not installed")"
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
xcrun_checks
xcode_select_checks
if [ "$FAILS" -eq 0 ]; then
	say GATE-OK
else
	say "GATE-FAIL checks=$FAILS"
	exit 1
fi
