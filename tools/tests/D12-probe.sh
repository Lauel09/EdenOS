#!/bin/sh
# SPDX-License-Identifier: MPL-2.0
set -u
MODE=${1:-host}
REPO=$(CDPATH= cd -- "$(dirname -- "$0")/../.." && pwd -P)
T=$(mktemp -d "${TMPDIR:-/tmp}/d12probe.XXXXXX")
trap 'rm -rf "$T"' EXIT
CACHE=$T/cache
FAILS=0
DEV=$T/dev
PREFIX=$T/prefix

say() { echo "D12-$*"; }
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

mkexe() { printf '#!/bin/sh\n%s\n' "$2" >"$1"; chmod +x "$1"; }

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

fixture() {
	mkdir -p "$DEV/usr/bin" "$DEV/SDKs/MacOSX.sdk" "$DEV/SDKs/MacOSX15.0.sdk" \
		"$DEV/SDKs/MacOSX14.0.sdk" "$DEV/SDKs/iPhoneOS18.0.sdk" "$DEV/Platforms/MacOSX.platform/Developer/usr/bin" \
		"$DEV/Toolchains/XcodeDefault.xctoolchain/usr/bin" "$DEV/Toolchains/Swift.xctoolchain/usr/bin" \
		"$CACHE" "$T/home" "$T/other.sdk" "$PREFIX"
	printf '{"CanonicalName":"macosx26.0","Version":"26.0","ProductBuildVersion":"26A1"}\n' >"$DEV/SDKs/MacOSX.sdk/SDKSettings.json"
	printf '{"CanonicalName":"macosx15.0","Version":"15.0","ProductBuildVersion":"15A1"}\n' >"$DEV/SDKs/MacOSX15.0.sdk/SDKSettings.json"
	printf '<plist><dict><key>Version</key><string>14.0</string></dict></plist>\n' >"$DEV/SDKs/MacOSX14.0.sdk/SDKSettings.plist"
	printf '{"CanonicalName":"iphoneos18.0","Version":"18.0","ProductBuildVersion":"18A1"}\n' >"$DEV/SDKs/iPhoneOS18.0.sdk/SDKSettings.json"
	printf '{"CanonicalName":"macosx26.0","Version":"26.0"}\n' >"$T/other.sdk/SDKSettings.json"
	printf '<plist><dict><key>CFBundleShortVersionString</key><string>26.0</string></dict></plist>\n' >"$DEV/Platforms/MacOSX.platform/Info.plist"
	printf '<plist><dict><key>CFBundleIdentifier</key><string>com.example.swift</string></dict></plist>\n' >"$DEV/Toolchains/Swift.xctoolchain/Info.plist"
	mkexe "$DEV/usr/bin/xcrun" xcrun
	mkexe "$DEV/usr/bin/envtool" 'echo SDK=$SDKROOT MANPATH=$MANPATH'
	mkexe "$DEV/usr/bin/devtool" devtool
	mkexe "$DEV/Toolchains/XcodeDefault.xctoolchain/usr/bin/tctool" tctool
	mkexe "$DEV/Toolchains/Swift.xctoolchain/usr/bin/swifttool" swifttool
	mkexe "$DEV/Platforms/MacOSX.platform/Developer/usr/bin/plattool" plattool
	mkclt 2.5.0 json
	mkclt 3.0.0 plist
	mkclt 9.9.9 json
	mkclt 4.0.0 json
}

run_xcrun() {
	env -i PATH=/usr/bin:/bin TMPDIR="$CACHE" DEVELOPER_DIR="$DEV" HOME="$T/home" "$XCRUN" "$@"
}
run_xcrun_tc() {
	_tc=$1
	shift
	env -i PATH=/usr/bin:/bin TMPDIR="$CACHE" DEVELOPER_DIR="$DEV" HOME="$T/home" TOOLCHAINS="$_tc" "$XCRUN" "$@"
}
run_xcrun_sdkroot() {
	_sdk=$1
	shift
	env -i PATH=/usr/bin:/bin TMPDIR="$CACHE" DEVELOPER_DIR="$DEV" HOME="$T/home" SDKROOT="$_sdk" "$XCRUN" "$@"
}
run_xcs() {
	env -i PATH=/usr/bin:/bin TMPDIR="$CACHE" XCODE_SELECT_CLT_PREFIX="$PREFIX" "$XCODE_SELECT" "$@"
}
run_xcs_url() {
	env -i PATH=/usr/bin:/bin TMPDIR="$CACHE" XCODE_SELECT_CLT_PREFIX="$PREFIX" XCODE_SELECT_CLT_URL="$1" "$XCODE_SELECT" --install
}
run_xcs_url_sha() {
	env -i PATH=/usr/bin:/bin TMPDIR="$CACHE" XCODE_SELECT_CLT_PREFIX="$PREFIX" XCODE_SELECT_CLT_URL="$1" XCODE_SELECT_CLT_SHA256="$2" "$XCODE_SELECT" --install
}

xcrun_checks() {
	out=$(run_xcrun --show-sdk-path 2>&1 | norm)
	check xcrun-default-sdk "$(eq "$out" "@T@/dev/SDKs/MacOSX.sdk")"
	out=$(run_xcrun --sdk macosx --show-sdk-path 2>&1 | norm)
	check xcrun-sdk-bare "$(eq "$out" "@T@/dev/SDKs/MacOSX.sdk")"
	out=$(run_xcrun --sdk macosx15.0 --show-sdk-path 2>&1 | norm)
	check xcrun-sdk-exact "$(eq "$out" "@T@/dev/SDKs/MacOSX15.0.sdk")"
	run_xcrun --sdk macosx15 --show-sdk-path >"$T/o" 2>&1
	rc=$?
	out=$(norm <"$T/o")
	check xcrun-sdk-no-prefix-rc "$(eq "$rc" 1)"
	check xcrun-sdk-no-prefix-msg "$(has "$out" 'xcrun: error: SDK "macosx15" cannot be located')"
	check xcrun-sdk-no-prefix-lookup "$(has "$out" "unable to lookup item 'Path' in SDK 'macosx15'")"
	out=$(run_xcrun --sdk "$T/other.sdk" --show-sdk-path 2>&1 | norm)
	check xcrun-sdk-path "$(eq "$out" "@T@/other.sdk")"
	out=$(run_xcrun --sdk "$T/other.sdk" --show-sdk-version 2>&1 | norm)
	check xcrun-sdk-path-version "$(eq "$out" "26.0")"
	out=$(run_xcrun_sdkroot macosx15.0 --show-sdk-path 2>&1 | norm)
	check xcrun-sdkroot-name "$(eq "$out" "@T@/dev/SDKs/MacOSX15.0.sdk")"
	out=$(run_xcrun_sdkroot /nonexistent --show-sdk-path 2>&1 | norm)
	check xcrun-sdkroot-path "$(eq "$out" "/nonexistent")"
	out=$(run_xcrun --sdk macosx26.0 --show-sdk-version 2>&1 | norm)
	check xcrun-sdk-version "$(eq "$out" "26.0")"
	out=$(run_xcrun --sdk macosx15.0 --show-sdk-build-version 2>&1 | norm)
	check xcrun-sdk-build "$(eq "$out" "15A1")"
	out=$(run_xcrun --sdk macosx14.0 --show-sdk-version 2>&1 | norm)
	check xcrun-sdk-plist-version "$(eq "$out" "14.0")"
	out=$(run_xcrun --sdk macosx --show-sdk-platform-path 2>&1 | norm)
	check xcrun-platform "$(eq "$out" "@T@/dev/Platforms/MacOSX.platform")"
	out=$(run_xcrun_tc com.example.swift -f swifttool 2>&1 | norm)
	check xcrun-toolchain-id "$(eq "$out" "@T@/dev/Toolchains/Swift.xctoolchain/usr/bin/swifttool")"
	out=$(run_xcrun --toolchain Swift -f swifttool 2>&1 | norm)
	check xcrun-toolchain-name "$(eq "$out" "@T@/dev/Toolchains/Swift.xctoolchain/usr/bin/swifttool")"
	out=$(run_xcrun --toolchain bogus --show-toolchain-path 2>&1 | norm)
	check xcrun-toolchain-bogus-display "$(eq "$out" "@T@/dev/Toolchains/XcodeDefault.xctoolchain")"
	out=$(run_xcrun envtool 2>&1 | norm)
	check xcrun-manpath "$(eq "$out" "SDK=@T@/dev/SDKs/MacOSX.sdk MANPATH=@T@/dev/SDKs/MacOSX.sdk/usr/share/man:@T@/dev/usr/share/man:@T@/dev/Toolchains/XcodeDefault.xctoolchain/usr/share/man:")"
	out=$(run_xcrun -f /bin/sh 2>&1 | norm)
	check xcrun-abs-path "$(eq "$out" "/bin/sh")"
	rm -rf "$CACHE"
	mkdir -p "$CACHE"
	out=$(run_xcrun_tc XcodeDefault -v -f devtool 2>&1 | norm)
	check xcrun-cache-key "$(has "$out" "xcrun: note: database key is: devtool|@T@/dev/SDKs/MacOSX.sdk|XcodeDefault|@T@/dev|")"
	run_xcrun --sdk bogus -f devtool >"$T/o" 2>"$T/e"
	rc=$?
	out=$(norm <"$T/o")
	err=$(norm <"$T/e")
	check xcrun-bad-sdk-run-rc "$(eq "$rc" 0)"
	check xcrun-bad-sdk-run-path "$(eq "$out" "@T@/dev/usr/bin/devtool")"
	check xcrun-bad-sdk-run-msg "$(has "$err" 'xcrun: error: SDK "bogus" cannot be located')"
	run_xcrun --sdk bogus --show-sdk-path >"$T/o" 2>&1
	rc=$?
	out=$(norm <"$T/o")
	check xcrun-bad-sdk-show-rc "$(eq "$rc" 1)"
	check xcrun-bad-sdk-show-msg "$(has "$out" 'xcrun: error: unable to lookup item')"
}

xcode_select_checks() {
	out=$(run_xcs_url "$T/clt-3.0.0.tar.gz" 2>&1 | norm)
	check xcs-install-plist-version "$(eq "$out" "xcode-select: installed Command Line Tools 3.0.0 at @T@/prefix/CommandLineTools-3.0.0")"
	check xcs-install-plist-tree "$(ok test -x "$PREFIX/CommandLineTools-3.0.0/usr/bin/xcrun")"
	n=$(run_xcs --list 2>/dev/null | wc -l | tr -d ' ')
	check xcs-list-one "$(eq "$n" 1)"
	out=$(run_xcs_url "$T/clt-3.0.0.tar.gz" 2>&1 | norm)
	check xcs-reinstall-note "$(has "$out" "already installed")"
	n=$(run_xcs --list 2>/dev/null | wc -l | tr -d ' ')
	check xcs-reinstall-single "$(eq "$n" 1)"
	run_xcs_url "$T/clt-2.5.0.tar.gz" >/dev/null 2>&1
	out=$(run_xcs --switch-version latest 2>&1 | norm)
	check xcs-switch-latest "$(eq "$out" "xcode-select: switched to Command Line Tools 3.0.0")"
	out=$(run_xcs --list 2>&1 | norm)
	check xcs-latest-active "$(has "$out" "3.0.0 @T@/prefix/CommandLineTools-3.0.0 (active)")"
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
	check xcs-install-dir "$(eq "$out" "xcode-select: installed Command Line Tools 4.0.0 at @T@/prefix/CommandLineTools-4.0.0")"
	left=$(ls -a "$PREFIX" 2>/dev/null | grep -c '^\.CommandLineTools')
	check xcs-no-staging-leftovers "$(eq "$left" 0)"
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
times >"$T/t0"
start_s=$(date +%s)
xcrun_checks
xcode_select_checks
times >"$T/t1"
end_s=$(date +%s)
cpu_of() { awk '{for(i=1;i<=NF;i++){split($i,a,"m"); s+=a[1]*60000+a[2]*1000}} END{printf "%d", s}' "$1"; }
cpu_ms=$(( $(cpu_of "$T/t1") - $(cpu_of "$T/t0") ))
say "elapsed $((end_s - start_s))s wall, ${cpu_ms}ms cpu"
if [ "$MODE" = host ] && [ "$cpu_ms" -ge 2000 ]; then
	say "CHECK-cpu-budget FAIL (${cpu_ms}ms)"
	FAILS=$((FAILS + 1))
fi
if [ "$FAILS" -eq 0 ]; then
	say GATE-OK
else
	say "GATE-FAIL checks=$FAILS"
	exit 1
fi
